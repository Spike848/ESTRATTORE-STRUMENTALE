#pragma once

// Otto FFT complesse affiancate, scritte in Blood (ThirdParty/blood): da 6 a 11 volte piu' veloci di Fft.
// Servono AVX2 e FMA: dove mancano, o con una dimensione che non sanno fare, StereoStft usa Fft.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#if defined (_MSC_VER) && defined (_M_X64)
 #include <intrin.h>
 #define ES_BLOOD 1
extern "C" uint32_t suono_otto (uint64_t n, const float* tw, size_t twLen, float* re, size_t reLen, float* im, size_t imLen,
                                float* workRe, size_t workReLen, float* workIm, size_t workImLen);
#else
 #define ES_BLOOD 0
#endif

namespace es
{

class Fft8
{
public:
    /** Il processore ha tutto cio' che Blood da' per scontato (x86-64-v3)? */
    static bool available() noexcept
    {
       #if ES_BLOOD
        static const bool ok = []
        {
            int r[4];
            __cpuid (r, 0);          if (r[0] < 7) return false;
            __cpuid (r, (int) 0x80000000); if ((unsigned) r[0] < 0x80000001u) return false;
            __cpuid (r, (int) 0x80000001); if ((r[2] & (1 << 5)) == 0) return false;                         // LZCNT
            __cpuid (r, 1);
            constexpr int need = 1 << 12 | 1 << 22 | 1 << 27 | 1 << 28 | 1 << 29;                              // FMA, MOVBE, OSXSAVE, AVX, F16C
            if ((r[2] & need) != need || (_xgetbv (0) & 6) != 6) return false;
            __cpuidex (r, 7, 0);
            constexpr int more = 1 << 3 | 1 << 5 | 1 << 8;                                                     // BMI1, AVX2, BMI2
            return (r[1] & more) == more;
        }();
        return ok;
       #else
        return false;
       #endif
    }

    /** Resta vuota (ready() falso) se non si puo' usare. */
    Fft8 (int size, bool wanted) : n ((size_t) size)
    {
        if (! wanted || ! available()) return;
        twiddles.resize (2 * n);
        for (size_t i = 0; i < n; ++i)
        {
            const double w = -2.0 * 3.14159265358979323846 * (double) i / (double) n;
            twiddles[i] = (float) std::cos (w);
            twiddles[n + i] = (float) std::sin (w);
        }
        for (auto* v : { &re, &im, &workRe, &workIm }) v->assign (8 * n, 0.0f);
        if (! run()) { n = 0; for (auto* v : { &twiddles, &re, &im, &workRe, &workIm }) std::vector<float>().swap (*v); }
    }

    bool ready() const noexcept { return ! re.empty(); }

    /** Trasforma sul posto re e im: l'elemento i della trasformata j sta in i * 8 + j. Falso = non fatto, dati da rifare. */
    bool run() noexcept
    {
       #if ES_BLOOD
        return suono_otto (n, twiddles.data(), twiddles.size(), re.data(), re.size(), im.data(), im.size(),
                           workRe.data(), workRe.size(), workIm.data(), workIm.size()) == 1;
       #else
        return false;
       #endif
    }

    std::vector<float> re, im;

private:
    size_t n;
    std::vector<float> twiddles, workRe, workIm;
};

} // namespace es
