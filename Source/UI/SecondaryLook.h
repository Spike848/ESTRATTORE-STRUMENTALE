#pragma once
#include <JuceHeader.h>
#include "LookAndFeel.h"
#include "DarkTitleBar.h"

// Copiato da BACKQUALIZER (SecondaryLook.h): aspetto di messaggi, menu e suggerimenti.
// Stessa notte viola della finestra principale, superfici piatte, bordi sottili, arancio solo per l'azione principale.
namespace Dlg
{
    const juce::Colour bg          { 0xff0f0d0d };   // fondo delle finestre (uguale alla barra del titolo)
    const juce::Colour card        { 0xff171515 };   // riquadri
    const juce::Colour field       { 0xff0c0b0b };   // elenchi e caselle di testo
    const juce::Colour control     { 0xff262323 };   // pulsanti e menu a tendina
    const juce::Colour text        { 0xfff5f4f4 };
    const juce::Colour dim         { 0xffb0abac };
    const juce::Colour onPrimary   { 0xffffffff };   // testo sul rosso
    constexpr float cardRadius = 10.0f, radius = 7.0f;
    constexpr int margin = 16, gap = 12, buttonH = 30;

    inline juce::Colour hairline (float a = 0.085f) { return juce::Colours::white.withAlpha (a); }
    inline juce::Font font (float h, bool bold = false) { return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain)); }

    inline void drawCard (juce::Graphics& g, juce::Rectangle<int> r)
    {
        g.setColour (card);
        g.fillRoundedRectangle (r.toFloat(), cardRadius);
        g.setColour (hairline());
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), cardRadius, 1.0f);
    }
    inline void drawField (juce::Graphics& g, juce::Rectangle<int> r)
    {
        g.setColour (field);
        g.fillRoundedRectangle (r.toFloat(), radius);
        g.setColour (hairline());
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), radius, 1.0f);
    }
    inline void heading (juce::Label& l, const juce::String& t, float h = 16.0f)
    {
        l.setText (t, juce::dontSendNotification);
        l.setFont (font (h, true));
        l.setColour (juce::Label::textColourId, text);
        l.setBorderSize ({ 0, 0, 0, 0 });
    }
    inline void note (juce::Label& l, const juce::String& t = {})
    {
        l.setText (t, juce::dontSendNotification);
        l.setFont (font (14.0f));
        l.setColour (juce::Label::textColourId, dim);
        l.setBorderSize ({ 0, 0, 0, 0 });
        l.setMinimumHorizontalScale (1.0f);
    }

    /** Percorso accorciato al centro: disco e nome del file restano sempre visibili. */
    inline juce::String fitPath (const juce::String& s, const juce::Font& f, float w)
    {
        if (juce::GlyphArrangement::getStringWidth (f, s) <= w) return s;
        int keep = s.length() - 1;
        while (keep > 8)
        {
            const auto t = s.substring (0, keep / 3) + "..." + s.substring (s.length() - (keep - keep / 3));
            if (juce::GlyphArrangement::getStringWidth (f, t) <= w) return t;
            --keep;
        }
        return s;
    }

    /** Riga di un elenco: selezionata (arancio tenue con barretta) o sotto il mouse. */
    inline void drawRow (juce::Graphics& g, int w, int h, bool selected, bool hovered)
    {
        if (! selected && ! hovered) return;
        const auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (3.0f, 1.0f);
        g.setColour (selected ? Palette::fireOrange.withAlpha (hovered ? 0.27f : 0.21f) : juce::Colours::white.withAlpha (0.055f));
        g.fillRoundedRectangle (r, 5.0f);
        if (selected)
        {
            g.setColour (Palette::fireOrange);
            g.fillRoundedRectangle (r.withWidth (3.0f).reduced (0.0f, 4.0f), 1.5f);
        }
    }
    inline int hoverRow (const juce::Component& list) { return (int) list.getProperties().getWithDefault ("bq.hoverRow", -1); }

    /** Tiene in "bq.hoverRow" la riga sotto il mouse e ridisegna solo le due righe che cambiano. */
    struct RowHover : private juce::MouseListener
    {
        explicit RowHover (juce::ListBox& l) : list (l) { list.addMouseListener (this, true); }
        ~RowHover() override { list.removeMouseListener (this); }
    private:
        void set (int row)
        {
            const int old = hoverRow (list);
            if (row == old) return;
            list.getProperties().set ("bq.hoverRow", row);
            if (old >= 0) list.repaintRow (old);
            if (row >= 0) list.repaintRow (row);
        }
        void update (const juce::MouseEvent& e) { const auto p = e.getEventRelativeTo (&list).getPosition(); set (list.contains (p) ? list.getRowContainingPosition (p.x, p.y) : -1); }
        void mouseEnter (const juce::MouseEvent& e) override { update (e); }
        void mouseMove (const juce::MouseEvent& e) override  { update (e); }
        void mouseDrag (const juce::MouseEvent& e) override  { update (e); }
        void mouseExit (const juce::MouseEvent& e) override  { update (e); }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails&) override { update (e); }
        juce::ListBox& list;
    };

    /** Testi dei componenti di JUCE (menu delle caselle di testo) in italiano. */
    inline void installTexts()
    {
        juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (
            "language: Italian\ncountries: it\n"
            "\"Cancel\" = \"Annulla\"\n"
            "\"Cut\" = \"Taglia\"\n"
            "\"Copy\" = \"Copia\"\n"
            "\"Paste\" = \"Incolla\"\n"
            "\"Delete\" = \"Elimina\"\n"
            "\"Select All\" = \"Seleziona tutto\"\n"
            "\"Undo\" = \"Annulla\"\n"
            "\"Redo\" = \"Ripeti\"\n", false));
    }
}

//==============================================================================
/** Look del programma: la finestra principale resta quella di StudioLookAndFeel, qui si aggiungono menu, suggerimenti
    e messaggi. Con dialogMode anche pulsanti, caselle ed elenchi prendono lo stile delle finestre secondarie. */
class AppLookAndFeel : public StudioLookAndFeel
{
public:
    explicit AppLookAndFeel (bool dialogs = false) : dialogMode (dialogs)
    {
        using namespace juce;
        setColour (PopupMenu::backgroundColourId, Colour (0xff181616));
        setColour (PopupMenu::textColourId, Dlg::text);
        setColour (PopupMenu::headerTextColourId, Palette::fireOrange);
        setColour (PopupMenu::highlightedBackgroundColourId, Palette::fireOrange.withAlpha (0.24f));
        setColour (PopupMenu::highlightedTextColourId, Colours::white);
        setColour (AlertWindow::backgroundColourId, Dlg::card);
        setColour (AlertWindow::textColourId, Dlg::text);
        setColour (AlertWindow::outlineColourId, Dlg::hairline (0.16f));
        setColour (TextEditor::highlightColourId, Palette::fireOrange.withAlpha (0.35f));
        setColour (TextEditor::highlightedTextColourId, Colours::white);
        setColour (CaretComponent::caretColourId, Palette::fireOrange);
        setColour (ProgressBar::backgroundColourId, Dlg::card);
        setColour (FileSearchPathListComponent::backgroundColourId, Dlg::field);   // scelta delle cartelle di JUCE (Opzioni > Cerca plugin)
        if (! dialogMode) return;
        setColour (ResizableWindow::backgroundColourId, Dlg::bg);
        setColour (Label::textColourId, Dlg::text);
        setColour (ListBox::backgroundColourId, Dlg::field);
        setColour (ListBox::outlineColourId, Colours::transparentBlack);
        setColour (ListBox::textColourId, Dlg::text);
        setColour (TextEditor::backgroundColourId, Dlg::field);
        setColour (TextEditor::textColourId, Dlg::text);
        setColour (ComboBox::textColourId, Dlg::text);
        setColour (ToggleButton::textColourId, Dlg::text);
        setColour (TextButton::textColourOffId, Dlg::text);
        setColour (Slider::textBoxTextColourId, Dlg::text);
        setColour (TableHeaderComponent::backgroundColourId, Dlg::card);
        setColour (FileSearchPathListComponent::backgroundColourId, Colours::transparentBlack);
    }

    //============================================================================== menu
    static bool systemRounds()   // Windows 11 arrotonda e ombreggia da solo le finestre a comparsa
    {
        static const bool w11 = juce::SystemStats::getOperatingSystemType() == juce::SystemStats::Windows11;
        return w11;
    }
    static constexpr int menuPad = 12, menuRight = 34;   // a destra: segno di spunta o freccia del sottomenu

    int getMenuWindowFlags() override { return systemRounds() ? 0 : juce::ComponentPeer::windowHasDropShadow; }
    void preparePopupMenuWindow (juce::Component& w) override { if (systemRounds()) DarkTitleBar::roundPopup (w); }
    int getPopupMenuBorderSize() override { return 5; }
    int getPopupMenuBorderSizeWithOptions (const juce::PopupMenu::Options&) override { return 5; }
    juce::Font getPopupMenuFont() override { return Dlg::font (14.5f); }

    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (findColour (juce::PopupMenu::backgroundColourId));
        Sangue::dried (g, { 0.0f, 0.0f, (float) w, (float) h }, 1.8f, 0.0f, 0.9f, 2.6f);   // solo nel margine: le voci restano pulite
        if (! systemRounds()) { g.setColour (Dlg::hairline (0.16f)); g.drawRect (0, 0, w, h); }
    }
    void drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int w, int h, const juce::PopupMenu::Options&) override { drawPopupMenuBackground (g, w, h); }

    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator, int standardHeight, int& w, int& h) override
    {
        if (isSeparator) { w = 60; h = 9; return; }
        w = juce::GlyphArrangement::getStringWidthInt (getPopupMenuFont(), text) + menuPad + menuRight + 4;
        h = juce::jlimit (28, 34, standardHeight);
    }
    void getIdealPopupMenuSectionHeaderSizeWithOptions (const juce::String& text, int, int& w, int& h, const juce::PopupMenu::Options&) override
    {
        w = juce::GlyphArrangement::getStringWidthInt (Dlg::font (13.5f, true), text) + menuPad * 2 + 8;
        h = 30;
    }
    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area, const juce::String& name) override
    {
        // il componente dell'intestazione e' gia' rientrato del bordo del menu: il testo si allinea a quello delle voci
        g.setFont (Dlg::font (13.5f, true));
        g.setColour (findColour (juce::PopupMenu::headerTextColourId));
        g.drawText (name, area.withTrimmedLeft (menuPad - getPopupMenuBorderSize()).withTrimmedBottom (4), juce::Justification::bottomLeft, true);
    }
    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                            bool hasSubMenu, const juce::String& text, const juce::String& shortcut, const juce::Drawable* icon, const juce::Colour* colour) override
    {
        using namespace juce;
        if (isSeparator)
        {
            g.setColour (Dlg::hairline (0.11f));
            g.fillRect (area.reduced (menuPad, 0).withSizeKeepingCentre (area.getWidth() - menuPad * 2, 1));
            return;
        }
        auto r = area.toFloat().reduced (5.0f, 1.0f);
        const bool hot = isHighlighted && isActive;
        if (hot)
        {
            g.setColour (findColour (PopupMenu::highlightedBackgroundColourId));
            g.fillRoundedRectangle (r, 5.0f);
        }
        // le voci non cliccabili sono spiegazioni da leggere: grigio chiaro, non trasparente
        const auto c = colour != nullptr ? *colour
                     : hot ? findColour (PopupMenu::highlightedTextColourId)
                     : isActive ? findColour (PopupMenu::textColourId) : Dlg::dim;
        r.removeFromLeft ((float) menuPad - 5.0f);
        auto right = r.removeFromRight ((float) menuRight - 5.0f);
        if (icon != nullptr) { icon->drawWithin (g, r.removeFromLeft (18.0f).withSizeKeepingCentre (18.0f, 18.0f), RectanglePlacement::centred, 1.0f); r.removeFromLeft (8.0f); }
        const auto mark = right.removeFromRight (24.0f).withSizeKeepingCentre (12.0f, 12.0f);
        if (hasSubMenu) Ui::drawIcon (g, "chev-right", mark, hot ? Palette::fireOrange : Dlg::dim);
        else if (isTicked) drawCheck (g, mark, Palette::fireOrange);
        g.setFont (getPopupMenuFont());
        if (shortcut.isNotEmpty())
        {
            g.setColour (Dlg::dim);
            const float sw = GlyphArrangement::getStringWidth (g.getCurrentFont(), shortcut) + 4.0f;
            g.drawText (shortcut, r.removeFromRight (sw), Justification::centredRight, false);
        }
        g.setColour (c);
        g.drawText (text, r, Justification::centredLeft, true);
    }
    void drawPopupMenuUpDownArrow (juce::Graphics& g, int width, int height, bool up) override
    {
        const auto bg = findColour (juce::PopupMenu::backgroundColourId);
        g.setGradientFill (juce::ColourGradient (bg, 0.0f, (float) height * 0.5f, bg.withAlpha (0.0f), 0.0f, up ? (float) height : 0.0f, false));
        g.fillRect (1, 1, width - 2, height - 2);
        chevron (g, { (float) width * 0.5f, (float) height * 0.5f }, up, Palette::fireOrange);
    }

    static void drawCheck (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float thickness = 2.0f)
    {
        juce::Path p;
        p.startNewSubPath (r.getX() + r.getWidth() * 0.04f, r.getY() + r.getHeight() * 0.54f);
        p.lineTo (r.getX() + r.getWidth() * 0.36f, r.getY() + r.getHeight() * 0.86f);
        p.lineTo (r.getX() + r.getWidth() * 0.96f, r.getY() + r.getHeight() * 0.18f);
        g.setColour (c);
        g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    static void chevron (juce::Graphics& g, juce::Point<float> c, bool up, juce::Colour col)
    {
        const float d = up ? 2.3f : -2.3f;
        juce::Path p;
        p.startNewSubPath (c.x - 4.5f, c.y + d); p.lineTo (c.x, c.y - d); p.lineTo (c.x + 4.5f, c.y + d);
        g.setColour (col);
        g.strokePath (p, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    //============================================================================== suggerimenti
    void drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height) override
    {
        const auto r = juce::Rectangle<float> ((float) width, (float) height);
        g.setColour (juce::Colour (0xff211e1f));
        g.fillRoundedRectangle (r, Dlg::radius);
        g.setColour (Dlg::hairline (0.2f));
        g.drawRoundedRectangle (r.reduced (0.5f), Dlg::radius, 1.0f);
        layoutTooltipText (text, Dlg::text).draw (g, r.reduced (10.0f, 7.0f));
    }

    //============================================================================== messaggi
    int getAlertBoxWindowFlags() override { return juce::ComponentPeer::windowAppearsOnTaskbar | (systemRounds() ? 0 : (int) juce::ComponentPeer::windowHasDropShadow); }
    int getAlertWindowButtonHeight() override { return 34; }
    juce::Font getAlertWindowTitleFont() override   { return Dlg::font (18.0f, true); }
    juce::Font getAlertWindowMessageFont() override { return Dlg::font (15.0f); }
    juce::Font getAlertWindowFont() override        { return Dlg::font (13.0f); }
    juce::Array<int> getWidthsForTextButtons (juce::AlertWindow&, const juce::Array<juce::TextButton*>& buttons) override
    {
        juce::Array<int> w;
        for (auto* b : buttons) w.add (juce::jmax (96, juce::GlyphArrangement::getStringWidthInt (Dlg::font (14.5f, true), b->getButtonText()) + 36));
        return w;
    }

    static constexpr int alertPad = 24, alertFooter = 66, alertIcon = 40;

    /** Titolo e testo del messaggio (rifatti solo quando il messaggio si disegna: succede di rado). */
    static juce::TextLayout alertText (const juce::String& s, float height, bool bold, juce::Colour c, float maxW)
    {
        juce::AttributedString a;
        a.setJustification (juce::Justification::topLeft);
        a.setLineSpacing (bold ? 0.0f : 3.0f);
        a.append (s, Dlg::font (height, bold), c);
        juce::TextLayout t;
        t.createLayout (a, maxW);
        return t;
    }

    /** Dispone un messaggio come le altre finestre: icona a sinistra, titolo, testo, eventuale casella, pulsanti in basso a destra. */
    static void arrangeAlert (juce::AlertWindow& w, const juce::String& message, bool editor = false)
    {
        using namespace juce;
        w.getProperties().set ("bq.msg", message);
        const int iconW = w.getAlertType() != MessageBoxIconType::NoIcon ? alertIcon + 16 : 0;
        const float maxW = message.length() > 420 ? 600.0f : 430.0f;
        const auto title = alertText (w.getName(), 18.0f, true, Dlg::text, maxW), msg = alertText (message, 15.0f, false, Dlg::dim, maxW);
        int buttonsW = 0;
        for (int i = 0; i < w.getNumButtons(); ++i) buttonsW += w.getButton (i)->getWidth() + (i > 0 ? 8 : 0);
        const int textW = (int) std::ceil (jmax (title.getWidth(), msg.getWidth())) + 2;
        const int width = jmax (380, textW + iconW + alertPad * 2, buttonsW + alertPad * 2);
        int h = alertPad + (int) std::ceil (title.getHeight()) + 8 + (int) std::ceil (msg.getHeight());
        if (editor) h += 8 + 34;
        h = jmax (h, alertPad + (iconW > 0 ? alertIcon : 0)) + 22 + alertFooter;
        w.setBounds (w.getBounds().withSizeKeepingCentre (width, h));

        if (editor)
            if (auto* te = w.getTextEditor ("name"))
            {
                te->setBounds (alertPad, h - alertFooter - 22 - 34, width - alertPad * 2, 34);
                te->setIndents (10, 0);
                te->setJustification (Justification::centredLeft);
                te->applyFontToAllText (Dlg::font (15.0f));
            }
        bool hasReturn = false;
        for (int i = 0; i < w.getNumButtons(); ++i) hasReturn = hasReturn || w.getButton (i)->isRegisteredForShortcut (KeyPress (KeyPress::returnKey));
        if (! hasReturn && w.getNumButtons() > 0) Ui::style (*w.getButton (0), "primary");
        int x = width - alertPad - buttonsW;
        for (int i = 0; i < w.getNumButtons(); ++i)
        {
            auto* b = w.getButton (i);
            b->setBounds (x, h - alertFooter + (alertFooter - 34) / 2, b->getWidth(), 34);
            x += b->getWidth() + 8;
        }
    }

    std::unique_ptr<juce::AlertWindow> createAlertWindowForOptions (const juce::MessageBoxOptions& opt) override
    {
        auto aw = LookAndFeel_V2::createAlertWindowForOptions (opt);   // pulsanti e tasti rapidi come sempre
        arrangeAlert (*aw, opt.getMessage());
        return aw;
    }

    void drawAlertBox (juce::Graphics& g, juce::AlertWindow& a, const juce::Rectangle<int>&, juce::TextLayout&) override
    {
        using namespace juce;
        const auto r = a.getLocalBounds();
        g.fillAll (Dlg::card);
        const bool arranged = a.getProperties().contains ("bq.msg");
        const auto footer = r.withTop (r.getBottom() - alertFooter);
        if (arranged)
        {
            g.setColour (Dlg::bg);       g.fillRect (footer);
            g.setColour (Dlg::hairline()); g.fillRect (footer.withHeight (1));
            Sangue::dried (g, r.toFloat(), 3.4f, systemRounds() ? 8.0f : 0.0f, 0.95f, 4.5f);   // sotto titolo e pulsanti
        }
        if (systemRounds()) DarkTitleBar::roundPopup (a);
        else { g.setColour (a.findColour (AlertWindow::outlineColourId)); g.drawRect (r); }

        if (! arranged)
        {
            // finestre preparate da JUCE (avanzamento della ricerca plugin, scelta delle cartelle): titolo e testo allineati al contenuto
            const auto margin = a.proportionOfWidth (0.1f);
            const auto text = a.getDescription().fromFirstOccurrenceOf (a.getName() + ". ", false, false).trim();
            const auto col = r.reduced (margin, 0);
            g.setFont (Dlg::font (18.0f, true)); g.setColour (Dlg::text);
            g.drawText (a.getName(), col.withTop (20).withHeight (24), Justification::centredLeft, true);
            auto lines = StringArray::fromLines (text); lines.removeEmptyStrings();
            const int slash = lines.size() > 0 ? lines[lines.size() - 1].lastIndexOfChar ('\\') : -1;
            if (slash > 0)   // file in esame: nome ben leggibile, cartella sotto
            {
                const auto path = lines[lines.size() - 1];
                lines.set (lines.size() - 1, path.substring (slash + 1));
                lines.add (path.substring (0, slash));
            }
            int y = 54;
            for (int i = 0; i < jmin (3, lines.size()); ++i, y += 21)
            {
                g.setColour (slash > 0 && i == lines.size() - 2 ? Dlg::text : Dlg::dim);
                const auto f = Dlg::font (14.5f);
                g.setFont (f);
                g.drawText (Dlg::fitPath (lines[i], f, (float) col.getWidth()), col.withTop (y).withHeight (20), Justification::centredLeft, false);
            }
            return;
        }

        int x = alertPad;
        if (a.getAlertType() != MessageBoxIconType::NoIcon)
        {
            const auto type = a.getAlertType();
            const auto c = type == MessageBoxIconType::WarningIcon ? Palette::warning : type == MessageBoxIconType::QuestionIcon ? Palette::fireOrange : Colour (0xffdfaab3);
            const auto tile = Rectangle<float> ((float) alertPad, (float) alertPad, (float) alertIcon, (float) alertIcon);
            g.setColour (c.withAlpha (0.15f));
            g.fillRoundedRectangle (tile, 10.0f);
            g.setColour (c);
            if (type == MessageBoxIconType::WarningIcon)
            {
                const auto t = tile.withSizeKeepingCentre (24.0f, 22.0f).translated (0.0f, -1.0f);
                Path p;
                p.addTriangle (t.getCentreX(), t.getY(), t.getRight(), t.getBottom(), t.getX(), t.getBottom());
                g.strokePath (p.createPathWithRoundedCorners (4.0f), PathStrokeType (2.0f, PathStrokeType::curved));
                g.fillRoundedRectangle (t.getCentreX() - 1.1f, t.getY() + 7.5f, 2.2f, 7.0f, 1.1f);
                g.fillEllipse (t.getCentreX() - 1.3f, t.getY() + 16.2f, 2.6f, 2.6f);
            }
            else
            {
                g.setFont (Dlg::font (26.0f, true));
                g.drawText (type == MessageBoxIconType::QuestionIcon ? "?" : "i", tile, Justification::centred, false);
            }
            x += alertIcon + 16;
        }
        const float tw = (float) (r.getWidth() - x - alertPad) + 1.0f;
        const auto title = alertText (a.getName(), 18.0f, true, Dlg::text, tw), msg = alertText (a.getProperties()["bq.msg"].toString(), 15.0f, false, Dlg::dim, tw);
        const float th = std::ceil (title.getHeight());
        title.draw (g, { (float) x, (float) alertPad, tw, th + 2.0f });
        msg.draw (g, { (float) x, (float) alertPad + th + 8.0f, tw, (float) footer.getY() - (float) alertPad - th - 8.0f });
    }

    //============================================================================== controlli delle finestre secondarie
    bool inDialog (const juce::Component& c) const { return dialogMode || c.findParentComponentOfClass<juce::AlertWindow>() != nullptr; }
    static bool isPrimary (const juce::Button& b)
    {
        // nei messaggi e' il pulsante del tasto Invio, o il primo se nessuno lo usa (vedi arrangeAlert)
        return Ui::styleOf (b) == "primary" || (b.findParentComponentOfClass<juce::AlertWindow>() != nullptr
                                                && dynamic_cast<juce::AlertWindow*> (b.getParentComponent()) != nullptr
                                                && b.isRegisteredForShortcut (juce::KeyPress (juce::KeyPress::returnKey)));
    }

    juce::Font getTextButtonFont (juce::TextButton& b, int h) override
    {
        return inDialog (b) ? Dlg::font (juce::jmin (14.5f, (float) h * 0.6f), isPrimary (b)) : StudioLookAndFeel::getTextButtonFont (b, h);
    }
    int getTextButtonWidthToFitText (juce::TextButton& b, int h) override
    {
        return inDialog (b) ? juce::GlyphArrangement::getStringWidthInt (getTextButtonFont (b, h), b.getButtonText()) + 26 : StudioLookAndFeel::getTextButtonWidthToFitText (b, h);
    }
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg, bool over, bool down) override
    {
        if (! inDialog (b)) { StudioLookAndFeel::drawButtonBackground (g, b, bg, over, down); return; }
        const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const float rad = juce::jmin (Dlg::radius, r.getHeight() * 0.3f);
        const bool en = b.isEnabled(), hot = over && en, on = b.getToggleState();
        const bool focus = b.hasKeyboardFocus (false);
        if (isPrimary (b) || on)
        {
            auto tone = [&] (juce::uint32 c) { const auto k = juce::Colour (c); return (down ? k.darker (0.12f) : hot ? k.brighter (0.16f) : k).withMultipliedAlpha (en ? 1.0f : 0.4f); };
            g.setGradientFill (juce::ColourGradient (tone (0xffdc1f3a), 0.0f, r.getY(), tone (0xffb8182f), 0.0f, r.getBottom(), false));
            g.fillRoundedRectangle (r, rad);
            if (focus) { g.setColour (juce::Colour (0xfffff3ec)); g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.5f); }
            return;
        }
        g.setColour ((down ? Dlg::control.darker (0.2f) : hot ? Dlg::control.brighter (0.16f) : Dlg::control).withMultipliedAlpha (en ? 1.0f : 0.45f));
        g.fillRoundedRectangle (r, rad);
        g.setColour (focus ? Palette::focus.withAlpha (0.85f) : hot ? Palette::fireOrange.withAlpha (0.75f) : Dlg::hairline (en ? 0.12f : 0.06f));
        g.drawRoundedRectangle (r.reduced (0.5f), rad, focus ? 1.5f : 1.0f);
    }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down) override
    {
        if (! inDialog (b)) { StudioLookAndFeel::drawButtonText (g, b, over, down); return; }
        const auto c = (isPrimary (b) || b.getToggleState() ? Dlg::onPrimary : Dlg::text).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f);
        const auto sign = b.getProperties()["bq.sign"].toString();
        if (sign.isNotEmpty())   // "+" e "-" disegnati: stessa forma a ogni dimensione
        {
            const auto m = b.getLocalBounds().toFloat().getCentre();
            g.setColour (c);
            g.fillRoundedRectangle (juce::Rectangle<float> (11.0f, 1.7f).withCentre (m), 0.8f);
            if (sign == "+") g.fillRoundedRectangle (juce::Rectangle<float> (1.7f, 11.0f).withCentre (m), 0.8f);
            return;
        }
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (c);
        g.drawText (b.getButtonText(), b.getLocalBounds().reduced (6, 0), juce::Justification::centred, true);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool down) override
    {
        if (! inDialog (b)) { StudioLookAndFeel::drawToggleButton (g, b, over, down); return; }
        const float h = (float) b.getHeight(), box = 16.0f;
        const auto r = juce::Rectangle<float> (4.5f, (h - box) * 0.5f, box, box);
        const bool on = b.getToggleState(), hot = over && b.isEnabled();
        const float en = b.isEnabled() ? 1.0f : 0.45f;
        g.setColour ((on ? (hot ? Palette::accent.brighter (0.2f) : Palette::accent) : Dlg::field).withMultipliedAlpha (en));
        g.fillRoundedRectangle (r, 4.5f);
        if (! on)
        {
            g.setColour (hot ? Palette::fireOrange : Dlg::hairline (0.3f * en));
            g.drawRoundedRectangle (r.reduced (0.5f), 4.5f, 1.0f);
        }
        else drawCheck (g, r.reduced (3.5f), Dlg::onPrimary.withMultipliedAlpha (en));
        g.setColour (b.findColour (juce::ToggleButton::textColourId).withMultipliedAlpha (en));
        g.setFont (Dlg::font (14.5f));
        g.drawText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (30).withTrimmedRight (2), juce::Justification::centredLeft, true);
        if (b.hasKeyboardFocus (false))
        {
            g.setColour (Palette::focus.withAlpha (0.8f));
            g.drawRoundedRectangle (r.expanded (2.5f), 6.5f, 1.4f);
        }
    }

    juce::Font getComboBoxFont (juce::ComboBox& b) override { return inDialog (b) ? Dlg::font (14.5f) : StudioLookAndFeel::getComboBoxFont (b); }
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override
    {
        StudioLookAndFeel::positionComboBoxText (b, l);
        if (inDialog (b)) l.setBounds (5, 1, b.getWidth() - 32, b.getHeight() - 2);
    }
    void drawComboBox (juce::Graphics& g, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox& b) override
    {
        if (! inDialog (b)) { StudioLookAndFeel::drawComboBox (g, w, h, down, bx, by, bw, bh, b); return; }
        const auto r = juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f);
        const bool hot = b.isEnabled() && (b.isMouseOver (true) || b.isPopupActive());
        g.setColour (Dlg::control.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.fillRoundedRectangle (r, Dlg::radius);
        g.setColour (b.hasKeyboardFocus (true) ? Palette::focus.withAlpha (0.8f) : hot ? Palette::fireOrange.withAlpha (0.75f) : Dlg::hairline (0.12f));
        g.drawRoundedRectangle (r.reduced (0.5f), Dlg::radius, 1.0f);
        chevron (g, { (float) w - 16.0f, (float) h * 0.5f }, false, Palette::fireOrange);
    }

    void fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor& t) override
    {
        if (! inDialog (t)) { StudioLookAndFeel::fillTextEditorBackground (g, w, h, t); return; }
        g.setColour (Dlg::field);
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h), Dlg::radius);
    }
    void drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& t) override
    {
        if (! inDialog (t)) { StudioLookAndFeel::drawTextEditorOutline (g, w, h, t); return; }
        const bool focus = t.hasKeyboardFocus (true) && ! t.isReadOnly();
        g.setColour (focus ? Palette::fireOrange.withAlpha (0.85f) : Dlg::hairline (0.12f));
        g.drawRoundedRectangle (juce::Rectangle<float> ((float) w, (float) h).reduced (0.5f), Dlg::radius, focus ? 1.4f : 1.0f);
    }

    juce::Font getLabelFont (juce::Label& l) override
    {
        return dialogMode && ! l.getFont().isBold() && juce::exactlyEqual (l.getFont().getHeight(), 15.0f) ? Dlg::font (14.5f) : StudioLookAndFeel::getLabelFont (l);
    }

    int getDefaultScrollbarWidth() override { return dialogMode ? 12 : StudioLookAndFeel::getDefaultScrollbarWidth(); }
    void drawScrollbar (juce::Graphics& g, juce::ScrollBar& s, int x, int y, int w, int h, bool vertical, int start, int size, bool over, bool down) override
    {
        if (! inDialog (s)) { StudioLookAndFeel::drawScrollbar (g, s, x, y, w, h, vertical, start, size, over, down); return; }
        if (dialogMode && dynamic_cast<juce::Viewport*> (s.getParentComponent()) == nullptr) g.fillAll (Dlg::bg);   // barre della finestra rimpicciolita: il contenuto non traspare
        auto t = vertical ? juce::Rectangle<int> (x, y + start, w, size).toFloat() : juce::Rectangle<int> (x + start, y, size, h).toFloat();
        t = vertical ? t.withSizeKeepingCentre (6.0f, t.getHeight() - 6.0f) : t.withSizeKeepingCentre (t.getWidth() - 6.0f, 6.0f);
        g.setColour (over || down ? Palette::fireOrange.withAlpha (0.85f) : juce::Colours::white.withAlpha (0.2f));
        g.fillRoundedRectangle (t, 3.0f);
    }

    void drawTableHeaderBackground (juce::Graphics& g, juce::TableHeaderComponent& h) override
    {
        g.fillAll (Dlg::card);
        g.setColour (Dlg::hairline (0.11f));
        g.fillRect (h.getLocalBounds().removeFromBottom (1));
    }
    void drawTableHeaderColumn (juce::Graphics& g, juce::TableHeaderComponent&, const juce::String& name, int, int w, int h, bool over, bool down, int flags) override
    {
        auto r = juce::Rectangle<int> (w, h).withTrimmedLeft (12).withTrimmedRight (6);
        const bool sorted = (flags & (juce::TableHeaderComponent::sortedForwards | juce::TableHeaderComponent::sortedBackwards)) != 0;
        g.setFont (Dlg::font (14.0f, true));
        g.setColour (over || down ? Palette::fireOrange : sorted ? Dlg::text : Dlg::dim);
        g.drawText (name, r, juce::Justification::centredLeft, true);
        if (sorted)
        {
            const float x = (float) r.getX() + juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), name) + 13.0f;
            if (x + 6.0f < (float) w) chevron (g, { x, (float) h * 0.5f }, (flags & juce::TableHeaderComponent::sortedForwards) != 0, Palette::fireOrange);
        }
    }

    void drawLevelMeter (juce::Graphics& g, int w, int h, float level) override
    {
        // barra continua, niente quadratini
        const auto r = juce::Rectangle<float> ((float) w, (float) h).withSizeKeepingCentre ((float) w, 8.0f);
        g.setColour (Dlg::field);
        g.fillRoundedRectangle (r, 4.0f);
        const float v = juce::jlimit (0.0f, 1.0f, level);
        if (v > 0.01f)
        {
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (r.withWidth (r.getWidth() * v).getSmallestIntegerContainer());
            g.setGradientFill (juce::ColourGradient (Palette::fireYellow, 0.0f, 0.0f, Palette::fireRed, (float) w, 0.0f, false));
            g.fillRoundedRectangle (r, 4.0f);
        }
        g.setColour (Dlg::hairline (0.12f));
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    }

    void drawProgressBar (juce::Graphics& g, juce::ProgressBar& b, int width, int height, double progress, const juce::String& text) override
    {
        if (! inDialog (b)) { StudioLookAndFeel::drawProgressBar (g, b, width, height, progress, text); return; }
        g.fillAll (Dlg::card);
        auto r = juce::Rectangle<float> ((float) width, (float) height);
        const bool known = progress >= 0.0 && progress <= 1.0;
        if (known)
        {
            g.setFont (Dlg::font (14.0f, true)); g.setColour (Dlg::text);
            g.drawText (juce::String (juce::roundToInt (progress * 100.0)) + "%", r.removeFromRight (46.0f), juce::Justification::centredRight, false);
        }
        r = r.withSizeKeepingCentre (r.getWidth(), 8.0f);
        g.setColour (Dlg::field);
        g.fillRoundedRectangle (r, 4.0f);
        const float phase = (float) (juce::Time::getMillisecondCounter() % 1600) / 1600.0f;
        const auto fill = known ? r.withWidth (r.getWidth() * (float) progress)
                                : juce::Rectangle<float> (r.getX() + (r.getWidth() * 1.3f) * phase - r.getWidth() * 0.3f, r.getY(), r.getWidth() * 0.3f, 8.0f).getIntersection (r);
        g.setGradientFill (juce::ColourGradient (Palette::fireYellow, r.getX(), 0.0f, Palette::fireOrange, r.getRight(), 0.0f, false));
        if (fill.getWidth() > 1.0f) g.fillRoundedRectangle (fill, 4.0f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float lo, float hi, const juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (! inDialog (s) || style != juce::Slider::LinearHorizontal) { StudioLookAndFeel::drawLinearSlider (g, x, y, w, h, pos, lo, hi, style, s); return; }
        const auto track = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).withSizeKeepingCentre ((float) w, 5.0f);
        g.setColour (Dlg::control);
        g.fillRoundedRectangle (track, 2.5f);
        g.setColour (Palette::fireOrange);
        g.fillRoundedRectangle (track.withRight (juce::jmax (track.getX() + 5.0f, pos)), 2.5f);
        g.setColour (s.isMouseOverOrDragging() ? juce::Colours::white : juce::Colour (0xfffff3ec));
        g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ pos, track.getCentreY() }));
        if (s.hasKeyboardFocus (false)) { g.setColour (Palette::focus); g.drawEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre ({ pos, track.getCentreY() }), 1.5f); }
    }

    void drawResizableWindowBorder (juce::Graphics& g, int w, int h, const juce::BorderSize<int>& b, juce::ResizableWindow& win) override
    {
        if (! win.getProperties().contains ("bq.secondary")) StudioLookAndFeel::drawResizableWindowBorder (g, w, h, b, win);
    }

private:
    const bool dialogMode;
};

/** Unica copia per tutte le finestre secondarie (SharedResourcePointer). */
struct DialogLookAndFeel : AppLookAndFeel { DialogLookAndFeel() : AppLookAndFeel (true) {} };

/** Suggerimenti con gli angoli arrotondati davvero trasparenti. */
struct RoundTooltipWindow : juce::TooltipWindow
{
    RoundTooltipWindow (juce::Component* parent, int delayMs) : TooltipWindow (parent, delayMs) { setOpaque (false); }
};
