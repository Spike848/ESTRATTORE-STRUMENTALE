#pragma once

// Parti interne del modulo Jobs, visibili anche alla prova --autotest-lavori.
#include "../Core/Types.h"
#include <condition_variable>
#include <mutex>
#include <thread>

namespace es
{

//==============================================================================
// Nomi e cartelle (Names.cpp)

/** Nome di file o cartella valido in Windows, mai vuoto, lungo al massimo maxUnits unita' UTF-16. */
juce::String safeFileName (const juce::String& text, int maxUnits);

/** Crea una cartella nuova: "nome", poi "nome (2)", "nome (3)"... Mai una gia' esistente. File() se non ci riesce. */
juce::File createNewFolder (const juce::File& parent, const juce::String& name);

/** Cancella una cartella temporanea. Riprova per un paio di secondi: Windows tiene occupata per un attimo
    la cartella di un programma appena chiuso. */
bool deleteTempFolder (const juce::File& dir);

/** Vuoto se l'intervallo ha senso, altrimenti l'errore da mostrare. */
juce::String rangeError (const SeparationOptions&);

/** "" per il brano intero, " (prova 0.30-1.00)" per 30 secondi, " (1.00-2.30)" o " (da 1.00)" per gli altri intervalli. */
juce::String rangeSuffix (const SeparationOptions&);

//==============================================================================
// Documenti JSON che sopravvivono a un arresto improvviso (JsonDocument.cpp)

/** Accanto a file.json ci sono file.json.bak (la versione precedente) e, se un file era illeggibile,
    file.json.rovinato-<data>: non si butta mai via nulla in silenzio. */
juce::var loadDocument (const juce::File&);                       // oggetto vuoto se non c'e' nulla di leggibile
bool saveDocument (const juce::File&, const juce::String& json);  // atomico

/** Esegue salvataggi e altri lavori su disco fuori dal MT, in ordine. Il distruttore li finisce tutti. */
class DiskWorker
{
public:
    explicit DiskWorker (juce::File document);
    ~DiskWorker();
    void save (const juce::var& document);                // conta solo l'ultimo stato richiesto
    void run (std::function<void()> task);                // dopo i salvataggi gia' richiesti
private:
    void loop();
    const juce::File file;
    std::mutex mutex;
    std::condition_variable wake;
    std::optional<juce::String> pending;
    std::vector<std::function<void()>> tasks;
    bool quit = false;
    std::thread thread;
};

juce::var toVar (const SeparationOptions&, bool withRange);
SeparationOptions optionsFromVar (const juce::var&, bool withRange);

//==============================================================================
// yt-dlp (Downloader.cpp)

/** Le due operazioni verso l'esterno, sostituibili nella prova. */
struct DownloaderHooks
{
    /** Scarica url in un file nuovo. Restituisce "" oppure l'errore in italiano. */
    std::function<juce::String (const juce::String& url, const juce::File& dest, juce::int64 maxBytes,
                                const std::function<void (double)>& progress, const CancelToken&)> fetch;
    /** Avvia il programma nella cartella data. Restituisce il codice di uscita, -1 se non parte o viene fermato. */
    std::function<int (const juce::File& exe, const juce::StringArray& args, const juce::File& dir,
                       const std::function<void (const juce::String&)>& onLine, const CancelToken&)> run;
};

DownloaderHooks realDownloaderHooks();
juce::StringArray ytDlpArguments (const juce::String& url);

//==============================================================================
// Costruzione con percorsi espliciti: le funzioni di Types.h usano quelli dell'utente

std::unique_ptr<ISettingsStore> createSettingsStore (const juce::File& file);
std::unique_ptr<ILibrary> createLibrary (const juce::File& file, std::function<bool (const juce::File&)> moveToTrash);
bool moveToRecycleBin (const juce::File&);   // mai cancellato per sempre: false se il disco non ha il Cestino
std::unique_ptr<IDownloader> createDownloader (const juce::File& toolsDir, DownloaderHooks);
std::unique_ptr<IJobQueue> createJobQueue (ISeparatorEngine&, IDownloader&, ILibrary&, const juce::File& tempRoot, int idleReleaseMs);

//==============================================================================
/** Prova del modulo con un motore finto e cartelle temporanee: non tocca i dati dell'utente ne' la scheda grafica.
    Da un thread di lavoro, con il MT attivo. args: --rete prova anche yt-dlp vero. Restituisce il codice di uscita. */
int runJobsSelfTest (const juce::StringArray& args);

} // namespace es
