#pragma once

#include "../Core/Types.h"
#include <onnxruntime_cxx_api.h>
#include <string>
#include <utility>

namespace es
{

/** Sessione ONNX con un ingresso e un'uscita float. */
class TensorSession
{
public:
    /** fixedDimensions: dimensioni dinamiche del modello da bloccare, cosi' DirectML prepara un grafo piu' veloce. */
    TensorSession (const ModelInfo&, Device, std::vector<int64_t> inputShape,
                   const std::vector<std::pair<const char*, int64_t>>& fixedDimensions = {});

    /** Elabora input. Il puntatore vale fino alla chiamata successiva. */
    const float* run();

    /** Da un altro thread: ferma il calcolo in corso, e run() lancia Ort::Exception finche' non si torna a false. */
    void setStopped (bool stop) { if (stop) runOptions.SetTerminate(); else runOptions.UnsetTerminate(); }

    static void requireSize (size_t actual, size_t expected);

    std::vector<float> input;
    std::vector<int64_t> outputShape;
    size_t outputSize = 0;

private:
    std::vector<int64_t> shape;
    Ort::RunOptions runOptions;
    Ort::Session session { nullptr };
    std::string inputName, outputName;
    std::vector<Ort::Value> result;
};

std::unique_ptr<class Network> loadDeEcho (const ModelInfo&, Device);   // DeEcho.cpp

} // namespace es
