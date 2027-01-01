#pragma once

#include <JuceHeader.h>
#include "Sangue.h"

// Tema "sangue": nero quasi pieno, rosso sangue, osso. I nomi vecchi (fire*, violet) restano per non toccare ogni riga.
namespace Palette
{
    // contrasti pensati per la leggibilita' (testo secondario >= 7:1 sul fondo)
    // stile "terminale": nero, testo bianco, bordi sottili grigi, angoli vivi
    const juce::Colour background   { 0xff0a0a0a };
    const juce::Colour panel        { 0xff141313 };
    const juce::Colour panelLight   { 0xff201d1d };
    const juce::Colour outline      { 0xff302b2c };
    const juce::Colour violet       { 0xffe0405a };   // rosso vivo: cio' che si misura e il master
    const juce::Colour text         { 0xffffffff };
    const juce::Colour textDim      { 0xffa0a0a0 };
    const juce::Colour focus        { 0xffffd34d };   // anello di focus da tastiera: giallo, l'unico
    const juce::Colour accent       { 0xffdc1f3a };   // rosso sangue
    const juce::Colour fireRed      { 0xffb8182f };
    const juce::Colour fireOrange   { 0xfff4475f };
    const juce::Colour fireYellow   { 0xffff93ae };
    const juce::Colour warning      { 0xffffc21f };   // avvisi: ambra, per non confonderli con il tema
    const juce::Colour mute         { 0xffff8a1e };   // arancio: traccia muta o errore, si stacca dal rosso del tema
    const juce::Colour solo         { 0xfff5c400 };   // giallo: solo
    const juce::Colour danger       { 0xffff2020 };

    inline juce::Colour trackColour (int i)
    {
        static const juce::uint32 cols[] = { 0xffdc1f3a, 0xffff93ae, 0xfffff3ec, 0xfff4475f,
                                             0xff94142b, 0xffd28995, 0xffb8182f, 0xffffc4cf };
        return juce::Colour (cols[(size_t) juce::jmax (0, i) % std::size (cols)]);
    }

    inline juce::ColourGradient fireGradient (juce::Rectangle<float> r, bool vertical = true)
    {
        juce::ColourGradient g (fireYellow, vertical ? r.getX() : r.getX(), vertical ? r.getBottom() : r.getY(),
                                fireRed,    vertical ? r.getX() : r.getRight(), vertical ? r.getY() : r.getY(), false);
        g.addColour (0.5, fireOrange);
        return g;
    }
}


// Stili e icone dell'interfaccia: si impostano sulle proprieta' del componente, il LookAndFeel li disegna.
namespace Ui
{
    // un solo sistema di misure per la finestra principale: margini, raggi, bordi a riposo
    constexpr float panelRadius = 12.0f, controlRadius = 7.0f;
    inline juce::Colour hairline (float a = 0.075f)              { return juce::Colours::white.withAlpha (a); }
    inline juce::Colour controlFill()                            { return juce::Colour (0xff252222); }

    /** Pannello a riposo: superficie scura e bordo sottile neutro (l'alone resta alle cose attive). */
    inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour top = juce::Colour (0xf01c1919), juce::Colour bottom = juce::Colour (0xf0110f0f), bool wet = true)
    {
        g.setGradientFill (juce::ColourGradient (top, 0.0f, r.getY(), bottom, 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, panelRadius);
        if (wet) Sangue::dried (g, r, 5.2f, panelRadius, 0.95f, 4.2f);
        g.setColour (hairline());
        g.drawRoundedRectangle (r.reduced (0.5f), panelRadius, 1.0f);
    }

    /** "primary" (azione principale), "ghost" (trasparente, appare al passaggio), "pill" (interruttore tondo), "chip" (effetto). */
    inline void style (juce::Component& c, const char* s)       { c.getProperties().set ("bq.style", s); }
    inline void icon (juce::Component& c, const char* name)     { c.getProperties().set ("bq.icon", name); }
    inline juce::String styleOf (const juce::Component& c)       { return c.getProperties()["bq.style"].toString(); }

    /** Icone a tratto disegnate in un quadrato r. */
    inline void drawIcon (juce::Graphics& g, const juce::String& name, juce::Rectangle<float> r, juce::Colour c)
    {
        using namespace juce;
        const float s = jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (s, s);
        const float lw = jmax (1.4f, s * 0.1f);
        auto P = [&] (float x, float y) { return Point<float> (r.getX() + x * s, r.getY() + y * s); };
        Path p;
        auto line = [&] (float x1, float y1, float x2, float y2) { p.startNewSubPath (P (x1, y1)); p.lineTo (P (x2, y2)); };
        bool fill = false;

        if (name == "trash")
        {
            line (0.18f, 0.27f, 0.82f, 0.27f);
            line (0.40f, 0.27f, 0.40f, 0.15f); line (0.40f, 0.15f, 0.60f, 0.15f); line (0.60f, 0.15f, 0.60f, 0.27f);
            line (0.27f, 0.27f, 0.32f, 0.86f); line (0.32f, 0.86f, 0.68f, 0.86f); line (0.68f, 0.86f, 0.73f, 0.27f);
            line (0.43f, 0.42f, 0.44f, 0.72f); line (0.57f, 0.42f, 0.56f, 0.72f);
        }
        else if (name == "lock")
        {
            p.addRectangle (P (0.22f, 0.46f).x, P (0.22f, 0.46f).y, 0.56f * s, 0.40f * s);
            line (0.34f, 0.46f, 0.34f, 0.30f); line (0.34f, 0.30f, 0.42f, 0.18f); line (0.42f, 0.18f, 0.58f, 0.18f);
            line (0.58f, 0.18f, 0.66f, 0.30f); line (0.66f, 0.30f, 0.66f, 0.46f);
        }
        else if (name == "plus")        { line (0.5f, 0.15f, 0.5f, 0.85f); line (0.15f, 0.5f, 0.85f, 0.5f); }
        else if (name == "close")  { line (0.22f, 0.22f, 0.78f, 0.78f); line (0.78f, 0.22f, 0.22f, 0.78f); }
        else if (name == "new")
        {
            p.startNewSubPath (P (0.22f, 0.08f)); p.lineTo (P (0.6f, 0.08f)); p.lineTo (P (0.8f, 0.28f)); p.lineTo (P (0.8f, 0.92f));
            p.lineTo (P (0.22f, 0.92f)); p.closeSubPath();
            line (0.58f, 0.08f, 0.58f, 0.3f); line (0.58f, 0.3f, 0.8f, 0.3f);
        }
        else if (name == "open")
        {
            p.startNewSubPath (P (0.08f, 0.82f)); p.lineTo (P (0.08f, 0.2f)); p.lineTo (P (0.38f, 0.2f)); p.lineTo (P (0.46f, 0.3f));
            p.lineTo (P (0.84f, 0.3f)); p.lineTo (P (0.84f, 0.42f));
            p.startNewSubPath (P (0.08f, 0.82f)); p.lineTo (P (0.24f, 0.44f)); p.lineTo (P (0.95f, 0.44f)); p.lineTo (P (0.8f, 0.82f)); p.closeSubPath();
        }
        else if (name == "save" || name == "saveas")
        {
            p.startNewSubPath (P (0.12f, 0.12f)); p.lineTo (P (0.72f, 0.12f)); p.lineTo (P (0.88f, 0.28f)); p.lineTo (P (0.88f, 0.88f));
            p.lineTo (P (0.12f, 0.88f)); p.closeSubPath();
            p.addRectangle (Rectangle<float> (P (0.3f, 0.12f), P (0.62f, 0.34f)));
            p.addRectangle (Rectangle<float> (P (0.28f, 0.56f), P (0.72f, 0.88f)));
            if (name == "saveas") { line (0.62f, 0.72f, 0.98f, 0.72f); line (0.8f, 0.54f, 0.8f, 0.9f); }
        }
        else if (name == "audio")   // altoparlante con onde
        {
            p.startNewSubPath (P (0.1f, 0.38f)); p.lineTo (P (0.28f, 0.38f)); p.lineTo (P (0.5f, 0.18f)); p.lineTo (P (0.5f, 0.82f));
            p.lineTo (P (0.28f, 0.62f)); p.lineTo (P (0.1f, 0.62f)); p.closeSubPath();
            p.addCentredArc (P (0.5f, 0.5f).x, P (0.5f, 0.5f).y, s * 0.2f, s * 0.2f, 0.0f, 0.75f, 2.4f, true);
            p.addCentredArc (P (0.5f, 0.5f).x, P (0.5f, 0.5f).y, s * 0.36f, s * 0.36f, 0.0f, 0.75f, 2.4f, true);
        }
        else if (name == "note")    // nota musicale
        {
            p.addEllipse (Rectangle<float> (P (0.16f, 0.62f), P (0.44f, 0.86f)));
            p.addEllipse (Rectangle<float> (P (0.56f, 0.52f), P (0.84f, 0.76f)));
            line (0.43f, 0.74f, 0.43f, 0.2f); line (0.83f, 0.64f, 0.83f, 0.1f);
            line (0.43f, 0.2f, 0.83f, 0.1f); line (0.43f, 0.32f, 0.83f, 0.22f);
        }
        else if (name == "crown")   // corona (master)
        {
            p.startNewSubPath (P (0.14f, 0.78f)); p.lineTo (P (0.1f, 0.3f)); p.lineTo (P (0.33f, 0.52f)); p.lineTo (P (0.5f, 0.2f));
            p.lineTo (P (0.67f, 0.52f)); p.lineTo (P (0.9f, 0.3f)); p.lineTo (P (0.86f, 0.78f)); p.closeSubPath();
        }
        else if (name == "wave")    // forma d'onda
        {
            p.startNewSubPath (P (0.05f, 0.5f));
            for (int i = 1; i <= 24; ++i)
            {
                const float t = (float) i / 24.0f, env = std::sin (t * MathConstants<float>::pi);
                p.lineTo (P (0.05f + 0.9f * t, 0.5f + 0.36f * env * std::sin (t * 30.0f)));
            }
        }
        else if (name == "bars")    // barre dello spettro
        {
            const float hs[] = { 0.35f, 0.6f, 0.85f, 0.5f, 0.7f };
            for (int i = 0; i < 5; ++i) line (0.18f + 0.16f * (float) i, 0.88f, 0.18f + 0.16f * (float) i, 0.88f - 0.7f * hs[i]);
        }
        else if (name == "curve")   // curva morbida
        {
            p.startNewSubPath (P (0.08f, 0.72f));
            p.cubicTo (P (0.35f, 0.72f), P (0.4f, 0.28f), P (0.62f, 0.3f));
            p.cubicTo (P (0.78f, 0.32f), P (0.82f, 0.5f), P (0.94f, 0.42f));
        }
        else if (name == "power")   // accensione
        {
            p.addCentredArc (P (0.5f, 0.55f).x, P (0.5f, 0.55f).y, s * 0.32f, s * 0.32f, 0.0f, 0.6f, MathConstants<float>::twoPi - 0.6f, true);
            line (0.5f, 0.12f, 0.5f, 0.5f);
        }
        else if (name == "chain")   // anelli di catena
        {
            p.addRoundedRectangle (Rectangle<float> (P (0.08f, 0.36f), P (0.58f, 0.64f)), s * 0.14f);
            p.addRoundedRectangle (Rectangle<float> (P (0.42f, 0.36f), P (0.92f, 0.64f)), s * 0.14f);
        }
        else if (name == "mic")     // microfono: capsula, archetto e asta
        {
            p.addRoundedRectangle (Rectangle<float> (P (0.36f, 0.08f), P (0.64f, 0.58f)), s * 0.14f);
            p.startNewSubPath (P (0.22f, 0.44f));
            p.cubicTo (P (0.22f, 0.82f), P (0.78f, 0.82f), P (0.78f, 0.44f));
            line (0.5f, 0.72f, 0.5f, 0.92f); line (0.34f, 0.92f, 0.66f, 0.92f);
        }
        else if (name == "plug")    // modulo plugin
        {
            p.addRectangle (Rectangle<float> (P (0.14f, 0.34f), P (0.86f, 0.86f)));
            line (0.36f, 0.1f, 0.36f, 0.34f); line (0.64f, 0.1f, 0.64f, 0.34f);
            line (0.3f, 0.6f, 0.7f, 0.6f);
        }
        else if (name == "preset")  // cursori
        {
            for (int k = 0; k < 3; ++k)
            {
                const float y = 0.22f + 0.28f * (float) k, kx = k == 1 ? 0.66f : (k == 0 ? 0.34f : 0.5f);
                line (0.1f, y, 0.9f, y);
                p.addEllipse (Rectangle<float> (s * 0.18f, s * 0.18f).withCentre (P (kx, y)));
            }
        }
        else if (name == "test")    // cuffie
        {
            p.addCentredArc (P (0.5f, 0.55f).x, P (0.5f, 0.55f).y, s * 0.38f, s * 0.38f, 0.0f, -1.75f, 1.75f, true);
            p.addRectangle (Rectangle<float> (P (0.08f, 0.52f), P (0.28f, 0.88f)));
            p.addRectangle (Rectangle<float> (P (0.72f, 0.52f), P (0.92f, 0.88f)));
        }
        else if (name == "zoom")
        {
            p.addEllipse (Rectangle<float> (P (0.1f, 0.1f), P (0.66f, 0.66f)));
            line (0.6f, 0.6f, 0.9f, 0.9f);
        }
        else if (name == "power")
        {
            p.addCentredArc (P (0.5f, 0.55f).x, P (0.5f, 0.55f).y, s * 0.34f, s * 0.34f, 0.0f, 0.6f, MathConstants<float>::twoPi - 0.6f, true);
            line (0.5f, 0.1f, 0.5f, 0.5f);
        }
        else if (name == "muted")   // altoparlante barrato
        {
            p.startNewSubPath (P (0.1f, 0.38f)); p.lineTo (P (0.28f, 0.38f)); p.lineTo (P (0.5f, 0.18f)); p.lineTo (P (0.5f, 0.82f));
            p.lineTo (P (0.28f, 0.62f)); p.lineTo (P (0.1f, 0.62f)); p.closeSubPath();
            line (0.66f, 0.37f, 0.92f, 0.63f); line (0.92f, 0.37f, 0.66f, 0.63f);
        }
        else if (name == "pause")   { line (0.36f, 0.22f, 0.36f, 0.78f); line (0.64f, 0.22f, 0.64f, 0.78f); }
        else if (name == "warning") // triangolo con punto esclamativo
        {
            p.startNewSubPath (P (0.5f, 0.12f)); p.lineTo (P (0.93f, 0.86f)); p.lineTo (P (0.07f, 0.86f)); p.closeSubPath();
            line (0.5f, 0.4f, 0.5f, 0.6f); line (0.5f, 0.73f, 0.5f, 0.735f);
        }
        else if (name == "chev-right") { p.startNewSubPath (P (0.38f, 0.2f)); p.lineTo (P (0.68f, 0.5f)); p.lineTo (P (0.38f, 0.8f)); }
        else if (name == "chev-down")  { p.startNewSubPath (P (0.2f, 0.36f)); p.lineTo (P (0.5f, 0.66f)); p.lineTo (P (0.8f, 0.36f)); }
        // icone aggiunte per ESTRATTORE STRUMENTALE (il resto del file e' quello di BACKQUALIZER)
        else if (name == "play")
        {
            p.startNewSubPath (P (0.28f, 0.14f)); p.lineTo (P (0.84f, 0.5f)); p.lineTo (P (0.28f, 0.86f)); p.closeSubPath();
            fill = true;
        }
        else if (name == "stop-bars")   // pausa piena, per il pulsante grande
        {
            p.addRoundedRectangle (Rectangle<float> (P (0.22f, 0.16f), P (0.42f, 0.84f)), s * 0.05f);
            p.addRoundedRectangle (Rectangle<float> (P (0.58f, 0.16f), P (0.78f, 0.84f)), s * 0.05f);
            fill = true;
        }
        else if (name == "more")        // tre punti
        {
            for (float x : { 0.18f, 0.5f, 0.82f }) p.addEllipse (Rectangle<float> (s * 0.16f, s * 0.16f).withCentre (P (x, 0.5f)));
            fill = true;
        }
        else if (name == "retry")       // freccia circolare
        {
            p.addCentredArc (P (0.5f, 0.52f).x, P (0.5f, 0.52f).y, s * 0.34f, s * 0.34f, 0.0f, 0.9f, 5.9f, true);
            line (0.80f, 0.10f, 0.78f, 0.34f); line (0.78f, 0.34f, 0.55f, 0.32f);
        }
        else if (name == "check")       { p.startNewSubPath (P (0.16f, 0.54f)); p.lineTo (P (0.40f, 0.78f)); p.lineTo (P (0.86f, 0.24f)); }
        else if (name == "clock")
        {
            p.addEllipse (Rectangle<float> (P (0.12f, 0.12f), P (0.88f, 0.88f)));
            line (0.5f, 0.28f, 0.5f, 0.52f); line (0.5f, 0.52f, 0.66f, 0.62f);
        }
        else if (name == "download")
        {
            line (0.5f, 0.12f, 0.5f, 0.62f); line (0.28f, 0.42f, 0.5f, 0.64f); line (0.72f, 0.42f, 0.5f, 0.64f);
            line (0.14f, 0.68f, 0.14f, 0.86f); line (0.14f, 0.86f, 0.86f, 0.86f); line (0.86f, 0.86f, 0.86f, 0.68f);
        }
        else if (name == "dot")        { p.addEllipse (r.reduced (s * 0.3f)); fill = true; }

        g.setColour (c);
        if (fill) g.fillPath (p);
        else      g.strokePath (p, PathStrokeType (lw, PathStrokeType::curved, PathStrokeType::rounded));
    }
}

class StudioLookAndFeel : public juce::LookAndFeel_V4
{
public:
    StudioLookAndFeel()
        : LookAndFeel_V4 (juce::LookAndFeel_V4::ColourScheme (
              Palette::background, Palette::panel, Palette::panelLight, Palette::outline,
              Palette::text, Palette::accent, juce::Colours::white, Palette::accent, Palette::text))
    {
        setDefaultSansSerifTypefaceName ("Segoe UI");   // stesso carattere degli effetti
        setColour (juce::TextButton::buttonColourId, Palette::panelLight);
        setColour (juce::TextButton::buttonOnColourId, Palette::accent);
        setColour (juce::TextButton::textColourOffId, Palette::text);
        setColour (juce::ComboBox::backgroundColourId, Palette::background);
        setColour (juce::ComboBox::outlineColourId, Palette::outline);
        setColour (juce::ComboBox::arrowColourId, Palette::textDim);
        setColour (juce::Slider::trackColourId, Palette::textDim);
        setColour (juce::Slider::backgroundColourId, juce::Colour (0xff050304));
        setColour (juce::Slider::thumbColourId, juce::Colour (0xfffff3ec));
        setColour (juce::Slider::rotarySliderFillColourId, Palette::text);
        setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff050304));
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxTextColourId, Palette::text);
        setColour (juce::Label::textColourId, Palette::text);
        setColour (juce::PopupMenu::backgroundColourId, Palette::panel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Palette::fireOrange);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);
        setColour (juce::PopupMenu::textColourId, Palette::text);
        setColour (juce::ScrollBar::thumbColourId, Palette::outline.brighter (0.5f));
        setColour (juce::ResizableWindow::backgroundColourId, Palette::background);
        setColour (juce::TooltipWindow::backgroundColourId, Palette::panelLight);
        setColour (juce::TooltipWindow::textColourId, Palette::text);
        setColour (juce::TooltipWindow::outlineColourId, Palette::outline.brighter (0.6f));
        setColour (juce::ListBox::backgroundColourId, Palette::panel);
        setColour (juce::TableHeaderComponent::backgroundColourId, Palette::panelLight);
        setColour (juce::TableHeaderComponent::textColourId, Palette::text);
        setColour (juce::TableHeaderComponent::outlineColourId, Palette::outline);
        setColour (juce::ProgressBar::foregroundColourId, Palette::text);
        setColour (juce::AlertWindow::backgroundColourId, Palette::panel);
        setColour (juce::AlertWindow::outlineColourId, Palette::outline.brighter (0.6f));
        setColour (juce::TextEditor::backgroundColourId, Palette::background);
        setColour (juce::TextEditor::outlineColourId, Palette::outline);
        setColour (juce::TextEditor::focusedOutlineColourId, Palette::text);
        setColour (juce::ToggleButton::tickColourId, Palette::text);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override
    {
        return juce::Font (juce::FontOptions (juce::jmin (14.0f, (float) buttonHeight * 0.6f)));
    }

    juce::Font getPopupMenuFont() override { return juce::Font (juce::FontOptions (14.0f)); }
    juce::Font getComboBoxFont (juce::ComboBox& b) override { return juce::Font (juce::FontOptions (juce::jmin (13.0f, (float) b.getHeight() * 0.62f))); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }

    juce::TextLayout layoutTooltipText (const juce::String& text, juce::Colour colour)   // alloca: niente noexcept
    {
        juce::AttributedString s;
        s.setJustification (juce::Justification::centredLeft);
        s.append (text, juce::Font (juce::FontOptions (14.0f)), colour);
        juce::TextLayout tl;
        tl.createLayoutWithBalancedLineLengths (s, 420.0f);
        return tl;
    }

    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos, juce::Rectangle<int> parentArea) override
    {
        const auto tl = layoutTooltipText (tipText, juce::Colours::black);
        const int w = (int) (tl.getWidth() + 20.0f), h = (int) (tl.getHeight() + 14.0f);
        return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                     screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
                   .constrainedWithin (parentArea);
    }

    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        auto r = juce::Rectangle<float> ((float) width, (float) height);
        g.setGradientFill (juce::ColourGradient (Palette::panelLight.brighter (0.1f), 0.0f, 0.0f, Palette::panel, 0.0f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Palette::fireOrange.withAlpha (0.85f));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.2f);
        layoutTooltipText (text, Palette::text).draw (g, r.reduced (10.0f, 7.0f));
    }

    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardHeight, int& w, int& h) override
    {
        LookAndFeel_V4::getIdealPopupMenuItemSize (text, isSeparator, standardHeight, w, h);
        if (! isSeparator) h = juce::jmax (h, 28);
    }

    static void drawFocusRing (juce::Graphics& g, juce::Rectangle<float> r, float /*radius*/)
    {
        g.setColour (Palette::focus.withAlpha (0.85f));
        g.drawRoundedRectangle (r.reduced (1.0f), 6.0f, 2.0f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool) override
    {
        const float h = (float) b.getHeight();
        const float box = juce::jmin (18.0f, h - 6.0f);
        auto tick = juce::Rectangle<float> (4.0f, (h - box) * 0.5f, box, box);
        const bool on = b.getToggleState();
        if (on) { g.setGradientFill (Palette::fireGradient (tick, true)); g.fillRoundedRectangle (tick, 4.0f); }
        else    { g.setColour (juce::Colour (0xff0d0a0b)); g.fillRoundedRectangle (tick, 4.0f); }
        g.setColour (on ? b.findColour (juce::ToggleButton::tickColourId).brighter (0.2f)
                        : (highlighted ? Palette::textDim : Palette::outline.brighter (0.4f)));
        g.drawRoundedRectangle (tick, 4.0f, 1.5f);
        if (on)
        {
            juce::Path p;
            p.startNewSubPath (tick.getX() + box * 0.24f, tick.getCentreY());
            p.lineTo (tick.getX() + box * 0.43f, tick.getBottom() - box * 0.27f);
            p.lineTo (tick.getRight() - box * 0.22f, tick.getY() + box * 0.27f);
            g.setColour (juce::Colour (0xff120d0e));
            g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (b.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.45f));
        g.setFont (juce::FontOptions (juce::jmin (15.0f, h * 0.6f)));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) tick.getRight() + 8).withTrimmedRight (2),
                          juce::Justification::centredLeft, 2, 0.8f);
        if (b.hasKeyboardFocus (false))
            drawFocusRing (g, b.getLocalBounds().toFloat(), 5.0f);
    }

    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height, bool vertical,
                        int thumbStart, int thumbSize, bool over, bool down) override
    {
        auto thumb = vertical ? juce::Rectangle<float> ((float) x, (float) (y + thumbStart), (float) width, (float) thumbSize)
                              : juce::Rectangle<float> ((float) (x + thumbStart), (float) y, (float) thumbSize, (float) height);
        thumb = thumb.reduced (vertical ? 3.0f : 1.0f, vertical ? 1.0f : 3.0f);
        g.setColour (over || down ? Palette::fireOrange.withAlpha (0.8f) : Palette::outline.brighter (0.6f));
        g.fillRoundedRectangle (thumb, juce::jmin (thumb.getWidth(), thumb.getHeight()) * 0.5f);
    }

    //==============================================================================
    // barra del titolo della finestra principale (disegnata da noi): logo, nome, progetto con menu, pulsanti a destra
    struct TitleBarButton : juce::Button
    {
        explicit TitleBarButton (int t) : juce::Button (t == 4 ? "Chiudi" : t == 2 ? "Massimizza" : "Riduci a icona"), type (t) {}
        int type;   // 1 = riduci, 2 = massimizza, 4 = chiudi (come DocumentWindow::TitleBarButtons)
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (3.0f, 4.0f);
            if (type == 4 && (over || down))   // a riposo e' neutro come gli altri due: rosso solo al passaggio
            {
                g.setColour (down ? Palette::fireRed.darker (0.2f) : Palette::fireRed);
                g.fillRoundedRectangle (r, 7.0f);
            }
            else if (over || down)
            {
                g.setColour (juce::Colours::white.withAlpha (down ? 0.14f : 0.08f));
                g.fillRoundedRectangle (r, 7.0f);
            }
            const auto c = r.getCentre();
            g.setColour (juce::Colours::white.withAlpha (over ? 1.0f : 0.78f));
            if (type == 1) g.fillRect (juce::Rectangle<float> (12.0f, 1.4f).withCentre (c));
            else if (type == 2)
            {
                auto* tlw = dynamic_cast<juce::ResizableWindow*> (getTopLevelComponent());
                if (tlw != nullptr && (tlw->isFullScreen() || tlw->isKioskMode() || (bool) tlw->getProperties()["bq.maximised"]))
                {
                    g.drawRect (juce::Rectangle<float> (9.0f, 9.0f).withCentre (c.translated (-1.5f, 1.5f)), 1.3f);
                    g.drawLine (c.x - 3.0f + 1.5f, c.y - 6.0f + 1.5f, c.x + 6.0f - 1.5f + 1.5f, c.y - 6.0f + 1.5f, 1.3f);
                    g.drawLine (c.x + 4.5f + 1.5f, c.y - 6.0f + 1.5f, c.x + 4.5f + 1.5f, c.y + 3.0f - 1.5f + 1.5f, 1.3f);
                }
                else g.drawRect (juce::Rectangle<float> (11.0f, 11.0f).withCentre (c), 1.3f);
            }
            else
            {
                g.drawLine (c.x - 5.5f, c.y - 5.5f, c.x + 5.5f, c.y + 5.5f, 1.6f);
                g.drawLine (c.x + 5.5f, c.y - 5.5f, c.x - 5.5f, c.y + 5.5f, 1.6f);
            }
        }
    };
    juce::Button* createDocumentWindowButton (int buttonType) override
    {
        auto* b = new TitleBarButton (buttonType);
        b->setTooltip (b->getName());
        return b;
    }
    void positionDocumentWindowButtons (juce::DocumentWindow&, int titleBarX, int titleBarY, int titleBarW, int titleBarH,
                                        juce::Button* minimiseButton, juce::Button* maximiseButton, juce::Button* closeButton, bool) override
    {
        int x = titleBarX + titleBarW - 4;
        for (auto* b : { closeButton, maximiseButton, minimiseButton })
            if (b != nullptr) { x -= 46; b->setBounds (x, titleBarY, 46, titleBarH); x -= 2; }
    }
    void drawDocumentWindowTitleBar (juce::DocumentWindow& w, juce::Graphics& g, int width, int height,
                                     int, int, const juce::Image* icon, bool) override
    {
        const auto b = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff181516), 0.0f, 0.0f, juce::Colour (0xff0f0d0e), 0.0f, (float) height, false));
        g.fillRect (b);
        g.setGradientFill (juce::ColourGradient (Palette::violet.withAlpha (0.28f), (float) width * 0.8f, 0.0f, Palette::violet.withAlpha (0.0f), (float) width * 0.45f, (float) height * 2.0f, true));
        g.fillRect (b);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRect (b.withTop ((float) height - 1.0f));

        float x = 12.0f;
        static const juce::Image titleLogo = juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
        juce::ignoreUnused (icon);
        if (titleLogo.isValid())
        {
            g.setOpacity (1.0f);   // JUCE abbassa l'opacita' quando la finestra non e' attiva
            g.drawImage (titleLogo, juce::Rectangle<float> (x, ((float) height - 22.0f) * 0.5f, 22.0f, 22.0f), juce::RectanglePlacement::centred);
            x += 30.0f;
        }
        // nome finestra: "BACKQUALIZER  -  progetto *"
        const auto full = w.getName();
        const auto app = full.upToFirstOccurrenceOf ("  -  ", false, false);
        const auto proj = full.fromFirstOccurrenceOf ("  -  ", false, false);
        const juce::Font bold (juce::FontOptions (14.0f, juce::Font::bold)), reg (juce::FontOptions (14.0f));
        g.setFont (bold);
        g.setColour (Palette::text);
        const float aw = juce::GlyphArrangement::getStringWidth (bold, app);
        g.drawText (app, juce::Rectangle<float> (x, 0.0f, aw + 2.0f, (float) height), juce::Justification::centredLeft, false);
        x += aw + 8.0f;
        w.getProperties().remove ("bq.menuX0");
        if (proj.isNotEmpty())
        {
            g.setColour (Palette::fireOrange);
            g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ x + 2.0f, (float) height * 0.5f }));
            x += 12.0f;
            const float x0 = x - 4.0f;
            g.setFont (reg);
            g.setColour (Palette::text.withAlpha (0.92f));
            const float pw = juce::jmin ((float) width * 0.4f, juce::GlyphArrangement::getStringWidth (reg, proj) + 2.0f);
            g.drawText (proj, juce::Rectangle<float> (x, 0.0f, pw, (float) height), juce::Justification::centredLeft, true);
            x += pw + 6.0f;
            juce::Path chev;   // freccia: clic = menu del progetto
            chev.startNewSubPath (x, (float) height * 0.5f - 2.0f);
            chev.lineTo (x + 4.0f, (float) height * 0.5f + 2.0f);
            chev.lineTo (x + 8.0f, (float) height * 0.5f - 2.0f);
            g.setColour (Palette::fireOrange);
            g.strokePath (chev, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            w.getProperties().set ("bq.menuX0", (double) x0);
            w.getProperties().set ("bq.menuX1", (double) (x + 14.0f));
        }
    }
    void drawResizableWindowBorder (juce::Graphics& g, int w, int h, const juce::BorderSize<int>&, juce::ResizableWindow& win) override
    {
        if (win.isFullScreen()) return;
        g.setGradientFill (juce::ColourGradient (Palette::fireOrange.withAlpha (0.35f), 0.0f, 0.0f, Palette::violet.withAlpha (0.5f), (float) w, (float) h, false));
        g.drawRect (0, 0, w, h, 1);
    }

    /** Etichette della barra di stato: il testo diviso da "  |  " diventa una fila di voci ben spaziate. */
    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        if (! l.getProperties().contains ("bq.pills")) { LookAndFeel_V4::drawLabel (g, l); return; }
        // testo semplice con divisori sottili: niente riquadri dentro il riquadro della barra
        const juce::Font f (juce::FontOptions (12.5f));
        g.setFont (f);
        float x = 0.0f;
        const float h = (float) l.getHeight(), w = (float) l.getWidth();
        const auto col = l.findColour (juce::Label::textColourId);
        if (l.getProperties().contains ("bq.accent"))
        {
            Ui::drawIcon (g, "new", { 0.0f, (h - 13.0f) * 0.5f, 13.0f, 13.0f }, Palette::fireOrange);
            x = 20.0f;
        }
        else
        {
            g.setColour (Ui::hairline (0.12f));
            g.fillRect (juce::Rectangle<float> (0.0f, h * 0.5f - 7.0f, 1.0f, 14.0f));
            x = 14.0f;
        }
        for (auto part : juce::StringArray::fromTokens (l.getText(), "|", ""))
        {
            part = part.trim();
            if (part.isEmpty() || w - x < 30.0f) continue;
            const float pw = juce::jmin (w - x, juce::GlyphArrangement::getStringWidth (f, part) + 2.0f);
            g.setColour (col);
            g.drawText (part, juce::Rectangle<float> (x, 0.0f, pw, h), juce::Justification::centredLeft, true);
            x += pw + 18.0f;
        }
    }

    /** Riempimento dei controlli: superficie quasi piatta (sfumatura verticale appena accennata). */
    static void glossyFill (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour c, bool hover, bool down)
    {
        const auto base = down ? c.darker (0.12f) : (hover ? c.brighter (0.12f) : c);
        g.setGradientFill (juce::ColourGradient (base.brighter (0.05f), r.getX(), r.getY(), base.darker (0.10f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, radius);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                               bool highlighted, bool down) override
    {
        // un solo sistema: stessa altezza, stesso raggio, superfici piatte e bordo sottile.
        // Il colore pieno e' riservato a cio' che e' acceso; al passaggio il bordo diventa arancio.
        const auto style = Ui::styleOf (b);
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const float radius = juce::jmin (Ui::controlRadius, r.getHeight() * 0.34f);
        const bool on = b.getToggleState();
        const bool en = b.isEnabled();
        const bool hot = (highlighted || down) && en;
        const auto onCol = b.findColour (juce::TextButton::buttonOnColourId);

        if (style == "primary")
        {
            // azione principale: fuoco pieno, senza riflessi
            const float br = down ? -0.1f : (hot ? 0.18f : 0.0f);
            auto tone = [br] (juce::Colour c) { return br < 0.0f ? c.darker (-br) : c.brighter (br); };
            juce::ColourGradient fg (tone (juce::Colour (0xffdc1f3a)), r.getX(), r.getY(), tone (juce::Colour (0xffa8152b)), r.getRight(), r.getBottom(), false);
            g.setGradientFill (fg);
            g.fillRoundedRectangle (r, radius);
        }
        else if (style == "ghost" || style == "chainhead")
        {
            if (on) glossyFill (g, r, radius, bg, highlighted, down);
            else if (hot)
            {
                g.setColour (juce::Colours::white.withAlpha (down ? 0.13f : 0.075f));
                g.fillRoundedRectangle (r, style == "chainhead" ? 10.0f : radius);
            }
        }
        else if (style == "dashed" || style == "rail")
        {
            // posto libero ("aggiungi"): superficie appena accennata, si accende al passaggio
            const float rad = style == "rail" ? Ui::panelRadius : juce::jmin (10.0f, juce::jmax (radius, r.getHeight() * 0.12f));
            g.setColour (hot ? Palette::fireOrange.withAlpha (down ? 0.20f : 0.12f) : juce::Colours::white.withAlpha (0.028f));
            g.fillRoundedRectangle (r, rad);
            g.setColour (hot ? Palette::fireOrange.withAlpha (0.75f) : Ui::hairline (0.09f));
            g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
            if (style == "rail")
            {
                const auto disc = juce::Rectangle<float> (26.0f, 26.0f).withCentre (r.getCentre());
                g.setColour (hot ? Palette::fireOrange : Ui::controlFill().brighter (0.08f));
                g.fillEllipse (disc);
            }
        }
        else
        {
            auto base = on ? onCol : Ui::controlFill();
            if (style == "chip" && ! on) base = bg.interpolatedWith (Ui::controlFill(), 0.7f);
            if (! on && b.getProperties().contains ("bq.tint"))   // spento ma riconoscibile (M viola, S arancio)
                base = base.interpolatedWith (juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["bq.tint"]), 0.16f);
            if (! en) base = base.withMultipliedAlpha (0.6f);
            glossyFill (g, r, radius, base, hot, down);
            g.setColour (on ? onCol.brighter (0.5f) : (hot ? Palette::fireOrange.withAlpha (0.8f) : Ui::hairline (0.11f)));
            g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);
        }
        if (b.hasKeyboardFocus (false))
            drawFocusRing (g, r, radius);
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool down) override
    {
        const auto iconName = b.getProperties()["bq.icon"].toString();
        if (Ui::styleOf (b) == "chip")
        {
            // chip: punto colorato (se c'e') e testo allineato a sinistra, con "..." se non ci sta; la latenza a destra, attenuata
            auto area = b.getLocalBounds().toFloat().withTrimmedLeft (9.0f).withTrimmedRight (7.0f);
            if (b.getProperties().contains ("bq.dot"))
            {
                const auto dot = juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["bq.dot"]);
                const auto c = juce::Point<float> (area.getX() + 3.0f, area.getCentreY());
                const bool dotHover = (bool) b.getProperties()["bq.dotHover"];
                g.setColour (dot.withAlpha (dotHover ? 0.45f : 0.20f));   // al passaggio l'alone cresce: e' un interruttore
                g.fillEllipse (juce::Rectangle<float> (dotHover ? 16.0f : 11.0f, dotHover ? 16.0f : 11.0f).withCentre (c));
                g.setColour (dotHover ? dot.brighter (0.4f) : dot);
                g.fillEllipse (juce::Rectangle<float> (6.5f, 6.5f).withCentre (c));
                area.removeFromLeft (14.0f);
            }
            const juce::Font f (juce::FontOptions (juce::jmin (12.5f, (float) b.getHeight() * 0.62f)));
            const auto col = b.findColour (juce::TextButton::textColourOffId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.7f);
            g.setFont (f);
            const auto full = b.getButtonText();
            const auto lat = full.fromLastOccurrenceOf ("   ", false, false);
            if (lat.isNotEmpty() && lat.length() < full.length())
            {
                const float lw = juce::GlyphArrangement::getStringWidth (f, lat) + 2.0f;
                g.setColour (col.withMultipliedAlpha (0.65f));
                g.drawText (lat, area.removeFromRight (lw), juce::Justification::centredRight, false);
                area.removeFromRight (4.0f);
                g.setColour (col);
                g.drawText (full.upToLastOccurrenceOf ("   ", false, false), area, juce::Justification::centredLeft, true);
                return;
            }
            g.setColour (col);
            g.drawText (full, area, juce::Justification::centredLeft, true);
            return;
        }
        if (Ui::styleOf (b) == "chainhead")
        {
            // titolo della catena: icona nel suo tassello, "CATENA" piccolo sopra il nome della traccia
            const bool master = (bool) b.getProperties()["bq.master"];
            const auto tint = master ? Palette::violet.brighter (0.25f) : Palette::fireOrange;
            auto r = b.getLocalBounds().toFloat().reduced (8.0f, 0.0f);
            const auto tile = r.removeFromLeft (34.0f).withSizeKeepingCentre (34.0f, 34.0f);
            g.setColour (tint.withAlpha (0.14f));
            g.fillRoundedRectangle (tile, 9.0f);
            Ui::drawIcon (g, iconName, tile.reduced (8.0f), tint);
            r.removeFromLeft (10.0f);
            Ui::drawIcon (g, "chev-down", r.removeFromRight (13.0f), highlighted ? Palette::fireOrange : Palette::textDim);
            r.removeFromRight (4.0f);
            const auto name = b.getButtonText().fromFirstOccurrenceOf ("  -  ", false, false);
            auto two = r.withSizeKeepingCentre (r.getWidth(), 36.0f);
            g.setColour (Palette::textDim);
            g.setFont (juce::FontOptions (11.5f));
            g.drawText ("Catena effetti", two.removeFromTop (16.0f), juce::Justification::centredLeft, true);
            g.setColour (Palette::text);
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawText (name.isEmpty() ? juce::String ("-") : name, two, juce::Justification::centredLeft, true);
            return;
        }
        auto colour = b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                          .withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.65f);
        if (Ui::styleOf (b) == "rail" && (highlighted || down)) colour = juce::Colours::black;
        if (! b.getToggleState() && b.getProperties().contains ("bq.tint"))
            colour = colour.interpolatedWith (juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["bq.tint"]).brighter (0.5f), 0.55f);
        if (Ui::styleOf (b) == "ghost" && ! b.getToggleState() && ! highlighted && ! down)
            colour = colour.withMultipliedAlpha (0.92f);
        if ((highlighted || down) && b.getProperties().contains ("bq.hover"))   // colore al passaggio del mouse
            colour = juce::Colour ((juce::uint32) (juce::int64) b.getProperties()["bq.hover"]);
        if (iconName.isEmpty())
        {
            LookAndFeel_V4::drawButtonText (g, b, highlighted, down);
            return;
        }
        const auto font = getTextButtonFont (b, b.getHeight());
        const auto text = b.getButtonText();
        const float h = (float) b.getHeight();
        const float is = juce::jmin (18.0f, h * 0.52f);
        auto area = b.getLocalBounds().toFloat().reduced (8.0f, 0.0f);
        if (text.isEmpty())
        {
            const float is2 = juce::jmin (is, 14.0f + (Ui::styleOf (b) == "ghost" ? 3.0f : 0.0f));
            Ui::drawIcon (g, iconName, b.getLocalBounds().toFloat().withSizeKeepingCentre (is2, is2), colour);
            return;
        }
        const float tw = juce::jmin (area.getWidth() - is - 6.0f, juce::GlyphArrangement::getStringWidth (font, text) + 2.0f);
        const float x = b.getProperties().contains ("bq.left") ? 1.0f : area.getCentreX() - (is + 6.0f + tw) * 0.5f;
        Ui::drawIcon (g, iconName, { x, (h - is) * 0.5f, is, is }, colour);
        g.setFont (font);
        g.setColour (colour);
        g.drawText (text, juce::Rectangle<float> (x + is + 6.0f, 0.0f, tw, h), juce::Justification::centredLeft, true);
    }

    /** Cursore verticale basso: la corsa del fader coincide con l'altezza delle barre del meter accanto. */
    static constexpr int faderEnd = 8;
    int getSliderThumbRadius (juce::Slider& s) override
    {
        return s.getSliderStyle() == juce::Slider::LinearVertical ? faderEnd : LookAndFeel_V4::getSliderThumbRadius (s);
    }
    /** Pan delle colonne ("bq.pan" = larghezza della colonna del fader): manopola sopra il fader, valore sopra il meter. */
    juce::Slider::SliderLayout getSliderLayout (juce::Slider& s) override
    {
        if (! s.getProperties().contains ("bq.pan")) return LookAndFeel_V4::getSliderLayout (s);
        juce::Slider::SliderLayout l;
        auto b = s.getLocalBounds();
        l.sliderBounds = b.removeFromLeft ((int) s.getProperties()["bq.pan"]);
        b.removeFromLeft (4);
        l.textBoxBounds = b.withTop (b.getCentreY()).withHeight (17);
        return l;
    }
    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        const bool pan = s.getProperties().contains ("bq.pan");
        if (! pan && s.getSliderStyle() != juce::Slider::LinearVertical) return l;   // solo fader e pan delle colonne
        l->setFont (juce::FontOptions (13.0f));
        l->setBorderSize (juce::BorderSize<int> (0));
        l->setMinimumHorizontalScale (0.85f);
        if (pan) l->setJustificationType (juce::Justification::centredLeft);
        return l;
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float, const juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style == juce::Slider::LinearVertical)
        {
            // fader: scanalatura incassata, colonna di fuoco luminosa fino al cursore, cursore metallico con riga arancio
            auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
            auto track = bounds.withSizeKeepingCentre (6.0f, bounds.getHeight());
            g.setColour (juce::Colour (0xff050406));
            g.fillRoundedRectangle (track, 3.0f);
            g.setColour (Ui::hairline (0.12f));
            g.drawRoundedRectangle (track, 3.0f, 1.0f);
            const bool hot = s.isMouseOverOrDragging();
            auto fill = track.withTop (sliderPos).reduced (1.0f, 0.0f);
            if (fill.getHeight() > 0.5f)
            {
                g.setGradientFill (Palette::fireGradient (track, true));
                g.fillRoundedRectangle (fill, 2.0f);
                if (hot)   // alone solo mentre si usa
                {
                    g.setColour (Palette::fireOrange.withAlpha (0.22f));
                    g.fillRoundedRectangle (fill.expanded (3.0f, 0.0f), 4.0f);
                }
            }
            if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)   // marker 0 dB solo se lo 0 e' nel range
            {
                const auto zeroY = (float) s.getPositionOfValue (0.0);
                g.setColour (Palette::textDim.withAlpha (0.55f));
                g.fillRect (juce::Rectangle<float> (track.getX() - 9.0f, std::floor (zeroY), 6.0f, 1.0f));
                g.fillRect (juce::Rectangle<float> (track.getRight() + 3.0f, std::floor (zeroY), 6.0f, 1.0f));
            }
            auto thumb = juce::Rectangle<float> (28.0f, 13.0f).withCentre ({ track.getCentreX(), sliderPos });
            if (hot)
            {
                g.setColour (Palette::fireOrange.withAlpha (0.25f));
                g.fillRoundedRectangle (thumb.expanded (4.0f, 3.0f), 6.0f);
            }
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffefeeee), thumb.getX(), thumb.getY(), juce::Colour (0xffa6a3a3), thumb.getX(), thumb.getBottom(), false));
            g.fillRoundedRectangle (thumb, 3.0f);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.drawRoundedRectangle (thumb, 3.0f, 1.0f);
            g.setColour (hot ? Palette::fireYellow : Palette::fireOrange);
            g.fillRect (thumb.withSizeKeepingCentre (thumb.getWidth() - 6.0f, 2.0f));
            if (s.hasKeyboardFocus (false))
            {
                g.setColour (Palette::focus);
                g.drawRoundedRectangle (thumb.expanded (3.0f), 4.0f, 2.0f);
            }
            return;
        }
        if (style != juce::Slider::LinearHorizontal)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, 0, 0, style, s);
            return;
        }

        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
        auto track = bounds.withSizeKeepingCentre (bounds.getWidth(), 4.0f);
        g.setColour (juce::Colour (0xff050304));
        g.fillRoundedRectangle (track, 2.0f);
        g.setColour (Palette::outline);
        g.drawRoundedRectangle (track, 2.0f, 1.0f);

        auto filled = track.withRight (sliderPos);
        g.setGradientFill (juce::ColourGradient (Palette::fireRed, track.getX(), 0.0f, Palette::fireOrange, track.getRight(), 0.0f, false));
        g.fillRoundedRectangle (filled, 2.0f);

        // marker 0 dB, solo se lo 0 e' dentro il range
        if (s.getMinimum() < 0.0 && s.getMaximum() > 0.0)
        {
            auto zeroX = (float) s.getPositionOfValue (0.0);
            g.setColour (Palette::textDim.withAlpha (0.6f));
            g.drawVerticalLine ((int) zeroX, track.getY() - 4.0f, track.getBottom() + 4.0f);
        }

        auto thumb = juce::Rectangle<float> (8.0f, 16.0f).withCentre ({ sliderPos, track.getCentreY() });
        g.setColour (Palette::text);
        g.fillRoundedRectangle (thumb, 2.5f);
        if (s.hasKeyboardFocus (false))
        {
            g.setColour (Palette::focus);
            g.drawRect (thumb.expanded (3.0f), 2.0f);
        }
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        // manopola come negli effetti: corpo scuro con riflesso, arco di fuoco luminoso, punto indicatore
        auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (3.0f);
        auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        auto centre = bounds.getCentre();
        auto angle = startAngle + pos * (endAngle - startAngle);
        auto midAngle = (startAngle + endAngle) * 0.5f;
        const bool hot = slider.isMouseOverOrDragging();
        const float lw = 3.5f;
        auto arcR = radius - lw * 0.5f;

        juce::Path bg;
        bg.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.strokePath (bg, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path val;
        val.addCentredArc (centre.x, centre.y, arcR, arcR, 0.0f, juce::jmin (midAngle, angle), juce::jmax (midAngle, angle), true);
        if (hot)
        {
            g.setColour (Palette::fireOrange.withAlpha (0.35f));
            g.strokePath (val, juce::PathStrokeType (lw + 4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setGradientFill (juce::ColourGradient (Palette::fireYellow, centre.x, centre.y - radius, Palette::fireRed, centre.x, centre.y + radius, false));
        g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        auto knobR = radius - lw - 3.0f;
        auto kb = juce::Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (centre);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff353434), kb.getX(), kb.getY(), juce::Colour (0xff131212), kb.getRight(), kb.getBottom(), false));
        g.fillEllipse (kb);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawEllipse (kb.reduced (0.5f), 1.0f);

        juce::Point<float> tip (centre.x + knobR * 0.62f * std::sin (angle), centre.y - knobR * 0.62f * std::cos (angle));
        g.setColour (Palette::fireYellow.withAlpha (0.35f));
        g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (tip));
        g.setColour (hot ? juce::Colours::white : Palette::fireYellow);
        g.fillEllipse (juce::Rectangle<float> (3.6f, 3.6f).withCentre (tip));
        if (slider.hasKeyboardFocus (false))
        {
            g.setColour (Palette::focus);
            g.drawEllipse (juce::Rectangle<float> (radius * 2.0f + 2.0f, radius * 2.0f + 2.0f).withCentre (centre), 2.0f);
        }
    }

    // testo dei menu a tendina: se non ci sta finisce con "..." invece di venire schiacciato
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (3, 1, juce::jmax (1, box.getWidth() - 26), box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setMinimumHorizontalScale (1.0f);
    }

    void drawComboBoxTextWhenNothingSelected (juce::Graphics& g, juce::ComboBox& box, juce::Label& label) override
    {
        g.setColour (Palette::textDim.withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.65f));
        g.setFont (label.getFont());
        g.drawText (box.getTextWhenNothingSelected(), label.getBounds().withTrimmedLeft (5), juce::Justification::centredLeft, true);
    }

    void drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
        const bool hot = box.isMouseOver (true) && box.isEnabled();
        const float rad = juce::jmin (Ui::controlRadius, r.getHeight() * 0.34f);
        glossyFill (g, r, rad, juce::Colour (0xff161414).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.6f), hot, false);
        g.setColour (hot ? Palette::fireOrange.withAlpha (0.8f) : Ui::hairline (0.11f));
        g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.0f);
        if (box.hasKeyboardFocus (true))
            drawFocusRing (g, r, 6.0f);

        // freccia a V arancio
        juce::Path arrow;
        auto ax = (float) width - 13.0f, ay = (float) height * 0.5f;
        arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
        arrow.lineTo (ax, ay + 2.5f);
        arrow.lineTo (ax + 4.0f, ay - 2.0f);
        g.setColour (hot ? Palette::fireYellow : Palette::fireOrange.withAlpha (0.85f));
        g.strokePath (arrow, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawProgressBar (juce::Graphics& g, juce::ProgressBar&, int width, int height, double progress, const juce::String& text) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) width, (float) height);
        g.setColour (juce::Colour (0xff050304));
        g.fillRect (r);
        if (progress >= 0.0 && progress <= 1.0)
        {
            g.setGradientFill (Palette::fireGradient (r, false));
            g.fillRect (r.withWidth (r.getWidth() * (float) progress));
        }
        g.setColour (Palette::text);
        g.drawText (text, r, juce::Justification::centred);
    }
};
