#pragma once

// FFT complessa a base mista (2, 3, 4, 5, 7) e STFT/iSTFT stereo equivalenti a torch.stft/istft
// (center=True, reflect, finestra di Hann periodica, nessuna normalizzazione).
// juce::dsp::FFT accetta solo potenze di due, mentre MDX-NET usa 6144 e 7680.

#include "Fft8.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace es
{

struct Cpx
{
    float re = 0.0f, im = 0.0f;
    Cpx operator+ (Cpx o) const noexcept { return { re + o.re, im + o.im }; }
    Cpx operator- (Cpx o) const noexcept { return { re - o.re, im - o.im }; }
    Cpx operator* (Cpx o) const noexcept { return { re * o.re - im * o.im, re * o.im + im * o.re }; }
    Cpx operator* (float g) const noexcept { return { re * g, im * g }; }
};

class Fft
{
public:
    explicit Fft (int size) : n (size), twiddles ((size_t) size)
    {
        const double step = -2.0 * 3.14159265358979323846 / n;
        for (int i = 0; i < n; ++i) twiddles[(size_t) i] = { (float) std::cos (step * i), (float) std::sin (step * i) };
        for (int rest = n; rest > 1;)
        {
            const int p = rest % 4 == 0 ? 4 : rest % 2 == 0 ? 2 : rest % 3 == 0 ? 3 : rest % 5 == 0 ? 5 : 7;
            factors.push_back (p);
            rest /= p;   // le dimensioni usate qui hanno solo fattori fino a 7
        }
    }

    int size() const noexcept { return n; }

    /** in e out devono essere diversi. */
    void forward (const Cpx* in, Cpx* out) const noexcept { step (in, out, n, 1, 0); }

private:
    void step (const Cpx* in, Cpx* out, int len, int stride, size_t level) const noexcept
    {
        if (len == 1) { *out = *in; return; }
        const int p = factors[level], m = len / p;
        for (int q = 0; q < p; ++q) step (in + (ptrdiff_t) q * stride, out + (ptrdiff_t) q * m, m, stride * p, level + 1);
        const Cpx* w = twiddles.data();
        if (p == 4)
        {
            for (int k = 0; k < m; ++k)
            {
                const size_t t = (size_t) k * (size_t) stride;
                const Cpx a = out[k], b = out[k + m] * w[t], c = out[k + 2 * m] * w[2 * t], d = out[k + 3 * m] * w[3 * t];
                const Cpx s = a + c, u = a - c, v = b + d, x = b - d;
                out[k] = s + v;
                out[k + 2 * m] = s - v;
                out[k + m] = { u.re + x.im, u.im - x.re };
                out[k + 3 * m] = { u.re - x.im, u.im + x.re };
            }
        }
        else if (p == 2)
        {
            for (int k = 0; k < m; ++k)
            {
                const Cpx a = out[k], b = out[k + m] * w[(size_t) k * (size_t) stride];
                out[k] = a + b;
                out[k + m] = a - b;
            }
        }
        else   // 3, 5 e 7
        {
            const size_t rootStep = (size_t) (n / p);
            for (int k = 0; k < m; ++k)
            {
                Cpx v[7];
                v[0] = out[k];
                for (int q = 1; q < p; ++q) v[q] = out[k + q * m] * w[(size_t) q * (size_t) k * (size_t) stride];
                for (int r = 0; r < p; ++r)
                {
                    Cpx sum = v[0];
                    for (int q = 1; q < p; ++q) sum = sum + v[q] * w[(size_t) ((q * r) % p) * rootStep];
                    out[k + r * m] = sum;
                }
            }
        }
    }

    int n;
    std::vector<Cpx> twiddles;
    std::vector<int> factors;
};

/** Trasforma un blocco stereo di lunghezza fissa: frames = length / hop + 1, bins = nFft / 2 + 1. */
class StereoStft
{
public:
    /** fast = false: sempre e solo Fft (per i confronti). */
    StereoStft (int fftSize, int hopSize, int blockLength, bool fast = true)
        : fft (fftSize), eight (fftSize, fast), nFft (fftSize), hop (hopSize), length (blockLength), frames (blockLength / hopSize + 1), bins (fftSize / 2 + 1),
          window ((size_t) fftSize), norm ((size_t) (blockLength + fftSize)), a ((size_t) fftSize), b ((size_t) fftSize)
    {
        for (int i = 0; i < nFft; ++i)
            window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * i / nFft));
        for (int f = 0; f < frames; ++f)
            for (int i = 0; i < nFft; ++i) norm[(size_t) (f * hop + i)] += window[(size_t) i] * window[(size_t) i];
        for (auto& ch : padded) ch.resize ((size_t) (length + nFft));
    }

    int numFrames() const noexcept { return frames; }
    int numBins() const noexcept   { return bins; }
    bool usesBlood() const noexcept { return eight.ready(); }

    /** store (frame, bin, left, right) riceve ogni valore. */
    template <typename Store> void forward (const float* left, const float* right, Store&& store)
    {
        const int half = nFft / 2;
        const float* in[2] { left, right };
        for (int c = 0; c < 2; ++c)
        {
            auto* p = padded[c].data();
            std::copy (in[c], in[c] + length, p + half);
            for (int i = 0; i < half; ++i) { p[half - 1 - i] = in[c][i + 1]; p[half + length + i] = in[c][length - 2 - i]; }
        }
        int f = 0;
        for (; f < frames && eight.ready(); f += 8)   // otto finestre alla volta; se non riesce, il resto va una per volta
        {
            const int count = std::min (8, frames - f);
            float *re = eight.re.data(), *im = eight.im.data();
            const float *l = padded[0].data() + (ptrdiff_t) f * hop, *r = padded[1].data() + (ptrdiff_t) f * hop;
            for (int i = 0; i < nFft; ++i, re += 8, im += 8)
            {
                const float w = window[(size_t) i];
                for (int j = 0; j < count; ++j) { re[j] = l[i + (ptrdiff_t) j * hop] * w; im[j] = r[i + (ptrdiff_t) j * hop] * w; }
                for (int j = count; j < 8; ++j) re[j] = im[j] = 0.0f;
            }
            if (! eight.run()) break;
            re = eight.re.data(); im = eight.im.data();
            for (int k = 0; k < bins; ++k)
            {
                const ptrdiff_t z = (ptrdiff_t) k * 8, y = k == 0 ? 0 : (ptrdiff_t) (nFft - k) * 8;
                for (int j = 0; j < count; ++j)
                    store (f + j, k, Cpx { 0.5f * (re[z + j] + re[y + j]), 0.5f * (im[z + j] - im[y + j]) }, Cpx { 0.5f * (im[z + j] + im[y + j]), 0.5f * (re[y + j] - re[z + j]) });
            }
        }
        for (; f < frames; ++f)
        {
            // i due canali reali viaggiano insieme in una sola trasformata complessa
            const float* l = padded[0].data() + (ptrdiff_t) f * hop;
            const float* r = padded[1].data() + (ptrdiff_t) f * hop;
            for (int i = 0; i < nFft; ++i) a[(size_t) i] = { l[i] * window[(size_t) i], r[i] * window[(size_t) i] };
            fft.forward (a.data(), b.data());
            for (int k = 0; k < bins; ++k)
            {
                const Cpx z = b[(size_t) k], y = b[(size_t) (k == 0 ? 0 : nFft - k)];
                store (f, k, Cpx { 0.5f * (z.re + y.re), 0.5f * (z.im - y.im) }, Cpx { 0.5f * (z.im + y.im), 0.5f * (y.re - z.re) });
            }
        }
    }

    /** load (frame, bin, left&, right&) fornisce ogni valore. */
    template <typename Load> void inverse (Load&& load, float* left, float* right)
    {
        for (auto& ch : padded) std::fill (ch.begin(), ch.end(), 0.0f);
        const float scale = 1.0f / (float) nFft;
        int f = 0;
        for (; f < frames && eight.ready(); f += 8)
        {
            const int count = std::min (8, frames - f);
            float *re = eight.re.data(), *im = eight.im.data();
            if (count < 8) { std::fill (eight.re.begin(), eight.re.end(), 0.0f); std::fill (eight.im.begin(), eight.im.end(), 0.0f); }
            for (int k = 0; k < bins; ++k)
            {
                const bool edge = k == 0 || k == nFft / 2;
                const ptrdiff_t z = (ptrdiff_t) k * 8, y = (ptrdiff_t) (nFft - k) * 8;
                for (int j = 0; j < count; ++j)
                {
                    Cpx l, r;
                    load (f + j, k, l, r);
                    if (edge) { l.im = 0.0f; r.im = 0.0f; }
                    re[z + j] = l.re - r.im; im[z + j] = -(l.im + r.re);
                    if (! edge) { re[y + j] = l.re + r.im; im[y + j] = l.im - r.re; }
                }
            }
            if (! eight.run()) break;
            for (int j = 0; j < count; ++j)
            {
                float* l = padded[0].data() + (ptrdiff_t) (f + j) * hop;
                float* r = padded[1].data() + (ptrdiff_t) (f + j) * hop;
                const float *x = eight.re.data() + j, *y = eight.im.data() + j;
                for (int i = 0; i < nFft; ++i)
                {
                    const float g = window[(size_t) i] * scale;
                    l[i] += x[(ptrdiff_t) i * 8] * g;
                    r[i] -= y[(ptrdiff_t) i * 8] * g;
                }
            }
        }
        for (; f < frames; ++f)
        {
            for (int k = 0; k < bins; ++k)
            {
                Cpx l, r;
                load (f, k, l, r);
                if (k == 0 || k == nFft / 2) { l.im = 0.0f; r.im = 0.0f; }
                // spettro di (sinistro + i destro), coniugato: cosi' la trasformata diretta fa da inversa
                a[(size_t) k] = { l.re - r.im, -(l.im + r.re) };
                if (k > 0 && k < nFft / 2) a[(size_t) (nFft - k)] = { l.re + r.im, l.im - r.re };
            }
            fft.forward (a.data(), b.data());
            float* l = padded[0].data() + (ptrdiff_t) f * hop;
            float* r = padded[1].data() + (ptrdiff_t) f * hop;
            for (int i = 0; i < nFft; ++i)
            {
                const float g = window[(size_t) i] * scale;
                l[i] += b[(size_t) i].re * g;
                r[i] -= b[(size_t) i].im * g;
            }
        }
        const int half = nFft / 2;
        for (int i = 0; i < length; ++i)
        {
            const float w = norm[(size_t) (i + half)], g = w > 1.0e-11f ? 1.0f / w : 0.0f;
            left[i]  = padded[0][(size_t) (i + half)] * g;
            right[i] = padded[1][(size_t) (i + half)] * g;
        }
    }

private:
    Fft fft;
    Fft8 eight;
    int nFft, hop, length, frames, bins;
    std::vector<float> window, norm;
    std::vector<Cpx> a, b;
    std::vector<float> padded[2];
};

} // namespace es
