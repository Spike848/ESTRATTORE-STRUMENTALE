#pragma once
#include "Widgets.h"

namespace es::ui
{
const Colour okGreen { 0xff3ddc97 };

//==============================================================================
/** Un lavoro in coda, con il suo avanzamento e i suoi pulsanti. */
class QueueRow : public Component, public SettableTooltipClient
{
public:
    struct Actions { std::function<void (const Job&)> cancel, retry, remove, listen; };

    QueueRow (const Job& j, const Actions& a) : actions (a), job (j)
    {
        setUp (stop, "ghost", "close", "Annulla questo lavoro");
        setUp (again, "ghost", "retry", "Riprova");
        setUp (listen, "ghost", "play", "Ascolta il risultato");
        setUp (discard, "ghost", "trash", "Togli dalla coda (i file restano)");
        stop.onClick    = [this] { actions.cancel (Job (job)); };
        again.onClick   = [this] { actions.retry (Job (job)); };
        listen.onClick  = [this] { actions.listen (Job (job)); };
        discard.onClick = [this] { actions.remove (Job (job)); };
        for (auto* b : { &stop, &again, &listen, &discard }) addChildComponent (b);
        keyboardFocusOnly (*this);
        update (j);
    }

    const String& id() const { return job.id; }
    const Job& current() const { return job; }
    bool isIndeterminate() const { return ! job.isFinished() && job.state != JobState::waiting && job.progress.fraction < 0.0; }

    void update (const Job& j)
    {
        const bool stateChanged = j.state != job.state || ! laidOut;
        job = j;
        if (stateChanged)
        {
            laidOut = true;
            stop.setVisible (! job.isFinished());
            again.setVisible (job.state == JobState::failed || job.state == JobState::cancelled);
            listen.setVisible (job.state == JobState::done && job.libraryId.isNotEmpty());
            discard.setVisible (job.isFinished());
            resized();
        }
        setTitle (title() + ", " + detail());
        setTooltip (job.error.isNotEmpty() ? job.error : job.warning.isNotEmpty() ? job.warning : job.source);
        repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 0).withSizeKeepingCentre (getWidth() - 16, 30);
        for (auto* b : { &discard, &listen, &again, &stop })
            if (b->isVisible()) b->setBounds (r.removeFromRight (32).reduced (1, 0));
        textRight = r.getRight() - 6;
    }

    void paint (Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.0f, 2.0f);
        const bool active = ! job.isFinished() && job.state != JobState::waiting;
        g.setColour (Colours::white.withAlpha (active ? 0.055f : 0.028f));
        g.fillRoundedRectangle (r, 8.0f);
        g.setColour (active ? Palette::fireOrange.withAlpha (0.45f) : Ui::hairline (0.06f));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);

        const auto [icon, colour] = look();
        const auto tile = Rectangle<float> (r.getX() + 9.0f, r.getCentreY() - 16.0f, 32.0f, 32.0f);
        g.setColour (colour.withAlpha (0.15f));
        g.fillRoundedRectangle (tile, 8.0f);
        Ui::drawIcon (g, icon, tile.reduced (8.0f), colour);

        auto text = Rectangle<int> ((int) tile.getRight() + 11, 0, textRight - (int) tile.getRight() - 11, getHeight());
        const bool bar = active;
        text = text.withSizeKeepingCentre (text.getWidth(), bar ? 48 : 37);
        auto top = text.removeFromTop (19);
        if (bar && job.progress.fraction >= 0.0)
        {
            g.setColour (Palette::fireYellow);
            g.setFont (font (13.0f, true));
            g.drawText (String ((int) (job.progress.fraction * 100.0)) + "%", top.removeFromRight (42), Justification::centredRight, false);
        }
        g.setColour (job.state == JobState::cancelled ? Palette::textDim : Palette::text);
        g.setFont (font (14.0f, true));
        g.drawText (title(), top, Justification::centredLeft, true);
        g.setColour (job.state == JobState::failed ? Palette::mute.brighter (0.35f)
                     : job.state == JobState::done && job.warning.isNotEmpty() ? Palette::warning : Palette::textDim);
        g.setFont (font (12.5f));
        g.drawText (detail(), text.removeFromTop (18), Justification::centredLeft, true);
        if (bar)
        {
            text.removeFromTop (4);
            const auto track = text.removeFromTop (5).toFloat();
            g.setColour (Colour (0xff050304));
            g.fillRoundedRectangle (track, 2.5f);
            auto fill = track.withWidth (track.getWidth() * (float) jlimit (0.0, 1.0, job.progress.fraction));
            if (job.progress.fraction < 0.0)
            {
                const float phase = (float) (Time::getMillisecondCounter() % 1600) / 1600.0f;
                fill = track.withX (track.getX() + track.getWidth() * (1.3f * phase - 0.3f)).withWidth (track.getWidth() * 0.3f).getIntersection (track);
            }
            if (fill.getWidth() > 1.0f)
            {
                g.setGradientFill (ColourGradient (Palette::fireRed, track.getX(), 0.0f, Palette::fireOrange, track.getRight(), 0.0f, false));
                g.fillRoundedRectangle (fill, 2.5f);
                if (job.progress.fraction > 0.0)
                {
                    for (float x = track.getX() + 9.0f; x < fill.getRight() - 6.0f; x += 23.0f)   // cola sotto la barra, a passi non tutti uguali
                    {
                        const float k = 0.5f + 0.5f * std::sin (x * 1.7f), w = 1.6f + 1.2f * k;
                        g.fillRoundedRectangle (x + 9.0f * k, track.getCentreY(), w, 4.0f + 3.5f * k, w * 0.5f);
                    }
                    g.fillEllipse (Rectangle<float> (9.0f, 9.0f).withCentre ({ fill.getRight() - 2.0f, track.getCentreY() }));
                    g.setColour (Sangue::bone.withAlpha (0.85f));
                    g.fillEllipse (Rectangle<float> (2.4f, 2.4f).withCentre ({ fill.getRight() - 3.4f, track.getCentreY() - 1.6f }));
                }
            }
        }
    }

private:
    String title() const { return job.title.isNotEmpty() ? job.title : job.source; }
    std::pair<const char*, Colour> look() const
    {
        switch (job.state)
        {
            case JobState::waiting:     return { "clock", Palette::textDim };
            case JobState::downloading: return { "download", Palette::violet.brighter (0.4f) };
            case JobState::separating:  return { "wave", Palette::fireOrange };
            case JobState::done:        return job.warning.isNotEmpty() ? std::pair { "warning", Palette::warning } : std::pair { "check", okGreen };
            case JobState::cancelled:   return { "close", Palette::textDim };
            case JobState::failed:      break;
        }
        return { "warning", Palette::mute };
    }
    String detail() const
    {
        switch (job.state)
        {
            case JobState::waiting:     return "In attesa" + separator() + describe (job.options);
            case JobState::downloading: return job.progress.message.isNotEmpty() ? job.progress.message : String ("Scarico l'audio");
            case JobState::separating:  return (job.progress.message.isNotEmpty() ? job.progress.message : String ("Separo")) + separator() + modelName (job.options.modelId);
            case JobState::done:        return job.warning.isNotEmpty() ? job.warning : "Finito" + separator() + describe (job.options);
            case JobState::cancelled:   return "Annullato";
            case JobState::failed:      break;
        }
        return job.error.isNotEmpty() ? job.error : String ("Errore sconosciuto");
    }

    const Actions& actions;
    Job job;
    TextButton stop, again, listen, discard;
    int textRight = 0;
    bool laidOut = false;
};

//==============================================================================
class QueuePanel : public Component, private Timer
{
public:
    QueuePanel()
    {
        viewport.setViewedComponent (&list, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (10);
        viewport.setWantsKeyboardFocus (false);
        addAndMakeVisible (viewport);
        clear.setButtonText ("Pulisci");
        setUp (clear, "ghost", "trash", "Togli dalla coda i lavori finiti (i file restano)");
        clear.onClick = [this] { if (onClear) onClear(); };
        addChildComponent (clear);
        keyboardFocusOnly (*this);
    }
    QueueRow::Actions actions;
    std::function<void()> onClear;

    void setJobs (const std::vector<Job>& jobs)
    {
        // le righe esistenti restano: focus da tastiera e scorrimento non saltano
        OwnedArray<QueueRow> next;
        for (const auto& j : jobs)
        {
            QueueRow* row = nullptr;
            for (int i = 0; i < rows.size(); ++i)
                if (rows[i]->id() == j.id) { row = rows.removeAndReturn (i); row->update (j); break; }
            if (row == nullptr) { row = new QueueRow (j, actions); list.addAndMakeVisible (row); }
            next.add (row);
        }
        const bool grew = next.size() > lastCount;
        lastCount = next.size();
        rows.swapWith (next);
        bool finished = false;
        for (auto* r : rows) finished = finished || r->current().isFinished();
        anyFinished = finished;
        resized();
        repaint();
        if (grew) viewport.setViewPosition (0, list.getHeight());
        followAnimation();
    }
    void progress (const Job& j)
    {
        for (auto* r : rows) if (r->id() == j.id) r->update (j);
        followAnimation();
    }
    void setHeaderVisible (bool v) { headerVisible = v; resized(); repaint(); }
    bool hasFinished() const { return anyFinished; }

    void paint (Graphics& g) override
    {
        Ui::drawPanel (g, getLocalBounds().toFloat());
        if (headerVisible)
        {
            Ui::drawIcon (g, "bars", { 13.0f, 13.0f, 15.0f, 15.0f }, Palette::fireOrange);
            g.setColour (Palette::text);
            g.setFont (font (15.0f, true));
            g.drawText ("Coda", 36, 6, 100, 28, Justification::centredLeft, false);
        }
        if (rows.isEmpty())
        {
            paintEmpty (g, "Nessuna canzone in coda.\nAggiungine una: la separazione parte da sola.", viewport.getBounds());
        }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        clear.setVisible (headerVisible && anyFinished);   // nella finestra stretta il pulsante sta accanto alle schede
        if (headerVisible)
        {
            clear.setBounds (r.removeFromTop (28).removeFromRight (90));
            r.removeFromTop (4);
        }
        viewport.setBounds (r);
        const int h = rows.size() * rowHeight;
        const int w = r.getWidth() - (h > r.getHeight() ? viewport.getScrollBarThickness() + 2 : 0);
        list.setSize (w, h);
        for (int i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, i * rowHeight, w, rowHeight);
    }

private:
    static constexpr int rowHeight = 62;
    void followAnimation()
    {
        bool any = false;
        for (auto* r : rows) any = any || r->isIndeterminate();
        if (any != isTimerRunning()) { if (any) startTimerHz (30); else stopTimer(); }
    }
    void timerCallback() override { for (auto* r : rows) if (r->isIndeterminate()) r->repaint(); }

    Viewport viewport;
    Component list;
    OwnedArray<QueueRow> rows;
    TextButton clear;
    bool headerVisible = true, anyFinished = false;
    int lastCount = 0;
};

//==============================================================================
class LibraryPanel : public Component, private ListBoxModel
{
public:
    LibraryPanel()
    {
        list.setModel (this);
        list.setRowHeight (52);
        list.setColour (ListBox::backgroundColourId, Colours::transparentBlack);
        list.setOutlineThickness (0);
        list.setTitle ("Libreria");
        list.getViewport()->setScrollBarThickness (10);
        addAndMakeVisible (list);
        hover = std::make_unique<Dlg::RowHover> (list);
    }
    ~LibraryPanel() override { hover.reset(); list.setModel (nullptr); }

    std::function<void (const LibraryEntry&, bool play)> onOpen;
    std::function<void (const LibraryEntry&, Rectangle<int> screenArea)> onMenu;
    std::function<void (const LibraryEntry&)> onRemove;

    void setEntries (std::vector<LibraryEntry> e)
    {
        const auto selected = selectedId();
        entries = std::move (e);
        list.updateContent();
        list.deselectAllRows();
        select (selected);
        repaint();
    }
    void select (const String& id)
    {
        for (int i = 0; i < (int) entries.size(); ++i)
            if (entries[(size_t) i].id == id) list.selectRow (i);
    }
    void setCurrent (const String& id, bool isPlaying)
    {
        if (id == currentId && isPlaying == playing) return;
        currentId = id;
        playing = isPlaying;
        list.repaint();
    }
    void setHeaderVisible (bool v) { headerVisible = v; resized(); repaint(); }

    void paint (Graphics& g) override
    {
        Ui::drawPanel (g, getLocalBounds().toFloat());
        if (headerVisible)
        {
            Ui::drawIcon (g, "note", { 13.0f, 13.0f, 15.0f, 15.0f }, Palette::violet.brighter (0.4f));
            g.setColour (Palette::text);
            g.setFont (font (15.0f, true));
            g.drawText ("Libreria", 36, 6, 120, 28, Justification::centredLeft, false);
            if (! entries.empty())
            {
                g.setColour (Palette::textDim);
                g.setFont (font (12.5f));
                g.drawText (entries.size() == 1 ? String ("1 brano") : String (entries.size()) + " brani",
                            getLocalBounds().removeFromTop (34).withTrimmedTop (6).withTrimmedRight (14), Justification::centredRight, false);
            }
        }
        if (entries.empty())
        {
            paintEmpty (g, utf8 ("La libreria è vuota.\nQui trovi le canzoni già separate."), list.getBounds());
        }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (5, 6);
        if (headerVisible) r.removeFromTop (32);
        list.setBounds (r);
    }

private:
    static constexpr int menuWidth = 36;
    const LibraryEntry* at (int row) const { return isPositiveAndBelow (row, (int) entries.size()) ? &entries[(size_t) row] : nullptr; }
    String selectedId() const { const auto* e = at (list.getSelectedRow()); return e != nullptr ? e->id : String(); }

    int getNumRows() override { return (int) entries.size(); }
    String getNameForRow (int row) override { const auto* e = at (row); return e != nullptr ? e->title : String(); }
    String getTooltipForRow (int row) override { const auto* e = at (row); return e != nullptr ? e->title + "\n" + describe (e->options) + "\n" + e->source : String(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool selected) override
    {
        const auto* e = at (row);
        if (e == nullptr) return;
        const bool hovered = Dlg::hoverRow (list) == row, on = e->id == currentId;
        Dlg::drawRow (g, w, h, selected, hovered);
        if (selected && list.hasKeyboardFocus (true))
        {
            g.setColour (Palette::focus.withAlpha (0.55f));
            g.drawRoundedRectangle (Rectangle<float> ((float) w, (float) h).reduced (3.5f, 1.5f), 5.0f, 1.0f);
        }
        const auto tile = Rectangle<float> (12.0f, (float) h * 0.5f - 15.0f, 30.0f, 30.0f);
        const auto c = on ? Palette::fireOrange : Palette::violet.brighter (0.4f);
        g.setColour (c.withAlpha (0.14f));
        g.fillRoundedRectangle (tile, 8.0f);
        Ui::drawIcon (g, on && playing ? "bars" : hovered || on ? "play" : "note", tile.reduced (8.5f), c);

        auto text = Rectangle<int> (52, 0, w - 52 - menuWidth, h).withSizeKeepingCentre (w - 52 - menuWidth, 37);
        g.setColour (Palette::text);
        g.setFont (font (14.0f, true));
        g.drawText (e->title, text.removeFromTop (19), Justification::centredLeft, true);
        g.setColour (Palette::textDim);
        g.setFont (font (12.5f));
        g.drawText (timeText (e->durationSeconds) + separator() + modelName (e->options.modelId) + separator() + dateText (e->created), text, Justification::centredLeft, true);
        Ui::drawIcon (g, "more", Rectangle<int> (w - menuWidth, 0, menuWidth - 6, h).withSizeKeepingCentre (17, 17).toFloat(),
                      hovered || selected ? Palette::text : Palette::textDim.withAlpha (0.6f));
    }
    void listBoxItemClicked (int row, const MouseEvent& e) override
    {
        const auto* entry = at (row);
        if (entry == nullptr) return;
        if (! e.mods.isPopupMenu() && e.x < list.getVisibleRowWidth() - menuWidth) { if (onOpen) onOpen (LibraryEntry (*entry), false); return; }
        const auto area = list.localAreaToGlobal (list.getRowPosition (row, true));
        if (onMenu) onMenu (LibraryEntry (*entry), e.mods.isPopupMenu() ? Rectangle<int> (e.getScreenPosition(), e.getScreenPosition()) : area.withLeft (area.getRight() - menuWidth));
    }
    void listBoxItemDoubleClicked (int row, const MouseEvent& e) override
    {
        if (const auto* entry = at (row); entry != nullptr && onOpen && e.x < list.getVisibleRowWidth() - menuWidth) onOpen (LibraryEntry (*entry), true);
    }
    void returnKeyPressed (int row) override { if (const auto* e = at (row); e != nullptr && onOpen) onOpen (LibraryEntry (*e), true); }
    void deleteKeyPressed (int row) override { if (const auto* e = at (row); e != nullptr && onRemove) onRemove (LibraryEntry (*e)); }

    ListBox list;
    std::unique_ptr<Dlg::RowHover> hover;
    std::vector<LibraryEntry> entries;
    String currentId;
    bool playing = false, headerVisible = true;
};

//==============================================================================
/** Ascolto: traccia, forma d'onda, comandi, volume e meter. */
class PlayerPanel : public Component, private Timer
{
public:
    PlayerPanel (StemPlayer& p, ISettingsStore& s) : player (p), settings (s), wave (p)
    {
        setUp (playButton, "primary", "play", "Ascolta (Spazio)");
        playButton.onClick = [this] { toggle(); };
        setUp (saveButton, "ghost", "save", "Salva una copia di una traccia (Ctrl+S)");
        setUp (folderButton, "ghost", "open", "Apri la cartella con le tracce di questo brano");
        setUp (moreButton, "ghost", "more", "Altre azioni su questo brano");
        saveButton.onClick   = [this] { if (onSave) onSave (saveButton); };
        folderButton.onClick = [this] { if (onFolder) onFolder(); };
        moreButton.onClick   = [this] { if (onMore) onMore (moreButton); };
        stems.onSelect = [this] (int i) { chooseStem (shown[(size_t) i]); };

        volume.setSliderStyle (Slider::LinearHorizontal);
        volume.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
        volume.setRange (0.0, 1.0, 0.01);
        volume.setDoubleClickReturnValue (true, 0.8);
        volume.setTitle ("Volume");
        volume.setWantsKeyboardFocus (true);
        volume.setMouseClickGrabsKeyboardFocus (false);
        wave.setMouseClickGrabsKeyboardFocus (false);
        volume.setTooltip ("Volume di ascolto: non cambia i file");
        volume.setValue (settings.get().volume, dontSendNotification);
        player.setVolume (volume.getValue());
        volume.onValueChange = [this] { player.setVolume (volume.getValue()); repaint (volumeIcon); if (! volume.isMouseButtonDown()) saveVolume(); };
        volume.onDragEnd = [this] { saveVolume(); };
        wave.onSeek = [this] { refreshTime(); };

        for (Component* c : std::initializer_list<Component*> { &playButton, &saveButton, &folderButton, &moreButton, &stems, &wave, &volume, &meter }) addAndMakeVisible (c);
        keyboardFocusOnly (*this);
        refresh();
    }

    std::function<void (Component&)> onSave, onMore;
    std::function<void()> onFolder, onPlayStateChanged;
    std::function<void (const String&)> onProblem;

    void setEntry (const LibraryEntry& e) { entry = e; refresh(); }
    void clearEntry() { entry.reset(); refresh(); }
    const std::optional<LibraryEntry>& current() const { return entry; }

    void toggle()
    {
        if (player.isPlaying()) player.pause();
        else if (! player.play()) { if (player.error().isNotEmpty() && onProblem) onProblem (player.error()); }
        refreshTransport();
    }
    void chooseStem (int s)
    {
        if (! player.hasStem (s)) return;
        player.setStem (s);
        refreshStems();
        wave.repaint();
    }

    /** Da chiamare quando cambia il brano caricato o il suo stato. */
    void refresh()
    {
        const bool ready = player.state() == StemPlayer::State::ready;
        playButton.setEnabled (ready);
        playButton.setAlpha (ready ? 1.0f : 0.4f);
        saveButton.setEnabled (ready);
        for (auto* b : { &saveButton, &folderButton, &moreButton }) b->setVisible (entry.has_value());
        volume.setEnabled (true);
        refreshStems();
        refreshTransport();
        resized();
        repaint();
    }
    void refreshTransport()
    {
        const bool on = player.isPlaying();
        Ui::icon (playButton, on ? "stop-bars" : "play");
        playButton.setTooltip (on ? "Pausa (Spazio)" : "Ascolta (Spazio)");
        playButton.setTitle (on ? "Pausa" : "Ascolta");
        playButton.repaint();
        wasPlaying = on;
        if (! isTimerRunning()) startTimerHz (60);
        if (onPlayStateChanged) onPlayStateChanged();
    }
    void showLevels (float l, float r) { meter.setLevels (l, r); Sangue::pulse() = Sangue::fromPeak (jmax (l, r)); stopTimer(); }   // schermate dimostrative

    void paint (Graphics& g) override
    {
        Ui::drawPanel (g, getLocalBounds().toFloat(), Colour (0xf01c1919), Colour (0xf0110f0f));
        Ui::drawIcon (g, "test", { 14.0f, 15.0f, 16.0f, 16.0f }, Palette::fireOrange);
        auto t = titleArea;
        const auto name = entry ? entry->title : String ("Ascolto");
        const auto f = font (15.0f, true);
        g.setColour (Palette::text);
        g.setFont (f);
        g.drawText (name, t, Justification::centredLeft, true);
        t.removeFromLeft (roundToInt (widthOf (f, name)) + 14);
        if (entry && t.getWidth() > 90)
        {
            g.setColour (Palette::textDim);
            g.setFont (font (12.5f));
            g.drawText (describe (entry->options), t, Justification::centredLeft, true);
        }
        g.setColour (Palette::text);
        g.setFont (font (15.0f, true));
        const auto now = timeText (player.position());
        g.drawText (now, timeArea, Justification::centredLeft, false);
        g.setColour (Palette::textDim);
        g.setFont (font (13.0f));
        g.drawText ("/ " + timeText (player.length()), timeArea.withTrimmedLeft (roundToInt (widthOf (font (15.0f, true), now)) + 7), Justification::centredLeft, false);
        Ui::drawIcon (g, volume.getValue() <= 0.0 ? "muted" : "audio", volumeIcon.toFloat(), Palette::textDim);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12, 9);
        meter.setBounds (r.removeFromRight (62).withTrimmedTop (2));
        r.removeFromRight (12);
        auto top = r.removeFromTop (28);
        for (auto* b : { &moreButton, &folderButton, &saveButton }) { b->setBounds (top.removeFromRight (32)); top.removeFromRight (2); }
        titleArea = top.withTrimmedLeft (26).withTrimmedRight (8);
        r.removeFromTop (6);

        const int stemsW = stems.idealWidth();
        const bool twoLines = r.getWidth() < 46 + 124 + stemsW + 160;
        auto bottom = r.removeFromBottom (34);
        r.removeFromBottom (7);
        playButton.setBounds (bottom.removeFromLeft (46));
        bottom.removeFromLeft (12);
        timeArea = bottom.removeFromLeft (112);
        auto vol = bottom.removeFromRight (jmin (170, bottom.getWidth() - (twoLines ? 0 : stemsW + 8)));
        volumeIcon = vol.removeFromLeft (18).withSizeKeepingCentre (17, 17);
        vol.removeFromLeft (6);
        volume.setBounds (vol);
        if (twoLines)
        {
            stems.setBounds (r.removeFromBottom (28));
            r.removeFromBottom (6);
        }
        else stems.setBounds (bottom.withSizeKeepingCentre (jmin (stemsW, bottom.getWidth()), 30));
        wave.setBounds (r);
    }

private:
    void refreshStems()
    {
        shown.clear();
        std::vector<SegmentBar::Item> items;
        for (int s = 0; s < StemPlayer::numStems; ++s)
        {
            if (s == StemPlayer::vocalsWithEcho && ! player.hasStem (s)) continue;   // esiste solo se si e' tolta l'eco
            shown.push_back (s);
            items.push_back ({ StemPlayer::stemName (s), "Passa a questa traccia senza perdere il punto (tasto " + String ((int) shown.size()) + ")", player.hasStem (s) });
        }
        const bool changed = (int) shown.size() != lastShown;
        lastShown = (int) shown.size();
        stems.setItems (items);
        const auto it = std::find (shown.begin(), shown.end(), player.stem());
        stems.setSelected (player.state() == StemPlayer::State::ready && it != shown.end() ? (int) (it - shown.begin()) : -1);
        if (changed) resized();
    }
    void refreshTime()
    {
        const int s = (int) player.position();
        if (s != lastSecond) { lastSecond = s; repaint (timeArea); }
    }
    void saveVolume()
    {
        auto s = settings.get();
        if (approximatelyEqual (s.volume, volume.getValue())) return;
        s.volume = volume.getValue();
        settings.set (s);
    }
    void timerCallback() override
    {
        const auto [l, r] = player.takeLevels();
        const bool lit = meter.setLevels (l, r);
        Sangue::pulse() = lit ? jmax (Sangue::fromPeak (jmax (l, r)), Sangue::pulse() * 0.93f) : 0.0f;   // i cuori sentono la musica
        wave.refreshPlayhead();
        refreshTime();
        if (player.isPlaying() != wasPlaying) refreshTransport();   // fine del brano o uscita audio staccata
        const auto p = player.peaks (player.stem());
        const bool drawing = p != nullptr && p->ready.load() < (int) p->values.size() && player.state() == StemPlayer::State::ready;
        if (! player.isPlaying() && ! lit && ! drawing) { Sangue::pulse() = 0.0f; stopTimer(); }
    }

    StemPlayer& player;
    ISettingsStore& settings;
    std::optional<LibraryEntry> entry;
    TextButton playButton, saveButton, folderButton, moreButton;
    SegmentBar stems;
    std::vector<int> shown;
    WaveformView wave;
    Slider volume;
    SegmentMeter meter;
    Rectangle<int> titleArea, timeArea, volumeIcon;
    int lastSecond = -1, lastShown = -1;
    bool wasPlaying = false;
};

} // namespace es::ui
