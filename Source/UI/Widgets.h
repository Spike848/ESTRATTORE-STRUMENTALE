#pragma once
#include "../Core/Types.h"
#include "LookAndFeel.h"
#include "Sangue.h"
#include "SecondaryLook.h"
#include "StemPlayer.h"

namespace es::ui
{
using namespace juce;

inline Font font (float h, bool bold = false) { return Font (FontOptions (h, bold ? Font::bold : Font::plain)); }
inline float widthOf (const Font& f, const String& s) { return GlyphArrangement::getStringWidth (f, s); }

/** 83 -> "1:23", 3723 -> "1:02:03" */
inline String timeText (double seconds)
{
    const int t = jmax (0, (int) seconds), h = t / 3600, m = (t / 60) % 60, s = t % 60;
    return h > 0 ? String::formatted ("%d:%02d:%02d", h, m, s) : String::formatted ("%d:%02d", m, s);
}

/** "1:23", "83", "83,5", "1:02:03"; niente se non e' un tempo. "1.23" vale 1:23, come si scrive spesso in italiano. */
inline std::optional<double> parseTime (const String& text)
{
    auto t = text.trim();
    const auto afterDot = t.fromFirstOccurrenceOf (".", false, false);
    if (! t.containsAnyOf (":,") && t.indexOfChar ('.') > 0 && afterDot.length() == 2 && afterDot.containsOnly ("0123456789") && afterDot.getIntValue() < 60)
        t = t.replaceCharacter ('.', ':');
    auto parts = StringArray::fromTokens (t.replaceCharacter (',', '.'), ":", "");
    if (parts.isEmpty() || parts.size() > 3) return std::nullopt;
    double total = 0.0;
    for (int i = 0; i < parts.size(); ++i)
    {
        const auto p = parts[i].trim();
        const bool last = i == parts.size() - 1;
        if (! p.containsOnly (last ? "0123456789." : "0123456789") || p.retainCharacters (".").length() > 1
            || ! p.containsAnyOf ("0123456789") || p.length() > 8) return std::nullopt;
        const double v = p.getDoubleValue();
        if (i > 0 && v >= 60.0) return std::nullopt;
        total = total * 60.0 + v;
    }
    return total;
}

inline String dateText (Time t)
{
    static const char* const months[] = { "gen", "feb", "mar", "apr", "mag", "giu", "lug", "ago", "set", "ott", "nov", "dic" };
    return String (t.getDayOfMonth()) + " " + months[t.getMonth()] + " " + String (t.getYear());
}

inline String separator() { return utf8 ("  \xc2\xb7  "); }

inline String modelName (const String& id) { return id == "kara" ? String ("Karaoke") : choiceName (id); }

/** Scelte di un lavoro in una riga: "Massima qualita' - senza eco - FLAC". */
inline String describe (const SeparationOptions& o)
{
    StringArray a { modelName (o.modelId) };
    if (o.deEcho) a.add ("senza eco");
    if (o.endSeconds) a.add ("da " + timeText (o.startSeconds) + " a " + timeText (*o.endSeconds));
    else if (o.startSeconds > 0.0) a.add ("da " + timeText (o.startSeconds));
    a.add (toString (o.format).toUpperCase());
    return a.joinIntoString (separator());
}

/** Con il mouse i pulsanti non prendono il focus: l'anello giallo compare solo usando la tastiera. */
inline void keyboardFocusOnly (Component& root)
{
    if (dynamic_cast<Button*> (&root) != nullptr) root.setMouseClickGrabsKeyboardFocus (false);
    for (auto* c : root.getChildren()) keyboardFocusOnly (*c);
}

inline void setUp (TextButton& b, const char* style, const char* icon, const String& tip)
{
    Ui::style (b, style);
    Ui::icon (b, icon);
    b.setTooltip (tip);
    if (String (style) == "primary") b.setColour (TextButton::textColourOffId, Colours::black);
    if (b.getButtonText().isEmpty()) b.setTitle (tip.upToFirstOccurrenceOf (" (", false, false));
}

inline void caption (Graphics& g, const String& text, Rectangle<int> r)
{
    g.setFont (font (11.5f));
    g.setColour (Palette::textDim);
    g.drawText (text, r, Justification::centredLeft, true);
}

/** Un riquadro senza niente dentro: il cuore fermo e quasi spento, e sotto la frase. */
inline void paintEmpty (Graphics& g, const String& text, Rectangle<int> area)
{
    if (area.getHeight() > 170)
    {
        auto box = area.withSizeKeepingCentre (area.getWidth(), 150);
        const auto at = box.removeFromTop (98).toFloat();
        g.beginTransparencyLayer (0.55f);
        Sangue::heart (g, { at.getCentreX(), at.getY() + 52.0f }, 64.0f, 0.0f, 0.0f);
        g.endTransparencyLayer();
        area = box;
    }
    g.setColour (Palette::textDim);
    g.setFont (font (14.0f));
    g.drawFittedText (text, area.reduced (16, 4), Justification::centred, 3, 1.0f);
}

//==============================================================================
/** Gruppo di scelte affiancate, come i modi dell'analizzatore di BACKQUALIZER: quella attiva e' viola. */
class SegmentBar : public Component
{
public:
    struct Item { String text, tip; bool enabled = true; };
    std::function<void (int)> onSelect;

    void setItems (const std::vector<Item>& items)
    {
        if (items.size() != (size_t) segments.size())
        {
            segments.clear();
            for (size_t i = 0; i < items.size(); ++i)
            {
                auto* s = segments.add (new Segment());
                s->onClick = [this, index = (int) i] { if (onSelect) onSelect (index); };
                addAndMakeVisible (s);
            }
            keyboardFocusOnly (*this);
            resized();
        }
        for (size_t i = 0; i < items.size(); ++i)
        {
            auto* s = segments[(int) i];
            if (s->getButtonText() != items[i].text) s->setButtonText (items[i].text);
            s->setTooltip (items[i].tip);
            s->setEnabled (items[i].enabled);
        }
        setSelected (selected);
    }
    void setSelected (int index)
    {
        selected = index;
        for (int i = 0; i < segments.size(); ++i) segments[i]->setToggleState (i == index, dontSendNotification);
    }
    int getSelected() const { return selected; }

    /** Larghezza con cui ogni testo ci sta senza essere tagliato. */
    int idealWidth() const
    {
        float w = 0.0f;
        for (auto* s : segments) w = jmax (w, widthOf (font (13.0f), s->getButtonText()));
        return segments.size() * (roundToInt (w) + 26);
    }

    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (Colour (0xff161414));
        g.fillRoundedRectangle (r, Ui::controlRadius);
        g.setColour (Ui::hairline (0.11f));
        g.drawRoundedRectangle (r.reduced (0.5f), Ui::controlRadius, 1.0f);
    }
    void resized() override
    {
        for (int i = 0; i < segments.size(); ++i)
        {
            const int x0 = getWidth() * i / segments.size(), x1 = getWidth() * (i + 1) / segments.size();
            segments[i]->setBounds (x0, 0, x1 - x0, getHeight());
        }
    }

private:
    struct Segment : Button
    {
        Segment() : Button ({}) {}
        void paintButton (Graphics& g, bool over, bool down) override
        {
            const auto r = getLocalBounds().toFloat().reduced (2.0f);
            const bool on = getToggleState();
            if (on || ((over || down) && isEnabled()))
            {
                g.setColour (on ? Sangue::deep.withMultipliedBrightness (isEnabled() ? 1.0f : 0.6f) : Colours::white.withAlpha (0.08f));
                g.fillRoundedRectangle (r, Ui::controlRadius - 2.0f);
            }
            g.setColour ((on ? Palette::text : Palette::textDim.brighter (0.2f)).withMultipliedAlpha (isEnabled() ? 1.0f : 0.45f));
            g.setFont (font (13.0f, on));
            g.drawText (getButtonText(), r.reduced (4.0f, 0.0f), Justification::centred, true);
            if (hasKeyboardFocus (false)) StudioLookAndFeel::drawFocusRing (g, getLocalBounds().toFloat(), 5.0f);
        }
    };
    OwnedArray<Segment> segments;
    int selected = -1;
};

//==============================================================================
/** Scelta con nome e spiegazione: accesa brilla come la traccia selezionata in BACKQUALIZER. */
class ChoiceCard : public Button
{
public:
    ChoiceCard (const String& id, const String& name, const String& text) : Button (name), choiceId (id), description (text)
    {
        setDescription (text);
    }
    const String choiceId;

    void paintButton (Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat().reduced (2.0f);
        const bool on = getToggleState(), en = isEnabled(), hot = over && en;
        const float rad = 9.0f;
        g.setColour (on ? Palette::fireOrange.withAlpha (0.13f) : Colours::white.withAlpha (hot ? 0.06f : 0.028f));
        g.fillRoundedRectangle (r, rad);
        if (on)
        {
            g.setColour (Palette::fireOrange.withAlpha (0.18f));
            g.drawRoundedRectangle (r.expanded (0.8f), rad + 1.0f, 1.6f);
        }
        g.setColour (on ? Palette::fireOrange.brighter (0.15f) : hot ? Palette::fireOrange.withAlpha (0.6f) : Ui::hairline (0.09f));
        g.drawRoundedRectangle (r.reduced (0.5f), rad, on ? 1.4f : 1.0f);

        const float a = en ? 1.0f : 0.5f;
        const auto dot = Rectangle<float> (14.0f, 14.0f).withCentre ({ r.getX() + 18.0f, r.getCentreY() });
        g.setColour ((on ? Palette::fireOrange : Palette::textDim.withAlpha (0.6f)).withMultipliedAlpha (a));
        g.drawEllipse (dot, 1.5f);
        if (on) g.fillEllipse (dot.reduced (3.6f));

        auto lines = r.withTrimmedLeft (34.0f).withTrimmedRight (8.0f).withSizeKeepingCentre (r.getWidth() - 42.0f, 34.0f);
        g.setColour (Palette::text.withMultipliedAlpha (a));
        g.setFont (font (14.0f, true));
        g.drawText (getName(), lines.removeFromTop (18.0f), Justification::centredLeft, true);
        g.setColour (en ? Palette::textDim : Palette::fireYellow.withAlpha (0.65f));
        g.setFont (font (12.0f));
        g.drawText (en ? description : String ("Modelli non installati"), lines, Justification::centredLeft, true);
        if (hasKeyboardFocus (false)) StudioLookAndFeel::drawFocusRing (g, getLocalBounds().toFloat(), rad);
    }

private:
    const String description;
};

//==============================================================================
/** Area che accetta le canzoni: e' anche un pulsante che apre la scelta dei file. */
class DropZone : public Button
{
public:
    DropZone() : Button ("Aggiungi canzoni") { setMouseCursor (MouseCursor::PointingHandCursor); }
    void setHighlighted (bool h) { if (h != highlighted) { highlighted = h; vein.excite (h ? 1.0f : base); if (h) vein.splash (heart(), 14, 130.0f); repaint(); } }
    void excite (float amount) { base = amount; if (! highlighted) vein.excite (amount); }
    void resized() override
    {
        const float size = heartSize();
        // quadretti da due punti: un quarto del lavoro; il cuore e' abbastanza grande da restare nitido. Nella finestra bassa da uno
        vein.set (getLocalBounds(), { .film = 3.0f + size * 0.07f, .drops = 1.0f + size * 0.02f, .heart = heart(), .size = size, .pool = 2.0f + size * 0.07f,
                                      .cell = hinted() ? 2.0f : 1.0f, .corner = Ui::panelRadius });
        under.clear();
        above.clear();
    }

    /** Sotto il pannello, in mezzo il sangue, sopra bordo e testo: solo il sangue cambia a ogni fotogramma. */
    void paintButton (Graphics& g, bool over, bool down) override
    {
        const auto all = getLocalBounds();
        under.draw (g, all, {}, [this] (Graphics& ig) { Ui::drawPanel (ig, getLocalBounds().toFloat().reduced (0.5f), Colour (0xe61a1617), Colour (0xe60e0c0d), false); });
        vein.paint (g);
        const int look = (over ? 1 : 0) | (down ? 2 : 0) | (highlighted ? 4 : 0) | (hasKeyboardFocus (false) ? 8 : 0);
        above.draw (g, all, String (look), [&] (Graphics& ig) { paintAbove (ig, over, down); });
    }

private:
    void paintAbove (Graphics& g, bool over, bool down)
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const bool hot = over || highlighted;
        if (hot)
        {
            g.setColour (Palette::fireOrange.withAlpha (highlighted ? 0.18f : down ? 0.14f : 0.07f));
            g.fillRoundedRectangle (r, Ui::panelRadius);
        }
        Path outline, dashed;
        outline.addRoundedRectangle (r.reduced (6.0f), Ui::panelRadius - 4.0f);
        const float dash[] = { 6.0f, 5.0f };
        PathStrokeType (highlighted ? 2.0f : 1.2f).createDashedStroke (dashed, outline, dash, 2);
        g.setColour (Palette::fireOrange.withAlpha (highlighted ? 1.0f : hot ? 0.85f : 0.42f));
        g.fillPath (dashed);

        const String title = highlighted ? String ("Lascia qui: parte subito") : String ("Trascina qui le tue canzoni");
        const float left = heart().x + heartSize() * 0.55f + (hinted() ? 20.0f : 10.0f);
        auto box = r.withTrimmedLeft (left).withSizeKeepingCentre (r.getWidth() - left, hinted() ? 46.0f : 24.0f);
        g.setColour (Palette::text);
        g.setFont (font (hinted() ? 19.0f : 15.0f, true));
        g.drawText (title, box.removeFromTop (hinted() ? 27.0f : 24.0f), Justification::centredLeft, true);
        if (hinted())
        {
            g.setColour (Palette::text.withAlpha (0.80f));   // piu' chiara del solito: dietro cadono le gocce
            g.setFont (font (13.0f));
            g.drawText (hintText, box.withTrimmedRight (16.0f), Justification::centredLeft, true);
        }
        if (hasKeyboardFocus (false)) StudioLookAndFeel::drawFocusRing (g, getLocalBounds().toFloat(), Ui::panelRadius);
    }

    Sangue::Vita vein { *this };
    Sangue::Ready under, above;
    float base = 0.0f;
    static constexpr const char* hintText = "oppure fai clic per sceglierle: WAV, MP3, FLAC, M4A, OGG e altri formati";
    bool hinted() const { return getHeight() > 90 && (float) getWidth() > widthOf (font (13.0f), hintText) + 170.0f; }   // c'e' posto per la seconda riga, accanto al cuore
    float heartSize() const { return jlimit (30.0f, 112.0f, (float) getHeight() * (hinted() ? 0.64f : 0.56f)); }
    /** A sinistra della scritta: insieme stanno in mezzo. */
    Point<float> heart() const
    {
        const float w = (float) getWidth(), h = (float) getHeight(), size = heartSize();
        const float text = hinted() ? widthOf (font (13.0f), hintText) : widthOf (font (15.0f, true), "Trascina qui le tue canzoni");
        return { jmax (20.0f + size * 0.5f, (w - text - size - 20.0f) * 0.5f + size * 0.5f), h * 0.5f + size * 0.10f };
    }
    bool highlighted = false;
};

//==============================================================================
/** Meter verticale a segmenti con scala in dB: sangue scuro in basso, rosso, osso in alto. */
class SegmentMeter : public Component, public SettableTooltipClient
{
public:
    SegmentMeter() { setTooltip ("Livello in uscita. Il numero indica il picco in dB: clic per azzerarlo."); }

    /** Da chiamare circa 60 volte al secondo; true finche' c'e' ancora qualcosa di acceso. */
    bool setLevels (float l, float r)
    {
        level[0] = jmax (l, level[0] * 0.922f);
        level[1] = jmax (r, level[1] * 0.922f);
        const float top = jmax (l, r);
        if (top >= hold) { hold = top; holdFrames = 90; }
        else if (holdFrames > 0) --holdFrames;
        else hold *= 0.959f;
        const int key = (lit (level[0]) << 20) ^ (lit (level[1]) << 10) ^ roundToInt (jmax (-60.0f, Decibels::gainToDecibels (hold)) * 10.0f);
        if (key != lastKey) { lastKey = key; repaint(); }
        return hold > 0.001f;
    }
    void mouseDown (const MouseEvent&) override { hold = 0.0f; lastKey = 0; repaint(); }

    void paint (Graphics& g) override
    {
        auto all = bars();
        g.setColour (Colour (0xe6070606));
        g.fillRoundedRectangle (all.toFloat().expanded (2.0f), 3.0f);
        g.setColour (Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (all.toFloat().expanded (2.0f), 3.0f, 1.0f);
        const int count = segments(), half = (all.getWidth() - 2) / 2;
        for (int i = 0; i < count; ++i)
        {
            const float t = (float) i / (float) jmax (1, count - 1);
            const auto c = t < 0.75f ? Sangue::deep.interpolatedWith (Sangue::blood, t / 0.75f)
                                     : Sangue::kick.interpolatedWith (Sangue::bone, (t - 0.75f) / 0.25f);
            const int y = all.getBottom() - (i + 1) * step + 1;
            for (int ch = 0; ch < 2; ++ch)
            {
                g.setColour (i < lit (level[ch]) ? c : c.withAlpha (0.11f));
                g.fillRect (all.getX() + ch * (half + 2), y, half, step - 1);
            }
        }
        g.setFont (font (11.0f));
        float lastY = -100.0f;
        for (int db : { 0, -6, -12, -24, -36, -48 })
        {
            const float y = (float) all.getBottom() - (float) all.getHeight() * position ((float) db);
            if (y - lastY < 13.0f) continue;
            lastY = y;
            g.setColour (db == 0 ? Palette::fireOrange : Palette::textDim);
            g.fillRect (Rectangle<float> ((float) all.getRight() + 4.0f, y, 3.0f, 1.0f));
            g.drawText (String (db), Rectangle<float> ((float) all.getRight() + 9.0f, y - 7.0f, 22.0f, 14.0f), Justification::centredLeft, false);
        }
        const float db = Decibels::gainToDecibels (hold, -60.0f);
        auto text = getLocalBounds().removeFromBottom (18).withWidth (all.getWidth() + 8);
        if (db >= 0.0f) { g.setColour (Palette::danger); g.fillRoundedRectangle (text.toFloat(), 4.0f); }
        g.setColour (db >= 0.0f ? Colours::white : Palette::fireYellow);
        g.setFont (font (12.5f));
        g.drawText (db <= -60.0f ? String ("-inf") : String (db, 1), text, Justification::centred, false);
    }

private:
    static constexpr int step = 4;
    Rectangle<int> bars() const { return getLocalBounds().withTrimmedTop (4).withTrimmedBottom (22).withTrimmedLeft (4).withTrimmedRight (30); }
    int segments() const { return jmax (1, bars().getHeight() / step); }
    static float position (float db) { return jlimit (0.0f, 1.0f, (db + 60.0f) / 63.0f); }
    int lit (float v) const { return roundToInt (position (Decibels::gainToDecibels (v, -60.0f)) * (float) segments()); }

    float level[2] {}, hold = 0.0f;
    int holdFrames = 0, lastKey = -1;
};

//==============================================================================
/** Forma d'onda della traccia attiva: clic o trascinamento per spostarsi, frecce da tastiera. */
class WaveformView : public Component, public SettableTooltipClient
{
public:
    explicit WaveformView (StemPlayer& p) : player (p)
    {
        setWantsKeyboardFocus (true);
        setMouseCursor (MouseCursor::PointingHandCursor);
        setTitle ("Posizione nel brano");
        setDescription ("Frecce sinistra e destra: 5 secondi. Inizio e Fine: estremi del brano.");
    }

    /** Ridisegna solo la striscia tra la vecchia posizione e la nuova. */
    void refreshPlayhead()
    {
        const int ready = readyBins();
        if (ready != lastReady) { lastReady = ready; repaint(); return; }
        const float x = xFor (player.position());
        if (std::abs (x - lastX) < 0.5f) return;
        repaint (Rectangle<float>::leftTopRightBottom (jmin (x, lastX) - 8.0f, 0.0f, jmax (x, lastX) + 8.0f, (float) getHeight()).getSmallestIntegerContainer());
        lastX = x;
    }

    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        g.setColour (Colour (0xcc090808));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (hasKeyboardFocus (false) ? Palette::focus.withAlpha (0.85f) : Ui::hairline (0.08f));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, hasKeyboardFocus (false) ? 2.0f : 1.0f);

        const auto state = player.state();
        if (state != StemPlayer::State::ready)
        {
            const bool failed = state == StemPlayer::State::failed;
            if (r.getHeight() > 80.0f)   // niente da ascoltare: il tracciato e' quasi piatto
            {
                const float y = r.getY() + r.getHeight() * 0.74f, k = jmin (24.0f, r.getHeight() * 0.17f);
                Path p;
                p.startNewSubPath (r.getX() + 14.0f, y);
                for (float c : { 0.2f, 0.8f })
                {
                    const float x = r.getX() + r.getWidth() * c;
                    for (auto [dx, dy] : { std::pair { -34.0f, 0.0f }, { -27.0f, -0.18f }, { -20.0f, 0.0f }, { -9.0f, 0.0f }, { -6.0f, 0.2f }, { 0.0f, -1.0f }, { 6.0f, 0.55f }, { 10.0f, 0.0f }, { 22.0f, 0.0f }, { 30.0f, -0.28f }, { 39.0f, 0.0f } })
                        p.lineTo (x + dx, y + dy * k);
                }
                p.lineTo (r.getRight() - 14.0f, y);
                g.setColour (failed ? Palette::mute.withAlpha (0.35f) : Sangue::deep.withAlpha (0.9f));
                g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
            }
            g.setColour (failed ? Palette::mute.brighter (0.3f) : Palette::textDim);
            g.setFont (font (14.0f));
            g.drawFittedText (failed ? player.error() : state == StemPlayer::State::loading ? String ("Apro le tracce...")
                                     : String ("Scegli un brano dalla libreria per ascoltarlo"),
                              getLocalBounds().reduced (16, 4), Justification::centred, 2, 1.0f);
            return;
        }
        const auto wave = waveArea();
        const auto clip = g.getClipBounds().toFloat();
        const float cy = wave.getCentreY();
        g.setColour (Ui::hairline (0.10f));
        g.fillRect (wave.withY (cy - 0.5f).withHeight (1.0f));

        const float headX = xFor (player.position());
        if (const auto p = player.peaks (player.stem()))
        {
            const auto [a, b] = colours (player.stem());
            const int total = (int) p->values.size(), ready = p->ready.load (std::memory_order_acquire);
            const int count = jmax (1, (int) (wave.getWidth() / 3.0f));
            for (int i = jmax (0, (int) ((clip.getX() - wave.getX()) / 3.0f) - 1); i < count; ++i)
            {
                const float x = wave.getX() + 3.0f * (float) i;
                if (x > clip.getRight()) break;
                const int from = (int) ((juce::int64) i * total / count), to = jmax (from + 1, (int) ((juce::int64) (i + 1) * total / count));
                if (to > ready) break;
                float v = 0.0f;
                for (int k = from; k < to; ++k) v = jmax (v, p->values[(size_t) k]);
                const float h = jmax (1.0f, jmin (1.0f, v) * (wave.getHeight() * 0.5f - 1.0f));
                g.setColour (a.interpolatedWith (b, (float) i / (float) count).withAlpha (x <= headX ? 1.0f : 0.34f));
                g.fillRect (Rectangle<float> (x, cy - h, 2.0f, 2.0f * h));
            }
        }
        // righello dei tempi
        const double len = player.length();
        double every = 1.0;
        for (double s : { 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0, 120.0, 300.0, 600.0, 1800.0, 3600.0 })
        {
            every = s;
            if (s / jmax (0.001, len) * wave.getWidth() >= 64.0) break;
        }
        g.setFont (font (11.0f));
        for (double t = 0.0; t < len; t += every)
        {
            const float x = xFor (t);
            g.setColour (Ui::hairline (0.12f));
            g.fillRect (Rectangle<float> (std::round (x), wave.getBottom() + 2.0f, 1.0f, 4.0f));
            if (x + 34.0f > r.getRight()) break;
            g.setColour (Palette::textDim);
            g.drawText (timeText (t), Rectangle<float> (x + 4.0f, wave.getBottom() + 1.0f, 50.0f, 13.0f), Justification::centredLeft, false);
        }
        if (hoverX >= wave.getX() && hoverX <= wave.getRight())
        {
            g.setColour (Colours::white.withAlpha (0.35f));
            g.fillRect (Rectangle<float> (hoverX, wave.getY(), 1.0f, wave.getHeight()));
            const auto box = Rectangle<float> (46.0f, 18.0f).withCentre ({ jlimit (r.getX() + 26.0f, r.getRight() - 26.0f, hoverX), wave.getY() + 11.0f });
            g.setColour (Colour (0xf0211e1f));
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (Palette::text);
            g.setFont (font (12.0f));
            g.drawText (timeText (secondsAt (hoverX)), box, Justification::centred, false);
        }
        g.setColour (Colours::white.withAlpha (0.18f));
        g.fillRect (Rectangle<float> (headX - 2.5f, wave.getY(), 6.0f, wave.getHeight()));
        g.setColour (Colours::white);
        g.fillRect (Rectangle<float> (headX - 0.5f, wave.getY(), 2.0f, wave.getHeight()));
    }

    void mouseMove (const MouseEvent& e) override { hoverX = e.position.x; repaint(); }
    void mouseExit (const MouseEvent&) override   { hoverX = -1.0f; repaint(); }
    void mouseDown (const MouseEvent& e) override { mouseDrag (e); }
    void mouseDrag (const MouseEvent& e) override
    {
        hoverX = e.position.x;
        player.seek (secondsAt (hoverX));
        repaint();
        if (onSeek) onSeek();
    }
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override   { repaint(); }
    bool keyPressed (const KeyPress& k) override
    {
        double to = player.position();
        if (k == KeyPress::leftKey)       to -= 5.0;
        else if (k == KeyPress::rightKey) to += 5.0;
        else if (k == KeyPress::homeKey)  to = 0.0;
        else if (k == KeyPress::endKey)   to = player.length() - 1.0;
        else return false;
        player.seek (jmax (0.0, to));
        repaint();
        if (onSeek) onSeek();
        return true;
    }
    std::function<void()> onSeek;

    static std::pair<Colour, Colour> colours (int stem)
    {
        switch (stem)
        {
            case StemPlayer::vocals:         return { Palette::fireYellow, Palette::fireOrange };
            case StemPlayer::instrumental:   return { Palette::violet, Colour (0xffdba1ab) };
            case StemPlayer::vocalsWithEcho: return { Palette::fireOrange, Palette::fireRed };
            default:                         return { Palette::fireOrange, Palette::violet };
        }
    }

private:
    Rectangle<float> waveArea() const { return getLocalBounds().toFloat().reduced (10.0f, 5.0f).withTrimmedBottom (14.0f); }
    float xFor (double s) const { const auto w = waveArea(); return w.getX() + (float) (s / jmax (0.001, player.length())) * w.getWidth(); }
    double secondsAt (float x) const { const auto w = waveArea(); return jlimit (0.0, 1.0, (double) (x - w.getX()) / jmax (1.0f, w.getWidth())) * player.length(); }
    int readyBins() const { const auto p = player.peaks (player.stem()); return p == nullptr ? 0 : p->ready.load(); }

    StemPlayer& player;
    float lastX = -1.0f, hoverX = -1.0f;
    int lastReady = -1;
};

} // namespace es::ui
