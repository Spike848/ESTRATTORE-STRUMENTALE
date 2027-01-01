#pragma once
#include <JuceHeader.h>
#include "LookAndFeel.h"

// Parti disegnate di BACKQUALIZER (MainComponent.h/.cpp): fondo, gocce al clic e all'apertura, voci della barra di stato.

namespace Backdrop
{
inline juce::Image render (int width, int height, float px, int toolbarHeight, int statusBarHeight)
{
    using namespace juce;
    Image backdrop;
    const int W = jmax (1, roundToInt ((float) width * px)), H = jmax (1, roundToInt ((float) height * px));
    backdrop = Image (Image::RGB, W, H, true);
    Graphics g (backdrop);
    g.addTransform (AffineTransform::scale (px));
    const float w = (float) width, h = (float) height;
    g.setGradientFill (ColourGradient (Colour (0xff120e0e), 0.0f, 0.0f, Colour (0xff080606), 0.0f, h, false));
    g.fillAll();
    g.setGradientFill (ColourGradient (Palette::violet.withAlpha (0.22f), w * 0.85f, 0.0f, Palette::violet.withAlpha (0.0f), w * 0.4f, h * 0.5f, true));
    g.fillAll();
    g.setGradientFill (ColourGradient (Palette::fireOrange.withAlpha (0.10f), w * 0.15f, h, Palette::fireOrange.withAlpha (0.0f), w * 0.55f, h * 0.4f, true));
    g.fillAll();

    // onde di seta: curve morbide (campionate fitte, nessuno spigolo) fatte di tanti fili paralleli, con alone
    struct Wave { float y0, y1, amp, freq, phase, spread; Colour a, b; float alpha; };
    const Wave waves[] = {
        { 0.92f, 0.30f, 0.07f, 0.9f, 0.10f, 0.110f, Palette::fireOrange, Palette::violet, 1.00f },
        { 1.02f, 0.52f, 0.06f, 0.8f, 0.35f, 0.035f, Palette::fireRed,    Palette::violet, 0.55f },
        { 0.70f, 0.08f, 0.08f, 0.7f, 0.60f, 0.080f, Palette::violet,     Palette::fireOrange, 0.55f },
        { 1.10f, 0.78f, 0.05f, 1.1f, 0.85f, 0.030f, Palette::violet,     Palette::violet.brighter (0.4f), 0.50f },
    };
    auto smooth = [] (float t) { return t * t * (3.0f - 2.0f * t); };
    for (auto& wv : waves)
    {
        auto curve = [&] (float off)
        {
            Path p;
            for (int i = 0; i <= 160; ++i)
            {
                const float t = (float) i / 160.0f;
                const float y = wv.y0 + (wv.y1 - wv.y0) * smooth (t) + wv.amp * std::sin (MathConstants<float>::twoPi * (wv.freq * t + wv.phase))
                                + off * (0.6f + 0.4f * std::sin (MathConstants<float>::twoPi * (t * 0.8f + wv.phase)));
                const Point<float> pt (-0.05f * w + t * 1.1f * w, y * h);
                if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            return p;
        };
        auto grad = [&] (float al)
        {
            ColourGradient cg (wv.a.withAlpha (0.0f), 0.0f, 0.0f, wv.b.withAlpha (0.0f), w, 0.0f, false);
            cg.addColour (0.18, wv.a.withAlpha (al));
            cg.addColour (0.55, wv.a.interpolatedWith (wv.b, 0.5f).withAlpha (al));
            cg.addColour (0.85, wv.b.withAlpha (al));
            return cg;
        };
        // velo sotto la curva
        {
            Path fillP (curve (0.0f));
            fillP.lineTo (1.05f * w, h * 1.1f);
            fillP.lineTo (-0.05f * w, h * 1.1f);
            fillP.closeSubPath();
            g.setGradientFill (ColourGradient (wv.a.withAlpha (0.045f * wv.alpha), 0.0f, wv.y1 * h, wv.b.withAlpha (0.0f), 0.0f, h, false));
            g.fillPath (fillP);
        }
        const auto main = curve (0.0f);
        for (int k = 3; k >= 1; --k)   // alone
        {
            g.setGradientFill (grad (wv.alpha * 0.09f / (float) k));
            g.strokePath (main, PathStrokeType (6.0f + 10.0f * (float) k, PathStrokeType::curved, PathStrokeType::rounded));
        }
        {
            // nastro tra il filo principale e quello piu' lontano: superficie di seta sfumata
            Path ribbon (curve (0.0f));
            Path far = curve (wv.spread);
            for (int i = 160; i >= 0; --i)
            {
                const float t = (float) i / 160.0f;
                const float y = wv.y0 + (wv.y1 - wv.y0) * smooth (t) + wv.amp * std::sin (MathConstants<float>::twoPi * (wv.freq * t + wv.phase))
                                + wv.spread * (0.6f + 0.4f * std::sin (MathConstants<float>::twoPi * (t * 0.8f + wv.phase)));
                ribbon.lineTo (-0.05f * w + t * 1.1f * w, y * h);
            }
            ribbon.closeSubPath();
            g.setGradientFill (grad (wv.alpha * 0.07f));
            g.fillPath (ribbon);
        }
        for (int k = 0; k < 14; ++k)   // fili di seta
        {
            g.setGradientFill (grad (wv.alpha * (k == 0 ? 1.0f : 0.26f / std::sqrt ((float) k))));
            g.strokePath (curve (wv.spread * (float) k / 13.0f), PathStrokeType (k == 0 ? 1.8f : 0.9f));
        }
    }
    // scintille lungo l'onda principale (pulviscolo luminoso)
    {
        Random rng (7);
        const auto& wv = waves[0];
        for (int i = 0; i < 260; ++i)
        {
            const float t = 0.15f + 0.6f * rng.nextFloat();
            const float y = wv.y0 + (wv.y1 - wv.y0) * smooth (t) + wv.amp * std::sin (MathConstants<float>::twoPi * (wv.freq * t + wv.phase));
            const float spread = (rng.nextFloat() - 0.3f) * 0.12f * (1.0f - std::abs (t - 0.4f));
            const Point<float> pt (-0.05f * w + t * 1.1f * w, (y + spread) * h);
            const float sz = 0.8f + 1.8f * rng.nextFloat() * rng.nextFloat();
            g.setColour (Palette::fireOrange.interpolatedWith (Palette::fireYellow, rng.nextFloat()).withAlpha (0.25f + 0.6f * rng.nextFloat()));
            g.fillEllipse (Rectangle<float> (sz, sz).withCentre (pt));
        }
    }
    // vignettatura ai bordi
    g.setGradientFill (ColourGradient (Colours::transparentBlack, w * 0.5f, h * 0.45f, Colours::black.withAlpha (0.55f), 0.0f, h * 1.1f, true));
    g.fillAll();
    // bordi della finestra: luce arancio a sinistra, viola a destra
    g.setGradientFill (ColourGradient (Palette::fireOrange.withAlpha (0.14f), 0.0f, h * 0.6f, Palette::fireOrange.withAlpha (0.0f), w * 0.12f, h * 0.6f, false));
    g.fillRect (0.0f, 0.0f, w * 0.12f, h);
    g.setGradientFill (ColourGradient (Palette::violet.withAlpha (0.14f), w, h * 0.4f, Palette::violet.withAlpha (0.0f), w * 0.88f, h * 0.4f, false));
    g.fillRect (w * 0.88f, 0.0f, w * 0.12f, h);
    {
        ColourGradient eg (Palette::fireOrange.withAlpha (0.38f), 0.0f, 0.0f, Palette::violet.withAlpha (0.42f), w, 0.0f, false);
        g.setGradientFill (eg);
        g.drawRoundedRectangle (Rectangle<float> (0.5f, 0.5f, w - 1.0f, h - 1.0f), 10.0f, 1.0f);
    }
    // barra in alto e barra di stato: fasce scure piene con una linea sottile, come parte della finestra
    const auto bar = Colour (0xff0d0c0c);
    g.setColour (bar.withAlpha (0.80f));
    g.fillRect (1.0f, 1.0f, w - 2.0f, (float) toolbarHeight - 1.0f);
    g.fillRect (1.0f, h - (float) statusBarHeight, w - 2.0f, (float) statusBarHeight - 1.0f);
    g.setColour (Ui::hairline (0.08f));
    g.fillRect (1.0f, (float) toolbarHeight - 1.0f, w - 2.0f, 1.0f);
    g.fillRect (1.0f, h - (float) statusBarHeight, w - 2.0f, 1.0f);
    return backdrop;
}
}

//==============================================================================
/** Strato sopra tutta l'app (non prende i clic): scintille e onde d'urto quando si clicca o si trascina,
    animazione d'apertura (dissolvenza dal nero e lama di luce). Lavora a 60 fps solo mentre c'e' qualcosa da animare. */
class SparkOverlay : public juce::Component, private juce::Timer
{
public:
    SparkOverlay() { setInterceptsMouseClicks (false, false); setAlwaysOnTop (true); }

    void startIntro() { introT = 0.0f; introOn = true; wake(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! isShowing()) return;
        const auto p = e.getEventRelativeTo (this).position;
        const bool big = dynamic_cast<juce::Button*> (e.eventComponent) != nullptr || dynamic_cast<juce::Slider*> (e.eventComponent) != nullptr
                         || dynamic_cast<juce::ComboBox*> (e.eventComponent) != nullptr;
        burst (p, big ? 16 : 6, big ? 150.0f : 90.0f);
        rings.push_back ({ p, 0.0f, big ? 0.45f : 0.3f, big ? 34.0f : 20.0f });
        wake();
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! isShowing() || dynamic_cast<juce::Slider*> (e.eventComponent) == nullptr) return;
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (now - lastDrag < 35.0) return;
        lastDrag = now;
        burst (e.getEventRelativeTo (this).position, 3, 70.0f);
        wake();
    }

    void paint (juce::Graphics& g) override
    {
        for (auto& r : rings)
        {
            const float u = r.t / r.life, rad = 4.0f + r.maxR * (1.0f - (1.0f - u) * (1.0f - u));
            g.setColour (Palette::fireYellow.withAlpha (0.7f * (1.0f - u)));
            g.drawEllipse (juce::Rectangle<float> (rad * 2.0f, rad * 2.0f).withCentre (r.p), 2.0f * (1.0f - u) + 0.6f);
        }
        for (auto& s : sparks)   // gocce: tonde, tirate dalla velocita', che si assottigliano
        {
            const float u = s.t / s.life, a = 1.0f - u;
            const auto tail = s.p - s.v * 0.035f;
            g.setColour (Palette::fireOrange.withAlpha (0.55f * a));
            g.drawLine ({ tail, s.p }, 2.2f * a + 0.4f);
            g.setColour (Palette::fireYellow.withAlpha (0.25f * a));
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (s.p));
            g.setColour (juce::Colour (0xfffff3ec).withAlpha (a));
            g.fillEllipse (juce::Rectangle<float> (2.4f, 2.4f).withCentre (s.p));
        }
        if (introOn)
        {
            const auto b = getLocalBounds().toFloat();
            // dissolvenza dal nero nei primi 0,5 s
            if (introT < 0.5f) { g.setColour (juce::Colours::black.withAlpha (1.0f - introT / 0.5f)); g.fillRect (b); }
            // lama di luce diagonale che attraversa tutto
            const float u = juce::jlimit (0.0f, 1.0f, (introT - 0.15f) / 1.0f);
            if (u > 0.0f && u < 1.0f)
            {
                const float x = -b.getWidth() * 0.3f + u * b.getWidth() * 1.6f, w = b.getWidth() * 0.18f;
                juce::ColourGradient lg (juce::Colours::transparentWhite, x - w, 0.0f, juce::Colours::transparentWhite, x + w, 0.0f, false);
                lg.addColour (0.5, juce::Colour (0xfff8a7b4).withAlpha (0.16f * std::sin (u * juce::MathConstants<float>::pi)));
                g.setGradientFill (lg);
                juce::Path p;
                p.addQuadrilateral (x - w, 0.0f, x + w, 0.0f, x + w - b.getHeight() * 0.35f, b.getHeight(), x - w - b.getHeight() * 0.35f, b.getHeight());
                g.fillPath (p);
            }
        }
    }

private:
    struct Spark { juce::Point<float> p, v; float t, life; };
    struct Ring { juce::Point<float> p; float t, life, maxR; };
    std::vector<Spark> sparks;
    std::vector<Ring> rings;
    juce::Random rng;
    double lastT = 0.0, lastDrag = 0.0;
    float introT = 0.0f;
    bool introOn = false;

    void burst (juce::Point<float> p, int n, float speed)
    {
        for (int i = 0; i < n && sparks.size() < 300; ++i)
        {
            const float a = rng.nextFloat() * juce::MathConstants<float>::twoPi, sp = speed * (0.4f + 0.8f * rng.nextFloat());
            sparks.push_back ({ p, { std::cos (a) * sp, std::sin (a) * sp - 40.0f }, 0.0f, 0.35f + 0.35f * rng.nextFloat() });
        }
    }
    void wake() { if (! isTimerRunning()) { lastT = juce::Time::getMillisecondCounterHiRes(); startTimerHz (60); } }
    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jmin (0.05, (now - lastT) * 0.001);
        lastT = now;
        for (auto& s : sparks) { s.t += dt; s.p += s.v * dt; s.v.y += 260.0f * dt; s.v *= 0.97f; }
        for (auto& r : rings) r.t += dt;
        sparks.erase (std::remove_if (sparks.begin(), sparks.end(), [] (const Spark& s) { return s.t >= s.life; }), sparks.end());
        rings.erase (std::remove_if (rings.begin(), rings.end(), [] (const Ring& r) { return r.t >= r.life; }), rings.end());
        if (introOn) { introT += dt; if (introT > 1.3f) introOn = false; }
        repaint();
        if (sparks.empty() && rings.empty() && ! introOn) stopTimer();
    }
};

//==============================================================================
/** Barra di stato: CPU, latenza e controllo L/R in fila, ognuno con il suo punto colorato. */
class StatusPills : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Pill { juce::String text; juce::Colour dot; };

    void set (std::vector<Pill> p)
    {
        bool same = p.size() == pills.size();
        for (size_t i = 0; same && i < p.size(); ++i) same = p[i].text == pills[i].text && p[i].dot == pills[i].dot;
        if (same) return;
        pills = std::move (p);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto f = font();
        g.setFont (f);
        const float h = (float) getHeight(), cy = h * 0.5f;
        float x = (float) getWidth();
        for (auto it = pills.rbegin(); it != pills.rend(); ++it)
        {
            const float tw = juce::GlyphArrangement::getStringWidth (f, it->text) + 2.0f;
            x -= tw;
            g.setColour (Palette::text.withAlpha (0.88f));
            g.drawText (it->text, juce::Rectangle<float> (x, 0.0f, tw, h), juce::Justification::centredLeft, false);
            x -= dotW;
            const juce::Point<float> c (x + 4.0f, cy);
            g.setColour (it->dot.withAlpha (0.22f));
            g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (c));
            g.setColour (it->dot);
            g.fillEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (c));
            x -= gap;
            if (std::next (it) != pills.rend())   // divisore sottile tra una voce e l'altra
            {
                g.setColour (Ui::hairline (0.12f));
                g.fillRect (juce::Rectangle<float> (x + gap * 0.5f - 0.5f, cy - 7.0f, 1.0f, 14.0f));
            }
        }
    }

    /** Larghezza occupata dalle voci (allineate a destra). */
    int usedWidth() const
    {
        const auto f = font();
        float w = 0.0f;
        for (auto& p : pills) w += juce::GlyphArrangement::getStringWidth (f, p.text) + 2.0f + dotW + gap;
        return juce::roundToInt (w);
    }

private:
    static constexpr float dotW = 14.0f, gap = 24.0f;
    static juce::Font font() { return juce::Font (juce::FontOptions (12.5f)); }
private:
    std::vector<Pill> pills;
};
