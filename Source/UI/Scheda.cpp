// La scheda grafica come la chiede JUCE, piu' una richiesta: niente thread di aiuto del driver. Per finestre come queste
// svegliarli a ogni fotogramma costa piu' del lavoro che tolgono (misurato: -15% di processore, -25% di scheda grafica).
// Nel CMakeLists D3D11CreateDevice e' ribattezzata schedaCrea: cosi' passa di qui senza modificare JUCE.
#include <windows.h>
#undef D3D11CreateDevice
#include <d3d11.h>

extern "C" HRESULT WINAPI schedaCrea (IDXGIAdapter* adapter, D3D_DRIVER_TYPE type, HMODULE software, UINT flags, const D3D_FEATURE_LEVEL* levels,
                                      UINT numLevels, UINT sdk, ID3D11Device** device, D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** context)
{
    static const auto real = reinterpret_cast<decltype (&::D3D11CreateDevice)> (reinterpret_cast<void*> (
        GetProcAddress (LoadLibraryExW (L"d3d11.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "D3D11CreateDevice")));
    if (real == nullptr) return E_FAIL;
    const auto hr = real (adapter, type, software, flags | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS, levels, numLevels, sdk, device, level, context);
    return SUCCEEDED (hr) ? hr : real (adapter, type, software, flags, levels, numLevels, sdk, device, level, context);
}
