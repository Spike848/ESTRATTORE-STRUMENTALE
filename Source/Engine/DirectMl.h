#pragma once
#include <onnxruntime_cxx_api.h>

namespace es
{
    /** Attiva DirectML sulle opzioni di una sessione (0 = scheda principale) e imposta cio' che DirectML richiede:
        niente memory pattern, esecuzione sequenziale. Lancia Ort::Exception se la scheda non e' utilizzabile. */
    void appendDirectMl (Ort::SessionOptions&, int adapterIndex = 0);

    /** Memoria video che Windows concede ancora a questo programma, in MB; -1 se non si puo' sapere. */
    int freeVideoMemoryMb (int adapterIndex = 0);
}
