#pragma once

// Elaborazione a blocchi sovrapposti di un brano di qualunque durata: in memoria restano solo pochi blocchi.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

namespace es
{

enum class Edge { zeros, reflect };   // cosa vede la rete prima dell'inizio e dopo la fine
enum class Fade { hann, linear };     // hann = tutto il blocco; linear = solo il primo e l'ultimo decimo

struct OverlapSettings
{
    int block = 0, step = 0;
    int margin = 0;                   // campioni a ogni estremo che servono solo da contesto e vengono scartati
    Edge edge = Edge::zeros;
    Fade fade = Fade::hann;
};

/** Lettura di campioni contigui, sempre dentro il brano. */
using StereoReader = std::function<void (int64_t start, int count, float* left, float* right)>;
/** Campioni finiti, in ordine e senza buchi. */
using StereoWriter = std::function<void (const float* left, const float* right, int count)>;
/** Un blocco dentro e uno fuori, della stessa lunghezza. */
using BlockProcess = std::function<void (const float* inL, const float* inR, float* outL, float* outR)>;

inline int64_t reflectIndex (int64_t i, int64_t length)
{
    if (length <= 1) return 0;
    const int64_t period = 2 * (length - 1);
    i = ((i % period) + period) % period;
    return i < length ? i : period - i;
}

/** Restituisce false se keepGoing (fraction) ha chiesto di fermarsi. */
inline bool overlapAdd (int64_t length, const OverlapSettings& s, const StereoReader& read, const BlockProcess& process,
                        const StereoWriter& write, const std::function<bool (double)>& keepGoing)
{
    const int block = s.block, step = s.step;
    std::vector<float> window ((size_t) block), weight ((size_t) block);
    for (int i = 0; i < block; ++i)
    {
        const int inside = block - 2 * s.margin, j = i - s.margin, fade = std::max (1, inside / 10);
        window[(size_t) i] = j < 0 || j >= inside ? 0.0f
            : s.fade == Fade::hann ? (float) (0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * (j + 0.5) / inside))
                                   : std::min (1.0f, (float) (std::min (j, inside - 1 - j) + 1) / (float) fade);
    }
    std::vector<float> in[2], out[2], sum[2];
    for (int c = 0; c < 2; ++c) { in[c].resize ((size_t) block); out[c].resize ((size_t) block); sum[c].resize ((size_t) block); }
    std::vector<float> tmp[2];

    // si parte prima dell'inizio, cosi' anche il primo campione e' coperto da tutti i blocchi previsti
    const int64_t first = step - block;
    for (int64_t start = first; start < length; start += step)
    {
        if (! keepGoing ((double) (start - first) / (double) (length - first))) return false;

        const int64_t from = std::max<int64_t> (0, start), to = std::min<int64_t> (length, start + block);
        for (auto& ch : in) std::fill (ch.begin(), ch.end(), 0.0f);
        if (to > from) read (from, (int) (to - from), in[0].data() + (from - start), in[1].data() + (from - start));
        if (s.edge == Edge::reflect && (from > start || to < start + block))
        {
            int64_t lo = length, hi = -1;
            auto forOutside = [&] (auto&& f)
            {
                for (int64_t i = start; i < from; ++i) f (i);
                for (int64_t i = to; i < start + block; ++i) f (i);
            };
            forOutside ([&] (int64_t i) { const auto m = reflectIndex (i, length); lo = std::min (lo, m); hi = std::max (hi, m); });
            for (auto& ch : tmp) ch.resize ((size_t) (hi - lo + 1));
            read (lo, (int) (hi - lo + 1), tmp[0].data(), tmp[1].data());
            forOutside ([&] (int64_t i)
            {
                for (int c = 0; c < 2; ++c) in[c][(size_t) (i - start)] = tmp[c][(size_t) (reflectIndex (i, length) - lo)];
            });
        }

        process (in[0].data(), in[1].data(), out[0].data(), out[1].data());
        for (int i = 0; i < block; ++i)
        {
            const auto n = (size_t) i;
            sum[0][n] += out[0][n] * window[n];
            sum[1][n] += out[1][n] * window[n];
            weight[n] += window[n];
        }

        // i primi step campioni non riceveranno altro: si consegnano
        for (int i = 0; i < step; ++i)
        {
            const auto n = (size_t) i;
            const float g = weight[n] > 0.0f ? 1.0f / weight[n] : 0.0f;   // nullo solo prima dell'inizio
            sum[0][n] *= g;
            sum[1][n] *= g;
        }
        const int64_t doneFrom = std::max<int64_t> (0, start), doneTo = std::min<int64_t> (length, start + step);
        if (doneTo > doneFrom) write (sum[0].data() + (doneFrom - start), sum[1].data() + (doneFrom - start), (int) (doneTo - doneFrom));
        for (auto* v : { &sum[0], &sum[1], &weight })
        {
            std::copy (v->begin() + step, v->end(), v->begin());
            std::fill (v->end() - step, v->end(), 0.0f);
        }
    }
    return keepGoing (1.0);
}

} // namespace es
