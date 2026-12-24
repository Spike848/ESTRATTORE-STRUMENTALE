// FFT, STFT e sovrapposizione dei blocchi: confronto con la definizione e ricostruzione esatta.
#include "../Source/Engine/Fft.h"
#include "../Source/Engine/OverlapAdd.h"
#include <array>
#include <cstdio>
#include <string>
#include <random>

using namespace es;

static double snr (const std::vector<float>& a, const std::vector<float>& b)
{
    double s = 0, e = 0;
    for (size_t i = 0; i < a.size(); ++i) { s += (double) a[i] * a[i]; const double d = (double) a[i] - b[i]; e += d * d; }
    return 10.0 * std::log10 (s / (e + 1e-30));
}

int main()
{
    int failures = 0;
    auto check = [&failures] (const char* what, double value, double minimum)
    {
        const bool ok = value >= minimum;
        std::printf ("%s %s: %.1f dB (minimo %.0f)\n", ok ? "ok  " : "FAIL", what, value, minimum);
        if (! ok) ++failures;
    };
    std::mt19937 rng (7);
    std::normal_distribution<float> noise (0.0f, 0.3f);

    for (int n : { 60, 672, 2048, 6144, 7680 })
    {
        std::vector<Cpx> in ((size_t) n), out ((size_t) n);
        for (auto& c : in) c = { noise (rng), noise (rng) };
        Fft (n).forward (in.data(), out.data());
        double s = 0, e = 0;
        for (int k = 0; k < n; k += std::max (1, n / 50))
        {
            double re = 0, im = 0;
            for (int i = 0; i < n; ++i)
            {
                const double p = -2.0 * 3.14159265358979323846 * ((double) ((int64_t) k * i % n)) / n;
                re += in[(size_t) i].re * std::cos (p) - in[(size_t) i].im * std::sin (p);
                im += in[(size_t) i].re * std::sin (p) + in[(size_t) i].im * std::cos (p);
            }
            s += re * re + im * im;
            e += std::pow (re - out[(size_t) k].re, 2) + std::pow (im - out[(size_t) k].im, 2);
        }
        check (("FFT " + std::to_string (n)).c_str(), 10.0 * std::log10 (s / (e + 1e-30)), 110.0);
    }

    for (auto [nFft, hop, frames] : { std::array { 6144, 1024, 256 }, std::array { 7680, 1024, 256 }, std::array { 2048, 441, 801 }, std::array { 672, 128, 200 } })
    {
        const int len = hop * (frames - 1);
        std::vector<float> l ((size_t) len), r ((size_t) len), ol ((size_t) len), orr ((size_t) len);
        for (auto& x : l) x = noise (rng);
        for (auto& x : r) x = noise (rng);
        StereoStft stft (nFft, hop, len);
        std::vector<Cpx> a ((size_t) (stft.numFrames() * stft.numBins())), b (a.size());
        stft.forward (l.data(), r.data(), [&] (int f, int k, Cpx x, Cpx y) { a[(size_t) (f * stft.numBins() + k)] = x; b[(size_t) (f * stft.numBins() + k)] = y; });
        stft.inverse ([&] (int f, int k, Cpx& x, Cpx& y) { x = a[(size_t) (f * stft.numBins() + k)]; y = b[(size_t) (f * stft.numBins() + k)]; }, ol.data(), orr.data());
        check (("STFT sinistro " + std::to_string (nFft)).c_str(), snr (l, ol), 100.0);
        check (("STFT destro " + std::to_string (nFft)).c_str(), snr (r, orr), 100.0);
    }

    for (int64_t length : { (int64_t) 1, (int64_t) 700, (int64_t) 1000, (int64_t) 54321 })
        for (auto edge : { Edge::zeros, Edge::reflect })
            for (int step : { 1000, 500, 250, 330, 300 })
            {
                std::vector<float> l ((size_t) length), r ((size_t) length), ol, orr;
                for (auto& x : l) x = noise (rng);
                for (auto& x : r) x = noise (rng);
                overlapAdd (length, { 1000, step, step == 300 ? 200 : 0, edge, step == 330 ? Fade::linear : Fade::hann },
                    [&] (int64_t s, int c, float* a, float* b) { std::copy_n (l.data() + s, c, a); std::copy_n (r.data() + s, c, b); },
                    [step] (const float* a, const float* b, float* x, float* y)
                    {
                        std::copy_n (a, 1000, x);
                        std::copy_n (b, 1000, y);
                        if (step == 300) { std::fill_n (x, 200, 9.0f); std::fill_n (y + 800, 200, 9.0f); }   // i margini vanno ignorati
                    },
                    [&] (const float* a, const float* b, int c) { ol.insert (ol.end(), a, a + c); orr.insert (orr.end(), b, b + c); },
                    [] (double) { return true; });
                const bool sameLength = ol.size() == l.size() && orr.size() == r.size();
                const double q = sameLength ? std::min (snr (l, ol), snr (r, orr)) : -999.0;
                if (q < 110.0 || length == 54321) check (("blocchi lunghezza " + std::to_string (length) + " passo " + std::to_string (step)).c_str(), q, 110.0);
            }
    return failures == 0 ? 0 : 1;
}
