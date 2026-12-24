// --autotest-lavori: prova del modulo Jobs con motore finto, in una cartella temporanea.
#include "../Core/Console.h"
#include "Jobs.h"
#include "Win32.h"
#include <algorithm>
#include <map>

namespace es
{

namespace
{

/** Esegue f sul MT e aspetta la fine. */
template <typename F> void onMT (F&& f)
{
    juce::WaitableEvent done;
    juce::MessageManager::callAsync ([&] { f(); done.signal(); });
    done.wait (-1);
}

template <typename F> bool waitFor (F&& condition, int timeoutMs = 10000)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    for (;;)
    {
        bool ok = false;
        onMT ([&] { ok = condition(); });
        if (ok) return true;
        if (juce::Time::getMillisecondCounter() > end) return false;
        juce::Thread::sleep (15);
    }
}

bool never() { return false; }

/** Il nome del file di ingresso decide il comportamento: "errore" (solo la prima volta), "eccezione", "lungo", "vuoto". */
class FakeEngine : public ISeparatorEngine
{
public:
    SeparationResult separate (const SeparationRequest& r, const ProgressCallback& progress, const CancelToken& cancel) override
    {
        struct Counter { std::atomic<int>& n; ~Counter() { --n; } } counter { active };
        maxActive = juce::jmax (maxActive.load(), ++active);
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) wrongThread = true;
        const auto name = r.input.getFileName();
        bool first = false;
        {
            const std::lock_guard lock (mutex);
            first = ++calls[name] == 1;
            requests.push_back (r);
        }
        SeparationResult result;
        if (name.contains ("eccezione")) throw std::runtime_error ("prova");
        const int steps = name.contains ("lungo") ? 1000 : 12;
        for (int i = 0; i < steps; ++i)
        {
            if (cancel.isCancelled()) { result.outcome = Outcome::cancelled; return result; }
            progress ({ i % 5 == 4 ? 0.0 : i / (double) steps, "Separo voce e strumentale" });   // ogni tanto torna indietro: la coda deve correggere
            juce::Thread::sleep (10);
        }
        if (name.contains ("errore") && first) { result.error = "Errore di prova"; return result; }
        result.outcome = Outcome::ok;
        if (name.contains ("vuoto")) return result;
        const auto make = [&r] (const char* stem)
        {
            const auto f = r.outputDir.getChildFile (r.baseName + " (" + stem + ").wav");
            f.replaceWithText (stem);
            return f;
        };
        result.files = { make ("Originale"), make ("Voce"), make ("Strumentale"), {} };
        result.durationSeconds = 12.5;
        result.warning = "Avviso di prova";
        return result;
    }

    void releaseModels() override { ++releases; if (active != 0) wrongThread = true; }

    std::atomic<int> active { 0 }, maxActive { 0 }, releases { 0 };
    std::atomic<bool> wrongThread { false };
    std::mutex mutex;
    std::map<juce::String, int> calls;
    std::vector<SeparationRequest> requests;
};

class FakeDownloader : public IDownloader
{
public:
    bool canHandle (const juce::String& url) const override { return url.startsWith ("https://"); }
    DownloadResult download (const juce::String& url, const juce::File& dir, const ProgressCallback& progress, const CancelToken& cancel) override
    {
        DownloadResult r;
        lastDir = dir;
        for (int i = 0; i < (url.contains ("lungo") ? 1000 : 10); ++i)
        {
            if (cancel.isCancelled()) { r.outcome = Outcome::cancelled; return r; }
            progress ({ i / 10.0, "Scarico l'audio" });
            juce::Thread::sleep (10);
        }
        r.outcome = Outcome::ok;
        r.audio = dir.getChildFile ("audio.webm");
        r.audio.replaceWithText ("x");
        r.title = "AC/DC: prova?";
        return r;
    }
    juce::File lastDir;
};

struct Watcher : IJobQueue::Listener
{
    void queueChanged() override { ++changes; check(); }
    void jobProgressed (const Job& j) override
    {
        ++progresses;
        check();
        if (j.progress.fraction >= 0.0)
        {
            if (j.progress.fraction < last[j.id]) decreased = true;
            last[j.id] = j.progress.fraction;
        }
    }
    void check() { if (! juce::MessageManager::getInstance()->isThisTheMessageThread()) wrongThread = true; }
    int changes = 0, progresses = 0;
    bool wrongThread = false, decreased = false;
    std::map<juce::String, double> last;
};

Job findJob (const IJobQueue& q, const juce::String& id)   // sul MT
{
    for (const auto& j : q.jobs()) if (j.id == id) return j;
    return {};
}

class SelfTest
{
public:
    int run (bool network)
    {
        root = createNewFolder (juce::File::getSpecialLocation (juce::File::tempDirectory), "es-autotest-lavori");
        if (root == juce::File()) { consoleLine ("ERRORE: non riesco a creare la cartella di prova", true); return 1; }
        names();
        arguments();
        settings();
        library();
        killedWhileSaving();
        queue();
        queueShutdown();
        process();
        downloader();
        if (network) realDownload();
        check (deleteTempFolder (root), "cartella di prova tolta");
        consoleLine (juce::String (passed) + " prove riuscite, " + juce::String (failed) + " fallite");
        return failed == 0 ? 0 : 1;
    }

private:
    void check (bool ok, const juce::String& what)
    {
        consoleLine ((ok ? "ok    " : "ERRORE ") + what, ! ok);
        ++(ok ? passed : failed);
    }

    juce::File inputFile (const juce::String& name)
    {
        const auto f = root.getChildFile ("ingresso").getChildFile (name);
        f.create();
        f.replaceWithText ("originale");
        return f;
    }

    void names()
    {
        check (safeFileName ("AC/DC: \"Back\" <in> Black?*|\\", 90) == "AC-DC- -Back- -in- Black----", "nomi: caratteri vietati");
        check (safeFileName ("..\\..\\x", 90) == "..-..-x" && safeFileName ("../..", 90) == "..-", "nomi: nessuna uscita dalla cartella");
        check (safeFileName (" fine.. . ", 90) == "fine" && safeFileName ("...", 90) == "Brano" && safeFileName ("", 90) == "Brano", "nomi: punti, spazi, vuoto");
        check (safeFileName ("con", 90) == "_con" && safeFileName ("COM1.live", 90) == "_COM1.live" && safeFileName ("Console", 90) == "Console", "nomi: riservati di Windows");
        const auto accents = utf8 ("Perché è così 日本");
        check (safeFileName (accents, 90) == accents, "nomi: accenti e altri alfabeti");
        juce::String emoji;
        for (int i = 0; i < 100; ++i) emoji << utf8 ("🎵");
        check (safeFileName (emoji, 21).length() == 10, "nomi: lunghezza in unita' di Windows, senza spezzare i simboli");
        const auto a = createNewFolder (root, "Brano"), b = createNewFolder (root, "Brano");
        check (a.getFileName() == "Brano" && b.getFileName() == "Brano (2)", "cartelle: mai una gia' esistente");

        SeparationOptions o;
        check (rangeError (o).isEmpty() && rangeSuffix (o).isEmpty(), "intervallo: brano intero");
        o.startSeconds = 45; o.endSeconds = 75;
        check (rangeError (o).isEmpty() && rangeSuffix (o) == " (prova 0.45-1.15)", "intervallo: prova da 30 secondi");
        o.endSeconds = 45;
        check (rangeError (o).isNotEmpty(), "intervallo: fine uguale all'inizio");
        o.endSeconds = std::numeric_limits<double>::quiet_NaN();
        check (rangeError (o).isNotEmpty(), "intervallo: numero non valido");
        o.endSeconds.reset(); o.startSeconds = -1;
        check (rangeError (o).isNotEmpty(), "intervallo: inizio negativo");
    }

    void arguments()
    {
        const std::vector<std::wstring> tricky { L"programma", L"", L"a b", L"a\"b", L"fine\\", L"x\\\\\"y", L"& del *.* | > %PATH% ^", L"\\\\server\\c d\\" };
        check (win32::splitArguments (win32::joinArguments (tricky)) == tricky, "argomenti: virgolette, barre e simboli della shell arrivano intatti");
        const juce::String url ("https://youtu.be/x?a=1&b=2");
        const auto args = ytDlpArguments (url);
        check (args[args.size() - 2] == "--" && args[args.size() - 1] == url && args[0] == "--ignore-config", "argomenti: il link e' solo dopo --");
    }

    void settings()
    {
        const auto file = root.getChildFile ("impostazioni/impostazioni.json");
        const auto open = [&file] (auto&& use) { onMT ([&] { const auto store = createSettingsStore (file); use (*store); }); };
        open ([&] (ISettingsStore& s)
        {
            check (s.get().outputDir == AppPaths::defaultOutput() && s.get().volume == 0.8, "impostazioni: valori iniziali");
            for (int i = 0; i <= 50; ++i)
            {
                auto v = s.get();
                v.volume = i / 100.0;
                v.zoom = 1.25;
                v.outputDir = root.getChildFile (utf8 ("Città"));
                v.options.modelId = "voc_ft";
                v.options.deEcho = true;
                v.options.device = Device::cpu;
                v.options.format = OutputFormat::mp3;
                v.options.startSeconds = 9;
                v.options.endSeconds = 39;
                s.set (v);
            }
        });
        const bool haveModel = isInstalled ("voc_ft");
        if (! haveModel) consoleLine ("SALTATA impostazioni: scelta di voc_ft (modello non presente accanto all'exe)");
        open ([&] (ISettingsStore& s)
        {
            const auto v = s.get();
            check (v.volume == 0.5 && v.zoom == 1.25 && v.outputDir.getFileName() == utf8 ("Città") && v.options.deEcho
                   && v.options.device == Device::cpu && v.options.format == OutputFormat::mp3
                   && (! haveModel || v.options.modelId == "voc_ft"), "impostazioni: ricaricate, ultimo valore salvato alla chiusura");
            check (v.options.startSeconds == 0 && ! v.options.endSeconds, "impostazioni: l'intervallo non si salva");
            auto w = v;
            w.volume = 0.7;
            s.set (w);
        });
        file.replaceWithText (file.loadFileAsString().substring (0, 40));   // troncato
        open ([&] (ISettingsStore& s) { check (s.get().volume == 0.5 && s.get().options.deEcho, "impostazioni: file troncato, uso la copia precedente"); });
        check (file.getParentDirectory().findChildFiles (juce::File::findFiles, false, "*.rovinato-*").size() == 1, "impostazioni: il file rovinato resta da parte");
        file.replaceWithText ("{\"volume\": 1e999, \"zoom\": \"grande\", \"opzioni\": 5, \"cartella\": \"relativa\"}");
        open ([&] (ISettingsStore& s)
        {
            const auto v = s.get();
            check (v.volume >= 0 && v.volume <= 1 && v.zoom == 1.0 && v.outputDir == AppPaths::defaultOutput() && v.options.modelId == defaultModelId(),
                   "impostazioni: valori assurdi sostituiti");
        });
        const char zeros[64] {};
        file.replaceWithData (zeros, sizeof (zeros));
        file.getSiblingFile ("impostazioni.json.bak").replaceWithText ("non json");
        open ([&] (ISettingsStore& s) { check (s.get().volume == 0.8, "impostazioni: anche la copia rovinata, valori iniziali"); });
    }

    LibraryEntry entry (const juce::String& title, const juce::File& source)
    {
        LibraryEntry e;
        e.title = title;
        e.source = source.getFullPathName();
        const auto dir = root.getChildFile ("tracce").getChildFile (title);
        const auto make = [&dir] (const char* n) { const auto f = dir.getChildFile (n); f.create(); return f; };
        e.files = { make ("o.wav"), make ("v.wav"), make ("s.wav"), {} };
        e.durationSeconds = 61.5;
        e.options.startSeconds = 5;
        e.options.endSeconds = 35;
        return e;
    }

    void library()
    {
        const auto file = root.getChildFile ("libreria/libreria.json");
        const auto source = inputFile ("canzone.mp3");
        std::vector<juce::File> trashed;
        const auto trash = [&trashed] (const juce::File& f) { trashed.push_back (f); return f.deleteFile(); };
        const auto open = [&] (auto&& use) { onMT ([&] { const auto l = createLibrary (file, trash); use (*l); }); };
        struct Counter : ILibrary::Listener { int n = 0; void libraryChanged() override { ++n; } } counter;
        juce::String first;
        const auto accent = utf8 ("Città");
        open ([&] (ILibrary& l)
        {
            l.addListener (&counter);
            first = l.add (entry (accent, source));
            l.add (entry ("Secondo", source));
            l.removeListener (&counter);
        });
        check (counter.n == 2, "libreria: listener avvisati");
        open ([&] (ILibrary& l)
        {
            const auto all = l.entries();
            const auto e = l.find (first);
            check (all.size() == 2 && all[0].title == "Secondo" && e && e->title == accent && e->durationSeconds == 61.5
                   && e->options.startSeconds == 5 && e->options.endSeconds == 35.0 && e->created.toMilliseconds() > 0
                   && e->files.vocals.existsAsFile() && e->files.vocalsBeforeDeEcho == juce::File(), "libreria: ricaricata, dal piu' recente");
            l.add (entry ("Terzo", source));
        });
        file.replaceWithText (file.loadFileAsString().dropLastCharacters (30));
        open ([&] (ILibrary& l)
        {
            check (l.entries().size() == 2, "libreria: file troncato, uso la copia precedente");
            l.add (entry ("Quarto", source));
        });
        LibraryEntry odd;
        open ([&] (ILibrary& l)
        {
            check (l.entries().size() == 3, "libreria: salvataggio dopo il recupero");
            odd = entry ("Strano", source);
            odd.files.original = source;                            // la sorgente tra le tracce
            odd.files.instrumental = l.find (first)->files.vocals;  // traccia usata da un altro brano
            l.remove (l.add (odd), true);
        });
        check (source.existsAsFile() && trashed.size() == 1 && trashed[0] == odd.files.vocals, "libreria: nel Cestino mai la sorgente ne' tracce di altri brani");
        trashed.clear();
        open ([&] (ILibrary& l)
        {
            l.remove (first, true);
            l.remove ("inesistente", true);
        });
        check (trashed.size() == 3 && ! root.getChildFile ("tracce").getChildFile (accent).exists(), "libreria: tolte le tracce e la cartella vuota");
        open ([&] (ILibrary& l) { l.remove (l.entries().front().id, false); check (l.entries().size() == 1, "libreria: tolta la voce"); });
        check (root.getChildFile ("tracce/Quarto/v.wav").existsAsFile(), "libreria: senza Cestino i file restano");
    }

    /** Un altro processo salva senza sosta e viene chiuso di forza: il documento deve restare sempre leggibile. */
    void killedWhileSaving()
    {
        const auto file = root.getChildFile ("arresto/libreria.json");
        const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName();
        int good = 0, killed = 0;
        const int rounds = 12;
        for (int i = 0; i < rounds; ++i)
        {
            juce::uint32 firstSave = 0;
            const auto r = win32::runProcess (exe.toWideCharPointer(), { L"--autotest-lavori", L"--scrittore", file.getFullPathName().toWideCharPointer() }, {},
                [&] (const std::string&) { if (firstSave == 0) firstSave = juce::Time::getMillisecondCounter(); },
                [&] { return firstSave != 0 && juce::Time::getMillisecondCounter() - firstSave > (juce::uint32) (60 + i * 17); }, 20000);
            if (r.started && r.stopped) ++killed;
            // si guarda il contenuto senza passare dal recupero, poi con il recupero
            juce::var direct;
            const bool mainOk = juce::JSON::parse (file.loadFileAsString(), direct).wasOk() && direct["numeri"].size() == 20000;
            const auto loaded = loadDocument (file);
            if (loaded["numeri"].size() == 20000) ++good;
            if (! mainOk) consoleLine ("      giro " + juce::String (i) + ": recuperato dalla copia precedente");
        }
        check (killed == rounds && good == rounds, "arresto durante il salvataggio: " + juce::String (good) + "/" + juce::String (rounds)
               + " documenti integri, " + juce::String (killed) + " processi chiusi di forza");
    }

    void queue()
    {
        FakeEngine engine;
        FakeDownloader download;
        Watcher watcher;
        std::unique_ptr<ILibrary> lib;
        std::unique_ptr<IJobQueue> q;
        const auto out = root.getChildFile ("uscita"), temp = root.getChildFile ("temporanei");
        onMT ([&]
        {
            lib = createLibrary (root.getChildFile ("coda/libreria.json"), [] (const juce::File&) { return true; });
            q = createJobQueue (engine, download, *lib, temp, 400);
            q->addListener (&watcher);
        });
        const auto idle = [&] { return ! q->isBusy(); };
        const auto job = [&] (const juce::String& id) { Job found; onMT ([&] { found = findJob (*q, id); }); return found; };
        const auto add = [&] (const juce::File& f, SeparationOptions o = {}) { juce::String id; onMT ([&] { id = q->addFile (f, o, out); }); return id; };
        const auto addUrl = [&] (const juce::String& u) { juce::String id; onMT ([&] { id = q->addUrl (u, {}, out); }); return id; };

        const auto song = inputFile ("Canzone.mp3");
        const auto other = inputFile ("Altra.flac");
        juce::String a, b, c;
        onMT ([&]
        {
            a = q->addFile (song, {}, out);
            b = q->addFile (song, {}, out);
            c = q->addFile (other, {}, out);
            check (findJob (*q, a).state == JobState::separating && findJob (*q, b).state == JobState::waiting, "coda: il primo parte, gli altri aspettano");
        });
        check (waitFor (idle), "coda: tre lavori finiti");
        check (job (a).state == JobState::done && job (b).state == JobState::done && job (c).state == JobState::done && engine.maxActive == 1,
               "coda: una separazione alla volta");
        check (job (a).warning == "Avviso di prova" && job (a).progress.fraction == 1.0, "coda: avviso e avanzamento finale");
        onMT ([&]
        {
            const auto ea = lib->find (findJob (*q, a).libraryId), eb = lib->find (findJob (*q, b).libraryId);
            check (ea && eb && ea->files.vocals != eb->files.vocals && ea->files.vocals.existsAsFile() && eb->files.vocals.existsAsFile()
                   && eb->files.vocals.getParentDirectory().getFileName() == "Canzone (2)", "coda: stesso brano due volte, niente sovrascritto");
        });
        check (song.loadFileAsString() == "originale", "coda: originale intatto");
        check (watcher.progresses > 3 && ! watcher.decreased && ! watcher.wrongThread && ! engine.wrongThread, "coda: avanzamento mai decrescente, thread giusti");
        check (waitFor ([&] { return engine.releases == 1; }, 3000), "coda: modelli liberati quando non si lavora");

        SeparationOptions sample;
        sample.startSeconds = 60; sample.endSeconds = 90; sample.deEcho = true;
        const auto s = add (song, sample);
        waitFor (idle);
        const auto sampleState = job (s).state;
        {
            const std::lock_guard lock (engine.mutex);
            const auto& r = engine.requests.back();
            check (sampleState == JobState::done && r.options.startSeconds == 60 && r.options.endSeconds == 90.0 && r.options.deEcho
                   && r.outputDir.getFileName() == "Canzone (prova 1.00-1.30)", "coda: prova da 30 secondi");
        }
        sample.endSeconds = 10;
        const auto wrong = add (song, sample);
        check (job (wrong).state == JobState::failed && job (wrong).error.isNotEmpty(), "coda: intervallo sbagliato rifiutato");

        const auto running = add (inputFile ("lungo.mp3")), waiting = add (song);
        waitFor ([&] { return engine.active == 1; });
        onMT ([&] { q->remove (running); q->cancel (waiting); });
        check (job (waiting).state == JobState::cancelled && job (running).state == JobState::separating, "coda: annullato un lavoro in attesa");
        const auto start = juce::Time::getMillisecondCounter();
        onMT ([&] { q->cancel (running); });
        const bool stopped = waitFor (idle, 3000);
        const auto stopMs = juce::Time::getMillisecondCounter() - start;
        check (stopped && job (running).state == JobState::cancelled && job (running).error.isEmpty()
               && ! out.getChildFile ("lungo").exists(), "coda: annullato il lavoro in corso in " + juce::String (stopMs) + " ms, nessun resto");
        onMT ([&] { q->retry (waiting); });
        check (waitFor (idle) && job (waiting).state == JobState::done, "coda: riprovato un lavoro annullato");

        const auto bad = add (inputFile ("errore.mp3")), thrown = add (inputFile ("eccezione.mp3")), hollow = add (inputFile ("vuoto.mp3")),
                   missing = add (root.getChildFile ("non c'e'.mp3")), after = add (song);
        waitFor (idle);
        check (job (bad).state == JobState::failed && job (bad).error == "Errore di prova", "coda: errore del motore mostrato");
        check (job (thrown).state == JobState::failed && job (thrown).error.isNotEmpty(), "coda: un'eccezione diventa un errore");
        check (job (hollow).state == JobState::failed, "coda: riuscito senza tracce e' un errore");
        check (job (missing).state == JobState::failed && job (missing).error.startsWith ("File non trovato"), "coda: file mancante");
        check (job (after).state == JobState::done, "coda: gli errori non fermano i lavori seguenti");
        onMT ([&] { watcher.last.clear(); q->retry (bad); });   // un nuovo tentativo riparte da zero
        check (waitFor (idle) && job (bad).state == JobState::done && job (bad).error.isEmpty(), "coda: riprovato dopo un errore");

        juce::String blocked;
        onMT ([&] { blocked = q->addFile (song, {}, song); });   // la cartella di uscita e' un file
        waitFor (idle);
        check (job (blocked).state == JobState::failed && job (blocked).error.contains ("cartella di uscita"), "coda: cartella di uscita impossibile");

        const auto link = addUrl (" https://esempio.it/x ");
        check (job (link).state == JobState::downloading, "coda: link in scaricamento");
        waitFor (idle);
        check (job (link).state == JobState::done && job (link).title == "AC/DC: prova?" && out.getChildFile ("AC-DC- prova-").isDirectory()
               && ! download.lastDir.exists(), "coda: link separato, titolo giusto, temporanei tolti");
        check (! watcher.decreased, "coda: avanzamento di un link mai decrescente");
        const auto badLink = addUrl ("file:///C:/x"), slowLink = addUrl ("https://esempio.it/lungo");
        check (job (badLink).state == JobState::failed && job (badLink).error.isNotEmpty(), "coda: link non valido rifiutato");
        onMT ([&] { q->cancel (slowLink); });
        check (waitFor (idle, 3000) && job (slowLink).state == JobState::cancelled && ! download.lastDir.exists(), "coda: annullato uno scaricamento");

        onMT ([&]
        {
            q->clearFinished();
            check (q->jobs().empty() && ! q->isBusy(), "coda: tolti i lavori finiti");
            q->removeListener (&watcher);
            q.reset();
            lib.reset();
        });
    }

    void queueShutdown()
    {
        FakeEngine engine;
        FakeDownloader download;
        juce::uint32 elapsed = 0;
        const auto out = root.getChildFile ("chiusura");
        size_t saved = 0;
        onMT ([&]
        {
            auto lib = createLibrary (root.getChildFile ("chiusura.json"), [] (const juce::File&) { return true; });
            auto q = createJobQueue (engine, download, *lib, root.getChildFile ("temporanei"), 60000);
            q->addFile (inputFile ("lungo.mp3"), {}, out);
            q->addFile (inputFile ("Canzone.mp3"), {}, out);
            while (engine.active == 0) juce::Thread::sleep (5);
            const auto start = juce::Time::getMillisecondCounter();
            q.reset();
            elapsed = juce::Time::getMillisecondCounter() - start;

            // finito mentre il MT era occupato: il risultato non si perde
            q = createJobQueue (engine, download, *lib, root.getChildFile ("temporanei"), 60000);
            q->addFile (inputFile ("Canzone.mp3"), {}, out);
            juce::Thread::sleep (800);
            q.reset();
            saved = lib->entries().size();
        });
        check (elapsed < 1000 && engine.active == 0 && ! out.getChildFile ("lungo").exists(), "chiusura: lavoro in corso fermato in " + juce::String (elapsed) + " ms");
        check (engine.releases == 2, "chiusura: modelli liberati");
        check (saved == 1, "chiusura: un lavoro appena finito entra in libreria");
    }

    void process()
    {
        const std::wstring system = juce::File::getSpecialLocation (juce::File::windowsSystemDirectory).getFullPathName().toWideCharPointer();
        int lines = 0;
        auto r = win32::runProcess (system + L"\\where.exe", { L"cmd.exe" }, {}, [&] (const std::string&) { ++lines; }, never, 20000);
        check (r.started && r.exitCode == 0 && lines > 0, "processo: uscita e codice letti");
        auto start = juce::Time::getMillisecondCounter();
        const auto since = [&start] { return juce::Time::getMillisecondCounter() - start; };
        r = win32::runProcess (system + L"\\ping.exe", { L"-n", L"30", L"127.0.0.1" }, {}, [] (const std::string&) {}, [&] { return since() > 300; }, 20000);
        check (r.stopped && since() < 2500, "processo: fermato a richiesta in " + juce::String (since()) + " ms");
        start = juce::Time::getMillisecondCounter();
        r = win32::runProcess (system + L"\\ping.exe", { L"-n", L"2", L"-w", L"6000", L"192.0.2.1" }, {}, [] (const std::string&) {}, never, 1500);
        check (r.silent && since() < 5000, "processo: fermato se resta muto");
        check (! win32::runProcess (L"C:\\non esiste.exe", {}, {}, [] (const std::string&) {}, never, 1000).started, "processo: programma mancante");
        check (win32::httpsGet (L"http://esempio.it/x", 10, [] (const char*, size_t) { return true; }, [] (uint64_t, uint64_t) {}, never)
               == win32::HttpResult::badStatus, "rete: rifiutato http per gli strumenti");
    }

    void downloader()
    {
        const auto tools = root.getChildFile ("strumenti"), exe = tools.getChildFile ("yt-dlp.exe"), record = tools.getChildFile ("yt-dlp.sha256");
        juce::String published = "versione 1", served = "manomesso", toolError;
        bool online = true;
        int fetches = 0, runs = 0;
        DownloaderHooks hooks;
        hooks.fetch = [&] (const juce::String& url, const juce::File& dest, juce::int64, const std::function<void (double)>& progress, const CancelToken&) -> juce::String
        {
            ++fetches;
            if (! online) return "Connessione a GitHub non riuscita: controlla la rete.";
            progress (0.5);
            if (url.endsWith ("yt-dlp.exe")) { dest.replaceWithText (served); return {}; }
            const auto sample = root.getChildFile ("impronta");
            sample.replaceWithText (published);
            const auto hash = juce::String (win32::sha256 (sample.getFullPathName().toWideCharPointer()));
            dest.replaceWithText (juce::String::repeatedString ("0", 64) + "  yt-dlp\n" + hash + "  yt-dlp.exe\n" + juce::String::repeatedString ("1", 64) + "  yt-dlp_x86.exe\n");
            return {};
        };
        hooks.run = [&] (const juce::File& program, const juce::StringArray&, const juce::File& dir, const std::function<void (const juce::String&)>& line, const CancelToken& cancel)
        {
            ++runs;
            const auto audio = dir.getChildFile ("audio.webm");
            audio.replaceWithText ("x");
            if (cancel.isCancelled()) return -1;
            if (toolError.isNotEmpty() && program.loadFileAsString() == "versione 1") { line ("ERROR: " + toolError); return 1; }
            line ("ES-TITOLO " + juce::JSON::toString (utf8 ("Città \"live\"")));
            line ("ES-AVANZAMENTO 50 100 NA");
            line ("ES-FILE " + juce::JSON::toString (audio.getFullPathName()));
            return 0;
        };
        const auto d = createDownloader (tools, hooks);
        const auto dest = root.getChildFile ("scaricati");
        double last = 0;
        bool decreased = false;
        const auto get = [&] (const juce::String& url, const CancelToken& cancel = {})
        {
            last = 0;
            return d->download (url, dest, [&] (const Progress& p) { if (p.fraction < last) decreased = true; last = p.fraction; }, cancel);
        };
        const juce::String url ("https://www.youtube.com/watch?v=abc&list=x");

        check (d->canHandle (url) && d->canHandle (" HTTP://youtu.be/a ") && d->canHandle ("https://music.youtube.com/watch?v=a")
               && ! d->canHandle ("https://soundcloud.com/a") && ! d->canHandle ("https://finto-youtube.com/a") && ! d->canHandle ("https://youtube.com.a.it/a") && ! d->canHandle ("") && ! d->canHandle ("C:\\a.mp3")
               && ! d->canHandle ("file:///C:/a") && ! d->canHandle ("--exec=x") && ! d->canHandle ("https://") && ! d->canHandle ("https://youtu.be/x y")
               && ! d->canHandle ("https://u:p@youtu.be/") && ! d->canHandle ("ytsearch:abc") && ! d->canHandle ("javascript:x"), "link: solo YouTube, http e https");
        auto r = get (url);
        check (r.outcome == Outcome::failed && r.error.contains ("SHA-256") && ! exe.exists() && runs == 0
               && tools.getNumberOfChildFiles (juce::File::findFiles) == 0, "yt-dlp: impronta sbagliata, non installato e mai avviato");
        served = published;
        r = get (url);
        check (r.outcome == Outcome::ok && r.title == utf8 ("Città \"live\"") && r.audio.existsAsFile() && exe.loadFileAsString() == published && ! decreased,
               "yt-dlp: installato dopo la verifica, titolo e file letti");
        fetches = 0;
        check (get (url).outcome == Outcome::ok && fetches == 0, "yt-dlp: la seconda volta non si riscarica");
        exe.replaceWithText ("rovinato");
        check (get (url).outcome == Outcome::ok && exe.loadFileAsString() == published && fetches == 2, "yt-dlp: programma alterato, riscaricato");
        record.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::days (8));
        online = false;
        check (get (url).outcome == Outcome::ok, "yt-dlp: senza rete va bene la versione verificata");
        online = true;
        fetches = 0;
        check (get (url).outcome == Outcome::ok && fetches == 1 && get (url).outcome == Outcome::ok && fetches == 1, "yt-dlp: controllo settimanale degli aggiornamenti");
        toolError = "[youtube] abc: Private video. Sign in";
        r = get (url);
        check (r.outcome == Outcome::failed && r.error == utf8 ("Il video è privato.") && r.audio == juce::File()
               && dest.getNumberOfChildFiles (juce::File::findFiles) == 0, "yt-dlp: errore in italiano, nessun resto");
        toolError = "Unable to extract nsig";
        runs = 0;
        r = get (url);
        check (r.outcome == Outcome::failed && r.error.contains ("nsig") && runs == 1, "yt-dlp: gia' aggiornato, non riprova a vuoto");
        published = served = "versione 2";
        check (get (url).outcome == Outcome::ok && exe.loadFileAsString() == "versione 2", "yt-dlp: si aggiorna e riprova quando un sito cambia");
        CancelToken cancelled;
        cancelled.cancel();
        r = get (url, cancelled);
        check (r.outcome == Outcome::cancelled && r.error.isEmpty(), "yt-dlp: annullato");
        check (get ("https://www.youtube.com/playlist?list=x").error.contains ("playlist"), "yt-dlp: playlist rifiutata");
    }

    /** Solo con --rete: scarica davvero yt-dlp e il primo video di YouTube (19 secondi). */
    void realDownload()
    {
        const auto tools = root.getChildFile ("strumenti veri"), dest = root.getChildFile (utf8 ("scaricati à %d"));
        const auto d = createDownloader (tools, realDownloaderHooks());
        auto start = juce::Time::getMillisecondCounter();
        auto r = d->download ("https://www.youtube.com/watch?v=jNQXAC9IVRw", dest, {}, {});
        check (r.outcome == Outcome::ok && r.title == "Me at the zoo", "rete: " + r.title + " | " + r.audio.getFileName() + " | " + juce::String (r.audio.getSize())
               + " byte | " + juce::String (juce::Time::getMillisecondCounter() - start) + " ms " + r.error);
        consoleLine ("      yt-dlp.sha256: " + tools.getChildFile ("yt-dlp.sha256").loadFileAsString().trim());
        if (r.audio.existsAsFile() && AppPaths::ffmpeg().existsAsFile())
        {
            juce::String info;
            realDownloaderHooks().run (AppPaths::ffmpeg(), { "-hide_banner", "-i", r.audio.getFullPathName(), "-f", "null", "-" }, dest,
                                       [&] (const juce::String& line) { if (line.contains ("Audio:") || line.contains ("time=")) info << line.trim() << " / "; }, {});
            check (info.contains ("time=00:00:1"), "rete: ffmpeg decodifica l'audio: " + info);
        }
        r = d->download ("https://www.youtube.com/watch?v=aaaaaaaaaaa", dest, {}, {});
        check (r.outcome == Outcome::failed && r.error.isNotEmpty(), "rete: video inesistente: " + r.error);
        r = d->download ("https://example.com/", dest, {}, {});
        check (r.outcome == Outcome::failed && r.error.isNotEmpty(), "rete: altro sito rifiutato: " + r.error);
        const CancelToken cancel;
        std::thread stopper ([cancel] { juce::Thread::sleep (1500); cancel.cancel(); });
        start = juce::Time::getMillisecondCounter();
        r = d->download ("https://www.youtube.com/watch?v=jNQXAC9IVRw", dest, {}, cancel);
        stopper.join();
        check (r.outcome == Outcome::cancelled, "rete: annullato dopo " + juce::String (juce::Time::getMillisecondCounter() - start) + " ms");
        check (deleteTempFolder (dest), "rete: tolto tutto dopo l'annullamento");
    }

    juce::File root;
    int passed = 0, failed = 0;
};

/** Processo figlio di killedWhileSaving: salva finche' non viene chiuso (al massimo 10 secondi). */
int endlessWriter (const juce::File& file)
{
    const auto end = juce::Time::getMillisecondCounter() + 10000;
    for (int n = 0; juce::Time::getMillisecondCounter() < end; ++n)
    {
        juce::Array<juce::var> numbers;
        for (int i = 0; i < 20000; ++i) numbers.add (n + i);
        auto* object = new juce::DynamicObject();
        const juce::var document (object);
        object->setProperty ("numeri", numbers);
        saveDocument (file, juce::JSON::toString (document));
        consoleLine ("salvato");
    }
    return 0;
}

} // namespace

int runJobsSelfTest (const juce::StringArray& args)
{
    if (const int i = args.indexOf ("--scrittore"); i >= 0) return endlessWriter (juce::File (args[i + 1]));
    return SelfTest().run (args.contains ("--rete"));
}

} // namespace es
