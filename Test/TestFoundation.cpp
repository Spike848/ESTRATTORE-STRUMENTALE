// Controlla catalogo, conversioni e annullamento.
#include "../Source/Core/Types.h"
#include <cstdio>

int main()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what)
    {
        std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what);
        if (! ok) ++failures;
    };
    check (es::separationModels().size() >= 3, "modelli da scegliere");
    check (es::findMode (es::defaultModelId()) != nullptr, "la scelta predefinita e' una modalita'");
    check (es::isInstalled (es::defaultModelId()), "la scelta predefinita e' installata");
    check (es::qualityModes().size() == 4 && es::defaultModelId() != "massima_plus", "quattro modalita' di qualita', Plus mai predefinita");
    check (! es::isInstalled ("nulla") && es::modelsFor ("deecho").empty(), "id non utilizzabili per separare");
    check (es::findModel ("nulla") == nullptr, "un id sconosciuto da' nullptr");
    check (es::deEchoModel().kind == es::ModelKind::vrDeEcho, "modello de-eco");
    for (auto f : { es::OutputFormat::wav, es::OutputFormat::flac, es::OutputFormat::mp3 })
        check (es::outputFormatFromString (es::toString (f)) == f, "formato andata e ritorno");
    const es::CancelToken a;
    const auto b = a;
    b.cancel();
    check (a.isCancelled(), "le copie di CancelToken condividono il segnale");
    return failures == 0 ? 0 : 1;
}
