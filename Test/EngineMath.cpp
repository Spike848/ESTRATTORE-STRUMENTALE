// FFT, STFT e sovrapposizione dei blocchi: confronto con la definizione e ricostruzione esatta.
#include "../Source/Engine/Fft.h"
#include "../Source/Engine/OverlapAdd.h"
#include <array>
#include <chrono>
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

    // la strada veloce (Blood) deve dare gli stessi numeri di quella in C++, anche con un gruppo di trasformate incompleto
    for (auto [nFft, hop, frames] : { std::array { 6144, 1024, 256 }, std::array { 7680, 1024, 257 }, std::array { 2048, 441, 801 }, std::array { 960, 240, 7 }, std::array { 672, 128, 20 } })
    {
        const int len = hop * (frames - 1);
        std::vector<float> l ((size_t) len), r ((size_t) len);
        for (auto& x : l) x = noise (rng);
        for (auto& x : r) x = noise (rng);
        std::vector<float> spectrum[2], audio[2];
        double ms[2] {};
        for (int fast = 0; fast < 2; ++fast)
        {
            StereoStft stft (nFft, hop, len, fast == 1);
            if (fast == 1 && stft.usesBlood() != (Fft8::available() && nFft != 672)) { std::printf ("FAIL Blood non usato a %d\n", nFft); ++failures; }
            const int bins = stft.numBins();
            auto& s = spectrum[fast];
            s.resize ((size_t) (stft.numFrames() * bins * 4));
            audio[fast].resize ((size_t) len * 2);
            for (int again = 0; again < 5; ++again)
            {
                const auto t = std::chrono::steady_clock::now();
                stft.forward (l.data(), r.data(), [&] (int f, int k, Cpx x, Cpx y) { auto* p = s.data() + (ptrdiff_t) (f * bins + k) * 4; p[0] = x.re; p[1] = x.im; p[2] = y.re; p[3] = y.im; });
                stft.inverse ([&] (int f, int k, Cpx& x, Cpx& y) { if (k == 0) return; const auto* p = s.data() + (ptrdiff_t) (f * bins + k) * 4; x = { p[0] * 0.7f, p[1] + 0.1f }; y = { p[2], p[3] * 0.5f }; }, audio[fast].data(), audio[fast].data() + len);
                const double d = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count();
                ms[fast] = again == 0 ? d : std::min (ms[fast], d);
            }
        }
        check (("Blood e C++, spettro " + std::to_string (nFft)).c_str(), snr (spectrum[0], spectrum[1]), 120.0);
        check (("Blood e C++, audio " + std::to_string (nFft)).c_str(), snr (audio[0], audio[1]), 120.0);
        std::printf ("     andata e ritorno: C++ %.2f ms, Blood %.2f ms\n", ms[0], ms[1]);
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
