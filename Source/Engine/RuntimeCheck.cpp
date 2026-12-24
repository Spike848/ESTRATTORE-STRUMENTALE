#include "../Core/Types.h"
#include "DirectMl.h"

namespace es
{

static juce::String shapeText (const std::vector<int64_t>& shape)
{
    juce::StringArray parts;
    for (auto d : shape) parts.add (d < 0 ? "?" : juce::String (d));
    return "[" + parts.joinIntoString (", ") + "]";
}

bool checkRuntime (juce::String& report)
{
    bool ok = true;
    juce::StringArray lines;
    try
    {
        lines.add ("ONNX Runtime " + juce::String (Ort::GetVersionString()));
        juce::StringArray providers;
        for (const auto& p : Ort::GetAvailableProviders()) providers.add (p);
        lines.add ("Provider: " + providers.joinIntoString (", "));
        ok = providers.contains ("DmlExecutionProvider");

        Ort::Env env (ORT_LOGGING_LEVEL_WARNING, "verifica");
        try
        {
            Ort::SessionOptions gpuOptions;   // apre solo il dispositivo: nessun modello va sulla scheda
            appendDirectMl (gpuOptions);
            lines.add ("DirectML: scheda pronta");
        }
        catch (const Ort::Exception& e) { lines.add ("DirectML: " + juce::String::fromUTF8 (e.what())); ok = false; }
        auto models = separationModels();
        models.push_back (deEchoModel());
        for (const auto& m : models)
        {
            const auto f = modelFile (m);
            if (! f.existsAsFile()) { lines.add (m.id + ": manca " + m.fileName); ok = false; continue; }
            try
            {
                Ort::SessionOptions options;
                Ort::Session session (env, f.getFullPathName().toWideCharPointer(), options);
                Ort::AllocatorWithDefaultOptions alloc;
                auto in = session.GetInputNameAllocated (0, alloc);
                auto out = session.GetOutputNameAllocated (0, alloc);
                // il TypeInfo deve restare vivo finche' si usa la vista sulla forma
                auto inInfo = session.GetInputTypeInfo (0);
                auto outInfo = session.GetOutputTypeInfo (0);
                const auto inShape = inInfo.GetTensorTypeAndShapeInfo().GetShape();
                lines.add (m.id + ": " + juce::String (in.get()) + " " + shapeText (inShape) + " -> "
                           + juce::String (out.get()) + " " + shapeText (outInfo.GetTensorTypeAndShapeInfo().GetShape()));
                if (m.kind == ModelKind::mdx
                    && (inShape.size() != 4 || inShape[2] != m.dimF || inShape[3] != m.dimT))
                {
                    lines.add (m.id + ": forma diversa da quella del catalogo");
                    ok = false;
                }
                const auto outShape = outInfo.GetTensorTypeAndShapeInfo().GetShape();
                if (m.kind == ModelKind::roformer
                    && (inShape.size() != 3 || inShape[2] != 4 * m.dimF || outShape.size() != 3 || outShape[0] != m.stems))
                {
                    lines.add (m.id + ": forma diversa da quella del catalogo");
                    ok = false;
                }
            }
            catch (const Ort::Exception& e) { lines.add (m.id + ": " + juce::String::fromUTF8 (e.what())); ok = false; }
        }
    }
    catch (const Ort::Exception& e) { lines.add (juce::String::fromUTF8 (e.what())); ok = false; }
    report = lines.joinIntoString ("\n");
    return ok;
}

} // namespace es
