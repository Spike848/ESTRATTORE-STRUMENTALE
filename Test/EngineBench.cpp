// Strumento di misura del motore, da riga di comando.
//   compare <a> <b> [inizio fine]              SNR e differenza di livello tra due file audio
//   prepare <cartella stem.mp4> <clip>          clip di MUSDB18: somma delle tracce e voce vera
//   infer <modello> <clip> <stime> [sovrapposizione] [cpu]   una stima della voce per ogni clip
//   score <clip> <stime> <a> <a+b> ...          SDR per clip e media; "a+b" = media delle stime
//   song, stems, judge                          indicatori senza tracce vere: un altro modello cerca voce nella base e base nella voce
//   probe <modello> <colonne>                   DirectML contro processore
//   replica <modello> <originale> <traccia di Replay> <inizio> <fine>
#include "../Source/Engine/AudioFiles.h"
#include "../Source/Engine/CommandLine.h"
#include "../Source/Engine/Networks.h"
#include "../Source/Engine/TensorSession.h"
#include <onnxruntime_cxx_api.h>
#include <cstdio>
#include <iostream>
#include <map>

using namespace es;
using Audio = std::vector<float>;   // stereo alternato

static Audio load (const juce::File& f)
{
    juce::MemoryBlock b;
    if (! f.loadFileAsData (b)) throw std::runtime_error ("manca " + f.getFullPathName().toStdString());
    Audio a (b.getSize() / 4);
    std::memcpy (a.data(), b.getData(), a.size() * 4);
    return a;
}

static void save (const juce::File& f, const Audio& a) { f.replaceWithData (a.data(), a.size() * 4); }

static double energy (const Audio& a) { double e = 0; for (float x : a) e += (double) x * x; return e; }
static double ratioDb (double a, double b) { return 10.0 * std::log10 ((a + 1e-12) / (b + 1e-12)); }

static double sdr (const Audio& truth, const Audio& estimate)
{
    double e = 0;
    for (size_t i = 0; i < truth.size(); ++i) { const double d = (double) truth[i] - estimate[i]; e += d * d; }
    return ratioDb (energy (truth), e);
}

static Audio minus (const Audio& a, const Audio& b) { Audio r (a.size()); for (size_t i = 0; i < a.size(); ++i) r[i] = a[i] - b[i]; return r; }

static juce::Array<juce::File> clipsIn (const juce::File& dir)
{
    auto list = dir.findChildFiles (juce::File::findFiles, false, "*.mix.raw");
    list.sort();
    return list;
}
static juce::String clipName (const juce::File& mix) { return mix.getFileName().upToLastOccurrenceOf (".mix.raw", false, false); }

/** "a+b" = media, "a*2+b" = pesata. */
static Audio estimateFor (const juce::File& cache, const juce::String& recipe, const juce::String& clip)
{
    Audio total;
    double weights = 0;
    for (const auto& part : juce::StringArray::fromTokens (recipe, "+", ""))
    {
        const auto id = part.upToFirstOccurrenceOf ("*", false, false);
        const double w = part.contains ("*") ? part.fromFirstOccurrenceOf ("*", false, false).getDoubleValue() : 1.0;
        const auto a = load (cache.getChildFile (id).getChildFile (clip + ".raw"));
        total.resize (a.size());
        for (size_t i = 0; i < a.size(); ++i) total[i] += (float) w * a[i];
        weights += w;
    }
    for (auto& x : total) x /= (float) weights;
    return total;
}

static double median (std::vector<double> v) { std::sort (v.begin(), v.end()); const auto n = v.size(); return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]); }
static double mean (const std::vector<double>& v) { double s = 0; for (double x : v) s += x; return v.empty() ? 0.0 : s / (double) v.size(); }

static void decodeOrThrow (const juce::File& in, const juce::File& out, double start = 0.0, std::optional<double> end = {})
{
    const auto error = decodeAudio (in, out, start, end, {});
    if (error.isNotEmpty()) throw std::runtime_error (error.toStdString());
}

static int compare (const juce::StringArray& a)
{
    ScratchFolder scratch;
    const double start = a.size() > 3 ? a[3].getDoubleValue() : 0.0;
    std::optional<double> end;
    if (a.size() > 4) end = a[4].getDoubleValue();
    decodeOrThrow (juce::File (a[1]), scratch.file ("a"));   // il primo e' gia' tagliato
    decodeOrThrow (juce::File (a[2]), scratch.file ("b"), start, end);
    auto x = load (scratch.file ("a")), y = load (scratch.file ("b"));
    std::printf ("campioni %lld e %lld\n", (long long) x.size() / 2, (long long) y.size() / 2);
    const auto n = std::min (x.size(), y.size());
    x.resize (n); y.resize (n);
    double xy = 0;
    for (size_t i = 0; i < n; ++i) xy += (double) x[i] * y[i];
    const double gain = xy / (energy (x) + 1e-12);
    Audio scaled (x);
    for (auto& s : scaled) s *= (float) gain;
    int bestLag = 0; double best = -1e9;   // conferma che non ci sia uno spostamento nel tempo
    for (int lag = -2000; lag <= 2000; ++lag)
    {
        double c = 0;
        for (size_t i = 2000; i + 2000 < n / 2 && i < 442000; ++i) c += (double) x[2 * i] * y[2 * (size_t) ((int64_t) i + lag)];
        if (c > best) { best = c; bestLag = lag; }
    }
    if (bestLag != 0)   // decoder diversi tengono o tolgono il silenzio iniziale degli mp3: si confronta anche da allineati
    {
        const auto skip = (size_t) std::abs (bestLag) * 2;
        const auto& lead = bestLag > 0 ? y : x;
        const auto& other = bestLag > 0 ? x : y;
        const Audio p (lead.begin() + (ptrdiff_t) skip, lead.end()), q (other.begin(), other.end() - (ptrdiff_t) skip);
        std::printf ("allineati: SNR %.2f dB, livello %+.3f dB\n", bestLag > 0 ? sdr (p, q) : sdr (q, p),
                     bestLag > 0 ? ratioDb (energy (q), energy (p)) : ratioDb (energy (p), energy (q)));
    }
    std::printf ("SNR %.2f dB, livello %+.3f dB, guadagno ottimo %.4f (SNR %.2f dB), ritardo %d campioni\n",
                 sdr (y, x), ratioDb (energy (x), energy (y)), gain, sdr (y, scaled), bestLag);
    return 0;
}

static int prepare (const juce::StringArray& a)
{
    const juce::File out (a[2]);
    out.createDirectory();
    ScratchFolder scratch;
    for (const auto& f : juce::File (a[1]).findChildFiles (juce::File::findFiles, false, "*.stem.mp4"))
    {
        Audio mix, voice;
        for (int s = 1; s <= 4; ++s)   // 1 batteria, 2 basso, 3 altro, 4 voce
        {
            juce::ChildProcess p;
            const auto raw = scratch.file ("s.raw");
            p.start (juce::StringArray { AppPaths::ffmpeg().getFullPathName(), "-nostdin", "-v", "error", "-y", "-i", f.getFullPathName(),
                                         "-map", "0:" + juce::String (s), "-ac", "2", "-ar", "44100", "-f", "f32le", raw.getFullPathName() });
            p.readAllProcessOutput();
            const auto x = load (raw);
            if (mix.empty()) mix.resize (x.size());
            for (size_t i = 0; i < std::min (mix.size(), x.size()); ++i) mix[i] += x[i];
            if (s == 4) voice = x;
        }
        voice.resize (mix.size());
        const auto name = f.getFileName().upToFirstOccurrenceOf (".stem.mp4", false, false);
        save (out.getChildFile (name + ".mix.raw"), mix);
        save (out.getChildFile (name + ".voc.raw"), voice);
    }
    std::printf ("%d clip\n", clipsIn (out).size());
    return 0;
}

static int infer (const juce::StringArray& a)
{
    // "id:801" = stesso modello con blocchi di 801 colonne
    const auto* known = findModel (a[1].upToFirstOccurrenceOf (":", false, false));
    if (known == nullptr) throw std::runtime_error ("modello sconosciuto");
    auto changed = *known;
    if (a[1].contains (":")) changed.dimT = a[1].fromFirstOccurrenceOf (":", false, false).getIntValue();
    const auto* model = &changed;
    const int overlap = a.size() > 4 ? a[4].getIntValue() : 0;
    const auto device = a.contains ("cpu") ? Device::cpu : Device::gpu;
    const auto dir = juce::File (a[3]).getChildFile (a[1].replaceCharacter (':', '_') + (overlap > 0 ? "@" + juce::String (overlap) : juce::String()));
    dir.createDirectory();
    auto t0 = juce::Time::getMillisecondCounterHiRes();
    const auto net = loadNetwork (*model, device);
    const auto settings = overlapFor (*model, *net, overlap);
    std::printf ("caricamento %.1f s, blocco %d passo %d\n", (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0, settings.block, settings.step);
    double seconds = 0, work = 0, firstRun = 0;
    int blocks = 0;
    for (const auto& f : clipsIn (juce::File (a[2])))
    {
        const auto mix = load (f);
        Audio out;
        const auto n = (int64_t) mix.size() / 2;
        t0 = juce::Time::getMillisecondCounterHiRes();
        overlapAdd (n, settings,
            [&] (int64_t s, int c, float* l, float* r) { for (int i = 0; i < c; ++i) { l[i] = mix[(size_t) (2 * (s + i))]; r[i] = mix[(size_t) (2 * (s + i) + 1)]; } },
            [&] (const float* il, const float* ir, float* ol, float* orr)
            {
                const auto t = juce::Time::getMillisecondCounterHiRes();
                net->process (il, ir, ol, orr);
                if (blocks++ == 0) firstRun = juce::Time::getMillisecondCounterHiRes() - t;
            },
            [&] (const float* l, const float* r, int c) { for (int i = 0; i < c; ++i) { out.push_back (l[i]); out.push_back (r[i]); } },
            [] (double) { return true; });
        work += (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        seconds += (double) n / 44100.0;
        if (model->primaryStem == Stem::instrumental) out = minus (mix, out);
        save (dir.getChildFile (clipName (f) + ".raw"), out);
    }
    std::printf ("%s: %.1f s di audio in %.1f s, %d blocchi, %.0f ms a blocco (primo %.0f ms)\n",
                 model->id.toRawUTF8(), seconds, work, blocks, (work * 1000.0 - firstRun) / std::max (1, blocks - 1), firstRun);
    return 0;
}

/** Taglio classico di MDX-NET (blocchi affiancati, bordi scartati, griglia dall'inizio del brano), con o senza la doppia
    passata a segno invertito: serve a capire se le differenze da Replay vengono solo dal modo di unire i blocchi. */
static int replica (const juce::StringArray& a)
{
    const auto* model = findModel (a[1]);
    const double start = a[4].getDoubleValue(), end = a[5].getDoubleValue();
    ScratchFolder scratch;
    decodeOrThrow (juce::File (a[2]), scratch.file ("mix"));
    decodeOrThrow (juce::File (a[3]), scratch.file ("ref"));
    const auto mix = load (scratch.file ("mix")), ref = load (scratch.file ("ref"));
    const auto net = loadNetwork (*model, Device::gpu);
    const int block = net->blockLength(), trim = model->nFft / 2, gen = block - 2 * trim;
    const auto n = (int64_t) mix.size() / 2, from = (int64_t) (start * 44100), to = std::min (n, (int64_t) (end * 44100));
    for (bool twice : { false, true })
    {
        Audio out (mix.size());
        std::vector<float> l ((size_t) block), r (l), x (l), y (l), x2 (l), y2 (l);
        for (int64_t at = from / gen * gen; at < to; at += gen)
        {
            for (int i = 0; i < block; ++i)
            {
                const int64_t p = at - trim + i;
                l[(size_t) i] = p >= 0 && p < n ? mix[(size_t) (2 * p)] : 0.0f;
                r[(size_t) i] = p >= 0 && p < n ? mix[(size_t) (2 * p + 1)] : 0.0f;
            }
            net->process (l.data(), r.data(), x.data(), y.data());
            if (twice)
            {
                for (auto* v : { &l, &r }) for (auto& s : *v) s = -s;
                net->process (l.data(), r.data(), x2.data(), y2.data());
                for (size_t i = 0; i < x.size(); ++i) { x[i] = 0.5f * (x[i] - x2[i]); y[i] = 0.5f * (y[i] - y2[i]); }
            }
            for (int i = 0; i < gen && at + i < n; ++i)
            {
                out[(size_t) (2 * (at + i))] = x[(size_t) (trim + i)];
                out[(size_t) (2 * (at + i) + 1)] = y[(size_t) (trim + i)];
            }
        }
        auto cut = [&] (const Audio& v) { return Audio (v.begin() + (ptrdiff_t) (2 * from), v.begin() + (ptrdiff_t) (2 * to)); };
        std::printf ("blocchi affiancati, %s: SNR %.2f dB\n", twice ? "doppia passata" : "una passata", sdr (cut (ref), cut (out)));
    }
    return 0;
}

/** Stessa entrata al processore e a DirectML: probe <modello> <colonne>. DirectML puo' sbagliare senza dare errori. */
static int probe (const juce::StringArray& a)
{
    const auto* m = findModel (a[1]);
    if (m == nullptr) throw std::runtime_error ("modello sconosciuto");
    const int columns = a[2].getIntValue();
    const bool deEcho = m->kind == ModelKind::vrDeEcho;
    const auto shape = deEcho ? std::vector<int64_t> { 1, 2, 673, 512 } : std::vector<int64_t> { 1, columns, 4100 };
    size_t count = 1;
    for (auto d : shape) count *= (size_t) d;
    std::vector<float> reference, x (count);
    juce::Random rng (5);
    for (auto& v : x) v = deEcho ? std::pow (rng.nextFloat(), 6.0f) : (rng.nextFloat() - 0.5f) * 8.0f;
    for (auto device : { Device::cpu, Device::gpu })
    {
        TensorSession s (*m, device, shape, { { "frames", columns } });
        s.input = x;
        s.run();
        const auto t = juce::Time::getMillisecondCounterHiRes();
        const float* y = s.run();
        const Audio out (y, y + s.outputSize);
        if (reference.empty()) reference = out;
        std::printf ("%s %s: %.0f ms, SNR rispetto al processore %.1f dB\n", m->id.toRawUTF8(), toString (device).toRawUTF8(),
                     juce::Time::getMillisecondCounterHiRes() - t, sdr (reference, out));
        std::fflush (stdout);
    }
    return 0;
}

/** Riverbero sintetico sulla voce vera e confronto con quella asciutta, prima e dopo il de-eco: dereverb <clip> [cpu] */
static int dereverb (const juce::StringArray& a)
{
    const auto net = loadNetwork (deEchoModel(), a.contains ("cpu") ? Device::cpu : Device::gpu);
    const auto settings = overlapFor (deEchoModel(), *net);
    std::vector<double> before, after, untouched;
    for (const auto& f : clipsIn (juce::File (a[1])))
    {
        const auto dry = load (f.getSiblingFile (clipName (f) + ".voc.raw"));
        const int n = (int) dry.size() / 2;
        const int block = net->blockLength();
        auto run = [&] (const std::vector<float>& l, const std::vector<float>& r)
        {
            float loudest = 0.0f;
            for (int at = 0; at < n; at += block)
            {
                std::vector<float> bl ((size_t) block), br (bl);
                std::copy_n (l.data() + at, std::min (block, n - at), bl.data());
                std::copy_n (r.data() + at, std::min (block, n - at), br.data());
                loudest = std::max (loudest, net->measure (bl.data(), br.data()));
            }
            net->setReference (loudest);
            Audio out;
            overlapAdd (n, settings, [&] (int64_t s, int c, float* x, float* y) { std::copy_n (l.data() + s, c, x); std::copy_n (r.data() + s, c, y); },
                        [&] (const float* il, const float* ir, float* ol, float* orr) { net->process (il, ir, ol, orr); },
                        [&] (const float* x, const float* y, int c) { for (int i = 0; i < c; ++i) { out.push_back (x[i]); out.push_back (y[i]); } },
                        [] (double) { return true; });
            return out;
        };
        std::vector<float> l ((size_t) n), r (l);
        for (size_t i = 0; i < (size_t) n; ++i) { l[i] = dry[2 * i]; r[i] = dry[2 * i + 1]; }
        untouched.push_back (sdr (dry, run (l, r)));
        juce::Reverb reverb;
        reverb.setSampleRate (44100.0);
        reverb.setParameters ({ 0.7f, 0.4f, 0.25f, 0.5f, 1.0f, 0.0f });
        reverb.processStereo (l.data(), r.data(), n);
        Audio wet (dry.size());
        for (size_t i = 0; i < (size_t) n; ++i) { wet[2 * i] = l[i]; wet[2 * i + 1] = r[i]; }
        before.push_back (sdr (dry, wet));
        after.push_back (sdr (dry, run (l, r)));
    }
    std::printf ("%d clip: SDR rispetto alla voce asciutta %.2f dB con riverbero, %.2f dB dopo il de-eco; voce senza riverbero aggiunto %.2f dB\n",
                 (int) before.size(), mean (before), mean (after), mean (untouched));
    return 0;
}

/** Porta un brano tra le clip: song <file> <inizio> <fine> <cartella> <nome> */
static int song (const juce::StringArray& a)
{
    const juce::File dir (a[4]);
    dir.createDirectory();
    decodeOrThrow (juce::File (a[1]), dir.getChildFile (a[5] + ".mix.raw"), a[2].getDoubleValue(), a[3].getDoubleValue());
    return 0;
}

/** Scrive voce e strumentale di ogni ricetta come nuove clip, per farle giudicare da un altro modello: stems <clip> <stime> <uscita> <ricette> */
static int stems (const juce::StringArray& a)
{
    const juce::File out (a[3]);
    out.createDirectory();
    for (const auto& f : clipsIn (juce::File (a[1])))
        for (int r = 4; r < a.size(); ++r)
        {
            const auto voice = estimateFor (juce::File (a[2]), a[r], clipName (f));
            save (out.getChildFile (clipName (f) + "__" + juce::String (r - 3) + "V.mix.raw"), voice);
            save (out.getChildFile (clipName (f) + "__" + juce::String (r - 3) + "S.mix.raw"), minus (load (f), voice));
        }
    return 0;
}

/** Indicatori senza tracce vere, in dB rispetto al brano: judge <clip> <giudizi> <giudice> <cartella stems> <ricette> */
static int judge (const juce::StringArray& a)
{
    const juce::File dir (a[4]), found = juce::File (a[2]).getChildFile (a[3]);
    std::printf ("%-52s %-8s %12s %18s %18s\n", "ricetta", "brano", "livello voce", "voce nella base", "base nella voce");
    for (int r = 5; r < a.size(); ++r)
        for (const auto& f : clipsIn (juce::File (a[1])))
        {
            const auto mix = load (f);
            const auto base = clipName (f) + "__" + juce::String (r - 4);
            const auto voice = load (dir.getChildFile (base + "V.mix.raw"));
            const auto inVoice = minus (voice, load (found.getChildFile (base + "V.raw")));
            std::printf ("%-52s %-8s %12.2f %18.2f %18.2f\n", a[r].toRawUTF8(), clipName (f).toRawUTF8(), ratioDb (energy (voice), energy (mix)),
                         ratioDb (energy (load (found.getChildFile (base + "S.raw"))), energy (mix)), ratioDb (energy (inVoice), energy (mix)));
        }
    return 0;
}

/** Quota di voce vera rimasta nella base e di base vera finita nella voce, in dB: minimi quadrati ogni mezzo secondo e canale
    su voce stimata = d * voce + c * base + altro. Si sommano le energie: { (1 - d)^2 voce, c^2 base }. */
static std::pair<double, double> leakage (const Audio& voice, const Audio& base, const Audio& estimate)
{
    double voiceLeft = 0, baseLost = 0, voiceTotal = 1e-9, baseTotal = 1e-9;
    constexpr size_t frame = 22050;
    for (size_t at = 0; at + 2 * frame <= voice.size(); at += 2 * frame)
        for (size_t c = 0; c < 2; ++c)
        {
            double vv = 1e-9, bb = 1e-9, vb = 0, ev = 0, eb = 0;
            for (size_t i = at + c; i < at + 2 * frame; i += 2)
            {
                vv += (double) voice[i] * voice[i];     bb += (double) base[i] * base[i];     vb += (double) voice[i] * base[i];
                ev += (double) estimate[i] * voice[i];  eb += (double) estimate[i] * base[i];
            }
            if (vv < 1e-3 * bb || bb < 1e-3 * vv) continue;   // serve che suonino tutte e due
            const double det = vv * bb - vb * vb;
            const double d = (ev * bb - eb * vb) / det, k = (eb * vv - ev * vb) / det;
            voiceLeft += (1 - d) * (1 - d) * vv;  voiceTotal += vv;
            baseLost += k * k * bb;               baseTotal += bb;
        }
    return { ratioDb (voiceLeft, voiceTotal), ratioDb (baseLost, baseTotal) };
}

static int score (const juce::StringArray& a)
{
    const juce::File clips (a[1]), cache (a[2]);
    std::printf ("%-44s %8s %8s %8s %8s %8s %9s %9s\n", "ricetta", "voce", "voceMed", "strum", "strumMed", "min", "vocInBase", "baseInVoc");
    for (int r = 3; r < a.size(); ++r)
    {
        std::vector<double> v, m, left, lost;
        for (const auto& f : clipsIn (clips))
        {
            const auto mix = load (f), voice = load (f.getSiblingFile (clipName (f) + ".voc.raw"));
            const auto estimate = estimateFor (cache, a[r], clipName (f));
            const double level = ratioDb (energy (voice), energy (mix));
            m.push_back (sdr (minus (mix, voice), minus (mix, estimate)));
            if (level > -40.0) v.push_back (sdr (voice, estimate));   // la SDR di una voce assente non ha senso
            const auto [voiceLeft, baseLost] = leakage (voice, minus (mix, voice), estimate);
            left.push_back (voiceLeft);
            lost.push_back (baseLost);
            m.back() = std::min (m.back(), 60.0);
        }
        std::printf ("%-44s %8.3f %8.3f %8.3f %8.3f %8.3f %9.2f %9.2f  (%d voce, %d strum)\n", a[r].toRawUTF8(), mean (v), median (v), mean (m), median (m),
                     *std::min_element (v.begin(), v.end()), median (left), median (lost), (int) v.size(), (int) m.size());
        std::fflush (stdout);
    }
    return 0;
}

int wmain (int argc, wchar_t** argv)   // wmain: i nomi dei brani possono avere accenti
{
    const juce::StringArray a (argv + 1, argc - 1);
    if (a.contains ("--separa")) return runSeparationCommand (a, {});   // stesso comando dell'app
    try
    {
        if (a[0] == "compare") return compare (a);
        if (a[0] == "prepare") return prepare (a);
        if (a[0] == "infer")   return infer (a);
        if (a[0] == "replica") return replica (a);
        if (a[0] == "probe") return probe (a);
        if (a[0] == "dereverb") return dereverb (a);
        if (a[0] == "song")  return song (a);
        if (a[0] == "stems") return stems (a);
        if (a[0] == "judge") return judge (a);
        if (a[0] == "score")   return score (a);
        std::printf ("comando sconosciuto\n");
        return 2;
    }
    catch (const std::exception& e) { std::printf ("ERRORE: %s\n", e.what()); return 1; }
}
