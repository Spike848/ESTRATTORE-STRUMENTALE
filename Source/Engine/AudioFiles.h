#pragma once

// Lettura e scrittura dei file audio tramite ffmpeg, e tracce intermedie su disco
// (float a 32 bit, stereo alternato, 44100 Hz): un brano lungo non occupa memoria.

#include "../Core/Types.h"

namespace es
{

constexpr int engineSampleRate = 44100;

/** Cartella di lavoro temporanea, eliminata alla fine. Sta in AppPaths::temp(): se il programma si interrompe di colpo
    la toglie l'avvio successivo della coda, che riconosce quelle ancora in uso dal file inUse, tenuto aperto. */
class ScratchFolder
{
public:
    ScratchFolder();
    ~ScratchFolder();
    juce::File file (const juce::String& name) const { return dir.getChildFile (name); }
    bool isValid() const { return dir.isDirectory(); }
private:
    juce::File dir;
    std::unique_ptr<juce::FileOutputStream> inUse;
    JUCE_DECLARE_NON_COPYABLE (ScratchFolder)
};

/** Traccia intermedia: i metodi lanciano std::runtime_error con un testo in italiano se il disco non risponde. */
class RawReader
{
public:
    explicit RawReader (const juce::File&);
    int64_t length() const noexcept { return frames; }
    void read (int64_t start, int count, float* left, float* right);
private:
    juce::FileInputStream in;
    int64_t frames = 0;
    std::vector<float> buffer;
};

class RawWriter
{
public:
    explicit RawWriter (const juce::File&);
    void write (const float* left, const float* right, int count);
    void close();
    float peak() const noexcept { return maximum; }
private:
    juce::FileOutputStream out;
    std::vector<float> buffer;
    float maximum = 0.0f;
};

/** Decodifica qualunque formato in una traccia intermedia, tagliando l'intervallo al campione.
    Restituisce un testo di errore, vuoto se va bene o se e' stato annullato. */
juce::String decodeAudio (const juce::File& input, const juce::File& rawOutput, double startSeconds,
                          std::optional<double> endSeconds, const CancelToken&);

/** Scrive una traccia intermedia nel formato scelto. gain = volume applicato. Stesse regole di decodeAudio. */
juce::String encodeAudio (const juce::File& raw, const juce::File& output, OutputFormat, float gain, const CancelToken&);

} // namespace es
