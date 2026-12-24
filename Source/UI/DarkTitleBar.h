#pragma once
#include <JuceHeader.h>

/** Barra del titolo di Windows scura con testo bianco (Windows 10 1809+ / 11). Colori 0xRRGGBB. */
void bqSetDarkTitleBar (void* hwnd, unsigned int captionRgb = 0, unsigned int borderRgb = 0x282828);
/** Menu e messaggi senza barra del titolo: angoli arrotondati e ombra del sistema (Windows 11). */
void bqRoundPopup (void* hwnd, unsigned int borderRgb);

namespace DarkTitleBar
{
    /** Da chiamare quando la finestra e' visibile (serve la finestra vera di Windows). */
    inline void apply (juce::Component& window)
    {
        if (auto* peer = window.getPeer())
            bqSetDarkTitleBar (peer->getNativeHandle());
    }
    /** Finestre secondarie e dei plugin: barra del titolo dello stesso colore del contenuto. */
    inline void applySecondary (juce::Component& window)
    {
        if (auto* peer = window.getPeer())
            bqSetDarkTitleBar (peer->getNativeHandle(), 0x0d0b13, 0x352f45);
    }
    /** Una volta sola per ogni finestra vera di Windows. */
    inline void roundPopup (juce::Component& window)
    {
        auto* peer = window.getPeer();
        if (peer == nullptr) return;
        const auto id = (juce::int64) (juce::pointer_sized_int) peer->getNativeHandle();
        if ((juce::int64) window.getProperties()["bq.round"] == id) return;
        window.getProperties().set ("bq.round", id);
        bqRoundPopup (peer->getNativeHandle(), 0x3d364e);
    }
}
