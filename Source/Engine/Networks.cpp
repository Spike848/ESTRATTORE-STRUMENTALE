#include "Networks.h"
#include "DirectMl.h"
#include "Fft.h"
#include "TensorSession.h"

namespace es
{

static Ort::Env& environment()
{
    static Ort::Env env (ORT_LOGGING_LEVEL_ERROR, "estrattore");
    return env;
}

TensorSession::TensorSession (const ModelInfo& model, Device device, std::vector<int64_t> inputShape,
                              const std::vector<std::pair<const char*, int64_t>>& fixedDimensions)
    : shape (std::move (inputShape))
{
    Ort::SessionOptions options;
    options.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
    for (const auto& [name, size] : fixedDimensions) options.AddFreeDimensionOverrideByName (name, size);
    if (device == Device::gpu) appendDirectMl (options);
    session = Ort::Session (environment(), modelFile (model).getFullPathName().toWideCharPointer(), options);
    Ort::AllocatorWithDefaultOptions allocator;
    inputName  = session.GetInputNameAllocated (0, allocator).get();
    outputName = session.GetOutputNameAllocated (0, allocator).get();
    size_t count = 1;
    for (auto d : shape) count *= (size_t) d;
    input.resize (count);
}

const float* TensorSession::run()
{
    auto memory = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
    auto tensor = Ort::Value::CreateTensor<float> (memory, input.data(), input.size(), shape.data(), shape.size());
    const char* in = inputName.c_str();
    const char* out = outputName.c_str();
    result.clear();   // libera l'uscita precedente prima di chiederne un'altra
    result = session.Run (runOptions, &in, &tensor, 1, &out, 1);
    const auto info = result.front().GetTensorTypeAndShapeInfo();
    outputSize = info.GetElementCount();
    outputShape = info.GetShape();
    const float* data = result.front().GetTensorData<float>();
    // con la memoria video esaurita DirectML puo' restituire valori non numerici invece di un errore
    if (! std::all_of (data, data + outputSize, [] (float x) { return std::isfinite (x); }))
        throw Ort::Exception ("valori non numerici in uscita", ORT_RUNTIME_EXCEPTION);
    return data;
}

void TensorSession::requireSize (size_t actual, size_t expected)
{
    if (actual != expected) throw Ort::Exception ("forma di uscita inattesa", ORT_INVALID_GRAPH);
}

//==============================================================================
/** MDX-NET: spettro [1, 4, dimF, dimT] = sinistro re/im, destro re/im. */
class MdxNetwork : public Network
{
public:
    MdxNetwork (const ModelInfo& m, Device device)
        : model (m), block (m.hop * (m.dimT - 1)), stft (m.nFft, m.hop, block), session (m, device, { 1, 4, m.dimF, m.dimT })
    {}

    int blockLength() const override { return block; }
    void setStopped (bool stop) override { session.setStopped (stop); }

    void process (const float* inL, const float* inR, float* outL, float* outR) override
    {
        const size_t f = (size_t) model.dimF, t = (size_t) model.dimT, plane = f * t;
        auto* x = session.input.data();
        stft.forward (inL, inR, [&] (int frame, int bin, Cpx l, Cpx r)
        {
            if (bin >= model.dimF) return;
            const size_t i = (size_t) bin * t + (size_t) frame;
            const float keep = bin < 3 ? 0.0f : 1.0f;   // come UVR: le prime tre righe non arrivano alla rete
            x[i] = l.re * keep;
            x[i + plane] = l.im * keep;
            x[i + 2 * plane] = r.re * keep;
            x[i + 3 * plane] = r.im * keep;
        });
        const float* y = session.run();
        TensorSession::requireSize (session.outputSize, 4 * plane);
        const float g = (float) model.compensate;
        stft.inverse ([&] (int frame, int bin, Cpx& l, Cpx& r)
        {
            if (bin >= model.dimF) return;
            const size_t i = (size_t) bin * t + (size_t) frame;
            l = Cpx { y[i], y[i + plane] } * g;
            r = Cpx { y[i + 2 * plane], y[i + 3 * plane] } * g;
        }, outL, outR);
    }

private:
    ModelInfo model;
    int block;
    StereoStft stft;
    TensorSession session;
};

//==============================================================================
/** BS-RoFormer e Mel-Band RoFormer: spettro [1, frame, 4 * bin] -> maschera complessa [stems, frame, 4 * bin].
    Indice nell'ultima dimensione: (bin * 2 + canale) * 2 + (0 reale, 1 immaginario). */
class RoformerNetwork : public Network
{
public:
    RoformerNetwork (const ModelInfo& m, Device device)
        : model (m), block (m.hop * (m.dimT - 1)), row (4 * (m.nFft / 2 + 1)), stft (m.nFft, m.hop, block),
          session (m, device, { 1, m.dimT, row }, { { "frames", m.dimT } })
    {}

    int blockLength() const override { return block; }
    void setStopped (bool stop) override { session.setStopped (stop); }

    void process (const float* inL, const float* inR, float* outL, float* outR) override
    {
        auto* x = session.input.data();
        stft.forward (inL, inR, [&] (int frame, int bin, Cpx l, Cpx r)
        {
            float* p = x + (size_t) frame * (size_t) row + 4 * bin;
            p[0] = l.re; p[1] = l.im; p[2] = r.re; p[3] = r.im;
        });
        const float* mask = session.run();
        const size_t plane = (size_t) model.dimT * (size_t) row;
        TensorSession::requireSize (session.outputSize, plane * (size_t) model.stems);
        stft.inverse ([&] (int frame, int bin, Cpx& l, Cpx& r)
        {
            if (bin == 0) return;   // come negli originali: la componente continua non viene stimata
            const size_t i = (size_t) frame * (size_t) row + 4 * (size_t) bin;
            Cpx ml { mask[i], mask[i + 1] }, mr { mask[i + 2], mask[i + 3] };
            if (model.stems == 2)
            {
                // due stime della voce: quella diretta e cio' che resta tolto lo strumentale
                const float* rest = mask + plane + i;
                ml = Cpx { 0.5f * (ml.re + 1.0f - rest[0]), 0.5f * (ml.im - rest[1]) };
                mr = Cpx { 0.5f * (mr.re + 1.0f - rest[2]), 0.5f * (mr.im - rest[3]) };
            }
            l = Cpx { x[i], x[i + 1] } * ml;
            r = Cpx { x[i + 2], x[i + 3] } * mr;
        }, outL, outR);
    }

private:
    ModelInfo model;
    int block, row;
    StereoStft stft;
    TensorSession session;
};

//==============================================================================
std::vector<int> blockChoices (const ModelInfo& m, Device device, int64_t length)
{
    if (m.kind != ModelKind::roformer) return { m.dimT };
    std::vector<int> list;
    for (int columns : { m.dimT, 1201, 801, 401 })
    {
        if (columns > m.dimT || (! list.empty() && columns >= list.back())) continue;
        // un blocco molto piu' lungo del brano vedrebbe quasi solo riflessioni, e il risultato peggiora
        if (columns > 401 && (int64_t) m.hop * (columns - 1) > length * 21 / 10) continue;
        if (columns > 801 && device == Device::cpu) continue;
        list.push_back (columns);
    }
    return list;
}

bool fitsInVideoMemory (const ModelInfo& m, int columns)
{
    const int free = freeVideoMemoryMb();
    return free < 0 || (int64_t) m.gpuMemoryMb * columns / m.dimT <= free;
}

std::unique_ptr<Network> loadNetwork (const ModelInfo& model, Device device, int columns)
{
    auto m = model;
    if (columns > 0) m.dimT = columns;
    if (m.kind == ModelKind::vrDeEcho) return loadDeEcho (m, device);
    if (m.kind == ModelKind::roformer) return std::make_unique<RoformerNetwork> (m, device);
    return std::make_unique<MdxNetwork> (m, device);
}

OverlapSettings overlapFor (const ModelInfo& m, const Network& network, int overlap)
{
    OverlapSettings s;
    s.block = network.blockLength();
    s.edge = m.kind == ModelKind::roformer ? Edge::reflect : Edge::zeros;
    s.margin = network.margin();
    s.step = (s.block - 2 * s.margin) / (overlap > 0 ? overlap : m.overlap);
    return s;
}

} // namespace es
