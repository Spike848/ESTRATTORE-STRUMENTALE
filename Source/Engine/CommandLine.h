#pragma once
#include "../Core/Types.h"

namespace es
{
    /** Comando --separa. Bloccante: va chiamato da un thread di lavoro.
        Codice di uscita: 0 riuscito, 1 fallito o annullato, 2 comando sbagliato o modello non installato. */
    int runSeparationCommand (const juce::StringArray& args, const CancelToken&);
}
