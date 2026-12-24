// Separato dal resto: <windows.h> qui non si mescola con JUCE
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dwmapi.h>
#pragma comment (lib, "dwmapi.lib")

void bqSetDarkTitleBar (void* handle, unsigned int captionRgb, unsigned int borderRgb)
{
    auto hwnd = (HWND) handle;
    if (hwnd == nullptr) return;
    const BOOL dark = TRUE;
    // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Windows 10 2004+ / 11); su Windows 10 1809-1909 lo stesso attributo era il 19
    if (FAILED (DwmSetWindowAttribute (hwnd, 20, &dark, sizeof (dark))))
        DwmSetWindowAttribute (hwnd, 19, &dark, sizeof (dark));
    // Windows 11: colori esatti (sulle versioni vecchie queste due chiamate falliscono e resta il tema scuro)
    auto ref = [] (unsigned int c) { return RGB ((c >> 16) & 255, (c >> 8) & 255, c & 255); };
    const COLORREF caption = ref (captionRgb), text = RGB (255, 255, 255), border = ref (borderRgb);
    DwmSetWindowAttribute (hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof (caption));
    DwmSetWindowAttribute (hwnd, 36 /* DWMWA_TEXT_COLOR */, &text, sizeof (text));
    DwmSetWindowAttribute (hwnd, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof (border));
}

void bqRoundPopup (void* handle, unsigned int borderRgb)
{
    auto hwnd = (HWND) handle;
    if (hwnd == nullptr) return;
    const int corners = 2;   // DWMWCP_ROUND: angoli arrotondati e ombra del sistema (Windows 11)
    const COLORREF border = RGB ((borderRgb >> 16) & 255, (borderRgb >> 8) & 255, borderRgb & 255);
    DwmSetWindowAttribute (hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corners, sizeof (corners));
    DwmSetWindowAttribute (hwnd, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof (border));
}
