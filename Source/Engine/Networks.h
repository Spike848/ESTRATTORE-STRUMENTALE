#pragma once

// Reti di separazione: un blocco di audio dentro, la parte stimata fuori. STFT e iSTFT sono qui, non nel file .onnx.

#include "../Core/Types.h"
#include "OverlapAdd.h"

namespace es
{

class Network
{
public:
    virtual ~Network() = default;
    virtual int blockLength() const = 0;
    /** Stima model.primaryStem. Lancia Ort::Exception se il calcolo fallisce. */
    virtual void process (const float* inL, const float* inR, float* outL, float* outR) = 0;

    /** Prima di process(): misura di un blocco (magnitudine massima) e riferimento per tutto il brano. Serve solo al de-eco. */
    virtual bool needsReference() const { return false; }
    virtual float measure (const float*, const float*) { return 0.0f; }
    virtual void setReference (float) {}
    /** Campioni ai bordi del blocco in cui la stima non e' affidabile. */
    virtual int margin() const { return 0; }
    /** Da un altro thread: true interrompe process() e measure() con una Ort::Exception; false permette di ricominciare. */
    virtual void setStopped (bool) = 0;
};

/** Lunghezze di blocco (in colonne dello spettro) da provare in ordine: la prima e' la migliore, le altre servono se manca memoria. */
std::vector<int> blockChoices (const ModelInfo&, Device, int64_t trackLength);
/** La memoria libera della scheda grafica basta per questo blocco? Da chiedere dopo aver chiuso gli altri modelli. */
bool fitsInVideoMemory (const ModelInfo&, int columns);

/** Apre il modello. columns = lunghezza del blocco, 0 = quella del catalogo.
    Lancia Ort::Exception se il file o il dispositivo non sono utilizzabili. */
std::unique_ptr<Network> loadNetwork (const ModelInfo&, Device, int columns = 0);

/** Sovrapposizione adatta al modello. overlap = quanti blocchi coprono ogni istante; 0 = valore consigliato. */
OverlapSettings overlapFor (const ModelInfo&, const Network&, int overlap = 0);

} // namespace es
