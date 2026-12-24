#include "AudioFiles.h"
#include <stdexcept>
#include <thread>

namespace es
{

static juce::String sampleAt (double seconds) { return juce::String ((juce::int64) std::llround (seconds * engineSampleRate)); }

ScratchFolder::ScratchFolder()
    : dir (AppPaths::temp().getChildFile ("lavoro-" + juce::Uuid().toString()))
{
    if (dir.createDirectory().wasOk()) inUse = dir.getChildFile (AppPaths::inUseName).createOutputStream();
}

ScratchFolder::~ScratchFolder()
{
    inUse.reset();
    dir.deleteRecursively();
}

//==============================================================================
static constexpr int bytesPerFrame = 2 * (int) sizeof (float);

RawReader::RawReader (const juce::File& f) : in (f)
{
    if (! in.openedOk()) throw std::runtime_error ("Impossibile leggere i dati temporanei su disco.");
    frames = in.getTotalLength() / bytesPerFrame;
}

void RawReader::read (int64_t start, int count, float* left, float* right)
{
    buffer.resize ((size_t) count * 2);
    const int bytes = count * bytesPerFrame;
    if (! in.setPosition (start * bytesPerFrame) || in.read (buffer.data(), bytes) != bytes)
        throw std::runtime_error ("Impossibile leggere i dati temporanei su disco.");
    for (size_t i = 0; i < (size_t) count; ++i) { left[i] = buffer[2 * i]; right[i] = buffer[2 * i + 1]; }
}

static constexpr const char* diskFull = "Impossibile scrivere i dati temporanei: controlla lo spazio libero sul disco.";

RawWriter::RawWriter (const juce::File& f) : out (f)
{
    if (! out.openedOk() || ! out.setPosition (0) || ! out.truncate().wasOk()) throw std::runtime_error (diskFull);
}

void RawWriter::write (const float* left, const float* right, int count)
{
    buffer.resize ((size_t) count * 2);
    for (size_t i = 0; i < (size_t) count; ++i)
    {
        // un valore non numerico rovinerebbe tutto il resto della catena
        const float l = std::isfinite (left[i]) ? left[i] : 0.0f, r = std::isfinite (right[i]) ? right[i] : 0.0f;
        buffer[2 * i] = l;
        buffer[2 * i + 1] = r;
        maximum = std::max (maximum, std::max (std::abs (l), std::abs (r)));
    }
    if (! out.write (buffer.data(), (size_t) count * (size_t) bytesPerFrame)) throw std::runtime_error (diskFull);
}

void RawWriter::close()
{
    out.flush();
    if (out.getStatus().failed()) throw std::runtime_error (diskFull);
}

//==============================================================================
struct FfmpegRun { bool started = false, ok = false; juce::String log; };

static FfmpegRun runFfmpeg (const juce::StringArray& arguments, const CancelToken& cancel, const char* logLevel = "error")
{
    FfmpegRun run;
    juce::StringArray command { AppPaths::ffmpeg().getFullPathName(), "-nostdin", "-hide_banner", "-loglevel", logLevel, "-y" };
    command.addArray (arguments);
    juce::ChildProcess process;
    if (! process.start (command, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr)) return run;
    run.started = true;

    // i messaggi vanno letti di continuo: con un file danneggiato riempirebbero il canale e ffmpeg si fermerebbe
    std::thread reader ([&process, &run] { run.log = process.readAllProcessOutput(); });
    while (process.isRunning())
    {
        if (cancel.isCancelled()) process.kill();
        juce::Thread::sleep (15);
    }
    reader.join();
    run.ok = process.getExitCode() == 0 && ! cancel.isCancelled();
    if (run.log.isNotEmpty()) juce::Logger::writeToLog ("ffmpeg: " + run.log);
    return run;
}

static juce::String ffmpegMissing()
{
    return utf8 ("Manca il componente ffmpeg.exe nella cartella \"tools\" del programma.");
}

/** Vero se la prima traccia audio ha un solo canale. ffmpeg senza uscita elenca le tracce, una per riga. */
static bool isMono (const juce::File& input, const CancelToken& cancel)
{
    for (const auto& line : juce::StringArray::fromLines (runFfmpeg ({ "-i", input.getFullPathName() }, cancel, "info").log))
        if (line.trimStart().startsWith ("Stream #0:") && line.contains (" Audio: "))
        {
            for (const auto& part : juce::StringArray::fromTokens (line.fromFirstOccurrenceOf (" Audio: ", false, false), ",", {}))
                if (part.trim() == "mono" || part.trim() == "1 channels") return true;
            return false;
        }
    return false;
}

juce::String decodeAudio (const juce::File& input, const juce::File& rawOutput, double startSeconds,
                          std::optional<double> endSeconds, const CancelToken& cancel)
{
    // asetpts azzera i tempi del contenitore: il taglio conta i campioni decodificati, come se si aprisse il file intero
    // un brano mono va copiato sui due lati a volume pieno: la conversione automatica lo abbasserebbe di 3 dB
    const juce::String toStereo = isMono (input, cancel) ? "aformat=sample_fmts=flt,pan=stereo|c0=c0|c1=c0" : "aformat=sample_fmts=flt:channel_layouts=stereo";
    if (cancel.isCancelled()) return {};
    juce::String filter = "aresample=" + juce::String (engineSampleRate) + "," + toStereo + ",asetpts=N/SR/TB";
    if (startSeconds > 0.0 || endSeconds.has_value())
    {
        filter << ",atrim=start_sample=" << sampleAt (startSeconds);
        if (endSeconds.has_value()) filter << ":end_sample=" << sampleAt (*endSeconds);
    }
    const auto run = runFfmpeg ({ "-i", input.getFullPathName(), "-map", "0:a:0", "-vn", "-af", filter,
                                  "-f", "f32le", rawOutput.getFullPathName() }, cancel);
    if (cancel.isCancelled()) return {};
    if (! run.started) return ffmpegMissing();
    if (! run.ok)
    {
        if (run.log.contains ("matches no streams")) return "Il file non contiene una traccia audio.";
        if (run.log.contains ("No space left")) return diskFull;
        return "Impossibile leggere il file audio: formato non riconosciuto o file danneggiato.";
    }
    if (rawOutput.getSize() < bytesPerFrame)
        return startSeconds > 0.0 ? utf8 ("L'inizio scelto \xc3\xa8 oltre la fine del brano.") : juce::String ("Il file audio \"" + input.getFileName() + "\" non contiene suono.");
    return {};
}

juce::String encodeAudio (const juce::File& raw, const juce::File& output, OutputFormat format, float gain, const CancelToken& cancel)
{
    juce::StringArray arguments { "-f", "f32le", "-ar", juce::String (engineSampleRate), "-ac", "2", "-i", raw.getFullPathName() };
    if (gain != 1.0f) arguments.addArray ({ "-af", "volume=" + juce::String (gain, 6) + ":precision=float" });
    if (format == OutputFormat::wav)       arguments.addArray ({ "-c:a", "pcm_f32le", "-rf64", "auto" });
    else if (format == OutputFormat::flac) arguments.addArray ({ "-c:a", "flac", "-sample_fmt", "s32", "-bits_per_raw_sample", "24" });
    else                                   arguments.addArray ({ "-c:a", "libmp3lame", "-b:a", "320k" });
    arguments.add (output.getFullPathName());
    const auto run = runFfmpeg (arguments, cancel);
    if (cancel.isCancelled()) return {};
    if (! run.started) return ffmpegMissing();
    if (! run.ok) return "Impossibile scrivere \"" + output.getFileName() + "\": controlla lo spazio libero e i permessi della cartella.";
    return {};
}

} // namespace es
