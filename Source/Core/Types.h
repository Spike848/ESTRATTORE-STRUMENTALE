#pragma once

// Tipi e interfacce condivisi di ESTRATTORE STRUMENTALE.
//
// Regole dei thread
//  - "MT" = message thread di JUCE. Impostazioni, coda e libreria si usano solo da li', e solo li' avvisano i listener.
//  - ISeparatorEngine e IDownloader sono bloccanti: si chiamano da un thread di lavoro, mai dal MT.
//    Le loro ProgressCallback arrivano sullo stesso thread che ha fatto la chiamata: chi le riceve torna sul MT da solo.
//  - Un solo lavoro di separazione alla volta (una sola scheda grafica).
//  - Nessuna eccezione esce da queste interfacce: gli errori sono testi in italiano gia' pronti per l'utente.
//  - I file originali dell'utente non vengono mai modificati ne' cancellati.

#include <JuceHeader.h>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace es
{

/** Testo con lettere accentate: juce::String (const char*) accetta solo ASCII. */
inline juce::String utf8 (const char* text) { return juce::String (juce::CharPointer_UTF8 (text)); }

//==============================================================================
// Catalogo dei modelli (dati in ModelCatalogue.cpp)

enum class ModelKind { mdx, vrDeEcho, roformer };
enum class Stem      { vocals, instrumental };

struct ModelInfo
{
    juce::String id;              // stabile: usato da impostazioni, libreria e --modello
    juce::String name;            // nome mostrato
    juce::String description;     // una riga in italiano
    juce::String fileName;        // file .onnx dentro AppPaths::models()
    ModelKind kind = ModelKind::mdx;
    Stem primaryStem = Stem::vocals;   // cio' che la rete stima; l'altra parte si ottiene per differenza
    int nFft = 0, hop = 1024, dimF = 0, dimT = 256;   // mdx e roformer; blocco = hop * (dimT - 1) campioni
    double compensate = 1.0;                          // solo mdx
    int stems = 1;                                    // solo roformer: 2 = la rete stima voce e strumentale insieme, in quest'ordine
    int overlap = 2;                                  // quanti blocchi coprono ogni istante (valori misurati, docs/QUALITA.md)
    int gpuMemoryMb = 0;                              // solo roformer: memoria video usata con blocchi da dimT colonne
};

const std::vector<ModelInfo>& separationModels();     // quelli da mostrare nella scelta, in ordine
const ModelInfo& deEchoModel();                       // usato dall'opzione "Togli eco e riverbero"
const ModelInfo* findModel (const juce::String& id);  // cerca in tutti; nullptr se sconosciuto
juce::File modelFile (const ModelInfo&);              // puo' non esistere: controllare prima di offrirlo

/** Modalita' di qualita' offerte all'utente. I singoli modelli stanno nell'elenco avanzato. */
struct ModeInfo
{
    juce::String id;                         // "massima_plus", "massima", "alta", "veloce": vale come SeparationOptions::modelId
    juce::String name, description;
    std::vector<juce::String> modelIds;      // piu' di uno = i risultati si combinano; vuoto = non ancora disponibile
    int passes = 1;                          // 2 = la voce ottenuta viene separata di nuovo; la musica tolta torna nello strumentale
};

const std::vector<ModeInfo>& qualityModes();          // dalla piu' lenta alla piu' veloce
const ModeInfo* findMode (const juce::String& id);

/** Modelli che servono per una modalita' o un singolo modello di separazione; vuoto se l'id e' sconosciuto. */
std::vector<const ModelInfo*> modelsFor (const juce::String& modeOrModelId);
bool isInstalled (const juce::String& modeOrModelId); // tutti i file necessari sono presenti
juce::String choiceName (const juce::String& modeOrModelId);   // nome da mostrare
juce::String defaultModelId();                        // la prima modalita' installata a un solo passaggio

//==============================================================================
// Percorsi (AppPaths.cpp)

namespace AppPaths
{
    juce::File models();          // <cartella exe>/models
    juce::File ffmpeg();          // <cartella exe>/tools/ffmpeg.exe
    juce::File userData();        // %APPDATA%/Estrattore Strumentale (creata se manca)
    juce::File defaultOutput();   // Musica/Estrattore Strumentale (non creata qui)
    juce::File temp();            // %TEMP%/Estrattore Strumentale: una sottocartella per lavoro (non creata qui)
    constexpr const char* inUseName = "in-uso";   // tenuto aperto da chi usa la sottocartella: finche' lo e' non si cancella
}

//==============================================================================
// Separazione

enum class Device       { gpu, cpu };          // gpu = DirectML
enum class OutputFormat { wav, flac, mp3 };    // mp3 = 320 kbit/s

juce::String toString (Device);                // "gpu" "cpu"
juce::String toString (OutputFormat);          // "wav" "flac" "mp3", anche estensione del file
Device deviceFromString (const juce::String&);              // sconosciuto -> gpu
OutputFormat outputFormatFromString (const juce::String&);  // sconosciuto -> wav

/** Annullamento condiviso: le copie si riferiscono allo stesso segnale. Usabile da qualunque thread. */
class CancelToken
{
public:
    void cancel() const noexcept              { flag->store (true); }
    bool isCancelled() const noexcept         { return flag->load(); }
private:
    std::shared_ptr<std::atomic<bool>> flag = std::make_shared<std::atomic<bool>> (false);
};

struct Progress
{
    double fraction = 0.0;        // 0..1 su tutta l'operazione, mai decrescente; < 0 = durata sconosciuta
    juce::String message;         // fase in italiano, es. "Separo voce e strumentale"
};
using ProgressCallback = std::function<void (const Progress&)>;

/** Scelte dell'utente per un lavoro. */
struct SeparationOptions
{
    juce::String modelId = defaultModelId();   // id di una modalita' o di un singolo modello
    bool deEcho = false;
    Device device = Device::gpu;
    OutputFormat format = OutputFormat::wav;
    double startSeconds = 0.0;
    std::optional<double> endSeconds;   // assente = fino alla fine. Prova da 30 secondi: end = start + 30
};

struct SeparationRequest
{
    juce::File input;
    juce::File outputDir;         // creata se manca; se un nome esiste gia' se ne sceglie un altro, senza sovrascrivere
    juce::String baseName;        // vuoto = nome del file di ingresso
    SeparationOptions options;
};

/** Tracce prodotte. Tutte a 44100 Hz stereo, stesso inizio e stessa lunghezza: si possono alternare in sincrono. */
struct StemFiles
{
    juce::File original;          // copia dell'intervallo elaborato, non il file dell'utente
    juce::File vocals;            // senza eco se deEcho
    juce::File instrumental;
    juce::File vocalsBeforeDeEcho;   // File() se deEcho e' spento
};

enum class Outcome { ok, cancelled, failed };

struct SeparationResult
{
    Outcome outcome = Outcome::failed;
    juce::String error;           // solo se failed
    juce::String warning;         // es. "Scheda grafica non disponibile: ho usato il processore."
    StemFiles files;              // validi solo se ok; con annullamento o errore non resta nessun file parziale
    double durationSeconds = 0.0;
    Device deviceUsed = Device::cpu;
};

class ISeparatorEngine
{
public:
    virtual ~ISeparatorEngine() = default;

    /** Bloccante, da un thread di lavoro. Controlla spesso il CancelToken. */
    virtual SeparationResult separate (const SeparationRequest&, const ProgressCallback&, const CancelToken&) = 0;

    /** Libera modelli e memoria della scheda grafica. Stesso thread di separate(), mai durante. */
    virtual void releaseModels() = 0;
};

//==============================================================================
// YouTube

struct DownloadResult
{
    Outcome outcome = Outcome::failed;
    juce::String error;
    juce::File audio;
    juce::String title;
};

class IDownloader
{
public:
    virtual ~IDownloader() = default;
    virtual bool canHandle (const juce::String& url) const = 0;   // veloce, senza rete, da qualunque thread
    /** Bloccante, da un thread di lavoro. Al bisogno scarica prima yt-dlp dalla fonte ufficiale. */
    virtual DownloadResult download (const juce::String& url, const juce::File& destDir,
                                     const ProgressCallback&, const CancelToken&) = 0;
};

//==============================================================================
// Impostazioni (MT)

struct Settings
{
    SeparationOptions options;    // ultime scelte; startSeconds / endSeconds non si salvano
    juce::File outputDir;         // mai vuota: in assenza, AppPaths::defaultOutput()
    double volume = 0.8;          // 0..1
    double zoom = 1.0;            // zoom dell'interfaccia
};

class ISettingsStore
{
public:
    virtual ~ISettingsStore() = default;
    virtual Settings get() const = 0;
    virtual void set (const Settings&) = 0;   // salvataggio su disco in background
};

//==============================================================================
// Libreria (MT)

struct LibraryEntry
{
    juce::String id;              // assegnato da add()
    juce::String title;
    juce::String source;          // percorso o indirizzo di partenza
    juce::Time created;
    SeparationOptions options;
    Device deviceUsed = Device::cpu;
    double durationSeconds = 0.0;
    StemFiles files;
};

class ILibrary
{
public:
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void libraryChanged() = 0;    // MT
    };

    virtual ~ILibrary() = default;
    virtual std::vector<LibraryEntry> entries() const = 0;                     // dal piu' recente
    virtual std::optional<LibraryEntry> find (const juce::String& id) const = 0;
    virtual juce::String add (LibraryEntry) = 0;                               // restituisce l'id
    /** Toglie dalla libreria; con filesToTrash le tracce prodotte vanno nel Cestino (mai il file di partenza). */
    virtual void remove (const juce::String& id, bool filesToTrash) = 0;
    virtual void addListener (Listener*) = 0;
    virtual void removeListener (Listener*) = 0;
};

//==============================================================================
// Coda (MT)

enum class JobState { waiting, downloading, separating, done, cancelled, failed };

struct Job
{
    juce::String id;
    juce::String source;          // percorso del file o indirizzo YouTube
    juce::String title;
    SeparationOptions options;
    juce::File outputDir;         // cartella scelta all'aggiunta; la coda crea una sottocartella per brano
    JobState state = JobState::waiting;
    Progress progress;
    juce::String error, warning;
    juce::String libraryId;       // quando done

    bool isFinished() const { return state == JobState::done || state == JobState::cancelled || state == JobState::failed; }
};

class IJobQueue
{
public:
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void queueChanged() = 0;                 // MT: lavori aggiunti, tolti o cambiati di stato
        virtual void jobProgressed (const Job&) = 0;     // MT: solo avanzamento, al massimo circa 20 volte al secondo
    };

    /** Il distruttore annulla il lavoro in corso e aspetta la fine del thread. */
    virtual ~IJobQueue() = default;

    virtual juce::String addFile (const juce::File&, const SeparationOptions&, const juce::File& outputDir) = 0;
    virtual juce::String addUrl (const juce::String& url, const SeparationOptions&, const juce::File& outputDir) = 0;
    virtual std::vector<Job> jobs() const = 0;           // in ordine di aggiunta
    virtual void cancel (const juce::String& id) = 0;    // in attesa o in corso
    virtual void retry (const juce::String& id) = 0;     // solo cancelled / failed
    virtual void remove (const juce::String& id) = 0;    // solo lavori finiti
    virtual void clearFinished() = 0;
    virtual bool isBusy() const = 0;                     // c'e' un lavoro in attesa o in corso
    virtual void addListener (Listener*) = 0;
    virtual void removeListener (Listener*) = 0;
};

//==============================================================================
// Interfaccia grafica

/** Contenuto della finestra principale. Main.cpp lo mette in uno ScaledContent. */
class MainView : public juce::Component
{
public:
    virtual bool handleShortcut (const juce::KeyPress&) { return false; }
    /** L'utente chiude la finestra: chiamare quit subito oppure dopo una conferma (es. coda in corso). */
    virtual void closeRequested (std::function<void()> quit) { quit(); }
    /** Lo zoom e' cambiato, anche se la misura del contenuto e' rimasta uguale. */
    virtual void zoomChanged() {}
};

//==============================================================================
// Costruzione. Ogni funzione e' definita una sola volta nel modulo indicato.

std::unique_ptr<ISeparatorEngine> createSeparatorEngine();   // Source/Engine
std::unique_ptr<IDownloader>      createDownloader();        // Source/Jobs
std::unique_ptr<ISettingsStore>   createSettingsStore();     // Source/Jobs
std::unique_ptr<ILibrary>         createLibrary();           // Source/Jobs
std::unique_ptr<IJobQueue>        createJobQueue (ISeparatorEngine&, IDownloader&, ILibrary&);   // Source/Jobs

/** Servizi dell'app. L'ordine conta: la coda e' l'ultima, quindi viene distrutta per prima. */
struct AppServices
{
    std::unique_ptr<ISettingsStore>   settings   = createSettingsStore();
    std::unique_ptr<ILibrary>         library    = createLibrary();
    std::unique_ptr<IDownloader>      downloader = createDownloader();
    std::unique_ptr<ISeparatorEngine> engine     = createSeparatorEngine();
    std::unique_ptr<IJobQueue>        queue      = createJobQueue (*engine, *downloader, *library);
};

std::unique_ptr<MainView> createMainView (AppServices&);     // Source/UI

/** Diagnosi (--verifica): versione di ONNX Runtime, provider, forma di ogni modello aperto su CPU. */
bool checkRuntime (juce::String& report);                    // Source/Engine

} // namespace es
