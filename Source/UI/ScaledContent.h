#pragma once
#include <JuceHeader.h>

/** Contenitore che ridimensiona il contenuto senza rompere testi e controlli.
    - Modalità "fit": il contenuto ha una dimensione di progetto fissa e viene ingrandito/rimpicciolito
      in modo uniforme (usata per le finestre degli effetti).
    - Modalità "fill": il contenuto usa tutto lo spazio; se la finestra è più piccola del minimo
      di progetto, tutto viene rimpicciolito in proporzione invece di sovrapporsi. In più c'è lo zoom
      (Ctrl + / Ctrl - / Ctrl 0). */
class ScaledContent : public juce::Component, private juce::ScrollBar::Listener
{
public:
    enum class Mode { fit, fill };

    ScaledContent (juce::Component* contentToOwn, int designW, int designH, Mode m)
        : content (contentToOwn), dw (juce::jmax (1, designW)), dh (juce::jmax (1, designH)), mode (m)
    {
        addAndMakeVisible (*content);
        for (auto* b : { &hbar, &vbar })
        {
            addChildComponent (b);
            b->addListener (this);
            b->setAutoHide (false);
        }
        setWantsKeyboardFocus (false);
        setSize (dw, dh);
    }

    juce::Component* getContent() const { return content.get(); }

    float getZoom() const { return zoom; }
    void setZoom (float z)
    {
        zoom = juce::jlimit (0.5f, 2.5f, z);
        resized();
        if (onZoomChanged) onZoomChanged (zoom);
    }
    std::function<void (float)> onZoomChanged;
    std::function<bool (const juce::KeyPress&)> onKey;   // scorciatoie del contenuto (es. Ctrl+S)

    void resized() override
    {
        const float w = (float) juce::jmax (1, getWidth()), h = (float) juce::jmax (1, getHeight());
        if (mode == Mode::fit)
        {
            const float s = juce::jmin (w / (float) dw, h / (float) dh);
            const float x = (w - (float) dw * s) * 0.5f, y = (h - (float) dh * s) * 0.5f;
            // spostamento a multipli di 4: pixel interi a 100, 125, 150 e 200% (altrimenti testi e fondo in cache diventano sfocati)
            auto snap = [] (float v) { return 4.0f * std::floor (v * 0.25f); };
            content->setTransform (juce::AffineTransform::scale (s).translated (snap (x), snap (y)));
            content->setBounds (0, 0, dw, dh);
        }
        else
        {
            // sotto il minimo di progetto rimpicciolisce, ma non oltre l'85% dello zoom: i testi restano leggibili.
            // Se ancora non ci sta, compaiono le barre di scorrimento (orizzontale e/o verticale).
            float s = zoom;
            s = juce::jmin (s, w / (float) dw, h / (float) dh);
            s = juce::jmax (s, zoom * minScaleOfZoom, 0.3f);
            const float bar = (float) scrollBarHeight;
            bool hs = w / s < (float) dw - 0.5f;
            bool vs = (h - (hs ? bar : 0.0f)) / s < (float) dh - 0.5f;
            if (vs && ! hs) hs = (w - bar) / s < (float) dw - 0.5f;   // la barra verticale toglie spazio in larghezza
            const float viewW = w - (vs ? bar : 0.0f), viewH = h - (hs ? bar : 0.0f);
            hbar.setVisible (hs);
            vbar.setVisible (vs);
            const int cw = hs ? dw : juce::roundToInt (viewW / s);
            const int ch = vs ? dh : juce::roundToInt (viewH / s);
            if (hs)
            {
                const double visible = (double) viewW / s;
                hbar.setBounds (0, getHeight() - scrollBarHeight, juce::roundToInt (viewW), scrollBarHeight);
                hbar.setRangeLimits (0.0, (double) dw, juce::dontSendNotification);
                hbar.setCurrentRange (juce::jlimit (0.0, juce::jmax (0.0, (double) dw - visible), offset), visible, juce::dontSendNotification);
                offset = hbar.getCurrentRangeStart();
            }
            else offset = 0.0;
            if (vs)
            {
                const double visible = (double) viewH / s;
                vbar.setBounds (getWidth() - scrollBarHeight, 0, scrollBarHeight, juce::roundToInt (viewH));
                vbar.setRangeLimits (0.0, (double) dh, juce::dontSendNotification);
                vbar.setCurrentRange (juce::jlimit (0.0, juce::jmax (0.0, (double) dh - visible), offsetY), visible, juce::dontSendNotification);
                offsetY = vbar.getCurrentRangeStart();
            }
            else offsetY = 0.0;
            scale = s;
            content->setBounds (0, 0, cw, ch);
            applyTransform();
        }
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d) override
    {
        // Maiusc + rotella (o rotella orizzontale) scorre di lato quando la finestra e' stretta
        if (hbar.isVisible() && (d.deltaX != 0.0f || e.mods.isShiftDown()))
            hbar.setCurrentRangeStart (hbar.getCurrentRangeStart() - (d.deltaX != 0.0f ? d.deltaX : d.deltaY) * 300.0);
        else if (vbar.isVisible() && d.deltaY != 0.0f)   // rotella: scorre in verticale quando la finestra e' bassa
            vbar.setCurrentRangeStart (vbar.getCurrentRangeStart() - d.deltaY * 300.0);
        else
            juce::Component::mouseWheelMove (e, d);
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (onKey && onKey (k)) return true;
        if (mode != Mode::fill || ! k.getModifiers().isCommandDown()) return false;
        const auto c = k.getTextCharacter();
        const int code = k.getKeyCode();
        if (c == '+' || c == '=' || code == juce::KeyPress::numberPadAdd) { setZoom (zoom * 1.1f); return true; }
        if (c == '-' || code == juce::KeyPress::numberPadSubtract)          { setZoom (zoom / 1.1f); return true; }
        if (c == '0' || code == juce::KeyPress::numberPad0)                  { setZoom (1.0f); return true; }
        return false;
    }

private:
    void scrollBarMoved (juce::ScrollBar* b, double start) override
    {
        if (b == &vbar) offsetY = start; else offset = start;
        applyTransform();
    }
    void applyTransform()
    {
        auto t = juce::AffineTransform::translation ((float) -offset, (float) -offsetY).scaled (scale);
        content->setTransform (t.isIdentity() ? juce::AffineTransform() : t);
    }

    static constexpr float minScaleOfZoom = 0.85f;
    static constexpr int scrollBarHeight = 12;
    juce::ScrollBar hbar { false }, vbar { true };
    double offset = 0.0, offsetY = 0.0;
    float scale = 1.0f;
    std::unique_ptr<juce::Component> content;
    int dw, dh;
    Mode mode;
    float zoom = 1.0f;
};
