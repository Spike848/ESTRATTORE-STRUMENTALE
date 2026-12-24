// Prove del motore completo su un breve suono generato: formati, nomi, intervalli, errori, annullamento, file parziali.
//   EngineRobust <cartella di prova> [cpu]
#include "../Source/Engine/AudioFiles.h"
#include <cstdio>
#include <random>

using namespace es;

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
    std::fflush (stdout);
    if (! ok) ++failures;
}

static std::vector<float> samples (const juce::File& f)
{
    ScratchFolder scratch;
    const auto raw = scratch.file ("x");
    if (decodeAudio (f, raw, 0.0, {}, {}).isNotEmpty()) return {};
    RawReader r (raw);
    std::vector<float> l ((size_t) r.length()), all (l);
    r.read (0, (int) r.length(), l.data(), all.data());
    l.insert (l.end(), all.begin(), all.end());
    return l;
}

static int tempFolders()
{
    return AppPaths::temp().findChildFiles (juce::File::findDirectories, false, "lavoro-*").size();
}

int wmain (int argc, wchar_t** argv)
{
    const juce::StringArray args (argv + 1, argc - 1);
    const juce::File dir (args[0]);
    dir.createDirectory();
    const int tempBefore = tempFolders();
    const auto source = dir.getChildFile (utf8 ("Canzone d'\xc3\xa8state \xe2\x80\x93 prova & 100%.wav"));
    {
        const auto raw = dir.getChildFile ("sorgente.raw");
        RawWriter w (raw);
        std::mt19937 rng (3);
        std::normal_distribution<float> noise (0.0f, 0.1f);
        std::vector<float> l (44100 * 8), r (l);
        for (size_t i = 0; i < l.size(); ++i)
        {
            const float tone = 0.9f * std::sin (0.0314f * (float) i);
            l[i] = tone + noise (rng);   // supera 1: serve anche a provare che non si taglia
            r[i] = 0.7f * tone + noise (rng);
        }
        w.write (l.data(), r.data(), (int) l.size());
        w.close();
        check (encodeAudio (raw, source, OutputFormat::wav, 1.0f, {}).isEmpty(), "sorgente creata");
        raw.deleteFile();
    }
    {
        // un file mono deve uscire uguale sui due lati e allo stesso livello, anche se va ricampionato
        const auto mono = dir.getChildFile ("mono.wav");
        juce::ChildProcess p;
        p.start (juce::StringArray { AppPaths::ffmpeg().getFullPathName(), "-nostdin", "-v", "error", "-y", "-f", "lavfi", "-i", "sine=440:r=48000:d=1", "-af", "volume=4",
                                     "-ac", "1", "-c:a", "pcm_f32le", mono.getFullPathName() });
        p.readAllProcessOutput();
        ScratchFolder scratch;
        const auto raw = scratch.file ("mono.raw");
        const auto error = decodeAudio (mono, raw, 0.0, {}, {});
        float peak = 0.0f, difference = 0.0f;
        int64_t length = 0;
        if (error.isEmpty())
        {
            RawReader r (raw);
            length = r.length();
            std::vector<float> l ((size_t) length), right (l);
            r.read (0, (int) length, l.data(), right.data());
            for (size_t i = 0; i < l.size(); ++i) { difference = std::max (difference, std::abs (l[i] - right[i])); if (i > 2000 && i + 2000 < l.size()) peak = std::max (peak, std::abs (l[i])); }
        }
        check (length == 44100 && difference == 0.0f && std::abs (peak - 0.5f) < 0.005f, "mono: livello conservato, picco " + juce::String (peak, 4) + " (atteso 0,5) " + error);   // sine di ffmpeg ha ampiezza 1/8
    }
    juce::MemoryBlock before, after;
    source.loadFileAsData (before);

    auto engine = createSeparatorEngine();
    SeparationRequest q;
    q.input = source;
    q.outputDir = dir.getChildFile ("uscita");
    q.options.modelId = "inst_hq_1";
    q.options.device = args.contains ("cpu") ? Device::cpu : Device::gpu;
    q.options.startSeconds = 1.25;
    q.options.endSeconds = 6.5;

    double last = -1.0;
    bool monotone = true;
    const auto progress = [&] (const Progress& p) { if (p.fraction < last) monotone = false; last = p.fraction; };
    auto a = engine->separate (q, progress, {});
    check (a.outcome == Outcome::ok, "separazione wav " + a.error + a.warning);
    check (monotone && last == 1.0, "avanzamento crescente fino a 1");
    check (a.deviceUsed == q.options.device, "dispositivo richiesto");
    const auto o = samples (a.files.original), v = samples (a.files.vocals), s = samples (a.files.instrumental), whole = samples (source);
    check (o.size() == 2 * (size_t) std::lround (5.25 * 44100) && v.size() == o.size() && s.size() == o.size(), "stessa lunghezza, esatta al campione");
    float worst = 0.0f, shift = 0.0f;
    for (size_t i = 0; i < o.size() && v.size() == o.size() && s.size() == o.size(); ++i) worst = std::max (worst, std::abs (o[i] - v[i] - s[i]));
    for (size_t i = 0; i < o.size() / 2; ++i) shift = std::max (shift, std::abs (o[i] - whole[i + 55125]));
    check (worst < 1.0e-5f, "voce + strumentale = originale (errore massimo " + juce::String (worst, 9) + ")");
    check (shift == 0.0f, "l'intervallo parte dal campione giusto");

    auto b = engine->separate (q, {}, {});
    check (b.outcome == Outcome::ok && b.files.vocals != a.files.vocals && a.files.vocals.existsAsFile(), "secondo giro: nuovo nome " + b.files.vocals.getFileName());

    for (auto format : { OutputFormat::flac, OutputFormat::mp3 })
    {
        auto r = q;
        r.options.format = format;
        r.baseName = "prova: formato?";
        const auto c = engine->separate (r, {}, {});
        const auto x = samples (c.files.original);
        float peak = 0.0f;
        for (float y : x) peak = std::max (peak, std::abs (y));
        check (c.outcome == Outcome::ok && c.files.vocals.hasFileExtension (toString (format)) && ! x.empty(),
               toString (format) + ": " + c.files.vocals.getFileName() + ", picco " + juce::String (peak, 3) + ", avviso: " + c.warning + c.error);
    }

    const auto filesBefore = q.outputDir.getNumberOfChildFiles (juce::File::findFiles);
    for (double at : { 0.0, 0.3, 0.96, 0.98 })
    {
        CancelToken token;
        const auto c = engine->separate (q, [&] (const Progress& p) { if (p.fraction >= at) token.cancel(); }, token);
        check (c.outcome == Outcome::cancelled && c.error.isEmpty(), "annullato al " + juce::String (at * 100.0, 0) + "%");
    }
    {
        // annullato a meta' di un blocco: il calcolo in corso si deve fermare senza aspettarne la fine
        auto r = q;
        r.options.modelId = args.contains ("cpu") ? "alta" : "inst_hq_1";
        CancelToken token;
        std::atomic<juce::uint32> asked { 0 };
        std::atomic<bool> separating { false }, over { false };
        std::thread stopper ([&]
        {
            while (! separating && ! over) juce::Thread::sleep (5);
            juce::Thread::sleep (args.contains ("cpu") ? 25000 : 300);   // dopo l'apertura del modello
            asked = juce::Time::getMillisecondCounter();
            token.cancel();
        });
        const auto c = engine->separate (r, [&] (const Progress& p) { if (p.message.startsWith ("Separo")) separating = true; }, token);
        const auto end = juce::Time::getMillisecondCounter();
        over = true;
        stopper.join();
        check (c.outcome == Outcome::cancelled && c.warning.isEmpty() && end - asked < 3000,
               "annullato durante il calcolo di " + r.options.modelId + ": fermo dopo " + juce::String ((int) (end - asked)) + " ms " + c.error);
    }
    if (isInstalled ("massima"))
    {
        auto big = q;
        big.options.modelId = "massima";
        big.options.endSeconds = 3.25;
        for (double at : { 0.1, 0.5 })
        {
            CancelToken token;
            const auto c = engine->separate (big, [&] (const Progress& p) { if (p.fraction >= at) token.cancel(); }, token);
            check (c.outcome == Outcome::cancelled, "massima annullata al " + juce::String (at * 100.0, 0) + "%");
        }
        // blocchi troppo lunghi per la memoria o modello guasto: qui si prova solo che un giro completo riesca
        double seen = -1.0;
        juce::StringArray messages;
        const auto c = engine->separate (big, [&] (const Progress& p) { if (p.fraction < seen) monotone = false; seen = p.fraction; messages.addIfNotAlreadyThere (p.message); }, {});
        check (c.outcome == Outcome::ok && monotone && c.deviceUsed == q.options.device, "massima completa: " + messages.joinIntoString (" / ") + c.error + c.warning);
        for (const auto& f : { c.files.original, c.files.vocals, c.files.instrumental }) f.deleteFile();   // creati da questa prova
        engine->releaseModels();
    }
    auto expectError = [&] (SeparationRequest r, const char* what)
    {
        const auto c = engine->separate (r, {}, {});
        check (c.outcome == Outcome::failed && c.error.isNotEmpty(), juce::String (what) + ": " + c.error);
    };
    auto r = q; r.options.startSeconds = 100.0; r.options.endSeconds.reset();
    expectError (r, "inizio oltre la fine");
    r = q; r.options.endSeconds = 0.5;
    expectError (r, "fine prima dell'inizio");
    const auto text = dir.getChildFile ("testo.mp3");
    text.replaceWithText ("non sono musica");
    r = q; r.input = text;
    expectError (r, "file non audio");
    r = q; r.input = dir.getChildFile ("manca.wav");
    expectError (r, "file mancante");
    r = q; r.outputDir = text.getChildFile ("sotto");
    expectError (r, "cartella impossibile");
    r = q; r.options.modelId = "nulla";
    expectError (r, "modello sconosciuto");
    check (q.outputDir.getNumberOfChildFiles (juce::File::findFiles) == filesBefore, "nessun file parziale dopo errori e annullamenti");

    r = q; r.options.startSeconds = 1.0; r.options.endSeconds = 1.05; r.baseName = "cortissimo";
    const auto tiny = engine->separate (r, {}, {});
    check (tiny.outcome == Outcome::ok && samples (tiny.files.vocals).size() == 2 * 2205, "brano di 50 ms " + tiny.error);

    source.loadFileAsData (after);
    check (before == after, "file dell'utente intatto");
    engine->releaseModels();
    check (tempFolders() == tempBefore, "cartelle temporanee eliminate");
    std::printf ("%d errori\n", failures);
    return failures == 0 ? 0 : 1;
}
