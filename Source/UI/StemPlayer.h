#pragma once
#include "../Core/Types.h"
#include <array>

namespace es
{

/** Lettore delle tracce di un brano. Tutte le tracce vengono lette insieme, dalla stessa posizione, e all'uscita se ne
    sente una sola: cambiare traccia e' una dissolvenza di pochi millesimi, sempre in sincrono.
    Si usa solo dal message thread; file, decodifica e forma d'onda lavorano su altri thread. */
class StemPlayer : private juce::AudioIODeviceCallback
{
public:
    enum Stem { original, vocals, instrumental, vocalsWithEcho, numStems };
    enum class State { empty, loading, ready, failed };

    /** Picchi per il disegno: i valori sotto "ready" sono pronti, gli altri arrivano mentre il file viene letto. */
    struct Peaks
    {
        std::vector<float> values;
        std::atomic<int> ready { 0 };
    };

    StemPlayer();
    ~StemPlayer() override;

    void load (const juce::String& id, const StemFiles&, bool play);
    /** Chiude tutti i file prima di tornare: dopo si possono spostare o cancellare. */
    void unload();

    State state() const                      { return current; }
    juce::String loadedId() const            { return entryId; }
    juce::String error() const               { return errorText; }

    bool play();                             // false = niente da suonare o uscita audio non disponibile (vedi error()). In apertura: parte appena pronto
    void pause()                             { playing = false; playWhenReady = false; }
    bool isPlaying() const                   { return playing.load(); }
    void seek (double seconds);
    double position() const;
    double length() const;

    bool hasStem (int) const;
    void setStem (int);
    int stem() const                         { return active.load(); }
    void setVolume (double v)                { volume = (float) (v * v); }   // corsa piu' naturale all'orecchio
    std::pair<float, float> takeLevels()     { return { levelL.exchange (0.0f), levelR.exchange (0.0f) }; }
    std::shared_ptr<const Peaks> peaks (int stem) const;
    juce::String outputName() const;         // vuoto = uscita audio chiusa

    std::function<void()> onChange;          // caricamento finito, fallito o annullato

    /** Prove senza scheda audio: stesso percorso della riproduzione vera. */
    void renderOffline (juce::AudioBuffer<float>&, double sampleRate);
    void playForTest()                       { playing = track != nullptr; }

    static const char* stemName (int);

private:
    struct Track;

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void render (float* const*, int channels, int numSamples);
    void prepareTrack (Track&);
    void install (std::shared_ptr<Track>);

    juce::AudioFormatManager formats;
    juce::AudioDeviceManager devices;
    juce::TimeSliceThread reading { "Lettura tracce" };

    mutable juce::CriticalSection trackLock;   // il thread audio la prova soltanto: se e' occupata tace per un blocco
    std::shared_ptr<Track> track, pending;     // pending: aperto dal thread di caricamento, non ancora in uso
    std::array<std::shared_ptr<Peaks>, numStems> peakData;

    State current = State::empty;
    bool playWhenReady = false;
    juce::String entryId, errorText;
    std::shared_ptr<std::atomic<bool>> loadCancelled;
    std::shared_ptr<int> alive = std::make_shared<int> (0);

    std::atomic<bool> playing { false };
    std::atomic<int> active { instrumental };
    std::atomic<float> volume { 0.64f }, levelL { 0.0f }, levelR { 0.0f };
    double deviceRate = 0.0;
    int deviceBlock = 512;
    bool deviceOpened = false;
    float gate = 0.0f, lastVolume = 0.64f;     // solo thread audio
    juce::AudioBuffer<float> scratch;

    juce::ThreadPool loader { 1 };             // ultimo: si ferma prima che il resto venga distrutto
};

} // namespace es
