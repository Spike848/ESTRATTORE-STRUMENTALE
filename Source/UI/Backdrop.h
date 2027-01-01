#pragma once
#include <JuceHeader.h>
#include "LookAndFeel.h"
#include "Sangue.h"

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
    Sangue::backdrop (g, w, h);
    // barra in alto e barra di stato: fasce scure piene con una linea sottile, come parte della finestra
    const auto bar = Colour (0xff0d0c0c);
    g.setColour (bar.withAlpha (0.80f));
    g.fillRect (1.0f, 1.0f, w - 2.0f, (float) toolbarHeight - 1.0f);
    g.fillRect (1.0f, h - (float) statusBarHeight, w - 2.0f, (float) statusBarHeight - 1.0f);
    g.setColour (Ui::hairline (0.08f));
    g.fillRect (1.0f, (float) toolbarHeight - 1.0f, w - 2.0f, 1.0f);
    g.fillRect (1.0f, h - (float) statusBarHeight, w - 2.0f, 1.0f);
    Sangue::dried (g, { 0.0f, 0.0f, w, h }, 0.0f, 0.0f, 0.95f, 6.0f);   // la pozza in fondo alla finestra
    return backdrop;
}
}

//==============================================================================
/** Strato sopra tutta l'app (non prende i clic): gocce e onde d'urto quando si clicca o si trascina,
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
            const float a = 1.0f - s.t / s.life, d = (1.6f + 3.2f * a) * (0.6f + s.life);
            g.setColour (Sangue::blood);
            g.drawLine ({ s.p - s.v * 0.03f, s.p }, d * 0.45f);
            g.fillEllipse (juce::Rectangle<float> (d, d).withCentre (s.p));
            g.setColour (Sangue::bone.withAlpha (0.8f * a));
            g.fillEllipse (juce::Rectangle<float> (d * 0.3f, d * 0.3f).withCentre (s.p - juce::Point<float> (d, d) * 0.18f));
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
            sparks.push_back ({ p, { std::cos (a) * sp, std::sin (a) * sp - 90.0f }, 0.0f, 0.35f + 0.35f * rng.nextFloat() });
        }
    }
    void wake() { if (! isTimerRunning()) { lastT = juce::Time::getMillisecondCounterHiRes(); startTimerHz (60); } }
    void timerCallback() override
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float dt = (float) juce::jmin (0.05, (now - lastT) * 0.001);
        lastT = now;
        for (auto& s : sparks) { s.t += dt; s.p += s.v * dt; s.v.y += 620.0f * dt; s.v *= 0.97f; }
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
