#include "Jobs.h"
#include "Win32.h"

namespace es
{

// Pubblicazione ufficiale. "latest" evita l'API di GitHub e il suo limite di richieste.
static const juce::String releaseBase = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/";
static constexpr const char* titleMark = "ES-TITOLO ";
static constexpr const char* fileMark  = "ES-FILE ";
static constexpr const char* progressMark = "ES-AVANZAMENTO ";

static std::wstring wide (const juce::String& s) { return s.toWideCharPointer(); }

DownloaderHooks realDownloaderHooks()
{
    DownloaderHooks hooks;
    hooks.fetch = [] (const juce::String& url, const juce::File& dest, juce::int64 maxBytes,
                      const std::function<void (double)>& progress, const CancelToken& cancel) -> juce::String
    {
        juce::FileOutputStream out (dest);
        if (! out.openedOk()) return "Non riesco a scrivere in " + dest.getParentDirectory().getFullPathName();
        const auto result = win32::httpsGet (wide (url), (uint64_t) maxBytes,
            [&out] (const char* data, size_t size) { return out.write (data, size); },
            [&progress] (uint64_t done, uint64_t total) { progress (total == 0 ? -1.0 : (double) done / (double) total); },
            [&cancel] { return cancel.isCancelled(); });
        out.flush();
        switch (result)
        {
            case win32::HttpResult::ok:           return out.getStatus().wasOk() ? juce::String() : juce::String ("Spazio su disco insufficiente.");
            case win32::HttpResult::stopped:      return "Annullato";
            case win32::HttpResult::noConnection: return "Connessione a GitHub non riuscita: controlla la rete.";
            case win32::HttpResult::writeError:   return "Spazio su disco insufficiente.";
            case win32::HttpResult::badStatus:
            case win32::HttpResult::tooLarge:     break;
        }
        return "GitHub ha dato una risposta inattesa: riprova tra qualche minuto.";
    };
    hooks.run = [] (const juce::File& exe, const juce::StringArray& args, const juce::File& dir,
                    const std::function<void (const juce::String&)>& onLine, const CancelToken& cancel)
    {
        std::vector<std::wstring> list;
        for (const auto& a : args) list.push_back (wide (a));
        const auto r = win32::runProcess (wide (exe.getFullPathName()), list, wide (dir.getFullPathName()),
            [&onLine] (const std::string& line) { onLine (juce::String::fromUTF8 (line.data(), (int) line.size())); },
            [&cancel] { return cancel.isCancelled(); }, 180000);
        return r.started && ! r.stopped && ! r.silent ? r.exitCode : -1;
    };
    return hooks;
}

/** Scompone un indirizzo http/https; host vuoto se non e' accettabile o non e' di YouTube. */
struct WebAddress
{
    juce::String host, path;

    explicit WebAddress (const juce::String& url)
    {
        if (url.length() > 2048 || ! (url.startsWithIgnoreCase ("https://") || url.startsWithIgnoreCase ("http://"))) return;
        for (auto p = url.getCharPointer(); ! p.isEmpty();)
        {
            const auto c = p.getAndAdvance();
            if (c <= 32 || c == 127 || c == '"' || c == '\\' || c == '<' || c == '>') return;
        }
        const auto rest = url.fromFirstOccurrenceOf ("://", false, false);
        const int end = rest.indexOfAnyOf ("/?#");
        const auto authority = end < 0 ? rest : rest.substring (0, end);
        if (authority.containsChar ('@')) return;   // niente nome utente e password nel link
        const auto name = authority.upToFirstOccurrenceOf (":", false, false).toLowerCase();
        const auto isIn = [&name] (const char* site) { return name == site || name.endsWith ("." + juce::String (site)); };
        if (! isIn ("youtube.com") && ! isIn ("youtu.be") && ! isIn ("youtube-nocookie.com")) return;
        host = name;
        path = end < 0 ? juce::String() : rest.substring (end);
    }

    bool isPlaylist() const
    {
        return path.startsWithIgnoreCase ("/playlist");
    }
};

juce::StringArray ytDlpArguments (const juce::String& url)
{
    return { "--ignore-config", "--no-plugin-dirs", "--no-cache-dir", "--no-playlist", "--playlist-items", "1",
             "--js-runtimes", "node",   // oltre a deno, gia' attivo: YouTube funziona meglio se uno dei due e' installato
             "--match-filters", "!is_live", "--color", "never", "--encoding", "utf-8",
             "--socket-timeout", "20", "--retries", "3", "--fragment-retries", "3",
             "--format", "bestaudio/best", "--fixup", "never", "--no-mtime",
             "--output", "audio.%(ext)s",   // nella cartella di lavoro del processo
             "--no-quiet", "--no-simulate", "--newline", "--progress",
             "--progress-template", juce::String ("download:") + progressMark
                 + "%(progress.downloaded_bytes)s %(progress.total_bytes)s %(progress.total_bytes_estimate)s",
             "--print", juce::String ("before_dl:") + titleMark + "%(title)j",
             "--print", juce::String ("after_move:") + fileMark + "%(filepath)j",
             "--ffmpeg-location", AppPaths::ffmpeg().getFullPathName(),
             "--", url };   // dopo "--" nulla puo' essere preso per un'opzione
}

class YtDlpDownloader : public IDownloader
{
public:
    YtDlpDownloader (const juce::File& dir, DownloaderHooks h) : toolsDir (dir), hooks (std::move (h)) {}

    bool canHandle (const juce::String& url) const override { return WebAddress (url.trim()).host.isNotEmpty(); }

    DownloadResult download (const juce::String& text, const juce::File& destDir,
                             const ProgressCallback& progress, const CancelToken& cancel) override
    {
        DownloadResult result;
        const auto url = text.trim();
        const WebAddress address (url);
        const auto fail = [&result, &cancel] (const juce::String& error)
        {
            result.outcome = cancel.isCancelled() ? Outcome::cancelled : Outcome::failed;
            result.error = cancel.isCancelled() ? juce::String() : error;
            return result;
        };
        if (address.host.isEmpty()) return fail (utf8 ("Il link non è l'indirizzo di un video di YouTube."));
        if (address.isPlaylist()) return fail (utf8 ("Questo è il link di una playlist: apri un singolo brano e copia il suo link."));

        double best = 0.0;
        const auto report = [&] (double fraction, const juce::String& message)
        {
            if (fraction >= 0.0) best = juce::jmax (best, juce::jmin (1.0, fraction));
            if (progress) progress ({ best, message });
        };

        auto error = ensureTool (weekly, report, cancel);
        if (error.isNotEmpty() || cancel.isCancelled()) return fail (error);
        if (destDir.createDirectory().failed()) return fail ("Non riesco a creare la cartella " + destDir.getFullPathName());

        bool maybeOutdated = false;
        error = runTool (url, destDir, report, cancel, result, maybeOutdated);
        if (error.isNotEmpty() && maybeOutdated && ! cancel.isCancelled())
        {
            // i siti cambiano spesso: se c'e' una versione nuova di yt-dlp si riprova una volta sola
            const auto before = installedHash();
            if (ensureTool (always, report, cancel).isEmpty() && installedHash() != before && ! cancel.isCancelled())
                error = runTool (url, destDir, report, cancel, result, maybeOutdated);
        }
        if (error.isNotEmpty() || cancel.isCancelled())
        {
            deletePartials (destDir);
            result.audio = juce::File();
            return fail (error);
        }
        result.outcome = Outcome::ok;
        return result;
    }

private:
    using Report = std::function<void (double, const juce::String&)>;
    static constexpr int weekly = 7, always = 0;   // giorni dopo i quali si cerca una versione nuova

    juce::File exe() const    { return toolsDir.getChildFile ("yt-dlp.exe"); }
    juce::File record() const { return toolsDir.getChildFile ("yt-dlp.sha256"); }

    static juce::String hashOf (const juce::File& f) { return juce::String (win32::sha256 (wide (f.getFullPathName()))); }

    /** SHA-256 verificato all'installazione, solo se il programma e' ancora identico; altrimenti vuoto. */
    juce::String installedHash() const
    {
        const auto expected = record().loadFileAsString().trim();
        return expected.length() == 64 && hashOf (exe()) == expected ? expected : juce::String();
    }

    juce::String ensureTool (int maxAgeDays, const Report& report, const CancelToken& cancel)
    {
        const auto current = installedHash();
        const auto age = juce::Time::getCurrentTime() - record().getLastModificationTime();
        if (current.isNotEmpty() && maxAgeDays > 0 && age.inDays() < maxAgeDays && age.inMilliseconds() >= 0) return {};
        const auto error = installLatest (current, report, cancel);
        return current.isNotEmpty() ? juce::String() : error;   // senza rete va bene la versione gia' verificata
    }

    juce::String installLatest (const juce::String& current, const Report& report, const CancelToken& cancel)
    {
        const juce::String message ("Preparo lo strumento per i link (yt-dlp)");
        report (0.0, message);
        if (toolsDir.createDirectory().failed()) return "Non riesco a creare la cartella " + toolsDir.getFullPathName();

        struct TempFile
        {
            explicit TempFile (const juce::File& dir) : file (dir.getChildFile (juce::Uuid().toString() + ".parte")) {}
            ~TempFile() { file.deleteFile(); }
            juce::File file;
        };
        const TempFile sums (toolsDir), program (toolsDir);

        auto error = hooks.fetch (releaseBase + "SHA2-256SUMS", sums.file, 1 << 20, [] (double) {}, cancel);
        if (error.isNotEmpty()) return error;
        juce::String expected;
        for (const auto& line : juce::StringArray::fromLines (sums.file.loadFileAsString()))
        {
            const auto words = juce::StringArray::fromTokens (line, " *\t", {});
            if (words[words.size() - 1] == "yt-dlp.exe") expected = words[0].toLowerCase();
        }
        if (expected.length() != 64 || ! expected.containsOnly ("0123456789abcdef"))
            return "GitHub non ha fornito l'impronta SHA-256 di yt-dlp: riprova tra qualche minuto.";
        if (expected == current)
        {
            record().setLastModificationTime (juce::Time::getCurrentTime());   // controllato oggi
            return {};
        }

        error = hooks.fetch (releaseBase + "yt-dlp.exe", program.file, 200 << 20,
                             [&] (double f) { report (f * 0.4, message); }, cancel);
        if (error.isNotEmpty()) return error;
        if (hashOf (program.file) != expected)
            return utf8 ("Lo strumento scaricato non corrisponde all'impronta SHA-256 pubblicata: non è stato installato. Riprova.");
        // prima il programma, poi l'impronta: se ci si ferma in mezzo non coincidono e si riscarica
        if (! win32::replaceFile (wide (exe().getFullPathName()), wide (program.file.getFullPathName()), {})
            || ! record().replaceWithText (expected + "\n"))
            return "Non riesco a installare yt-dlp in " + toolsDir.getFullPathName();
        return {};
    }

    juce::String runTool (const juce::String& url, const juce::File& destDir, const Report& report, const CancelToken& cancel,
                          DownloadResult& result, bool& maybeOutdated)
    {
        const juce::String message ("Scarico l'audio");
        report (0.4, message);
        juce::String lastError, path;
        const int code = hooks.run (exe(), ytDlpArguments (url), destDir, [&] (const juce::String& line)
        {
            if (line.startsWith (titleMark))     result.title = juce::JSON::fromString (line.substring (juce::String (titleMark).length())).toString();
            else if (line.startsWith (fileMark)) path = juce::JSON::fromString (line.substring (juce::String (fileMark).length())).toString();
            else if (line.startsWith (progressMark))
            {
                const auto n = juce::StringArray::fromTokens (line.substring (juce::String (progressMark).length()), " ", {});
                const double total = juce::jmax (n[1].getDoubleValue(), n[2].getDoubleValue());   // "NA" vale 0
                report (total > 0.0 ? 0.4 + 0.6 * n[0].getDoubleValue() / total : -1.0, message);
            }
            else if (line.startsWith ("ERROR:")) lastError = line.substring (6).trim();
        }, cancel);
        if (cancel.isCancelled()) return "Annullato";
        const auto audio = juce::File::isAbsolutePath (path) ? juce::File (path) : juce::File();
        if (code == 0 && audio.existsAsFile() && audio.isAChildOf (destDir))
        {
            result.audio = audio;
            return {};
        }
        return explain (code, lastError, maybeOutdated);
    }

    static juce::String explain (int code, const juce::String& error, bool& maybeOutdated)
    {
        struct Known { const char* text; const char* message; };
        static constexpr Known known[] {
            { "Unsupported URL",           "Questo sito non è supportato." },
            { "Private video",             "Il video è privato." },
            { "confirm your age",          "Il video ha un limite di età e richiede l'accesso: non si può scaricare." },
            { "not a bot",                 "YouTube chiede di confermare che non sei un robot: riprova più tardi." },
            { "members-only",              "Il video è riservato agli abbonati del canale." },
            { "in your country",           "Il video non è disponibile nel tuo Paese." },
            { "removed",                   "Il video è stato rimosso." },
            { "Video unavailable",         "Il video non è disponibile." },
            { "video is unavailable",      "Il video non è disponibile." },
            { "video is not available",    "Il video non è disponibile." },
            { "Incomplete YouTube ID",     "Il link di YouTube è incompleto." },
            { "DRM",                       "Il contenuto è protetto da DRM: non si può scaricare." },
            { "getaddrinfo",               "Connessione non riuscita: controlla la rete." },
            { "timed out",                 "Il sito non risponde: controlla la rete e riprova." },
            { "HTTP Error 404",            "La pagina non esiste." },
            { "HTTP Error 429",            "Troppe richieste al sito: riprova più tardi." },
            { "No space left",             "Spazio su disco insufficiente." },
        };
        maybeOutdated = false;
        for (const auto& k : known)
            if (error.containsIgnoreCase (k.text)) return utf8 (k.message);
        if (code == 0) return "Nessun audio da scaricare: il link porta a una diretta o a una pagina senza audio.";
        maybeOutdated = true;
        if (error.isEmpty()) return utf8 ("Lo strumento per i link si è fermato senza spiegazioni. Riprova.");
        return "Scaricamento non riuscito. Dettaglio tecnico: " + error.substring (0, 300);
    }

    static void deletePartials (const juce::File& dir)
    {
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, "audio.*"))
            for (int attempt = 0; attempt < 40 && ! f.deleteFile(); ++attempt) juce::Thread::sleep (50);
    }

    const juce::File toolsDir;
    const DownloaderHooks hooks;
};

std::unique_ptr<IDownloader> createDownloader (const juce::File& toolsDir, DownloaderHooks hooks)
{
    return std::make_unique<YtDlpDownloader> (toolsDir, std::move (hooks));
}

std::unique_ptr<IDownloader> createDownloader()
{
    return createDownloader (AppPaths::userData().getChildFile ("strumenti"), realDownloaderHooks());
}

} // namespace es
