#pragma once
#include "Widgets.h"

namespace es::ui
{

/** Colonna di sinistra: modello, opzioni, intervallo e uscita. Ogni scelta viene salvata subito. */
class OptionsPanel : public Component
{
public:
    explicit OptionsPanel (ISettingsStore& s) : store (s)
    {
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (10);
        viewport.setWantsKeyboardFocus (false);
        addAndMakeVisible (viewport);

        auto addCard = [this] (const String& id, const String& name, const String& text)
        {
            auto* c = cards.add (new ChoiceCard (id, name, text));
            c->onClick = [this, id] { choose (id); };
            content.addAndMakeVisible (c);
        };
        for (const auto& m : qualityModes()) addCard (m.id, m.name, m.description);
        if (const auto* kara = findModel ("kara")) addCard (kara->id, "Karaoke", "Toglie la voce principale, lascia i cori");

        advanced.addItem (utf8 ("Come la qualità scelta sopra"), 1);
        int id = 2;
        for (const auto& m : separationModels())
        {
            advanced.addItem (m.name, id);
            advanced.setItemEnabled (id, isInstalled (m.id));
            ++id;
        }
        advanced.setTitle ("Modello singolo");
        advanced.setTooltip (utf8 ("Per esperti: usa un solo modello preciso al posto della qualità scelta sopra"));
        advanced.onChange = [this]
        {
            const int index = advanced.getSelectedId() - 2;
            if (index >= 0) choose (separationModels()[(size_t) index].id);
            else if (findMode (settings.options.modelId) == nullptr) choose (defaultModelId());
        };
        content.addAndMakeVisible (advanced);

        deEcho.setButtonText ("Togli eco e riverbero");
        deEcho.onClick = [this] { settings.options.deEcho = deEcho.getToggleState(); save(); };
        sample.setButtonText ("Prova da 30 secondi");
        sample.setTooltip ("Elabora solo 30 secondi a partire dall'inizio indicato: utile per confrontare i modelli");
        sample.onClick = [this] { refreshRange(); };
        content.addAndMakeVisible (deEcho);
        content.addAndMakeVisible (sample);

        auto setUpTime = [this] (TextEditor& t, const char* empty, const char* title, const char* tip)
        {
            t.setLookAndFeel (&fieldLook.get());   // angoli arrotondati come gli altri controlli
            t.setTitle (title);
            t.setTooltip (tip);
            t.setInputRestrictions (9, "0123456789:.,");
            t.setFont (font (14.0f));
            t.setJustification (Justification::centredLeft);
            t.setIndents (8, 0);
            t.setTextToShowWhenEmpty (empty, Palette::textDim);
            t.setSelectAllWhenFocused (true);
            t.onTextChange = [this] { refreshRange(); };
            t.onEscapeKey = t.onReturnKey = [] { Component::unfocusAllComponents(); };
            content.addAndMakeVisible (t);
        };
        setUpTime (start, "0:00", "Inizio", "Da dove cominciare, in minuti e secondi (per esempio 1:05)");
        setUpTime (end, "Fine brano", "Fine", "Dove fermarsi, in minuti e secondi. Vuoto = fino alla fine");

        format.setItems ({ { "WAV", utf8 ("Senza perdita, file più grandi") }, { "FLAC", utf8 ("Senza perdita, file più piccoli") }, { "MP3", "Compresso a 320 kbit/s" } });
        format.onSelect = [this] (int i) { settings.options.format = (OutputFormat) i; save(); };
        device.setItems ({ { "Scheda grafica", utf8 ("Molto più veloce. Se non è disponibile si usa il processore") }, { "Processore", utf8 ("Funziona sempre, ma è molto più lento: conviene la qualità Veloce") } });
        device.onSelect = [this] (int i) { settings.options.device = i == 0 ? Device::gpu : Device::cpu; save(); };
        content.addAndMakeVisible (format);
        content.addAndMakeVisible (device);

        setUp (folder, "", "open", {});
        folder.setTitle ("Cambia la cartella dei risultati");
        folder.onClick = [this] { chooseFolder(); };
        content.addAndMakeVisible (folder);
        content.onPaint = [this] (Graphics& g) { paintContent (g); };
        keyboardFocusOnly (*this);
        refresh();
    }

    ~OptionsPanel() override { start.setLookAndFeel (nullptr); end.setLookAndFeel (nullptr); }

    /** Rilegge le impostazioni salvate (senza toccare intervallo e prova, che valgono solo per questa sessione). */
    void refresh()
    {
        settings = store.get();
        if (! isInstalled (settings.options.modelId)) settings.options.modelId = defaultModelId();
        const auto& o = settings.options;
        const auto* mode = findMode (o.modelId);
        int single = 1;
        for (size_t i = 0; i < separationModels().size(); ++i)
            if (mode == nullptr && separationModels()[i].id == o.modelId) single = (int) i + 2;
        advanced.setSelectedId (single, dontSendNotification);
        singleText = single > 1 ? separationModels()[(size_t) (single - 2)].description : String();
        for (auto* c : cards)
        {
            const bool installed = isInstalled (c->choiceId);
            c->setEnabled (installed);
            c->setToggleState (installed && c->choiceId == o.modelId, dontSendNotification);
        }
        const bool canDeEcho = modelFile (deEchoModel()).existsAsFile();
        deEcho.setEnabled (canDeEcho);
        deEcho.setTooltip (canDeEcho ? utf8 ("Pulisce la voce dopo la separazione. La voce con l'eco originale resta disponibile")
                                     : utf8 ("Il modello per togliere l'eco non è installato"));
        if (! canDeEcho) settings.options.deEcho = false;
        deEcho.setToggleState (o.deEcho, dontSendNotification);
        format.setSelected ((int) o.format);
        device.setSelected (o.device == Device::gpu ? 0 : 1);
        folder.setTooltip (settings.outputDir.getFullPathName() + "\nClic per cambiare cartella");
        refreshRange();
        content.repaint();
        if (onChange) onChange();
    }

    /** Scelte attuali; niente (e il motivo in error) se l'intervallo o il modello non vanno bene. */
    std::optional<SeparationOptions> options (String& error) const
    {
        auto o = settings.options;
        if (! isInstalled (o.modelId))
        {
            error = utf8 ("Mancano i file dei modelli: la separazione non può partire.");
            return std::nullopt;
        }
        error = rangeError();
        if (error.isNotEmpty()) return std::nullopt;
        o.startSeconds = parseTime (start.getText()).value_or (0.0);
        o.endSeconds.reset();
        if (sample.getToggleState()) o.endSeconds = o.startSeconds + 30.0;
        else if (end.getText().trim().isNotEmpty()) o.endSeconds = parseTime (end.getText());
        return o;
    }
    File outputDir() const { return settings.outputDir; }
    Device chosenDevice() const { return settings.options.device; }
    std::function<void()> onChange;

    /** Solo per le schermate dimostrative. */
    void showRange (const String& from, const String& to, bool sampleOn)
    {
        sample.setToggleState (sampleOn, dontSendNotification);
        start.setText (from, false);
        end.setText (to, false);
        refreshRange();
    }

    void paint (Graphics& g) override { Ui::drawPanel (g, getLocalBounds().toFloat()); }
    void resized() override
    {
        viewport.setBounds (getLocalBounds().reduced (2, 6));
        const int w = viewport.getWidth();
        layout (w);
        if (content.getHeight() > viewport.getHeight()) layout (w - viewport.getScrollBarThickness());
    }

private:
    struct Content : Component
    {
        std::function<void (Graphics&)> onPaint;
        void paint (Graphics& g) override { onPaint (g); }
    };

    void layout (int w)
    {
        captions.clear();
        auto r = Rectangle<int> (0, 0, w, 4000).reduced (10, 0);
        auto section = [&] (const String& text, int gap) { r.removeFromTop (gap); captions.push_back ({ text, r.removeFromTop (20).withTrimmedLeft (2) }); };
        header = r.removeFromTop (30);
        section (utf8 ("QUALITÀ"), 0);
        for (auto* c : cards) c->setBounds (r.removeFromTop (50));
        r.removeFromTop (6);
        section ("MODELLO SINGOLO (AVANZATO)", 0);
        advanced.setBounds (r.removeFromTop (28).reduced (2, 0));
        singleArea = r.removeFromTop (singleText.isEmpty() ? 0 : 20).withTrimmedLeft (2);
        section ("OPZIONI", 10);
        deEcho.setBounds (r.removeFromTop (28));
        sample.setBounds (r.removeFromTop (28));
        r.removeFromTop (6);
        {
            auto line = r.removeFromTop (20), fields = r.removeFromTop (28).reduced (2, 0);
            const int half = (fields.getWidth() - 8) / 2;
            captions.push_back ({ "INIZIO", line.removeFromLeft (half + 10).withTrimmedLeft (2) });
            captions.push_back ({ "FINE", line });
            start.setBounds (fields.removeFromLeft (half));
            fields.removeFromLeft (8);
            end.setBounds (fields);
            rangeArea = r.removeFromTop (rangeText.isEmpty() ? 4 : 20).withTrimmedLeft (2);
        }
        section ("FORMATO", 6);
        format.setBounds (r.removeFromTop (30).reduced (2, 0));
        section ("CALCOLO", 8);
        device.setBounds (r.removeFromTop (30).reduced (2, 0));
        section ("CARTELLA DEI RISULTATI", 8);
        folder.setBounds (r.removeFromTop (30).reduced (2, 0));
        content.setSize (w, r.getY() + 8);
        fitFolderName();
        content.repaint();
    }

    void paintContent (Graphics& g)
    {
        Ui::drawIcon (g, "preset", header.withWidth (16).withSizeKeepingCentre (16, 16).translated (3, 0).toFloat(), Palette::fireOrange);
        g.setColour (Palette::text);
        g.setFont (font (15.0f, true));
        g.drawText ("Separazione", header.withTrimmedLeft (28), Justification::centredLeft, true);
        for (auto& c : captions) caption (g, c.first, c.second);
        if (singleText.isNotEmpty()) caption (g, singleText, singleArea);
        if (rangeText.isNotEmpty())
        {
            g.setColour (rangeIsError ? Palette::mute.brighter (0.35f) : Palette::fireYellow.withAlpha (0.85f));
            g.setFont (font (12.0f));
            g.drawText (rangeText, rangeArea, Justification::centredLeft, true);
        }
    }

    void fitFolderName()
    {
        folder.setButtonText (Dlg::fitPath (settings.outputDir.getFullPathName(), font (14.0f), (float) jmax (60, folder.getWidth() - 48)));
    }

    void choose (const String& id) { settings.options.modelId = id; save(); }

    void save()
    {
        // zoom e volume possono essere cambiati altrove: si aggiornano solo le scelte di questo pannello
        auto s = store.get();
        s.options = settings.options;
        s.outputDir = settings.outputDir;
        store.set (s);
        refresh();
    }

    String rangeError() const
    {
        const bool hasStart = start.getText().trim().isNotEmpty(), hasEnd = end.getText().trim().isNotEmpty() && ! sample.getToggleState();
        const auto a = parseTime (start.getText()), b = parseTime (end.getText());
        if (hasStart && ! a) return "Inizio non valido: scrivi per esempio 1:05";
        if (hasEnd && ! b)   return "Fine non valida: scrivi per esempio 2:30";
        if (hasEnd && *b <= a.value_or (0.0)) return "La fine deve venire dopo l'inizio";
        return {};
    }

    void refreshRange()
    {
        const bool on = sample.getToggleState();
        end.setEnabled (! on);
        end.setAlpha (on ? 0.45f : 1.0f);
        rangeText = rangeError();
        rangeIsError = rangeText.isNotEmpty();
        if (! rangeIsError)
        {
            // si dice sempre come sono stati letti i tempi scritti a mano
            const double from = parseTime (start.getText()).value_or (0.0);
            const auto to = on ? std::optional<double> (from + 30.0) : parseTime (end.getText());
            if (to)              rangeText = "Solo da " + timeText (from) + " a " + timeText (*to);
            else if (from > 0.0) rangeText = "Da " + timeText (from) + " alla fine";
        }
        resized();
    }

    void chooseFolder()
    {
        chooser = std::make_unique<FileChooser> ("Scegli la cartella dei risultati", settings.outputDir);
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                              [safe = SafePointer<OptionsPanel> (this)] (const FileChooser& c)
        {
            if (safe == nullptr || c.getResult() == File()) return;
            safe->settings.outputDir = c.getResult();
            safe->save();
            safe->fitFolderName();
        });
    }

    SharedResourcePointer<DialogLookAndFeel> fieldLook;
    ISettingsStore& store;
    Settings settings;
    Viewport viewport;
    Content content;
    OwnedArray<ChoiceCard> cards;
    ComboBox advanced;
    ToggleButton deEcho, sample;
    TextEditor start, end;
    SegmentBar format, device;
    TextButton folder;
    std::unique_ptr<FileChooser> chooser;
    std::vector<std::pair<String, Rectangle<int>>> captions;
    Rectangle<int> header, rangeArea, singleArea;
    String rangeText, singleText;   // singleText: descrizione del modello singolo scelto
    bool rangeIsError = false;
};

} // namespace es::ui
