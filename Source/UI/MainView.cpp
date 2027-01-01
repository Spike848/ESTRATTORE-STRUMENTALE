#include "Backdrop.h"
#include "Demo.h"
#include "ListPanels.h"
#include "OptionsPanel.h"
#include "ScaledContent.h"

namespace es
{
using namespace juce;
using namespace ui;

namespace
{
    const char* const audioExtensions = "wav;mp3;flac;m4a;aac;ogg;opus;wma;aif;aiff;mp4;m4v;mov;mkv;webm";

    bool isAudioFile (const String& path) { return File (path).hasFileExtension (audioExtensions); }

    String filePatterns() { return "*." + String (audioExtensions).replace (";", ";*."); }

    //============================================================================== messaggi
    MessageBoxOptions removeMessage (const String& title)
    {
        return MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon)
                                  .withTitle ("Togliere il brano?")
                                  .withMessage (title + utf8 ("\n\nLe tracce prodotte possono restare nella loro cartella o andare nel Cestino (se il disco non ne ha uno, restano dove sono). La canzone di partenza non viene toccata."))
                                  .withButton ("Togli, tieni i file", 1)
                                  .withButton ("Sposta nel Cestino", 2)
                                  .withButton (MessageBoxButtonOptions ("Annulla", 0).withRole (MessageBoxButtonRole::cancel));
    }
    MessageBoxOptions closeMessage (bool separating, bool copying)
    {
        StringArray lost;
        if (separating) lost.add ("le canzoni in coda non finite vengono annullate");
        if (copying)    lost.add (utf8 ("la copia che stai salvando non sarà completata"));
        return MessageBoxOptions().withIconType (MessageBoxIconType::QuestionIcon)
                                  .withTitle (utf8 (separating ? "C'è una separazione in corso" : "C'è una copia in corso"))
                                  .withMessage ("Se chiudi adesso, " + lost.joinIntoString (" e ") + ".")
                                  .withButton (MessageBoxButtonOptions ("Continua a lavorare", 0).withRole (MessageBoxButtonRole::cancel).withPreferredAction())
                                  .withButton ("Chiudi comunque", 2);
    }
    MessageBoxOptions problemMessage (const String& title, const String& text)
    {
        return MessageBoxOptions().withIconType (MessageBoxIconType::WarningIcon).withTitle (title).withMessage (text).withButton (MessageBoxButtonOptions ("Ho capito", 0).withRole (MessageBoxButtonRole::cancel));
    }

    std::unique_ptr<AlertWindow> linkWindow (const String& initial, const String& problem)
    {
        const String message = problem.isNotEmpty() ? problem : String ("Incolla l'indirizzo di un video di YouTube: ne uso solo l'audio.");
        auto w = std::make_unique<AlertWindow> ("Aggiungi da un link", message, MessageBoxIconType::NoIcon);
        w->addTextEditor ("name", initial);
        if (auto* t = w->getTextEditor ("name")) t->setTitle ("Indirizzo del video");
        w->addButton ("Aggiungi", 1, KeyPress (KeyPress::returnKey));
        w->addButton ("Annulla", 0, KeyPress (KeyPress::escapeKey));
        AppLookAndFeel::arrangeAlert (*w, message, true);
        return w;
    }
    const char* const unknownLink = "Questo indirizzo non \xc3\xa8 un video di YouTube che riconosco. Controllalo e riprova.";

    //==============================================================================
    /** Avviso a tutta larghezza, come "Nessuna scheda audio attiva" in BACKQUALIZER. */
    struct Banner : Component
    {
        String text;
        void paint (Graphics& g) override
        {
            auto b = getLocalBounds().toFloat();
            g.setColour (Colour (0xf41c1919));
            g.fillRoundedRectangle (b, 10.0f);
            g.setGradientFill (ColourGradient (Palette::warning.withAlpha (0.13f), b.getX(), 0.0f, Palette::warning.withAlpha (0.0f), b.getX() + 340.0f, 0.0f, false));
            g.fillRoundedRectangle (b, 10.0f);
            g.setColour (Palette::warning.withAlpha (0.30f));
            g.drawRoundedRectangle (b.reduced (0.5f), 10.0f, 1.0f);
            b.removeFromLeft (12.0f);
            Ui::drawIcon (g, "warning", b.removeFromLeft (17.0f), Palette::warning);
            g.setColour (Palette::text);
            g.setFont (ui::font (13.5f));
            g.drawText (text, b.withTrimmedLeft (9.0f).withTrimmedRight (10.0f), Justification::centredLeft, true);
        }
    };
}

//==============================================================================
class MainScreen : public MainView,
                   public FileDragAndDropTarget,
                   public TextDragAndDropTarget,
                   private ILibrary::Listener,
                   private IJobQueue::Listener
{
public:
    explicit MainScreen (AppServices& s) : services (s), options (*s.settings), playerPanel (player, *s.settings)
    {
        // barra in alto: fa anche da barra del titolo
        ui::setUp (addButton, "primary", "plus", "Scegli le canzoni da separare (Ctrl+O)");
        ui::setUp (linkButton, "ghost", "chain", "Aggiungi da un link di YouTube (Ctrl+L, oppure Ctrl+V con l'indirizzo copiato)");
        ui::setUp (resultsButton, "ghost", "open", "Apri la cartella dei risultati");
        ui::setUp (zoomButton, "ghost", "zoom", "Dimensione dell'interfaccia (anche Ctrl + / Ctrl - / Ctrl 0)");
        addButton.onClick     = [this] { pickFiles(); };
        linkButton.onClick    = [this] { askLink ({}, {}); };
        resultsButton.onClick = [this] { openFolder (options.outputDir()); };
        zoomButton.onClick    = [this] { showZoomMenu(); };
        minButton.onClick     = [this] { if (auto* w = window()) w->setMinimised (true); };
        maxButton.onClick     = [this] { if (auto* w = window()) { w->maximiseButtonPressed(); maxButton.repaint(); } };
        closeButton.onClick   = [this] { if (auto* w = window()) w->closeButtonPressed(); };
        for (auto* b : { &addButton, &linkButton, &resultsButton, &zoomButton }) addAndMakeVisible (b);
        for (auto* b : { &minButton, &maxButton, &closeButton }) { addAndMakeVisible (b); b->setTooltip (b->getName()); }

        addAndMakeVisible (options);
        options.setCachedComponentImage (new Sangue::ReadyButton (options));   // sta accanto al sangue della barra: gia' pronta a ogni fotogramma
        options.onChange = [this] { refreshStatus(); };
        addChildComponent (banner);
        banner.text = utf8 ("Mancano i file dei modelli accanto al programma: la separazione non può partire.");
        addAndMakeVisible (drop);
        drop.setTooltip ("Scegli le canzoni da separare (Ctrl+O)");
        drop.onClick = [this] { pickFiles(); };

        tabs.setItems ({ { "Coda", {} }, { "Libreria", {} } });
        tabs.onSelect = [this] (int i) { showTab (i); };
        addChildComponent (tabs);
        ui::setUp (clearButton, "ghost", "trash", "Togli dalla coda i lavori finiti (i file restano)");
        clearButton.onClick = [this] { services.queue->clearFinished(); };
        addChildComponent (clearButton);

        queuePanel.actions = { [this] (const Job& j) { services.queue->cancel (j.id); },
                               [this] (const Job& j) { services.queue->retry (j.id); },
                               [this] (const Job& j) { services.queue->remove (j.id); },
                               [this] (const Job& j) { if (auto e = services.library->find (j.libraryId)) open (*e, true);
                                                       else showStatus (utf8 ("Questo brano non è più nella libreria")); } };
        queuePanel.onClear = [this] { services.queue->clearFinished(); };
        addAndMakeVisible (queuePanel);

        libraryPanel.onOpen   = [this] (const LibraryEntry& e, bool play) { open (e, play); };
        libraryPanel.onMenu   = [this] (const LibraryEntry& e, Rectangle<int> area) { showEntryMenu (e, area); };
        libraryPanel.onRemove = [this] (const LibraryEntry& e) { askRemove (e); };
        addAndMakeVisible (libraryPanel);

        playerPanel.onSave   = [this] (Component& c) { if (auto e = playerPanel.current()) showSaveMenu (*e, c.getScreenBounds()); };
        playerPanel.onMore   = [this] (Component& c) { if (auto e = playerPanel.current()) showEntryMenu (*e, c.getScreenBounds()); };
        playerPanel.onFolder = [this] { if (auto e = playerPanel.current()) openFolder (folderOf (*e)); };
        playerPanel.onProblem = [this] (const String& text) { AlertWindow::showAsync (problemMessage ("Ascolto non disponibile", text), nullptr); };
        playerPanel.onPlayStateChanged = [this] { libraryPanel.setCurrent (player.loadedId(), player.isPlaying()); refreshStatus(); };
        player.onChange = [this] { playerPanel.refresh(); };
        addAndMakeVisible (playerPanel);

        addAndMakeVisible (pills);
        status.setFont (FontOptions (12.5f));
        status.setColour (Label::textColourId, Palette::textDim);
        status.setMinimumHorizontalScale (1.0f);
        status.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (status);

        addAndMakeVisible (sparks);
        addMouseListener (&sparks, true);
        ui::keyboardFocusOnly (*this);
        for (auto* b : { &minButton, &maxButton, &closeButton }) b->setWantsKeyboardFocus (false);   // per quelli c'e' la tastiera di Windows (Alt+F4)

        services.library->addListener (this);
        services.queue->addListener (this);
        finishedJobs = finishedIds();
        queuePanel.setJobs (services.queue->jobs());
        libraryPanel.setEntries (services.library->entries());
        refreshTabs();
        refreshStatus();
        setSize (1380, 860);
    }

    ~MainScreen() override
    {
        stopCopies = true;   // le copie in corso si fermano al blocco successivo e tolgono il file provvisorio
        removeMouseListener (&sparks);
        services.queue->removeListener (this);
        services.library->removeListener (this);
    }

    void playIntro() { sparks.startIntro(); }

    //============================================================================== disegno
    void paint (Graphics& g) override
    {
        const float px = g.getInternalContext().getPhysicalPixelScaleFactor();
        if (! backdrop.isValid() || ! approximatelyEqual (backdropScale, px) || backdrop.getWidth() != jmax (1, roundToInt ((float) getWidth() * px))
            || backdrop.getHeight() != jmax (1, roundToInt ((float) getHeight() * px)))
        {
            backdropScale = px;
            backdrop = Backdrop::render (getWidth(), getHeight(), px, toolbarHeight, statusBarHeight);
        }
        if (approximatelyEqual (px, 1.0f)) g.drawImageAt (backdrop, 0, 0);
        else g.drawImageTransformed (backdrop, AffineTransform::scale (1.0f / px));

        vein.paint (g);
        const Rectangle<int> strip (0, 0, jmax (346, toolbarGroup.getRight() + 1), toolbarHeight);
        if (g.clipRegionIntersects (strip)) bar.draw (g, strip, toolbarGroup.toString(), [this] (Graphics& ig) { paintBar (ig); });
    }

    /** Quello che nella barra non cambia mai: gruppo dei pulsanti, separatore e nome. */
    void paintBar (Graphics& g)
    {
        const auto group = toolbarGroup.toFloat();
        g.setColour (Colour (0xd8141313));
        g.fillRoundedRectangle (group, 9.0f);
        g.setColour (Ui::hairline (0.07f));
        g.drawRoundedRectangle (group.reduced (0.5f), 9.0f, 1.0f);
        g.setColour (Ui::hairline (0.14f));
        g.fillRect (Rectangle<float> ((float) toolbarSeparator, 12.0f, 1.0f, (float) toolbarHeight - 24.0f));

        g.setColour (Palette::text);
        g.setFont (titleFont());
        g.drawText ("ESTRATTORE STRUMENTALE", Rectangle<float> (46.0f, 0.0f, 300.0f, (float) toolbarHeight), Justification::centredLeft, false);
    }

    void resized() override
    {
        vein.set ({ 0, 0, getWidth(), toolbarHeight - 1 }, { .film = 7.0f, .drops = 1.8f, .heart = { 23.0f, 23.0f }, .size = 31.0f, .floor = (float) toolbarHeight - 1.0f, .cell = 1.0f });
        auto r = getLocalBounds();
        auto top = r.removeFromTop (toolbarHeight).reduced (margin, 6);
        closeButton.setBounds (top.removeFromRight (44));
        top.removeFromRight (2);
        maxButton.setBounds (top.removeFromRight (40));
        minButton.setBounds (top.removeFromRight (40));
        top.removeFromRight (10);
        zoomButton.setButtonText (zoomText());
        zoomButton.setBounds (top.removeFromRight (buttonWidth (zoomButton)));
        top.removeFromRight (10);
        top.removeFromLeft (38 + roundToInt (ui::widthOf (titleFont(), "ESTRATTORE STRUMENTALE")) + 14);
        const bool tiny = getWidth() < 900;
        linkButton.setButtonText (tiny ? "" : "Link");
        resultsButton.setButtonText (tiny ? "" : "Risultati");
        const int groupW = buttonWidth (addButton) + buttonWidth (linkButton) + buttonWidth (resultsButton) + 22;
        int x = jmax (top.getX(), top.getCentreX() - groupW / 2);
        const int groupX = x;
        auto place = [&] (TextButton& b) { b.setBounds (x, top.getY(), buttonWidth (b), top.getHeight()); x = b.getRight() + 2; };
        x += 3;
        place (addButton);
        x += 5; toolbarSeparator = x; x += 6;
        place (linkButton);
        place (resultsButton);
        toolbarGroup = { groupX, 3, x + 1 - groupX, toolbarHeight - 6 };

        auto bottom = r.removeFromBottom (statusBarHeight).reduced (margin + 4, 0);
        pills.setBounds (bottom.removeFromRight (jmin (bottom.getWidth() * 3 / 5, pills.usedWidth() + 10)));
        status.setBounds (bottom.withTrimmedRight (10));

        r.reduce (margin, margin);
        options.setBounds (r.removeFromLeft (getWidth() < 960 ? 262 : 300));
        r.removeFromLeft (gap);
        banner.setVisible (automatic || ! isInstalled (defaultModelId()));
        if (banner.isVisible()) { banner.setBounds (r.removeFromTop (34)); r.removeFromTop (gap); }

        const bool narrow = r.getWidth() < 780;
        playerPanel.setBounds (r.removeFromBottom (r.getHeight() < 560 ? (narrow ? 190 : 170) : jlimit (200, 290, r.getHeight() * 32 / 100)));
        r.removeFromBottom (gap);
        drop.setBounds (r.removeFromTop (r.getHeight() < 380 ? 56 : jlimit (120, 190, r.getHeight() * 32 / 100)));
        r.removeFromTop (gap);

        tabbed = narrow;
        tabs.setVisible (tabbed);
        clearButton.setVisible (false);
        queuePanel.setHeaderVisible (! tabbed);
        libraryPanel.setHeaderVisible (! tabbed);
        if (tabbed)
        {
            auto line = r.removeFromTop (30);
            clearButton.setVisible (queuePanel.hasFinished());
            if (clearButton.isVisible()) { clearButton.setBounds (line.removeFromRight (36)); line.removeFromRight (gap); }
            tabs.setBounds (line);
            r.removeFromTop (gap);
            queuePanel.setBounds (r);
            libraryPanel.setBounds (r);
        }
        else
        {
            libraryPanel.setBounds (r.removeFromRight (jmin (480, r.getWidth() * 45 / 100)));
            r.removeFromRight (gap);
            queuePanel.setBounds (r);
        }
        showTab (tabs.getSelected() < 0 ? 0 : tabs.getSelected());
        sparks.setBounds (getLocalBounds());
        repaint();
    }

    //============================================================================== finestra
    void mouseDown (const MouseEvent& e) override
    {
        unfocusAllComponents();
        auto* w = window();
        dragging = w != nullptr && e.y < toolbarHeight && e.mods.isLeftButtonDown();
        if (dragging) dragger.startDraggingComponent (w, e.getEventRelativeTo (w));
    }
    void mouseDrag (const MouseEvent& e) override
    {
        if (auto* w = window(); w != nullptr && dragging && ! (bool) w->getProperties()["bq.maximised"])
            dragger.dragComponent (w, e.getEventRelativeTo (w), nullptr);
    }
    void mouseDoubleClick (const MouseEvent& e) override { if (e.y < toolbarHeight) maxButton.triggerClick(); }

    void zoomChanged() override { if (zoomButton.getButtonText() != zoomText()) resized(); }

    void closeRequested (std::function<void()> quit) override
    {
        const bool copying = copies.getNumJobs() > 0;
        if (! services.queue->isBusy() && ! copying) { quit(); return; }
        if (closeAsked) return;
        closeAsked = true;
        AlertWindow::showAsync (closeMessage (services.queue->isBusy(), copying), [safe = SafePointer<MainScreen> (this), quit] (int result)
        {
            if (safe == nullptr) return;
            safe->closeAsked = false;
            if (result == 2) quit();
        });
    }

    bool handleShortcut (const KeyPress& k) override
    {
        if (automatic) return true;
        const auto ctrl = [&k] (char c) { return k == KeyPress (c, ModifierKeys::ctrlModifier, 0); };
        if (ctrl ('o')) { pickFiles(); return true; }
        if (ctrl ('l')) { askLink ({}, {}); return true; }
        if (ctrl ('v')) { pasteLink(); return true; }
        if (ctrl ('s'))
        {
            if (auto e = playerPanel.current(); e && player.state() == StemPlayer::State::ready) showSaveMenu (*e, playerPanel.getScreenBounds().removeFromTop (40).removeFromRight (180));
            else showStatus ("Scegli prima un brano dalla libreria");
            return true;
        }
        if (k.getModifiers().isAnyModifierKeyDown()) return false;
        if (k.getKeyCode() == KeyPress::spaceKey) { if (player.state() == StemPlayer::State::ready) playerPanel.toggle(); return true; }
        const int digit = (int) k.getTextCharacter() - '1';
        if (isPositiveAndBelow (digit, (int) StemPlayer::numStems)) { playerPanel.chooseStem (digit); return true; }
        return false;
    }

    //============================================================================== trascinamento
    bool isInterestedInFileDrag (const StringArray&) override             { return true; }
    void fileDragEnter (const StringArray&, int, int) override            { drop.setHighlighted (true); }
    void fileDragExit (const StringArray&) override                       { drop.setHighlighted (false); }
    void filesDropped (const StringArray& files, int, int) override       { drop.setHighlighted (false); addFiles (files); }
    bool isInterestedInTextDrag (const String& text) override             { return services.downloader->canHandle (text.trim()); }
    void textDragEnter (const String&, int, int) override                 { drop.setHighlighted (true); }
    void textDragExit (const String&) override                            { drop.setHighlighted (false); }
    void textDropped (const String& text, int, int) override              { drop.setHighlighted (false); addLink (text.trim()); }

    //============================================================================== schermate dimostrative
    void showDemo (const String& state)
    {
        if (state == "trascina") drop.setHighlighted (true);
        if (state == "vuoto") return;
        options.showRange (state == "errori" ? "3:10" : "0:45", state == "errori" ? "2:00" : "", state != "errori");
        if (state == "libreria") showTab (1);
        const auto entries = services.library->entries();
        if (entries.empty()) return;
        open (entries.front(), false);
        libraryPanel.select (entries.front().id);
        player.onChange = [this]
        {
            const bool ready = player.state() == StemPlayer::State::ready;
            player.setStem (StemPlayer::vocals);
            player.seek (84.0);
            playerPanel.refresh();
            playerPanel.showLevels (ready ? 0.56f : 0.0f, ready ? 0.43f : 0.0f);
        };
    }

    void drive (const File& png, std::function<void (const String&, bool, const String&)> check, std::function<void()> done)
    {
        auto after = [safe = SafePointer<MainScreen> (this)] (int ms, std::function<void()> f)
        {
            Timer::callAfterDelay (ms, [safe, f] { if (safe != nullptr) f(); });
        };
        check ("tempi scritti a mano", parseTime ("1.30") == 90.0 && parseTime ("1:30") == 90.0 && parseTime ("83,5") == 83.5 && parseTime ("1.5") == 1.5
                                           && parseTime ("0.75") == 0.75 && parseTime ("1:02:03") == 3723.0 && ! parseTime ("1.2.3"), "1.30 vale 1:30");
        open (services.library->entries().front(), false);
        const bool wasLoading = player.state() == StemPlayer::State::loading;
        open (services.library->entries().front(), true);   // chiesto mentre le tracce si stanno ancora aprendo
        check ("ascolto chiesto durante l'apertura", wasLoading, "poi parte da solo");
        if (auto* sc = findParentComponentOfClass<ScaledContent>())
        {
            sc->setZoom (1.25f);
            const auto text = zoomButton.getButtonText();
            sc->setZoom (1.0f);
            check ("numero dello zoom", text == "125%" && zoomButton.getButtonText() == "100%", text);
        }
        const auto source = services.library->entries().front().files.vocals, copy = source.getSiblingFile ("copia.wav");
        const std::atomic<bool> go { false }, stop { true };
        const bool stopped = ! copyFile (source, copy, stop) && ! copy.exists(), copied = copyFile (source, copy, go) && copy.hasIdenticalContentTo (source);
        check ("copia di una traccia", stopped && copied && ! copyFile (source.getSiblingFile ("manca.wav"), copy, go) && copy.getSize() == source.getSize(), "intera, interrotta e senza sorgente");
        copy.deleteFile();
        after (3000, [=, this]
        {
            const double at = player.position();
            check ("ascolto dalla scheda audio", player.isPlaying() && at > 1.0, "dopo 3 s: " + String (at, 2) + " s, uscita " + (player.outputName().isEmpty() ? "chiusa" : "aperta")
                                                                                 + (player.error().isNotEmpty() ? ", " + player.error() : String()));
            handleShortcut (KeyPress ('3', 0, '3'));
            check ("tasto 3", player.stem() == StemPlayer::instrumental, StemPlayer::stemName (player.stem()));
            handleShortcut (KeyPress ('2', 0, '2'));
            check ("tasto 2", player.stem() == StemPlayer::vocals, StemPlayer::stemName (player.stem()));
            after (1000, [=, this]
            {
                const double later = player.position();
                check ("il cambio non perde il punto", later - at > 0.8 && later - at < 1.3, "avanti di " + String (later - at, 2) + " s in circa 1 s");
                handleShortcut (KeyPress (KeyPress::spaceKey, 0, ' '));
                after (400, [=, this]
                {
                    const double stopped = player.position();
                    after (400, [=, this]
                    {
                        check ("spazio = pausa", ! player.isPlaying() && approximatelyEqual (stopped, player.position()), String (player.position(), 2) + " s");
                        const auto traverser = createKeyboardFocusTraverser();
                        StringArray names;
                        int unnamed = 0;
                        for (auto* c : traverser->getAllComponents (this))
                        {
                            auto name = c->getTitle().isNotEmpty() ? c->getTitle() : c->getName();
                            if (auto* b = dynamic_cast<Button*> (c); b != nullptr && name.isEmpty()) name = b->getButtonText();
                            if (name.isEmpty()) { ++unnamed; name = "?"; }
                            names.add (name);
                        }
                        check ("ordine del focus", unnamed == 0 && names.size() > 20, String (names.size()) + ": " + names.joinIntoString (" > "));
                        getTopLevelComponent()->toFront (true);
                        linkButton.grabKeyboardFocus();
                        const bool ring = linkButton.hasKeyboardFocus (false);
                        FileOutputStream out (png);
                        if (out.openedOk()) PNGImageFormat().writeImageToStream (createComponentSnapshot (getLocalBounds(), true, 1.5f), out);
                        check ("focus sul pulsante Link", ring, ring ? "anello disegnato, schermata salvata" : "la finestra non ha avuto il focus da Windows");
                        services.library->remove (player.loadedId(), false);
                        check ("brano tolto", player.state() == StemPlayer::State::ready || player.state() == StemPlayer::State::empty, "lettore chiuso: " + String (player.loadedId().isEmpty() ? "si" : "no"));
                        done();
                    });
                });
            });
        });
    }

    /** Percorso intero con motore, coda, libreria e scheda audio veri: canzone, annullamento, ripresa, formati, link, Cestino. */
    void driveReal (const File& song, const String& link, const File& folder, std::function<void (const String&, bool, const String&)> check, std::function<void()> done)
    {
        const auto wait = [this] (int seconds, std::function<bool()> ready, std::function<void (bool)> next) { waitUntil (Time::getMillisecondCounter() + (uint32) seconds * 1000u, ready, next); };
        const auto shot = [this, folder] (const String& name)
        {
            const auto png = folder.getChildFile (name);
            png.deleteFile();
            FileOutputStream out (png);
            if (out.openedOk()) PNGImageFormat().writeImageToStream (createComponentSnapshot (getLocalBounds(), true, 1.0f), out);
        };
        const auto choose = [this] (const String& model, OutputFormat format, bool deEcho, const String& from, const String& to, bool sampleOn)
        {
            auto s = services.settings->get();
            s.options.modelId = model;
            s.options.format = format;
            s.options.deEcho = deEcho;
            services.settings->set (s);
            options.refresh();
            options.showRange (from, to, sampleOn);
        };
        // la prova segue solo i brani che aggiunge lei, e la finestra non accetta clic, tasti o file trascinati
        automatic = true;
        setInterceptsMouseClicks (false, false);
        banner.text = utf8 ("Prova automatica in corso: questa finestra non risponde ai comandi e si chiude da sola.");
        resized();
        const auto current = std::make_shared<String>();
        const auto track = [this, current] { const auto j = services.queue->jobs(); *current = j.empty() ? String() : j.back().id; };
        const auto last = [this, current]
        {
            for (const auto& j : services.queue->jobs()) if (j.id == *current) return j;
            return Job();
        };
        const auto finished = [last] { return last().isFinished(); };
        const auto describe = [this, last]
        {
            const auto j = last();
            const auto e = services.library->find (j.libraryId);
            return j.title + ", stato " + String ((int) j.state) + (j.error.isNotEmpty() ? ", errore: " + j.error : String()) + (j.warning.isNotEmpty() ? ", avviso: " + j.warning : String())
                 + (e ? ", " + String (e->durationSeconds, 2) + " s, " + toString (e->deviceUsed) + ", " + e->files.vocals.getFileName() : String());
        };
        // il primo brano finito dev'essere gia' nel lettore, i seguenti non lo sostituiscono; poi ognuno suona, traccia per traccia
        const auto listen = [=, this] (const String& what, std::function<void()> next)
        {
            const auto id = last().libraryId;
            const bool first = services.library->entries().size() == 1;
            check (what + ": brano nel lettore", (player.loadedId() == id) == first, first ? "aperto da solo" : "resta quello di prima");
            if (const auto e = services.library->find (id)) open (*e, false);
            wait (10, [this, id] { return player.loadedId() == id && player.state() != StemPlayer::State::loading; }, [=, this] (bool loaded)
            {
                const String before = (player.isPlaying() ? "in ascolto" : "fermo") + String (" a ") + String (player.position(), 2) + " s" + (loaded ? "" : ", NON caricato");
                if (! player.isPlaying()) playerPanel.toggle();
                Timer::callAfterDelay (1500, [=, this]
                {
                    const double at = player.position();
                    int stems = 0;
                    for (int s = 0; s < StemPlayer::numStems; ++s) if (player.hasStem (s)) { playerPanel.chooseStem (s); ++stems; }
                    playerPanel.chooseStem (StemPlayer::vocals);
                    check (what + ": ascolto", loaded && player.state() == StemPlayer::State::ready && player.isPlaying() && at > 0.5,
                           "prima " + before + "; " + String (at, 2) + " s dopo 1,5 s, " + String (stems) + " tracce " + player.error());
                    if (player.isPlaying()) playerPanel.toggle();
                    next();
                });
            });
        };

        const auto trash = [=, this]
        {
            const auto e = services.library->find (last().libraryId);
            if (! e) { check ("Cestino", false, "manca il brano"); done(); return; }
            closeEntry();
            services.library->remove (e->id, true);
            const auto voice = e->files.vocals;
            wait (15, [voice] { return ! voice.exists(); }, [=] (bool gone) { check ("Cestino", gone, voice.getFileName()); done(); });
        };
        const auto fromLink = [=, this]
        {
            if (link.isEmpty()) { trash(); return; }
            choose ("veloce", OutputFormat::mp3, false, "0:02", "0:10", false);
            addLink (link);
            track();
            wait (180, finished, [=] (bool) { check ("link", last().state == JobState::done, describe()); if (last().state == JobState::done) listen ("link", trash); else done(); });
        };
        const auto mp3 = [=, this]
        {
            choose ("alta", OutputFormat::mp3, false, "1:55", "2:05", false);
            addFiles ({ song.getFullPathName() });
            track();
            wait (180, finished, [=] (bool) { check ("Alta, mp3", last().state == JobState::done, describe()); listen ("Alta, mp3", fromLink); });
        };
        const auto cancelAndRetry = [=, this]
        {
            choose ("massima", OutputFormat::flac, false, "1:55", {}, true);
            addFiles ({ song.getFullPathName() });
            track();
            wait (120, [last] { return last().progress.fraction > 0.3; }, [=, this] (bool)
            {
                shot ("in-corso.png");
                const auto title = last().title;
                services.queue->cancel (last().id);
                wait (60, finished, [=, this] (bool)
                {
                    int partial = 0;
                    for (const auto& f : options.outputDir().findChildFiles (File::findFiles, true, "*.flac")) { ignoreUnused (f); ++partial; }
                    check ("annullamento di Massima", last().state == JobState::cancelled && partial == 0, String (partial) + " file rimasti");
                    services.queue->retry (last().id);
                    wait (300, finished, [=] (bool) { check ("Massima ripresa, flac", last().state == JobState::done, describe()); listen ("Massima, flac", mp3); });
                });
            });
        };
        choose ("veloce", OutputFormat::wav, true, "1:55", {}, true);
        addFiles ({ song.getFullPathName() });
        track();
        wait (180, finished, [=] (bool)
        {
            check ("Veloce con de-eco, wav", last().state == JobState::done, describe());
            listen ("Veloce, wav", [=] { shot ("finito.png"); cancelAndRetry(); });
        });
    }

    /** Una ripresa: fatti a un certo istante, punti del puntatore e clic. Il tempo e' quello dei fotogrammi, non dell'orologio. */
    struct Take
    {
        struct Point3 { double t; float x, y; };
        std::vector<std::pair<double, std::function<void()>>> events;
        std::vector<Point3> path;
        std::vector<double> clicks;
        std::function<void (double)> always;
        String dragged;               // file tenuto dal puntatore...
        double droppedAt = 0.0;       // ...fino a qui
        double length = 0.0;
        File folder;
        std::function<void (bool)> done;
        AudioBuffer<float> audio { 2, 2205 };
        size_t nextEvent = 0;
        int frame = 0;

        Point<float> pointer (double t) const
        {
            for (size_t i = 1; i < path.size(); ++i)
                if (t < path[i].t)
                {
                    const auto& a = path[i - 1];
                    const auto& b = path[i];
                    const float u = (float) jlimit (0.0, 1.0, (t - a.t) / (b.t - a.t)), s = u * u * (3.0f - 2.0f * u);
                    return { a.x + (b.x - a.x) * s, a.y + (b.y - a.y) * s };
                }
            return { path.back().x, path.back().y };
        }
    };

    void record (const String& scene, const File& folder, std::function<void (bool)> done)
    {
        auto take = std::make_shared<Take>();
        take->folder = folder;
        take->done = done;
        const auto stem = [this] (int s) { return [this, s] { playerPanel.chooseStem (s); }; };
        const auto start = [this] { player.playForTest(); playerPanel.refreshTransport(); };
        const auto choose = [this] (const String& model, OutputFormat format, bool deEcho, bool sampleOn)
        {
            return [=, this]
            {
                auto s = services.settings->get();
                s.options.modelId = model;
                s.options.format = format;
                s.options.deEcho = deEcho;
                services.settings->set (s);
                options.refresh();
                options.showRange (sampleOn ? "0:45" : "", {}, sampleOn);
            };
        };
        if (scene == "completa")
        {
            take->length = 13.0;
            take->dragged = "Le luci del porto.mp3";
            take->droppedAt = 1.6;
            take->path = { { 0.0, 1330, 470 }, { 0.2, 1330, 470 }, { 1.3, 850, 125 }, { 4.6, 850, 125 }, { 5.6, 349, 797 }, { 6.0, 349, 797 },
                           { 7.4, 805, 797 }, { 8.6, 805, 797 }, { 9.5, 884, 797 }, { 11.4, 884, 797 }, { 13.0, 1000, 700 } };
            take->clicks = { 5.8, 7.8, 9.9 };
            take->events = { { 0.9, [this] { drop.setHighlighted (true); } },
                             { 1.6, [this] { drop.setHighlighted (false); showStatus ("Aggiunta alla coda: Le luci del porto"); demo::setRecordingProgress (services, 0.0); } },
                             { 4.9, [this] { demo::setRecordingProgress (services, 1.0); } },
                             { 5.3, [this] { player.setStem (StemPlayer::original); player.seek (62.0); playerPanel.refresh(); } },
                             { 5.8, start }, { 7.8, stem (StemPlayer::vocals) }, { 9.9, stem (StemPlayer::instrumental) } };
            take->always = [this] (double t) { if (t > 1.7 && t < 4.85) demo::setRecordingProgress (services, jmin (0.99, (t - 1.7) / 3.1)); };
        }
        else if (scene == "ascolto")
        {
            take->length = 8.0;
            take->path = { { 0.0, 728, 799 }, { 1.4, 728, 799 }, { 2.0, 805, 799 }, { 3.6, 805, 799 }, { 4.2, 884, 799 }, { 6.0, 884, 799 }, { 7.6, 728, 799 }, { 8.0, 728, 799 } };
            take->clicks = { 2.3, 4.5 };
            demo::setRecordingProgress (services, 1.0);
            take->events = { { 0.0, [this, start] { player.setStem (StemPlayer::original); player.seek (62.0); playerPanel.refresh(); start(); } },
                             { 2.3, stem (StemPlayer::vocals) }, { 4.5, stem (StemPlayer::instrumental) } };
        }
        else if (scene == "scelte")
        {
            take->length = 9.0;
            take->path = { { 0.0, 200, 179 }, { 0.6, 200, 179 }, { 1.1, 200, 129 }, { 1.9, 200, 129 }, { 2.5, 200, 329 }, { 3.3, 200, 329 }, { 3.9, 33, 453 },
                           { 4.5, 33, 453 }, { 4.9, 33, 481 }, { 5.6, 33, 481 }, { 6.3, 157, 609 }, { 7.4, 157, 609 }, { 8.4, 200, 179 }, { 9.0, 200, 179 } };
            take->clicks = { 1.3, 2.7, 4.1, 5.1, 6.5, 8.6 };
            const auto wav = OutputFormat::wav, flac = OutputFormat::flac;
            take->events = { { 1.3, choose ("massima_plus", wav, false, false) }, { 2.7, choose ("kara", wav, false, false) }, { 4.1, choose ("kara", wav, true, false) },
                             { 5.1, choose ("kara", wav, true, true) }, { 6.5, choose ("kara", flac, true, true) }, { 8.6, choose ("massima", wav, false, false) } };
        }
        else { done (false); return; }
        folder.createDirectory();
        Timer::callAfterDelay (1500, [safe = SafePointer<MainScreen> (this), take] { if (safe != nullptr) safe->recordFrame (take); });   // tempo per le forme d'onda
    }

private:
    void recordFrame (std::shared_ptr<Take> take)
    {
        constexpr double rate = 20.0;
        const double t = take->frame / rate;
        if (t >= take->length) { take->done (true); return; }
        while (take->nextEvent < take->events.size() && take->events[take->nextEvent].first <= t + 1.0e-6) take->events[take->nextEvent++].second();
        if (take->always) take->always (t);
        player.renderOffline (take->audio, 44100.0);
        Timer::callAfterDelay (45, [safe = SafePointer<MainScreen> (this), take, t]   // un paio di giri per meter e cursore
        {
            if (safe == nullptr) return;
            auto image = safe->createComponentSnapshot (safe->getLocalBounds(), true, 1.0f);
            {
                Graphics g (image);
                const auto p = take->pointer (t);
                for (const double c : take->clicks)
                    if (const float u = (float) ((t - c) / 0.45); u >= 0.0f && u < 1.0f)
                    {
                        const float r = 6.0f + 22.0f * (1.0f - (1.0f - u) * (1.0f - u));
                        g.setColour (Palette::fireYellow.withAlpha (0.8f * (1.0f - u)));
                        g.drawEllipse (Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (p), 2.2f);
                    }
                if (take->dragged.isNotEmpty() && t < take->droppedAt)
                {
                    const auto f = ui::font (14.0f, true);
                    const auto chip = Rectangle<float> (p.x + 14.0f, p.y + 16.0f, ui::widthOf (f, take->dragged) + 50.0f, 34.0f);
                    g.setColour (Colour (0xf4272223));
                    g.fillRoundedRectangle (chip, 8.0f);
                    g.setColour (Palette::fireOrange);
                    g.drawRoundedRectangle (chip, 8.0f, 1.2f);
                    Ui::drawIcon (g, "note", chip.withTrimmedLeft (11.0f).withWidth (16.0f).withSizeKeepingCentre (16.0f, 16.0f), Palette::fireOrange);
                    g.setColour (Palette::text);
                    g.setFont (f);
                    g.drawText (take->dragged, chip.withTrimmedLeft (35.0f), Justification::centredLeft, false);
                }
                Path arrow;
                arrow.startNewSubPath (0.0f, 0.0f);
                for (const auto q : { Point<float> (0.0f, 17.0f), { 4.0f, 13.4f }, { 6.8f, 19.6f }, { 9.4f, 18.4f }, { 6.7f, 12.4f }, { 12.0f, 12.0f } }) arrow.lineTo (q);
                arrow.closeSubPath();
                arrow.applyTransform (AffineTransform::scale (1.25f).translated (p));
                g.setColour (Colours::white);
                g.fillPath (arrow);
                g.setColour (Colours::black);
                g.strokePath (arrow, PathStrokeType (1.2f));
            }
            const auto png = take->folder.getChildFile (String (take->frame).paddedLeft ('0', 4) + ".png");
            png.deleteFile();
            FileOutputStream out (png);
            if (! out.openedOk() || ! PNGImageFormat().writeImageToStream (image, out)) { take->done (false); return; }
            ++take->frame;
            safe->recordFrame (take);
        });
    }
    void waitUntil (uint32 deadline, std::function<bool()> ready, std::function<void (bool)> next)
    {
        const bool ok = ready();
        if (ok || Time::getMillisecondCounter() > deadline) { next (ok); return; }
        Timer::callAfterDelay (50, [safe = SafePointer<MainScreen> (this), deadline, ready, next] { if (safe != nullptr) safe->waitUntil (deadline, ready, next); });
    }
    static constexpr int toolbarHeight = 40, statusBarHeight = 30, margin = 8, gap = 6;
    static Font titleFont() { return ui::font (15.0f, true); }
    static int buttonWidth (TextButton& b)
    {
        return b.getButtonText().isEmpty() ? 34 : roundToInt (ui::widthOf (ui::font (14.0f), b.getButtonText())) + 42;
    }
    String zoomText() const
    {
        const auto* sc = findParentComponentOfClass<ScaledContent>();
        return String (roundToInt ((sc != nullptr ? sc->getZoom() : 1.0f) * 100.0f)) + "%";
    }
    DocumentWindow* window() { return dynamic_cast<DocumentWindow*> (getTopLevelComponent()); }

    //============================================================================== stato
    void libraryChanged() override
    {
        libraryPanel.setEntries (services.library->entries());
        if (player.loadedId().isNotEmpty() && ! services.library->find (player.loadedId())) closeEntry();
        refreshTabs();
        refreshStatus();
    }
    void queueChanged() override
    {
        const auto jobs = services.queue->jobs();
        const bool hadFinished = queuePanel.hasFinished();
        queuePanel.setJobs (jobs);
        if (tabbed && hadFinished != queuePanel.hasFinished()) resized();
        // il primo brano finito va da solo nel lettore; se c'e' gia' un brano, anche in pausa, resta quello
        for (const auto& j : jobs)
            if (j.state == JobState::done && ! finishedJobs.contains (j.id))
            {
                showStatus ("Pronto: " + j.title);
                if (player.state() == StemPlayer::State::empty || player.state() == StemPlayer::State::failed)
                    if (auto e = services.library->find (j.libraryId)) { open (*e, false); libraryPanel.select (e->id); }
            }
        finishedJobs = finishedIds();
        refreshTabs();
        refreshStatus();
    }
    void jobProgressed (const Job& j) override { queuePanel.progress (j); }

    StringArray finishedIds() const
    {
        StringArray ids;
        for (const auto& j : services.queue->jobs()) if (j.state == JobState::done) ids.add (j.id);
        return ids;
    }
    int unfinished() const
    {
        const auto jobs = services.queue->jobs();
        return (int) std::count_if (jobs.begin(), jobs.end(), [] (const Job& j) { return ! j.isFinished(); });
    }

    void refreshTabs()
    {
        const int waiting = unfinished(), songs = (int) services.library->entries().size();
        tabs.setItems ({ { waiting > 0 ? "Coda (" + String (waiting) + ")" : String ("Coda"), {} },
                         { songs > 0 ? "Libreria (" + String (songs) + ")" : String ("Libreria"), {} } });
    }
    void showTab (int i)
    {
        tabs.setSelected (i);
        queuePanel.setVisible (! tabbed || i == 0);
        libraryPanel.setVisible (! tabbed || i == 1);
        clearButton.setVisible (tabbed && i == 0 && queuePanel.hasFinished());
    }

    void refreshStatus()
    {
        const int left = unfinished();
        vein.excite (left > 0 ? 0.35f : 0.0f);   // una separazione in corso fa battere il cuore piu' in fretta
        drop.excite (left > 0 ? 0.35f : 0.0f);
        const auto output = player.outputName();
        pills.set ({ { options.chosenDevice() == Device::gpu ? "Calcolo: scheda grafica" : "Calcolo: processore", Palette::violet.brighter (0.3f) },
                     { left == 0 ? "Coda vuota" : left == 1 ? "1 canzone in coda" : String (left) + " canzoni in coda", left > 0 ? Palette::fireOrange : Palette::textDim },
                     { player.isPlaying() ? "In ascolto" : "Ascolto fermo", player.isPlaying() ? ui::okGreen : Palette::textDim } });
        pills.setTooltip (output);
        if (messageCount == 0)
            status.setText (left > 0 ? "Separazione in corso" : "Pronto", dontSendNotification);
        auto bottom = getLocalBounds().removeFromBottom (statusBarHeight).reduced (margin + 4, 0);
        pills.setBounds (bottom.removeFromRight (jmin (bottom.getWidth() * 3 / 5, pills.usedWidth() + 10)));
        status.setBounds (bottom.withTrimmedRight (10));
    }
    /** Messaggio breve nella barra di stato, per qualche secondo. */
    void showStatus (const String& text)
    {
        ++messageCount;
        status.setColour (Label::textColourId, Palette::warning);
        status.setText (text, dontSendNotification);
        Timer::callAfterDelay (7000, [safe = SafePointer<MainScreen> (this)]
        {
            if (safe == nullptr || --safe->messageCount > 0) return;
            safe->status.setColour (Label::textColourId, Palette::textDim);
            safe->refreshStatus();
        });
    }

    //============================================================================== aggiungere
    void pickFiles()
    {
        chooser = std::make_unique<FileChooser> ("Scegli le canzoni", File::getSpecialLocation (File::userMusicDirectory), filePatterns());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                              [safe = SafePointer<MainScreen> (this)] (const FileChooser& c)
        {
            if (safe == nullptr) return;
            StringArray paths;
            for (const auto& f : c.getResults()) paths.add (f.getFullPathName());
            if (! paths.isEmpty()) safe->addFiles (paths);
        });
    }
    void addFiles (const StringArray& paths)
    {
        StringArray good, bad;
        for (const auto& p : paths) (isAudioFile (p) ? good : bad).add (p);
        if (! good.isEmpty())
        {
            String problem;
            const auto o = options.options (problem);
            if (! o) { AlertWindow::showAsync (problemMessage ("Non posso cominciare", problem), nullptr); return; }
            int added = 0;
            for (const auto& p : good)
                if (services.queue->addFile (File (p), *o, options.outputDir()).isNotEmpty()) ++added;
            if (tabbed) showTab (0);
            if (added > 0) showStatus (added == 1 ? "Aggiunta alla coda: " + File (good[0]).getFileNameWithoutExtension() : String (added) + " canzoni aggiunte alla coda");
        }
        if (! bad.isEmpty())
        {
            for (auto& b : bad) b = File (b).getFileName();
            const int more = bad.size() - 6;
            if (more > 0) { bad.removeRange (6, more); bad.add (more == 1 ? String ("e un altro") : "e altri " + String (more)); }
            AlertWindow::showAsync (problemMessage (bad.size() == 1 ? "File non adatto" : "File non adatti",
                                                    "Non sono file audio che so leggere:\n\n" + bad.joinIntoString ("\n")), nullptr);
        }
    }
    void askLink (const String& initial, const String& problem)
    {
        auto* w = linkWindow (initial, problem).release();
        w->enterModalState (true, ModalCallbackFunction::create ([w, safe = SafePointer<MainScreen> (this)] (int result)
        {
            const auto url = w->getTextEditorContents ("name").trim();
            if (safe != nullptr && result == 1) safe->addLink (url);
        }), true);
        if (auto* t = w->getTextEditor ("name")) t->grabKeyboardFocus();
    }
    void addLink (const String& url)
    {
        if (! services.downloader->canHandle (url)) { askLink (url, utf8 (unknownLink)); return; }
        String problem;
        const auto o = options.options (problem);
        if (! o) { AlertWindow::showAsync (problemMessage ("Non posso cominciare", problem), nullptr); return; }
        if (services.queue->addUrl (url, *o, options.outputDir()).isNotEmpty()) showStatus ("Link aggiunto alla coda");
        if (tabbed) showTab (0);
    }
    void pasteLink()
    {
        const auto text = SystemClipboard::getTextFromClipboard().trim();
        if (services.downloader->canHandle (text)) addLink (text);
        else showStatus (utf8 ("Negli appunti non c'è un link di YouTube"));
    }

    //============================================================================== brani
    void open (const LibraryEntry& e, bool play)
    {
        if (player.loadedId() == e.id && player.state() != StemPlayer::State::failed)
        {
            if (play && player.state() == StemPlayer::State::loading) player.play();   // parte appena le tracce sono aperte
            else if (play && ! player.isPlaying()) playerPanel.toggle();
            return;
        }
        player.load (e.id, e.files, play);
        playerPanel.setEntry (e);
    }
    void closeEntry() { player.unload(); playerPanel.clearEntry(); }

    static File folderOf (const LibraryEntry& e)
    {
        return (e.files.instrumental != File() ? e.files.instrumental : e.files.original).getParentDirectory();
    }
    void openFolder (const File& f)
    {
        if (f.isDirectory()) f.startAsProcess();
        else showStatus (f == options.outputDir() ? utf8 ("La cartella dei risultati nasce con la prima canzone") : utf8 ("La cartella di questo brano non c'è più"));
    }

    struct SaveChoice { const char* menu; const char* suffix; File file; };
    static std::vector<SaveChoice> saveChoices (const LibraryEntry& e)
    {
        std::vector<SaveChoice> all { { "Strumentale...", "Strumentale", e.files.instrumental }, { "Voce...", "Voce", e.files.vocals },
                                      { "Voce con eco...", "Voce con eco", e.files.vocalsBeforeDeEcho }, { "Originale...", "Originale", e.files.original } };
        std::erase_if (all, [] (const SaveChoice& c) { return c.file == File(); });
        return all;
    }
    PopupMenu saveMenu (const LibraryEntry& e)
    {
        PopupMenu m;
        for (const auto& c : saveChoices (e)) m.addItem (c.menu, [this, c, title = e.title] { saveCopy (c, title); });
        return m;
    }
    void showSaveMenu (const LibraryEntry& e, Rectangle<int> area)
    {
        PopupMenu m;
        m.addSectionHeader ("Salva una copia");
        auto items = saveMenu (e);
        for (PopupMenu::MenuItemIterator it (items); it.next();) m.addItem (it.getItem());
        m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (area).withDeletionCheck (*this));
    }
    void showEntryMenu (const LibraryEntry& e, Rectangle<int> area)
    {
        PopupMenu m;
        m.addItem ("Ascolta", [this, e] { open (e, true); });
        m.addSubMenu ("Salva una copia", saveMenu (e));
        m.addItem ("Apri la cartella", [this, e] { openFolder (folderOf (e)); });
        m.addItem ("Separa di nuovo con le scelte attuali", e.source.isNotEmpty(), false, [this, e]
        {
            if (services.downloader->canHandle (e.source)) addLink (e.source);
            else if (File::isAbsolutePath (e.source)) addFiles ({ e.source });
            else showStatus (utf8 ("Questo brano viene da un indirizzo che non è di YouTube"));
        });
        m.addSeparator();
        m.addItem ("Togli dalla libreria...", [this, e] { askRemove (e); });
        m.showMenuAsync (PopupMenu::Options().withTargetScreenArea (area).withDeletionCheck (*this));
    }
    void askRemove (const LibraryEntry& e)
    {
        AlertWindow::showAsync (removeMessage (e.title), [safe = SafePointer<MainScreen> (this), id = e.id] (int result)
        {
            if (safe == nullptr || result == 0) return;
            if (safe->player.loadedId() == id) safe->closeEntry();   // Windows non sposta i file ancora aperti
            safe->services.library->remove (id, result == 2);
        });
    }
    /** A pezzi, cosi' si puo' interrompere. Scrive in un file provvisorio accanto: se qualcosa va storto quello che c'era resta intatto. */
    static bool copyFile (const File& from, const File& to, const std::atomic<bool>& stop)
    {
        FileInputStream in (from);
        if (! in.openedOk()) return false;
        TemporaryFile temp (to);
        {
            FileOutputStream out (temp.getFile());
            if (! out.openedOk()) return false;
            HeapBlock<char> block (1 << 20);
            for (int64 left = in.getTotalLength(); left > 0;)
            {
                const int n = stop ? 0 : in.read (block, 1 << 20);
                if (n <= 0 || ! out.write (block, (size_t) n)) return false;
                left -= n;
            }
            out.flush();
            if (out.getStatus().failed()) return false;
        }
        return ! stop && temp.overwriteTargetFileWithTemporary();
    }
    void saveCopy (const SaveChoice& c, const String& title)
    {
        const auto name = File::createLegalFileName (title + " - " + c.suffix) + c.file.getFileExtension();
        const auto start = (lastSaveDir != File() ? lastSaveDir : File::getSpecialLocation (File::userMusicDirectory)).getChildFile (name);
        chooser = std::make_unique<FileChooser> ("Salva una copia", start, "*" + c.file.getFileExtension());
        chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                              [safe = SafePointer<MainScreen> (this), from = c.file] (const FileChooser& fc)
        {
            if (safe == nullptr || fc.getResult() == File()) return;
            auto to = fc.getResult();
            if (! to.hasFileExtension (from.getFileExtension()))
            {
                to = File (to.getFullPathName() + from.getFileExtension());
                if (to.exists()) to = to.getNonexistentSibling();   // Windows ha chiesto conferma per l'altro nome, non per questo
            }
            safe->lastSaveDir = to.getParentDirectory();
            if (to == from) { safe->showStatus (utf8 ("È già il file della libreria")); return; }
            safe->showStatus ("Copio " + to.getFileName() + "...");
            safe->copies.addJob ([safe, from, to, &stop = safe->stopCopies]
            {
                const bool ok = copyFile (from, to, stop), missing = ! from.existsAsFile();
                MessageManager::callAsync ([safe, ok, missing, to]
                {
                    if (safe == nullptr) return;
                    if (ok) safe->showStatus ("Salvato: " + to.getFullPathName());
                    else if (missing) AlertWindow::showAsync (problemMessage ("Copia non riuscita", utf8 ("Il file della traccia non c'è più: è stato spostato o cancellato.")), nullptr);
                    else AlertWindow::showAsync (problemMessage ("Copia non riuscita", utf8 ("Non riesco a scrivere\n") + to.getFullPathName()
                                                                 + utf8 ("\n\nControlla lo spazio libero e i permessi della cartella.")), nullptr);
                });
            });
        });
    }

    void showZoomMenu()
    {
        auto* sc = findParentComponentOfClass<ScaledContent>();
        if (sc == nullptr) return;
        PopupMenu m;
        const int cur = roundToInt (sc->getZoom() * 100.0f);
        for (int z : { 70, 80, 90, 100, 110, 125, 150, 175, 200 }) m.addItem (z, String (z) + "%", true, z == cur);
        m.addSeparator();
        m.addItem (1, "Scorciatoie: Ctrl +  /  Ctrl -  /  Ctrl 0", false);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&zoomButton), [safe = SafePointer<ScaledContent> (sc)] (int z)
        {
            if (safe != nullptr && z >= 50) safe->setZoom ((float) z / 100.0f);
        });
    }

    AppServices& services;
    StemPlayer player;
    Image backdrop;
    Sangue::Ready bar;
    Sangue::Vita vein { *this };   // sangue della barra in alto, con il cuore al posto del logo
    float backdropScale = 0.0f;

    TextButton addButton { "Canzoni" }, linkButton { "Link" }, resultsButton { "Risultati" }, zoomButton;
    StudioLookAndFeel::TitleBarButton minButton { 1 }, maxButton { 2 }, closeButton { 4 };
    Rectangle<int> toolbarGroup;
    int toolbarSeparator = 0;
    ComponentDragger dragger;
    bool dragging = false, closeAsked = false, tabbed = false, automatic = false;

    OptionsPanel options;
    Banner banner;
    DropZone drop;
    SegmentBar tabs;
    TextButton clearButton;
    QueuePanel queuePanel;
    LibraryPanel libraryPanel;
    PlayerPanel playerPanel;
    Label status;
    StatusPills pills;
    SparkOverlay sparks;

    StringArray finishedJobs;
    int messageCount = 0;
    File lastSaveDir;
    std::unique_ptr<FileChooser> chooser;
    std::atomic<bool> stopCopies { false };
    ThreadPool copies { 1 };   // una copia alla volta; ultimo: alla chiusura si ferma prima che il resto venga distrutto
};

//==============================================================================
std::unique_ptr<MainView> createMainView (AppServices& s)
{
    auto v = std::make_unique<MainScreen> (s);
    v->playIntro();
    return v;
}

namespace demo
{
    std::unique_ptr<MainView> createView (AppServices& s, const String& state)
    {
        auto v = std::make_unique<MainScreen> (s);
        v->showDemo (state);
        return v;
    }

    void record (MainView& v, const String& scene, const File& folder, std::function<void (bool)> done)
    {
        dynamic_cast<MainScreen&> (v).record (scene, folder, std::move (done));
    }

    void driveInterface (MainView& v, const File& png, std::function<void (const String&, bool, const String&)> check, std::function<void()> done)
    {
        dynamic_cast<MainScreen&> (v).drive (png, std::move (check), std::move (done));
    }

    void driveRealApp (MainView& v, const File& song, const String& link, const File& folder,
                       std::function<void (const String&, bool, const String&)> check, std::function<void()> done)
    {
        dynamic_cast<MainScreen&> (v).driveReal (song, link, folder, std::move (check), std::move (done));
    }

    Image renderDialog (const String& name, float scale)
    {
        auto& look = LookAndFeel::getDefaultLookAndFeel();
        std::unique_ptr<AlertWindow> w;
        if (name == "link")             w = linkWindow ("https://www.youtube.com/watch?v=esempio", {});
        else if (name == "link-errato") w = linkWindow ("https://esempio.it/canzone", utf8 (unknownLink));
        else if (name == "rimuovi")     w = look.createAlertWindowForOptions (removeMessage ("Le luci del porto"));
        else if (name == "chiudi")      w = look.createAlertWindowForOptions (closeMessage (true, false));
        else return {};
        return w->createComponentSnapshot (w->getLocalBounds(), true, scale);
    }
}

} // namespace es
