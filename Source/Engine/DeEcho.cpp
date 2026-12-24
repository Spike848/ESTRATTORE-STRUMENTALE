// UVR-DeEcho-DeReverb (architettura VR 5.1, parametri "4band_v3").
//
// La rete guarda un'immagine di 672 righe composta da quattro bande, ognuna con la sua finestra, e restituisce quanto
// di ogni punto e' voce asciutta. In origine le bande basse si calcolano su audio ricampionato a 7350 e 14700 Hz; una
// finestra di Hann 6 o 3 volte piu' lunga a 44100 Hz da' le stesse righe, senza ricampionare. Per la sintesi le bande si
// sommano con pesi che fanno sempre 1: dove la rete non toglie nulla, la voce resta identica, anche sopra i 17,6 kHz.

#include "Fft.h"
#include "Networks.h"
#include "TensorSession.h"

namespace es
{

namespace
{
struct Band
{
    int nFft, decimation, cropStart, cropStop;   // righe usate dalla rete
    double fadeOutFrom, fadeOutTo;               // Hz: passaggio alla banda successiva
};

constexpr Band bands[] { { 3840, 6, 0, 85,    287.0,  609.0 },
                         { 1920, 6, 4, 87,    712.0,  1424.0 },
                         { 1536, 3, 17, 216,  3991.0, 6029.0 },
                         { 960,  1, 78, 383,  1.0e9,  1.1e9 } };
constexpr int hop = 480, modelBins = 673, windowFrames = 512, contextFrames = 64, splitBin = 85;
constexpr int lowPassStart = 668, lowPassStop = 672;

/** Peso della banda alla frequenza data: la somma su tutte le bande e' 1. */
float bandWeight (int band, double hz)
{
    double rest = 1.0;
    for (int b = 0;; ++b)
    {
        const double share = rest * (1.0 - juce::jlimit (0.0, 1.0, (hz - bands[b].fadeOutFrom) / (bands[b].fadeOutTo - bands[b].fadeOutFrom)));
        if (b == band) return (float) share;
        rest -= share;
    }
}
}

class DeEchoNetwork : public Network
{
public:
    DeEchoNetwork (const ModelInfo& m, Device device) : session (m, device, { 1, 2, modelBins, windowFrames }, { { "frames", windowFrames } })
    {
        for (int b = 0; b < 4; ++b)
        {
            stfts.push_back (std::make_unique<StereoStft> (bands[b].nFft, hop, blockLength()));
            const int bins = stfts.back()->numBins();
            spectra[b].resize ((size_t) (bins * windowFrames * 2));
            weights[b].resize ((size_t) bins);
            for (int k = 0; k < bins; ++k) weights[b][(size_t) k] = bandWeight (b, 44100.0 * k / bands[b].nFft);
        }
    }

    int blockLength() const override     { return hop * (windowFrames - 1); }
    int margin() const override          { return hop * contextFrames; }
    bool needsReference() const override { return true; }
    void setStopped (bool stop) override { session.setStopped (stop); }
    void setReference (float r) override { reference = juce::jmax (r, 1.0e-9f); }

    float measure (const float* l, const float* r) override
    {
        analyse (l, r);
        return *std::max_element (session.input.begin(), session.input.end());
    }

    void process (const float* inL, const float* inR, float* outL, float* outR) override
    {
        analyse (inL, inR);
        for (auto& x : session.input) x /= reference;
        const float* mask = session.run();
        const int frames = (int) (session.outputShape.empty() ? 0 : session.outputShape.back());
        TensorSession::requireSize (session.outputSize, (size_t) (2 * modelBins * juce::jmax (1, frames)));
        const int skipped = (windowFrames - frames) / 2;   // 64 se il modello scarta gia' il contesto, 0 se non lo fa

        std::vector<float> l ((size_t) blockLength()), r ((size_t) blockLength());
        std::fill_n (outL, blockLength(), 0.0f);
        std::fill_n (outR, blockLength(), 0.0f);
        int offset = 0;
        for (int b = 0; b < 4; ++b)
        {
            const int bins = stfts[(size_t) b]->numBins(), count = bands[b].cropStop - bands[b].cropStart;
            stfts[(size_t) b]->inverse ([&] (int frame, int bin, Cpx& x, Cpx& y)
            {
                const float w = weights[b][(size_t) bin];
                if (w <= 0.0f) return;
                const int row = juce::jmin (offset + juce::jlimit (0, count - 1, bin - bands[b].cropStart), lowPassStart - 1);
                const int column = juce::jlimit (0, frames - 1, frame - skipped);
                auto gain = [&] (int channel)
                {
                    const float m = juce::jlimit (0.0f, 1.0f, mask[(channel * modelBins + row) * frames + column]);
                    return w * std::pow (m, row < splitBin ? 1.0f + 0.1f / 3.0f : 1.1f);   // intensita' predefinita di UVR (5)
                };
                const Cpx* s = spectra[b].data() + 2 * (frame * bins + bin);
                x = s[0] * gain (0);
                y = s[1] * gain (1);
            }, l.data(), r.data());
            juce::FloatVectorOperations::add (outL, l.data(), blockLength());
            juce::FloatVectorOperations::add (outR, r.data(), blockLength());
            offset += count;
        }
    }

private:
    /** Riempie spectra e, non ancora divisa per il riferimento, l'immagine per la rete. */
    void analyse (const float* inL, const float* inR)
    {
        auto& image = session.input;
        std::fill (image.begin(), image.end(), 0.0f);
        int offset = 0;
        for (int b = 0; b < 4; ++b)
        {
            const auto& band = bands[b];
            const int bins = stfts[(size_t) b]->numBins();
            const float scale = 1.0f / (float) band.decimation;
            stfts[(size_t) b]->forward (inL, inR, [&] (int frame, int bin, Cpx l, Cpx r)
            {
                Cpx* s = spectra[b].data() + 2 * (frame * bins + bin);
                s[0] = l;
                s[1] = r;
                if (bin < band.cropStart || bin >= band.cropStop) return;
                const int row = offset + bin - band.cropStart;
                const float lowPass = row < lowPassStart ? 1.0f : (float) (lowPassStop - row - 1) / (float) (lowPassStop - lowPassStart);
                image[(size_t) (row * windowFrames + frame)] = std::hypot (l.re, l.im) * scale * lowPass;
                image[(size_t) ((modelBins + row) * windowFrames + frame)] = std::hypot (r.re, r.im) * scale * lowPass;
            });
            offset += band.cropStop - band.cropStart;
        }
    }

    TensorSession session;
    std::vector<std::unique_ptr<StereoStft>> stfts;
    std::vector<Cpx> spectra[4];
    std::vector<float> weights[4];
    float reference = 1.0f;
};

std::unique_ptr<Network> loadDeEcho (const ModelInfo& m, Device device) { return std::make_unique<DeEchoNetwork> (m, device); }

} // namespace es
