#include "Types.h"
#include <algorithm>

namespace es
{

// Parametri mdx di inst_hq_1 e voc_ft: tabella ufficiale di UVR (TRvlvr/application_data, model_data_new.json),
// trovata con l'impronta dei due file in models/.
// KARA: valori di UVR, confermati dall'impronta del file ufficiale .onnx.
// RoFormer: contratto in models/README-export.md; dimT e' il blocco indicato dagli autori.
static const std::vector<ModelInfo>& allModels()
{
    static const std::vector<ModelInfo> models
    {
        { "inst_hq_1", "UVR-MDX-NET Inst HQ 1", utf8 ("Modello MDX usato da Replay per le basi"),
          "UVR-MDX-NET-Inst_HQ_1.onnx", ModelKind::mdx, Stem::instrumental, 6144, 1024, 3072, 256, 1.035 },
        { "voc_ft", "UVR-MDX-NET Voc FT", utf8 ("Modello MDX usato da Replay per la voce"),
          "UVR-MDX-NET-Voc_FT.onnx", ModelKind::mdx, Stem::vocals, 7680, 1024, 3072, 256, 1.021 },
        { "kara", "UVR MDXNET KARA", utf8 ("Toglie la voce principale e lascia i cori"),
          "UVR_MDXNET_KARA.onnx", ModelKind::mdx, Stem::vocals, 6144, 1024, 2048, 256, 1.035 },
        { "leap_xe_voc", "BS-RoFormer Leap Xe (voce)", utf8 ("Il miglior modello singolo nelle nostre misure"),
          "BS-RoFormer-Leap-Xe-Voc_fp16.onnx", ModelKind::roformer, Stem::vocals, 2048, 512, 1025, 1722, 1.0, 1, 2, 7300 },
        { "leap_xe_inst", "BS-RoFormer Leap Xe (strumentale)", utf8 ("Come Leap Xe voce, ma addestrato sulla base"),
          "BS-RoFormer-Leap-Xe-Inst_fp16.onnx", ModelKind::roformer, Stem::instrumental, 2048, 512, 1025, 1722, 1.0, 1, 2, 7300 },
        { "ft1_voc", "BS-RoFormer FT1 (voce)", utf8 ("RoFormer pi\xc3\xb9 leggero, ottima voce"),
          "BS-RoFormer-FT1-Voc_fp16.onnx", ModelKind::roformer, Stem::vocals, 2048, 512, 1025, 1876, 1.0, 1, 4, 6300 },
        { "res2_voc", "BS-RoFormer Resurrection 2 (voce)", utf8 ("RoFormer leggero e veloce"),
          "BS-RoFormer-Resurrection2-Voc_fp16.onnx", ModelKind::roformer, Stem::vocals, 2048, 512, 1025, 1722, 1.0, 1, 2, 4500 },
        { "deux", "Mel-Band RoFormer Deux", utf8 ("Stima insieme voce e strumentale"),
          "MelBand-RoFormer-Deux_fp16.onnx", ModelKind::roformer, Stem::vocals, 2048, 441, 1025, 1301, 1.0, 2, 4, 5600 },
        { "deecho", "UVR-DeEcho-DeReverb", utf8 ("Toglie eco e riverbero dalla voce"),
          "UVR-DeEcho-DeReverb.onnx", ModelKind::vrDeEcho, Stem::vocals }
    };
    return models;
}

const std::vector<ModelInfo>& separationModels()
{
    static const std::vector<ModelInfo> list (allModels().begin(), allModels().end() - 1);   // l'ultimo e' il de-eco
    return list;
}

const ModelInfo& deEchoModel() { return allModels().back(); }

const ModelInfo* findModel (const juce::String& id)
{
    for (const auto& m : allModels())
        if (m.id == id) return &m;
    return nullptr;
}

// Composizione scelta in base alle misure su tracce vere: docs/QUALITA.md.
const std::vector<ModeInfo>& qualityModes()
{
    static const std::vector<ModeInfo> modes
    {
        // scelta a orecchio dall'utente su una voce larga e delicata; non e' la predefinita perche' richiede il doppio del tempo
        { "massima_plus", "Massima Plus", utf8 ("Due passaggi: richiede il doppio del tempo"), { "leap_xe_voc", "ft1_voc", "deux" }, 2 },
        { "massima", utf8 ("Massima qualit\xc3\xa0"), utf8 ("Tre modelli insieme: richiede pi\xc3\xb9 tempo"), { "leap_xe_voc", "ft1_voc", "deux" } },
        { "alta",    "Alta",   utf8 ("Ottima qualit\xc3\xa0 in meno tempo"), { "leap_xe_voc" } },
        { "veloce",  "Veloce", utf8 ("Pi\xc3\xb9 rapida, qualit\xc3\xa0 inferiore"), { "inst_hq_1", "voc_ft" } }
    };
    return modes;
}

// Il motore gestisce al massimo due passaggi: la voce del primo sta in un solo file.
const ModeInfo* findMode (const juce::String& id)
{
    for (const auto& m : qualityModes())
        if (m.id == id) return &m;
    return nullptr;
}

std::vector<const ModelInfo*> modelsFor (const juce::String& id)
{
    std::vector<const ModelInfo*> found;
    if (const auto* mode = findMode (id))
    {
        for (const auto& modelId : mode->modelIds)
            if (const auto* m = findModel (modelId)) found.push_back (m);
    }
    else if (const auto* m = findModel (id); m != nullptr && m->kind != ModelKind::vrDeEcho) found.push_back (m);
    return found;
}

bool isInstalled (const juce::String& id)
{
    const auto needed = modelsFor (id);
    return ! needed.empty() && std::all_of (needed.begin(), needed.end(), [] (const ModelInfo* m) { return modelFile (*m).existsAsFile(); });
}

juce::String choiceName (const juce::String& id)
{
    if (const auto* mode = findMode (id)) return mode->name;
    if (const auto* m = findModel (id))   return m->name;
    return id;
}

juce::String defaultModelId()
{
    for (const auto& m : qualityModes())
        if (m.passes == 1 && isInstalled (m.id)) return m.id;
    return qualityModes().back().id;
}

juce::File modelFile (const ModelInfo& m) { return AppPaths::models().getChildFile (m.fileName); }

juce::String toString (Device d)       { return d == Device::gpu ? "gpu" : "cpu"; }
juce::String toString (OutputFormat f) { return f == OutputFormat::flac ? "flac" : f == OutputFormat::mp3 ? "mp3" : "wav"; }

Device deviceFromString (const juce::String& s) { return s.equalsIgnoreCase ("cpu") ? Device::cpu : Device::gpu; }

OutputFormat outputFormatFromString (const juce::String& s)
{
    return s.equalsIgnoreCase ("flac") ? OutputFormat::flac : s.equalsIgnoreCase ("mp3") ? OutputFormat::mp3 : OutputFormat::wav;
}

} // namespace es
