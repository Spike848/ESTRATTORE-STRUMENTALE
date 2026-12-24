#include "CommandLine.h"
#include "../Core/Console.h"

namespace es
{

/** Legge gli argomenti; restituisce un errore in italiano, vuoto se sono validi. */
static juce::String parse (const juce::StringArray& args, SeparationRequest& request)
{
    auto& options = request.options;
    juce::StringArray paths;
    for (int i = 0; i < args.size(); ++i)
    {
        const auto a = args[i];
        const bool takesValue = a == "--modello" || a == "--formato" || a == "--inizio" || a == "--fine";
        if (takesValue && i + 1 >= args.size()) return "manca il valore di " + a;
        const auto value = takesValue ? args[++i].unquoted() : juce::String();

        if (a == "--separa") continue;
        else if (a == "--cpu")     options.device = Device::cpu;
        else if (a == "--de-eco")  options.deEcho = true;
        else if (a == "--modello") options.modelId = value;
        else if (a == "--formato")
        {
            options.format = outputFormatFromString (value);
            if (toString (options.format) != value) return "formato sconosciuto: " + value;
        }
        else if (a == "--inizio" || a == "--fine")
        {
            const auto number = value.replaceCharacter (',', '.');
            const bool valid = number.containsAnyOf ("0123456789") && number.containsOnly ("0123456789.") && number.indexOfChar ('.') == number.lastIndexOfChar ('.');
            if (! valid) return "numero di secondi non valido: " + value;
            if (a == "--inizio") options.startSeconds = number.getDoubleValue();
            else                 options.endSeconds = number.getDoubleValue();
        }
        else if (a.startsWith ("--")) return "opzione sconosciuta: " + a;
        else paths.add (a.unquoted());
    }
    if (paths.size() != 2) return "servono il file di ingresso e la cartella di uscita";
    if (options.endSeconds.has_value() && *options.endSeconds <= options.startSeconds) return "--fine deve essere maggiore di --inizio";

    const auto& choice = options.modelId;
    if (findMode (choice) == nullptr && modelsFor (choice).empty()) return "modello sconosciuto: " + choice;
    if (! isInstalled (choice)) return "modello non installato: " + choiceName (choice);
    if (options.deEcho && ! modelFile (deEchoModel()).existsAsFile()) return "modello non installato: " + deEchoModel().name;

    const auto here = juce::File::getCurrentWorkingDirectory();
    request.input = here.getChildFile (paths[0]);
    request.outputDir = here.getChildFile (paths[1]);
    if (! request.input.existsAsFile()) return "file non trovato: " + request.input.getFullPathName();
    return {};
}

int runSeparationCommand (const juce::StringArray& args, const CancelToken& cancel)
{
    SeparationRequest request;
    if (const auto error = parse (args, request); error.isNotEmpty())
    {
        consoleLine ("ERRORE: " + error, true);
        consoleLine ("Uso: --separa <ingresso> <cartella> [--modello <id>] [--formato wav|flac|mp3] [--cpu] [--de-eco] [--inizio s] [--fine s]", true);
        return 2;
    }

    int lastPercent = -1;
    juce::String lastMessage;
    const auto started = juce::Time::getMillisecondCounterHiRes();
    const auto result = createSeparatorEngine()->separate (request, [&] (const Progress& p)
    {
        const int percent = p.fraction < 0.0 ? 0 : (int) (p.fraction * 100.0);
        if (percent == lastPercent && p.message == lastMessage) return;
        lastPercent = percent;
        lastMessage = p.message;
        consoleLine (juce::String (percent) + "% " + p.message);
    }, cancel);

    if (result.warning.isNotEmpty()) consoleLine ("AVVISO: " + result.warning, true);
    if (result.outcome != Outcome::ok)
    {
        consoleLine (result.outcome == Outcome::cancelled ? juce::String ("Annullato") : "ERRORE: " + result.error, true);
        return 1;
    }
    const double seconds = (juce::Time::getMillisecondCounterHiRes() - started) / 1000.0;
    consoleLine ("Dispositivo: " + toString (result.deviceUsed));
    consoleLine ("Durata: " + juce::String (result.durationSeconds, 2) + " s, tempo impiegato: " + juce::String (seconds, 1) + " s");
    consoleLine ("Originale: " + result.files.original.getFullPathName());
    consoleLine ("Voce: " + result.files.vocals.getFullPathName());
    consoleLine ("Strumentale: " + result.files.instrumental.getFullPathName());
    if (result.files.vocalsBeforeDeEcho != juce::File())
        consoleLine ("Voce prima del de-eco: " + result.files.vocalsBeforeDeEcho.getFullPathName());
    return 0;
}

} // namespace es
