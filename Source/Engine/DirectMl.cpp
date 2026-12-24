// Separato dal resto: gli header di Direct3D portano <windows.h>, che non si mescola con JUCE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "DirectMl.h"
#include <dml_provider_factory.h>
#include <dxgi1_4.h>
#pragma comment (lib, "dxgi.lib")

void es::appendDirectMl (Ort::SessionOptions& options, int adapterIndex)
{
    const OrtDmlApi* dml = nullptr;
    Ort::ThrowOnError (Ort::GetApi().GetExecutionProviderApi ("DML", ORT_API_VERSION, reinterpret_cast<const void**> (&dml)));
    options.DisableMemPattern();
    options.SetExecutionMode (ORT_SEQUENTIAL);
    Ort::ThrowOnError (dml->SessionOptionsAppendExecutionProvider_DML (options, adapterIndex));
}

int es::freeVideoMemoryMb (int adapterIndex)
{
    IDXGIFactory1* factory = nullptr;
    IDXGIAdapter1* adapter = nullptr;
    IDXGIAdapter3* memory = nullptr;
    DXGI_QUERY_VIDEO_MEMORY_INFO info {};
    int free = -1;
    if (SUCCEEDED (CreateDXGIFactory1 (IID_PPV_ARGS (&factory)))
        && SUCCEEDED (factory->EnumAdapters1 ((UINT) adapterIndex, &adapter))
        && SUCCEEDED (adapter->QueryInterface (IID_PPV_ARGS (&memory)))
        && SUCCEEDED (memory->QueryVideoMemoryInfo (0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info)))
        free = info.Budget > info.CurrentUsage ? (int) ((info.Budget - info.CurrentUsage) >> 20) : 0;
    if (memory != nullptr) memory->Release();
    if (adapter != nullptr) adapter->Release();
    if (factory != nullptr) factory->Release();
    return free;
}
