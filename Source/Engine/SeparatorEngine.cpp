#include "../Core/Types.h"
#include "AudioFiles.h"
#include "Networks.h"
#include <onnxruntime_cxx_api.h>
#include <map>
#include <stdexcept>
#include <thread>

namespace es
{

namespace
{
struct Cancelled {};

/** Unisce le fasi in un solo avanzamento che non torna mai indietro. */
class PhaseProgress
{
public:
    PhaseProgress (const ProgressCallback& cb, const CancelToken& c) : callback (cb), cancel (c) {}

    void begin (double from, double to, const juce::String& text) { start = from; end = to; message = text; update (0.0); }

    const CancelToken& token() const noexcept { return cancel; }
    void throwIfCancelled() const { if (cancel.isCancelled()) throw Cancelled(); }

    void update (double fraction)
    {
        throwIfCancelled();
        best = juce::jlimit (best, 1.0, start + (end - start) * fraction);
        if (callback) callback ({ best, message });
    }

private:
    const ProgressCallback& callback;
    const CancelToken& cancel;
    double start = 0.0, end = 0.0, best = 0.0;
    juce::String message;
};

/** Un blocco dura anche venti secondi sul processore: l'annullamento deve raggiungere il calcolo in corso. */
class StopOnCancel
{
public:
    StopOnCancel (Network& n, const CancelToken& cancel) : net (n)
    {
        net.setStopped (false);
        watcher = std::jthread ([&net = net, cancel] (std::stop_token done)
        {
            while (! done.stop_requested() && ! cancel.isCancelled()) juce::Thread::sleep (20);
            if (cancel.isCancelled()) net.setStopped (true);
        });
    }
private:
    Network& net;
    std::jthread watcher;   // si ferma e si aspetta da solo alla distruzione
};

juce::String describe (const Ort::Exception& e) { return juce::String::fromUTF8 (e.what()); }
}

//==============================================================================
class SeparatorEngine : public ISeparatorEngine
{
public:
    SeparationResult separate (const SeparationRequest& request, const ProgressCallback& callback, const CancelToken& cancel) override
    {
        SeparationResult result;
        juce::Array<juce::File> written;
        try
        {
            run (request, callback, cancel, result, written);
            result.outcome = Outcome::ok;
            return result;
        }
        catch (const Cancelled&)            { result.outcome = Outcome::cancelled; }
        catch (const Ort::Exception& e)
        {
            juce::Logger::writeToLog ("ONNX Runtime: " + describe (e));
            result.error = utf8 ("Il modello non pu\xc3\xb2 essere eseguito: il file potrebbe essere danneggiato o la memoria insufficiente.");
        }
        catch (const std::bad_alloc&)       { result.error = "Memoria insufficiente per elaborare il brano."; }
        catch (const std::exception& e)     { result.error = juce::String::fromUTF8 (e.what()); }
        for (const auto& f : written) f.deleteFile();   // solo file creati qui
        result.files = {};
        result.warning.clear();
        return result;
    }

    void releaseModels() override { networks.clear(); }

private:
    static void check (const juce::String& error) { if (error.isNotEmpty()) throw std::runtime_error (error.toStdString()); }

    void run (const SeparationRequest& request, const ProgressCallback& callback, const CancelToken& cancel,
              SeparationResult& result, juce::Array<juce::File>& written)
    {
        const auto& options = request.options;
        const auto models = modelsFor (options.modelId);
        if (models.empty()) check (utf8 ("Questa modalit\xc3\xa0 non \xc3\xa8 ancora disponibile."));
        for (const auto* m : models)
            if (! modelFile (*m).existsAsFile()) check ("Manca il file del modello \"" + m->name + "\".");
        if (! request.input.existsAsFile()) check ("File non trovato: " + request.input.getFullPathName());
        if (options.endSeconds.has_value() && *options.endSeconds <= options.startSeconds) check ("La fine deve venire dopo l'inizio.");
        if (request.outputDir.createDirectory().failed()) check ("Impossibile creare la cartella di uscita: " + request.outputDir.getFullPathName());

        ScratchFolder scratch;
        if (! scratch.isValid()) check ("Impossibile creare la cartella temporanea.");
        PhaseProgress progress (callback, cancel);
        Device device = options.device;

        progress.begin (0.0, 0.03, "Leggo il brano");
        const auto mix = scratch.file ("mix.raw"), vocals = scratch.file ("voce.raw"), instrumental = scratch.file ("strumentale.raw");
        check (decodeAudio (request.input, mix, juce::jmax (0.0, options.startSeconds), options.endSeconds, cancel));
        progress.update (1.0);

        // 1. ogni modello scrive la sua stima della voce, poi se ne fa la media; con due passaggi si riparte dalla voce ottenuta.
        //    Lo strumentale e' sempre il resto del brano, quindi voce + strumentale = originale
        if (options.deEcho && ! modelFile (deEchoModel()).existsAsFile()) check ("Manca il file del modello \"" + deEchoModel().name + "\".");
        const double separationEnd = options.deEcho ? 0.80 : 0.95;
        const auto* mode = findMode (options.modelId);
        const int passes = mode != nullptr ? mode->passes : 1;
        const int steps = passes * (int) models.size();
        const double perStep = (separationEnd - 0.03) / (double) steps;
        const auto firstVocals = scratch.file ("voce-primo-passaggio.raw");
        float peak = 0.0f;
        for (int pass = 0, step = 0; pass < passes; ++pass)
        {
            const bool last = pass == passes - 1;
            const auto input = pass == 0 ? mix : firstVocals;
            juce::Array<juce::File> estimates;
            for (const auto* m : models)
            {
                const auto text = steps == 1 ? juce::String ("Separo voce e strumentale")
                                             : "Separo voce e strumentale (" + juce::String (step + 1) + " di " + juce::String (steps) + ")";
                progress.begin (0.03 + perStep * step, 0.03 + perStep * (step + 1), text);
                estimates.add (scratch.file ("stima" + juce::String (step) + ".raw"));
                runModel (*m, device, input, estimates.getLast(), progress, result);
                ++step;
            }
            const double done = 0.03 + perStep * step;
            progress.begin (done, last ? separationEnd + 0.01 : done, "Unisco i risultati");
            peak = combine (mix, input, estimates, models, last ? vocals : firstVocals, instrumental, progress);
            for (const auto& f : estimates) f.deleteFile();   // un'ora di musica occupa 1,3 GB per traccia
        }
        firstVocals.deleteFile();

        const auto dryVocals = scratch.file ("asciutta.raw");
        if (options.deEcho)
        {
            progress.begin (separationEnd + 0.01, 0.96, "Tolgo eco e riverbero");
            peak = juce::jmax (peak, runModel (deEchoModel(), device, vocals, dryVocals, progress, result));
        }

        // 3. file finali
        const auto names = chooseNames (request, options);
        const float gain = options.format == OutputFormat::wav || peak <= 1.0f ? 1.0f : 0.999f / peak;
        std::vector<std::pair<juce::File, juce::File>> jobs { { mix, names.original }, { options.deEcho ? dryVocals : vocals, names.vocals },
                                                              { instrumental, names.instrumental } };
        if (options.deEcho) jobs.push_back ({ vocals, names.vocalsBeforeDeEcho });
        const double perFile = 0.039 / (double) jobs.size();
        double at = 0.96;
        for (const auto& [raw, target] : jobs)
        {
            progress.begin (at, at + perFile, "Salvo le tracce");
            written.add (target);
            check (encodeAudio (raw, target, options.format, gain, cancel));
            at += perFile;
        }
        progress.begin (1.0, 1.0, "Finito");
        result.files = names;
        result.deviceUsed = device;
        result.durationSeconds = (double) RawReader (mix).length() / engineSampleRate;
        if (gain != 1.0f)
            addWarning (result, "Volume di tutte le tracce abbassato di " + juce::String (-juce::Decibels::gainToDecibels (gain), 1).replaceCharacter ('.', ',')
                                + " dB per evitare distorsioni.");
    }

    static void addWarning (SeparationResult& result, const juce::String& text)
    {
        if (result.warning.isNotEmpty()) result.warning << " ";
        result.warning << text;
    }

    struct Loaded { std::unique_ptr<Network> network; int columns = 0; };

    Network& network (const ModelInfo& m, Device device, int columns)
    {
        if (device != loadedOn) { networks.clear(); loadedOn = device; }
        auto& n = networks[m.id];
        if (n.network == nullptr || n.columns != columns)
        {
            n = {};   // prima si libera la memoria del blocco precedente
            n = { loadNetwork (m, device, columns), columns };
        }
        return *n.network;
    }

    /** Un insieme di modelli non resta tutto nella memoria della scheda grafica. */
    void keepOnly (const ModelInfo& m)
    {
        for (auto it = networks.begin(); it != networks.end();)
            it = it->first == m.id ? std::next (it) : networks.erase (it);
    }

    /** Restituisce il picco della stima. Sulla scheda grafica prova blocchi via via piu' corti, poi passa al processore. */
    float runModel (const ModelInfo& m, Device& device, const juce::File& mix, const juce::File& estimate,
                    PhaseProgress& progress, SeparationResult& result)
    {
        const auto choices = blockChoices (m, device, RawReader (mix).length());
        keepOnly (m);
        if (device == Device::gpu)
        {
            for (int columns : choices)
            {
                const auto loaded = networks.find (m.id);
                if (loaded == networks.end() || loadedOn != device || loaded->second.columns != columns)
                {
                    networks.clear();   // prima di misurare: il nostro stesso modello conterebbe come memoria occupata
                    if (columns != choices.back() && ! fitsInVideoMemory (m, columns)) continue;
                }
                try
                {
                    const float peak = runPass (m, network (m, device, columns), mix, estimate, progress);
                    if (columns != choices.front())
                        addWarning (result, "Poca memoria libera sulla scheda grafica: " + m.name + utf8 (" ha lavorato a blocchi pi\xc3\xb9 corti e il risultato pu\xc3\xb2 essere un po' diverso."));
                    return peak;
                }
                catch (const Ort::Exception& e)
                {
                    networks.clear();
                    progress.throwIfCancelled();   // fermato da noi: non e' un guasto della scheda
                    juce::Logger::writeToLog ("DirectML, " + m.id + " a " + juce::String (columns) + " colonne: " + describe (e));
                }
            }
            device = Device::cpu;
            addWarning (result, utf8 ("La scheda grafica non \xc3\xa8 riuscita a eseguire il modello: ho usato il processore, pi\xc3\xb9 lento."));
        }
        try { return runPass (m, network (m, device, blockChoices (m, device, RawReader (mix).length()).front()), mix, estimate, progress); }
        catch (const Ort::Exception&)
        {
            networks.clear();
            progress.throwIfCancelled();
            throw;
        }
    }

    /** Magnitudine massima di tutto il brano, che alcune reti usano per regolare il livello d'ingresso. */
    static float loudest (Network& net, RawReader& in, PhaseProgress& progress)
    {
        const int block = net.blockLength();
        std::vector<float> l ((size_t) block), r ((size_t) block);
        float best = 0.0f;
        for (int64_t at = 0; at < in.length(); at += block)
        {
            progress.update (0.0);   // solo per sentire l'annullamento
            std::fill (l.begin(), l.end(), 0.0f);
            std::fill (r.begin(), r.end(), 0.0f);
            in.read (at, (int) std::min<int64_t> (block, in.length() - at), l.data(), r.data());
            best = std::max (best, net.measure (l.data(), r.data()));
        }
        return best;
    }

    static float runPass (const ModelInfo& m, Network& net, const juce::File& mix, const juce::File& estimate, PhaseProgress& progress)
    {
        RawReader in (mix);
        RawWriter out (estimate);
        const StopOnCancel stop (net, progress.token());
        if (net.needsReference()) net.setReference (loudest (net, in, progress));
        overlapAdd (in.length(), overlapFor (m, net),
                    [&] (int64_t start, int count, float* l, float* r) { in.read (start, count, l, r); },
                    [&] (const float* il, const float* ir, float* ol, float* orr) { net.process (il, ir, ol, orr); },
                    [&] (const float* l, const float* r, int count) { out.write (l, r, count); },
                    [&] (double f) { progress.update (f); return true; });
        out.close();
        return out.peak();
    }

    /** input = cio' che i modelli hanno ascoltato: il brano, oppure la voce del passaggio precedente. */
    static float combine (const juce::File& mixFile, const juce::File& inputFile, const juce::Array<juce::File>& estimates, const std::vector<const ModelInfo*>& models,
                          const juce::File& vocals, const juce::File& instrumental, PhaseProgress& progress)
    {
        constexpr int size = 65536;
        RawReader mix (mixFile), input (inputFile);
        std::vector<std::unique_ptr<RawReader>> readers;
        for (const auto& f : estimates) readers.push_back (std::make_unique<RawReader> (f));
        RawWriter voiceOut (vocals), restOut (instrumental);
        std::vector<float> m[2], in[2], e[2], v[2], r[2];
        for (int c = 0; c < 2; ++c) for (auto* b : { &m[c], &in[c], &e[c], &v[c], &r[c] }) b->resize (size);
        const float weight = 1.0f / (float) models.size();
        float peak = 0.0f;
        for (int64_t at = 0; at < mix.length(); at += size)
        {
            progress.update ((double) at / (double) mix.length());
            const int n = (int) std::min<int64_t> (size, mix.length() - at);
            mix.read (at, n, m[0].data(), m[1].data());
            input.read (at, n, in[0].data(), in[1].data());
            for (auto& ch : v) std::fill (ch.begin(), ch.end(), 0.0f);
            for (size_t k = 0; k < models.size(); ++k)
            {
                readers[k]->read (at, n, e[0].data(), e[1].data());
                const bool isVoice = models[k]->primaryStem == Stem::vocals;
                for (int c = 0; c < 2; ++c)
                    for (size_t i = 0; i < (size_t) n; ++i) v[c][i] += weight * (isVoice ? e[c][i] : in[c][i] - e[c][i]);
            }
            for (int c = 0; c < 2; ++c)
                for (size_t i = 0; i < (size_t) n; ++i) { r[c][i] = m[c][i] - v[c][i]; peak = std::max (peak, std::abs (m[c][i])); }
            voiceOut.write (v[0].data(), v[1].data(), n);
            restOut.write (r[0].data(), r[1].data(), n);
        }
        voiceOut.close();
        restOut.close();
        return std::max (peak, std::max (voiceOut.peak(), restOut.peak()));
    }

    /** Nomi liberi per tutto il gruppo: "Brano - Voce.wav", poi "Brano (2) - Voce.wav"... */
    static StemFiles chooseNames (const SeparationRequest& request, const SeparationOptions& options)
    {
        auto base = juce::File::createLegalFileName (request.baseName.isNotEmpty() ? request.baseName : request.input.getFileNameWithoutExtension())
                        .substring (0, 120).trim().trimCharactersAtEnd (". ");
        if (base.isEmpty()) base = "Brano";
        for (int n = 1;; ++n)
        {
            const auto prefix = n == 1 ? base : base + " (" + juce::String (n) + ")";
            auto file = [&] (const char* part) { return request.outputDir.getChildFile (prefix + " - " + part + "." + toString (options.format)); };
            StemFiles f { file ("Originale"), file ("Voce"), file ("Strumentale"), file ("Voce prima del de-eco") };
            if (f.original.exists() || f.vocals.exists() || f.instrumental.exists() || f.vocalsBeforeDeEcho.exists()) continue;
            if (! options.deEcho) f.vocalsBeforeDeEcho = juce::File();
            return f;
        }
    }

    std::map<juce::String, Loaded> networks;
    Device loadedOn = Device::cpu;
};

std::unique_ptr<ISeparatorEngine> createSeparatorEngine() { return std::make_unique<SeparatorEngine>(); }

} // namespace es
