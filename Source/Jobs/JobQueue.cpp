#include "Jobs.h"
#include <algorithm>

namespace es
{

/** I lavori vivono sul MT. Il thread di lavoro ne riceve uno alla volta e lascia novita' e risultato in "shared",
    che un timer del MT legge 20 volte al secondo: nessuna chiamata in ritardo puo' raggiungere una coda distrutta. */
class JobQueue : public IJobQueue, private juce::Timer
{
public:
    JobQueue (ISeparatorEngine& e, IDownloader& d, ILibrary& l, const juce::File& temp, int idleMs)
        : engine (e), downloader (d), library (l), tempRoot (temp), idleReleaseMs (idleMs), worker ([this] { workerLoop(); }) {}

    ~JobQueue() override
    {
        stopTimer();
        runningToken.cancel();
        { const std::lock_guard lock (mutex); quit = true; }
        wake.notify_one();
        worker.join();
        if (finished && finished->outcome == Outcome::ok) library.add (finished->entry);   // finito proprio alla chiusura
    }

    juce::String addFile (const juce::File& file, const SeparationOptions& options, const juce::File& outputDir) override
    {
        return addJob (file.getFullPathName(), file.getFileNameWithoutExtension(), false, options, outputDir, {});
    }

    juce::String addUrl (const juce::String& text, const SeparationOptions& options, const juce::File& outputDir) override
    {
        const auto url = text.trim();
        return addJob (url, url, true, options, outputDir,
                       downloader.canHandle (url) ? juce::String() : utf8 ("Il link non è l'indirizzo di un video di YouTube."));
    }

    std::vector<Job> jobs() const override
    {
        std::vector<Job> result;
        for (const auto& i : items) result.push_back (i.job);
        return result;
    }

    void cancel (const juce::String& id) override
    {
        auto* item = findItem (id);
        if (item == nullptr || item->job.isFinished()) return;
        if (id == runningId)
        {
            runningToken.cancel();   // lo stato cambia quando il lavoro si e' fermato davvero
            item->job.progress.message = "Annullamento in corso";
        }
        else item->job.state = JobState::cancelled;
        changed();
    }

    void retry (const juce::String& id) override
    {
        auto* item = findItem (id);
        if (item == nullptr || (item->job.state != JobState::cancelled && item->job.state != JobState::failed)) return;
        if (item->refused) return;   // richiesta sbagliata in partenza: riprovare non cambia nulla
        item->job.state = JobState::waiting;
        item->job.progress = {};
        item->job.error.clear();
        item->job.warning.clear();
        startNext();
        changed();
    }

    void remove (const juce::String& id) override
    {
        if (std::erase_if (items, [&id] (const Item& i) { return i.job.id == id && i.job.isFinished(); }) > 0) changed();
    }

    void clearFinished() override
    {
        if (std::erase_if (items, [] (const Item& i) { return i.job.isFinished(); }) > 0) changed();
    }

    bool isBusy() const override
    {
        return std::any_of (items.begin(), items.end(), [] (const Item& i) { return ! i.job.isFinished(); });
    }

    void addListener (Listener* l) override    { listeners.add (l); }
    void removeListener (Listener* l) override { listeners.remove (l); }

private:
    struct Item
    {
        Job job;
        bool isUrl = false, refused = false;
    };

    struct Work
    {
        Job job;
        bool isUrl = false;
        CancelToken token;
    };

    struct Finished
    {
        Outcome outcome = Outcome::failed;
        juce::String error, warning;
        LibraryEntry entry;
    };

    //==============================================================================
    // MT

    juce::String addJob (const juce::String& source, const juce::String& title, bool isUrl, const SeparationOptions& options,
                         const juce::File& outputDir, juce::String error)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        Item item;
        item.isUrl = isUrl;
        item.job.id = juce::Uuid().toString();
        item.job.source = source;
        item.job.title = title;
        item.job.options = options;
        item.job.outputDir = outputDir == juce::File() ? AppPaths::defaultOutput() : outputDir;
        if (error.isEmpty()) error = rangeError (options);
        if (error.isNotEmpty())
        {
            item.refused = true;
            item.job.state = JobState::failed;
            item.job.error = error;
        }
        const auto id = item.job.id;
        items.push_back (std::move (item));
        startNext();
        changed();
        return id;
    }

    Item* findItem (const juce::String& id)
    {
        for (auto& i : items) if (i.job.id == id) return &i;
        return nullptr;
    }

    void startNext()
    {
        if (runningId.isNotEmpty()) return;
        const auto next = std::find_if (items.begin(), items.end(), [] (const Item& i) { return i.job.state == JobState::waiting; });
        if (next == items.end()) return stopTimer();
        runningId = next->job.id;
        runningToken = CancelToken();
        next->job.state = next->isUrl ? JobState::downloading : JobState::separating;
        next->job.progress = { 0.0, next->isUrl ? "Avvio lo scaricamento" : "Avvio la separazione" };
        {
            const std::lock_guard lock (mutex);
            work = Work { next->job, next->isUrl, runningToken };
            news.reset();
        }
        wake.notify_one();
        startTimerHz (20);
    }

    void timerCallback() override
    {
        std::optional<Job> update;
        std::optional<Finished> result;
        {
            const std::lock_guard lock (mutex);
            update = std::exchange (news, std::nullopt);
            result = std::exchange (finished, std::nullopt);
        }
        auto* item = findItem (runningId);
        if (item == nullptr) return;   // impossibile: un lavoro in corso non si toglie
        auto& job = item->job;

        bool newState = false;
        if (update)
        {
            newState = job.state != update->state || job.title != update->title;
            job.state = update->state;
            job.title = update->title;
            if (! runningToken.isCancelled()) job.progress = update->progress;
        }
        if (! result)
        {
            if (newState) changed();
            else if (update)
            {
                const auto copy = job;
                listeners.call ([&copy] (Listener& l) { l.jobProgressed (copy); });
            }
            return;
        }

        job.warning = result->warning;
        job.error = result->error;
        if (result->outcome == Outcome::ok)
        {
            job.state = JobState::done;
            job.progress = { 1.0, "Finito" };
        }
        else
        {
            job.state = result->outcome == Outcome::cancelled ? JobState::cancelled : JobState::failed;
            job.progress.message.clear();
        }
        const auto id = std::exchange (runningId, {});
        if (result->outcome == Outcome::ok)
        {
            const auto libraryId = library.add (result->entry);   // i listener possono modificare la coda
            if (auto* again = findItem (id)) again->job.libraryId = libraryId;
        }
        startNext();
        changed();
    }

    void changed() { listeners.call ([] (Listener& l) { l.queueChanged(); }); }

    //==============================================================================
    // Thread di lavoro

    void workerLoop()
    {
        // resti di un arresto improvviso. Dove c'e' il file "in uso" basta provare a toglierlo: se un'altra finestra lavora e' aperto
        // e Windows rifiuta. Gli scaricamenti non ce l'hanno: si tolgono solo se vecchi.
        for (const auto& old : tempRoot.findChildFiles (juce::File::findDirectories, false))
        {
            const auto mark = old.getChildFile (AppPaths::inUseName);
            if (mark.exists() ? mark.deleteFile() : old.getLastModificationTime() < juce::Time::getCurrentTime() - juce::RelativeTime::days (2)) old.deleteRecursively();
        }

        bool modelsLoaded = false;
        for (;;)
        {
            Work current;
            {
                std::unique_lock lock (mutex);
                const auto ready = [this] { return quit || work; };
                if (! modelsLoaded) wake.wait (lock, ready);
                else if (! wake.wait_for (lock, std::chrono::milliseconds (idleReleaseMs), ready))
                {
                    lock.unlock();
                    engine.releaseModels();   // la scheda grafica torna libera quando non si lavora
                    modelsLoaded = false;
                    continue;
                }
                if (quit) break;
                current = std::move (*work);
                work.reset();
            }
            modelsLoaded = true;
            Finished result;
            try { result = process (current); }
            catch (const std::bad_alloc&) { result.error = "Memoria insufficiente per completare il lavoro."; }
            catch (...)                   { result.error = "Errore imprevisto durante il lavoro."; }
            const std::lock_guard lock (mutex);
            finished = std::move (result);
        }
        if (modelsLoaded) engine.releaseModels();
    }

    Finished process (const Work& w)
    {
        auto job = w.job;
        Finished result;
        const auto fail = [&result] (const juce::String& error) { result.error = error; return result; };
        const auto publish = [this, &job] { const std::lock_guard lock (mutex); news = job; };
        // l'avanzamento riguarda tutto il lavoro: con un link, i primi due decimi sono lo scaricamento
        const auto progressIn = [&job, &publish] (double from, double to)
        {
            return [&job, &publish, from, to, best = from] (const Progress& p) mutable
            {
                if (p.fraction >= 0.0) best = juce::jmax (best, from + (to - from) * juce::jmin (1.0, p.fraction));
                job.progress = { p.fraction < 0.0 ? -1.0 : best, p.message };
                publish();
            };
        };

        struct TempFolder
        {
            juce::File dir;
            ~TempFolder() { if (dir != juce::File()) deleteTempFolder (dir); }
        } temp;

        SeparationRequest request;
        request.options = job.options;
        double separationStart = 0.0;
        if (w.isUrl)
        {
            temp.dir = createNewFolder (tempRoot, juce::Uuid().toString());
            if (temp.dir == juce::File()) return fail ("Non riesco a creare una cartella temporanea.");
            const auto download = downloader.download (job.source, temp.dir, progressIn (0.0, 0.2), w.token);
            if (download.outcome != Outcome::ok)
            {
                result.outcome = download.outcome;
                return fail (download.outcome == Outcome::failed && download.error.isEmpty() ? "Scaricamento non riuscito." : download.error);
            }
            request.input = download.audio;
            if (download.title.trim().isNotEmpty()) job.title = download.title.trim();
            separationStart = 0.2;
        }
        else request.input = juce::File (job.source);

        if (w.token.isCancelled()) { result.outcome = Outcome::cancelled; return result; }
        if (! request.input.existsAsFile()) return fail ("File non trovato: " + request.input.getFullPathName());
        job.state = JobState::separating;
        job.progress = { separationStart, "Avvio la separazione" };
        publish();

        // cartella + nome due volte (cartella del brano e file) + " (Voce prima del de-eco).wav" sotto i 260 caratteri di Windows
        const auto title = job.title + rangeSuffix (job.options);
        const int room = (250 - job.outputDir.getFullPathName().length() - 40) / 2;
        const auto name = safeFileName (title, juce::jlimit (12, 90, room));
        request.baseName = name;
        request.outputDir = createNewFolder (job.outputDir, name);
        if (request.outputDir == juce::File())
            return fail ("Non riesco a creare la cartella di uscita in " + job.outputDir.getFullPathName());

        // solo se vuota: File::deleteFile non tocca una cartella con dentro qualcosa
        struct EmptyFolderCleaner
        {
            juce::File dir;
            ~EmptyFolderCleaner() { if (dir.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0) dir.deleteFile(); }
        } cleaner { request.outputDir };

        const auto separation = engine.separate (request, progressIn (separationStart, 1.0), w.token);
        result.warning = separation.warning;
        if (separation.outcome != Outcome::ok)
        {
            result.outcome = separation.outcome;
            return fail (separation.outcome == Outcome::failed && separation.error.isEmpty() ? "Separazione non riuscita." : separation.error);
        }
        const auto& f = separation.files;
        if (! f.vocals.existsAsFile() || ! f.instrumental.existsAsFile()) return fail ("La separazione non ha prodotto le tracce.");

        result.outcome = Outcome::ok;
        result.entry.title = title;
        result.entry.source = job.source;
        result.entry.created = juce::Time::getCurrentTime();
        result.entry.options = job.options;
        result.entry.deviceUsed = separation.deviceUsed;
        result.entry.durationSeconds = separation.durationSeconds;
        result.entry.files = f;
        return result;
    }

    ISeparatorEngine& engine;
    IDownloader& downloader;
    ILibrary& library;
    const juce::File tempRoot;
    const int idleReleaseMs;

    // solo MT
    std::vector<Item> items;
    juce::String runningId;
    CancelToken runningToken;
    juce::ListenerList<Listener> listeners;

    // condivisi, protetti da mutex
    std::mutex mutex;
    std::condition_variable wake;
    std::optional<Work> work;
    std::optional<Job> news;
    std::optional<Finished> finished;
    bool quit = false;

    std::thread worker;   // ultimo: parte quando il resto e' pronto
};

std::unique_ptr<IJobQueue> createJobQueue (ISeparatorEngine& e, IDownloader& d, ILibrary& l, const juce::File& tempRoot, int idleReleaseMs)
{
    return std::make_unique<JobQueue> (e, d, l, tempRoot, idleReleaseMs);
}

std::unique_ptr<IJobQueue> createJobQueue (ISeparatorEngine& e, IDownloader& d, ILibrary& l)
{
    return createJobQueue (e, d, l, AppPaths::temp(), 60000);
}

} // namespace es
