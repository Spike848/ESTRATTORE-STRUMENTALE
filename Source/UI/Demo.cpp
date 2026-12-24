#include "Demo.h"
#include "StemPlayer.h"

namespace es::demo
{
using namespace juce;

namespace
{
    /** Musica finta: colpi ritmici per lo strumentale, frasi con pause per la voce, la somma per l'originale. */
    StemFiles writeStems (const File& folder, double rate, double seconds, bool withEcho)
    {
        folder.createDirectory();
        const int total = (int) (rate * seconds);
        AudioBuffer<float> voice (2, total), band (2, total);
        Random rng (11);
        for (int i = 0; i < total; ++i)
        {
            const double t = i / rate;
            const double part = std::fmod (t, 58.0);
            const float level = (float) (t < 9.0 ? t / 9.0 * 0.4 : part < 29.0 ? 0.55 : 0.78);
            const float beat = std::exp (-7.0f * (float) std::fmod (t, 0.52)), hat = std::exp (-16.0f * (float) std::fmod (t, 0.26));
            const float phrase = (float) std::pow (jmax (0.0, std::sin (t * 1.35) + 0.35 * std::sin (t * 0.41)), 0.7);
            const bool sings = t > 14.0 && part < 47.0;
            const float word = 0.55f + 0.45f * (float) std::sin (t * 9.0 + 2.0 * std::sin (t * 1.7));
            for (int c = 0; c < 2; ++c)
            {
                band.setSample (c, i, level * (0.62f * beat + 0.3f * hat + 0.12f) * (rng.nextFloat() * 2.0f - 1.0f));
                voice.setSample (c, i, sings ? 0.5f * phrase * word * (rng.nextFloat() * 2.0f - 1.0f) : 0.0f);
            }
        }
        WavAudioFormat wav;
        auto save = [&] (const char* name, const AudioBuffer<float>& b)
        {
            const auto file = folder.getChildFile (name);
            std::unique_ptr<OutputStream> out = file.createOutputStream();
            if (out != nullptr)
                if (auto writer = wav.createWriterFor (out, AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (16)))
                    writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            return file;
        };
        StemFiles f;
        f.vocals = save ("voce.wav", voice);
        f.instrumental = save ("strumentale.wav", band);
        if (withEcho) f.vocalsBeforeDeEcho = save ("voce con eco.wav", voice);
        for (int c = 0; c < 2; ++c) band.addFrom (c, 0, voice, c, 0, total);
        f.original = save ("originale.wav", band);
        return f;
    }

    struct DemoSettings : ISettingsStore
    {
        DemoSettings() { current.outputDir = File ("C:\\Musica\\Estrattore Strumentale"); }
        Settings get() const override         { return current; }
        void set (const Settings& s) override { current = s; }
        Settings current;
    };

    struct DemoLibrary : ILibrary
    {
        std::vector<LibraryEntry> list;
        ListenerList<Listener> listeners;
        std::vector<LibraryEntry> entries() const override { return list; }
        std::optional<LibraryEntry> find (const String& id) const override
        {
            for (auto& e : list) if (e.id == id) return e;
            return std::nullopt;
        }
        String add (LibraryEntry e) override { list.insert (list.begin(), e); listeners.call (&Listener::libraryChanged); return e.id; }
        void remove (const String& id, bool) override
        {
            std::erase_if (list, [&] (const LibraryEntry& e) { return e.id == id; });
            listeners.call (&Listener::libraryChanged);
        }
        void addListener (Listener* l) override    { listeners.add (l); }
        void removeListener (Listener* l) override { listeners.remove (l); }
    };

    struct DemoQueue : IJobQueue
    {
        std::vector<Job> list;
        LibraryEntry toRecord;   // solo per le riprese: il brano che si sta "separando"
        ListenerList<Listener> listeners;
        String addFile (const File&, const SeparationOptions&, const File&) override  { return {}; }
        String addUrl (const String&, const SeparationOptions&, const File&) override { return {}; }
        std::vector<Job> jobs() const override { return list; }
        void cancel (const String&) override   {}
        void retry (const String&) override    {}
        void remove (const String&) override   {}
        void clearFinished() override          {}
        bool isBusy() const override
        {
            return std::any_of (list.begin(), list.end(), [] (const Job& j) { return ! j.isFinished(); });
        }
        void addListener (Listener* l) override    { listeners.add (l); }
        void removeListener (Listener* l) override { listeners.remove (l); }
    };

    Job makeJob (const String& title, JobState state, double fraction = 0.0, const String& message = {})
    {
        Job j;
        j.id = "demo-" + title;
        j.title = title;
        j.source = "C:\\Musica\\" + title + ".mp3";
        j.state = state;
        j.progress = { fraction, message };
        j.options.modelId = "massima";
        return j;
    }
}

AppServices createServices (const String& state, const File& folder)
{
    auto settings = std::make_unique<DemoSettings>();
    auto library = std::make_unique<DemoLibrary>();
    auto queue = std::make_unique<DemoQueue>();

    if (state != "vuoto")
    {
        const auto stems = writeStems (folder, 8000.0, 222.0, true);
        const char* const titles[] = { "Le luci del porto", "Ferro e cenere", "Domenica mattina", "Notte sul raccordo (dal vivo)",
                                       "Un titolo molto lungo che non entra mai tutto intero nella riga della libreria", "Senza rete", "Piccola orchestra di quartiere" };
        const double lengths[] = { 222.0, 187.0, 254.0, 401.0, 305.0, 30.0, 3725.0 };
        const char* const modes[] = { "massima", "massima", "alta", "kara", "veloce", "veloce", "alta" };
        for (int i = 0; i < 7; ++i)
        {
            LibraryEntry e;
            e.id = "brano" + String (i);
            e.title = titles[i];
            e.source = "C:\\Musica\\" + e.title + ".mp3";
            e.created = Time (2026, 11, 22 - i, 9, 30);
            e.options.modelId = modes[i];
            e.options.deEcho = i == 0;
            e.durationSeconds = lengths[i];
            e.files = stems;
            library->list.push_back (e);
        }
        if (state == "errori")
        {
            auto failed = makeJob ("Ferro e cenere", JobState::failed);
            failed.error = utf8 ("Il file è rovinato o non contiene audio.");
            auto warned = makeJob ("Domenica mattina", JobState::done);
            warned.libraryId = "brano2";
            warned.warning = "Scheda grafica non disponibile: ho usato il processore.";
            queue->list = { failed, warned, makeJob ("Senza rete", JobState::cancelled), makeJob ("https://www.youtube.com/watch?v=esempio", JobState::downloading, -1.0, "Preparo lo scaricamento") };
            library->list.front().files = {};
            library->list.front().files.original = folder.getChildFile ("mancante.wav");
        }
        else if (state == "riprese")
        {
            queue->toRecord = library->list.front();
            queue->toRecord.options.deEcho = false;
            queue->toRecord.files.vocalsBeforeDeEcho = File();
            auto& l = library->list;
            l = { l[1], l[2], l[3], l[5] };
        }
        else
        {
            auto done = makeJob ("Le luci del porto", JobState::done);
            done.libraryId = "brano0";
            queue->list = { done, makeJob ("Vento di levante", JobState::separating, 0.46, "Separo voce e strumentale"),
                            makeJob ("Canzone dal link", JobState::waiting), makeJob ("Ultimo treno", JobState::waiting) };
        }
    }
    return { std::move (settings), std::move (library), createDownloader(), createSeparatorEngine(), std::move (queue) };
}

void setRecordingProgress (AppServices& s, double fraction)
{
    auto* queue = dynamic_cast<DemoQueue*> (s.queue.get());
    if (queue == nullptr) return;
    const auto& entry = queue->toRecord;
    const bool finished = fraction >= 1.0;
    auto job = makeJob (entry.title, finished ? JobState::done : JobState::separating, fraction,
                        fraction < 0.03 ? "Leggo il brano" : fraction > 0.92 ? "Salvo le tracce"
                          : "Separo voce e strumentale (" + String (1 + (int) ((fraction - 0.03) / 0.89 * 2.999)) + " di 3)");
    job.options = entry.options;
    if (finished) { job.libraryId = entry.id; s.library->add (entry); }
    const bool changed = finished || queue->list.empty();
    queue->list = { job };
    if (changed) queue->listeners.call (&IJobQueue::Listener::queueChanged);
    else         queue->listeners.call (&IJobQueue::Listener::jobProgressed, job);
}

//==============================================================================
bool checkPlayer (const File& folder, String& report)
{
    bool allOk = true;
    auto check = [&] (const String& name, bool ok, const String& detail)
    {
        allOk = allOk && ok;
        report << (ok ? "ok      " : "ERRORE  ") << name << ": " << detail << newLine;
    };

    // tre tracce che contengono lo stesso rumore a volumi diversi: se una e' fuori posto anche di un campione si vede
    folder.createDirectory();
    const double rate = 44100.0;
    const int total = 44100 * 12;
    const float levels[] = { 0.8f, 0.4f, 0.2f };
    std::vector<float> noise ((size_t) total);
    Random rng (5);
    for (auto& v : noise) v = rng.nextFloat() * 2.0f - 1.0f;
    StemFiles files;
    File* const targets[] = { &files.original, &files.vocals, &files.instrumental };
    for (int s = 0; s < 3; ++s)
    {
        AudioBuffer<float> b (2, total);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < total; ++i) b.setSample (c, i, noise[(size_t) i] * levels[s]);
        *targets[s] = folder.getChildFile ("prova" + String (s) + ".wav");
        std::unique_ptr<OutputStream> out = targets[s]->createOutputStream();
        WavAudioFormat wav;
        if (out != nullptr)
            if (auto w = wav.createWriterFor (out, AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24)))
                w->writeFromAudioSampleBuffer (b, 0, total);
    }

    StemPlayer player;
    player.setVolume (1.0);
    player.load ("prova", files, false);
    for (int i = 0; i < 300 && player.state() == StemPlayer::State::loading; ++i) Thread::sleep (10);
    check ("apertura", player.state() == StemPlayer::State::ready, String (player.length(), 3) + " s");
    if (player.state() != StemPlayer::State::ready) return false;

    AudioBuffer<float> block (2, 512);
    auto render = [&] (int blocks)
    {
        std::vector<float> out;
        for (int i = 0; i < blocks; ++i)
        {
            player.renderOffline (block, rate);
            out.insert (out.end(), block.getReadPointer (0), block.getReadPointer (0) + block.getNumSamples());
            Thread::sleep (4);   // come una scheda vera: la lettura in background ha il tempo di stare avanti
        }
        return out;
    };
    /** Campione del brano da cui parte out e volume della traccia riconosciuta. */
    auto locate = [&] (const float* out, int guess)
    {
        double best = -1.0; int where = -1; double gain = 0.0;
        for (int at = jmax (0, guess - 3000); at < jmin (total - 512, guess + 3000); ++at)
        {
            double xy = 0.0, xx = 0.0, yy = 0.0;
            for (int i = 0; i < 400; ++i) { const double x = noise[(size_t) (at + i)], y = out[i]; xy += x * y; xx += x * x; yy += y * y; }
            const double c = xy / std::sqrt (jmax (1.0e-12, xx * yy));
            if (c > best) { best = c; where = at; gain = xy / xx; }
        }
        return std::tuple { where, gain, best };
    };

    player.seek (3.0);
    player.setStem (StemPlayer::original);
    player.playForTest();
    int silent = 0;
    while (silent < 200) { player.renderOffline (block, rate); if (block.getMagnitude (0, 512) > 0.0f) break; ++silent; Thread::sleep (4); }
    auto out = render (20);
    const auto [at0, gain0, corr0] = locate (out.data() + 512, (int) (3.0 * rate) + 1000);
    check ("spostamento a 3 s", corr0 > 0.999 && std::abs (at0 - (int) (3.0 * rate) - 1024) < 8, "atteso " + String ((int) (3.0 * rate) + 1024) + ", trovato " + String (at0));
    check ("traccia originale", std::abs (gain0 - 0.8) < 0.01, "volume " + String (gain0, 3));

    int expected = at0 - 512 + (int) out.size();
    for (int s : { (int) StemPlayer::vocals, (int) StemPlayer::instrumental, (int) StemPlayer::original })
    {
        player.setStem (s);
        out = render (12);
        const auto [at, gain, corr] = locate (out.data() + 1024, expected + 1024);
        check (String ("cambio a ") + StemPlayer::stemName (s), corr > 0.999 && at == expected + 1024 && std::abs (gain - levels[s]) < 0.01,
               "scarto " + String (at - expected - 1024) + " campioni, volume " + String (gain, 3));
        // nella dissolvenza nessun buco: il livello resta tra le due tracce
        expected += (int) out.size();
    }

    player.pause();
    render (2);
    const double paused = player.position();
    out = render (5);
    check ("pausa", approximatelyEqual (paused, player.position()) && FloatVectorOperations::findMaximum (out.data(), (int) out.size()) <= 0.0f, "ferma a " + String (paused, 3) + " s");

    player.seek (11.9);
    player.playForTest();
    render (80);
    check ("fine del brano", ! player.isPlaying() && player.position() < 0.01, "posizione " + String (player.position(), 3) + " s");

    player.unload();
    bool deleted = true;
    for (auto* f : targets) deleted = f->deleteFile() && deleted;
    check ("file liberati", deleted, deleted ? "le tracce si possono cancellare" : "un file e' ancora aperto");

    player.load ("mancante", files, false);
    for (int i = 0; i < 300 && player.state() == StemPlayer::State::loading; ++i) Thread::sleep (10);
    check ("file mancanti", player.state() == StemPlayer::State::failed, player.error());
    return allOk;
}

} // namespace es::demo
