#include "Core/Console.h"
#include "Core/Types.h"
#include "Engine/CommandLine.h"
#include "Jobs/Jobs.h"
#include "UI/DarkTitleBar.h"
#include "UI/Demo.h"
#include "UI/LookAndFeel.h"
#include "UI/ScaledContent.h"
#include "UI/SecondaryLook.h"
#include <thread>

using es::utf8;

//==============================================================================
/** Finestra principale: la barra in alto dell'interfaccia fa da barra del titolo. */
class MainWindow : public juce::DocumentWindow
{
public:
    explicit MainWindow (es::AppServices& s)
        : DocumentWindow ("ESTRATTORE STRUMENTALE", Palette::background, DocumentWindow::allButtons), services (s)
    {
        setUsingNativeTitleBar (false);
        setTitleBarHeight (0);
        setTitleBarButtonsRequired (0, false);

        auto view = es::createMainView (services);
        mainView = view.get();
        auto* scaled = new ScaledContent (view.release(), minDesignW, minDesignH, ScaledContent::Mode::fill);
        scaled->setZoom ((float) services.settings->get().zoom);
        scaled->onZoomChanged = [this] (float z)
        {
            auto settings = services.settings->get();
            settings.zoom = z;
            services.settings->set (settings);
            mainView->zoomChanged();
        };
        scaled->onKey = [this] (const juce::KeyPress& k) { return mainView->handleShortcut (k); };
        setContentOwned (scaled, false);

        const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto area = display != nullptr ? display->userBounds.toNearestInt() : juce::Rectangle<int> (0, 0, 1540, 920);
        setResizable (true, false);
        setResizeLimits (480, 260, 10000, 10000);
        centreWithSize (juce::jmax (480, juce::jmin (1380, area.getWidth() - 40)),
                        juce::jmax (260, juce::jmin (860, area.getHeight() - 60)));
        setVisible (true);

        const auto icon = juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
        setIcon (icon);
        if (auto* peer = getPeer()) peer->setIcon (icon);
        DarkTitleBar::apply (*this);
    }

    void closeButtonPressed() override
    {
        mainView->closeRequested ([] { juce::JUCEApplication::quit(); });
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        auto* content = getContentComponent();
        return content != nullptr && content->keyPressed (k);
    }

    // senza barra del titolo si occupa l'area utile dello schermo: la barra delle applicazioni resta visibile
    void maximiseButtonPressed() override
    {
        if (isMaximised()) { getProperties().set (maximisedKey, false); setBounds (restoreBounds); }
        else if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getBounds()))
        {
            restoreBounds = getBounds();
            getProperties().set (maximisedKey, true);
            setBounds (d->userBounds.toNearestInt());
        }
        repaint();
    }

    void resized() override
    {
        DocumentWindow::resized();
        if (! isMaximised()) return;
        if (const auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getBounds()))
            if (getBounds() != d->userBounds.toNearestInt())   // ridimensionata dai bordi: non e' piu' massimizzata
            {
                getProperties().set (maximisedKey, false);
                restoreBounds = getBounds();
                repaint();
            }
    }

    es::MainView& view() const { return *mainView; }

    static constexpr int minDesignW = 760, minDesignH = 520;   // sotto questa misura il contenuto si rimpicciolisce

private:
    static constexpr const char* maximisedKey = "bq.maximised";   // letta anche da StudioLookAndFeel
    bool isMaximised() const { return (bool) getProperties()[maximisedKey]; }

    es::AppServices& services;
    es::MainView* mainView = nullptr;   // di proprieta' dello ScaledContent
    juce::Rectangle<int> restoreBounds;
};

//==============================================================================
class EstrattoreApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "ESTRATTORE STRUMENTALE"; }
    const juce::String getApplicationVersion() override { return ProjectInfo::versionString; }
    bool moreThanOneInstanceAllowed() override          { return hasCommand (getCommandLineParameterArray()); }

    void initialise (const juce::String&) override
    {
        const auto args = getCommandLineParameterArray();
        if (args.contains ("--separa"))         return runSeparation (args);
        if (args.contains ("--verifica"))       return runCheck();
        if (args.contains ("--autotest-lavori")) return runInBackground ([args] { return es::runJobsSelfTest (args); });
        if (args.contains ("--test-lettore"))   return runPlayerCheck();

        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        Dlg::installTexts();   // testi di JUCE in italiano, prima che nascano le finestre
        if (args.contains ("--screenshot"))     return runScreenshot (args);
        if (args.contains ("--riprese"))        return runRecording (args);
        if (args.contains ("--demo"))   // finestra vera con brani finti e volume a zero, per provare i comandi
        {
            demoFolder = newDemoFolder();
            services = std::make_unique<es::AppServices> (es::demo::createServices ("normale", demoFolder));
            auto settings = services->settings->get();
            settings.volume = 0.0;
            services->settings->set (settings);
        }
        else if (args.contains ("--prova-completa"))
        {
            if (args.indexOf ("--prova-completa") + 2 >= args.size()) return usageError ("--prova-completa vuole una canzone e una cartella");
            services = realServicesIn (toFile (args[args.indexOf ("--prova-completa") + 2]));
        }
        else services = std::make_unique<es::AppServices>();
        tooltips = std::make_unique<RoundTooltipWindow> (nullptr, 700);
        window = std::make_unique<MainWindow> (*services);
        if (args.contains ("--demo") && args.contains ("--prova-comandi"))
        {
            const auto png = toFile (args[args.indexOf ("--prova-comandi") + 1]);
            png.deleteFile();
            es::demo::driveInterface (window->view(), png,
                                      [this] (const juce::String& name, bool ok, const juce::String& detail)
                                      {
                                          allChecksOk = allChecksOk && ok;
                                          es::consoleLine ((ok ? "ok      " : "ERRORE  ") + name + ": " + detail);
                                      },
                                      [this] { finish (allChecksOk ? 0 : 1); });
        }
        if (const int i = args.indexOf ("--prova-completa"); i >= 0)   // --prova-completa <canzone> <cartella> [link]
            es::demo::driveRealApp (window->view(), toFile (args[i + 1]), args[i + 3], toFile (args[i + 2]),
                                    [this] (const juce::String& name, bool ok, const juce::String& detail)
                                    {
                                        allChecksOk = allChecksOk && ok;
                                        es::consoleLine ((ok ? "ok      " : "ERRORE  ") + name + ": " + detail);
                                    },
                                    [this] { finish (allChecksOk ? 0 : 1); });
    }

    void shutdown() override
    {
        cancelToken.cancel();
        if (worker.joinable()) worker.join();
        tooltips.reset();
        window.reset();
        screenshotView.reset();
        services.reset();
        if (demoFolder != juce::File()) demoFolder.deleteRecursively();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override
    {
        if (window != nullptr) window->closeButtonPressed();
        else quit();
    }

    void anotherInstanceStarted (const juce::String&) override
    {
        if (window == nullptr) return;
        window->setMinimised (false);
        window->toFront (true);
    }

private:
    static bool hasCommand (const juce::StringArray& args)
    {
        return args.contains ("--separa") || args.contains ("--verifica") || args.contains ("--screenshot") || args.contains ("--riprese") || args.contains ("--test-lettore")
            || args.contains ("--demo") || args.contains ("--prova-completa") || args.contains ("--autotest-lavori");
    }

    /** Servizi veri, ma con impostazioni, libreria, yt-dlp e risultati nella cartella di prova: i dati dell'utente non si toccano. */
    static std::unique_ptr<es::AppServices> realServicesIn (const juce::File& folder)
    {
        folder.createDirectory();
        auto settings = es::createSettingsStore (folder.getChildFile ("impostazioni.json"));
        auto start = settings->get();
        start.outputDir = folder.getChildFile ("risultati");
        start.volume = 0.0;
        settings->set (start);
        auto library = es::createLibrary (folder.getChildFile ("libreria.json"), es::moveToRecycleBin);
        auto downloader = es::createDownloader (folder.getChildFile ("strumenti"), es::realDownloaderHooks());
        auto engine = es::createSeparatorEngine();
        auto queue = es::createJobQueue (*engine, *downloader, *library);
        return std::make_unique<es::AppServices> (es::AppServices { std::move (settings), std::move (library), std::move (downloader),
                                                                    std::move (engine), std::move (queue) });
    }

    void finish (int exitCode)
    {
        setApplicationReturnValue (exitCode);
        quit();
    }

    void usageError (const juce::String& message)
    {
        es::consoleLine ("ERRORE: " + message, true);
        es::consoleLine ("Uso: --separa <ingresso> <cartella> [--modello <id>] [--formato wav|flac|mp3] [--cpu] [--de-eco] [--inizio s] [--fine s]", true);
        finish (2);
    }

    static juce::File toFile (const juce::String& path)
    {
        return juce::File::getCurrentWorkingDirectory().getChildFile (path.unquoted());
    }

    /** Il lavoro gira fuori dal message thread, come nell'app; quando finisce si esce con il suo codice. */
    template <typename Work> void runInBackground (Work work)
    {
        worker = std::thread ([this, work = std::move (work)]
        {
            const int code = work();
            juce::MessageManager::callAsync ([this, code] { finish (code); });
        });
    }

    void runCheck()
    {
        runInBackground ([]
        {
            juce::String report;
            const bool ok = es::checkRuntime (report);
            for (const auto& line : juce::StringArray::fromLines (report)) es::consoleLine (line);
            return ok ? 0 : 1;
        });
    }

    void runSeparation (const juce::StringArray& args)
    {
        runInBackground ([args, token = cancelToken] { return es::runSeparationCommand (args, token); });
    }

    static juce::File newDemoFolder()
    {
        return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Estrattore Strumentale demo " + juce::Uuid().toString());
    }

    void runPlayerCheck()
    {
        demoFolder = newDemoFolder();
        runInBackground ([folder = demoFolder]
        {
            juce::String report;
            const bool ok = es::demo::checkPlayer (folder, report);
            for (const auto& line : juce::StringArray::fromLines (report)) if (line.isNotEmpty()) es::consoleLine (line);
            return ok ? 0 : 1;
        });
    }

    bool writePng (const juce::Image& image, const juce::File& png)
    {
        png.getParentDirectory().createDirectory();
        png.deleteFile();
        juce::FileOutputStream out (png);
        const bool ok = image.isValid() && out.openedOk() && juce::PNGImageFormat().writeImageToStream (image, out);
        if (! ok) es::consoleLine ("ERRORE: non riesco a scrivere " + png.getFullPathName(), true);
        return ok;
    }

    /** Disegna l'interfaccia in memoria con brani finti, senza aprire finestre, e la salva in un PNG.
        --screenshot <png> [--stato normale|vuoto|errori|trascina|libreria|link|link-errato|rimuovi|chiudi] [--misura 1380x860] [--scala 1.5] */
    void runScreenshot (const juce::StringArray& args)
    {
        auto valueOf = [&args] (const char* name, const juce::String& fallback)
        {
            const int i = args.indexOf (name);
            return i >= 0 && i + 1 < args.size() ? args[i + 1] : fallback;
        };
        const auto path = valueOf ("--screenshot", {});
        if (path.isEmpty() || path.startsWith ("--")) return usageError ("manca il file PNG dopo --screenshot");
        const auto state = valueOf ("--stato", "normale"), size = valueOf ("--misura", "1380x860");
        if (! juce::StringArray { "normale", "vuoto", "errori", "trascina", "libreria", "link", "link-errato", "rimuovi", "chiudi" }.contains (state))
            return usageError ("stato sconosciuto: " + state);
        const float scale = juce::jlimit (0.5f, 4.0f, valueOf ("--scala", "1").getFloatValue());

        if (const auto dialog = es::demo::renderDialog (state, scale); dialog.isValid())
            return finish (writePng (dialog, toFile (path)) ? 0 : 1);

        demoFolder = newDemoFolder();
        services = std::make_unique<es::AppServices> (es::demo::createServices (state, demoFolder));
        screenshotView = std::make_unique<ScaledContent> (es::demo::createView (*services, state).release(),
                                                          MainWindow::minDesignW, MainWindow::minDesignH, ScaledContent::Mode::fill);
        screenshotView->setSize (juce::jlimit (480, 4000, size.upToFirstOccurrenceOf ("x", false, true).getIntValue()),
                                 juce::jlimit (260, 3000, size.fromFirstOccurrenceOf ("x", false, true).getIntValue()));
        screenshotView->setVisible (true);
        juce::Timer::callAfterDelay (1500, [this, scale, png = toFile (path)]   // tempo per i caricamenti in background
        {
            const auto image = screenshotView->createComponentSnapshot (screenshotView->getLocalBounds(), true, scale);
            finish (writePng (image, png) ? 0 : 1);
        });
    }

    /** Fotogrammi per le GIF del README, senza aprire finestre: --riprese <cartella> [--scena completa|ascolto|scelte] */
    void runRecording (const juce::StringArray& args)
    {
        const int i = args.indexOf ("--riprese"), s = args.indexOf ("--scena");
        if (i + 1 >= args.size()) return usageError ("manca la cartella dopo --riprese");
        demoFolder = newDemoFolder();
        services = std::make_unique<es::AppServices> (es::demo::createServices ("riprese", demoFolder));
        auto view = es::demo::createView (*services, "vuoto");
        auto& v = *view;
        screenshotView = std::make_unique<ScaledContent> (view.release(), MainWindow::minDesignW, MainWindow::minDesignH, ScaledContent::Mode::fill);
        screenshotView->setSize (1380, 860);
        screenshotView->setVisible (true);
        es::demo::record (v, s >= 0 && s + 1 < args.size() ? args[s + 1] : juce::String ("completa"), toFile (args[i + 1]),
                          [this] (bool ok) { finish (ok ? 0 : 1); });
    }

    AppLookAndFeel lookAndFeel;
    std::unique_ptr<es::AppServices> services;
    std::unique_ptr<MainWindow> window;
    std::unique_ptr<ScaledContent> screenshotView;
    std::unique_ptr<juce::TooltipWindow> tooltips;
    bool allChecksOk = true;
    juce::File demoFolder;   // brani finti delle schermate e delle prove: cancellata all'uscita
    es::CancelToken cancelToken;
    std::thread worker;
};

START_JUCE_APPLICATION (EstrattoreApp)
