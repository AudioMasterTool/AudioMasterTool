#include "MainComponent.h"
#include "app/Shell.h"
#include "app/StartComponent.h"
#include "app/ToolPicker.h"
#include "i18n/I18n.h"
#include "keys/ShortcutsPanel.h"
#include "core/AudioEngine.h"
#include "core/DeviceHub.h"
#include "app/DataFolderChooser.h"
#include "core/Restart.h"
#include "library/LibraryManager.h"
#include "plugins/PluginWorker.h"
#include "plugins/RemotePlugin.h"
#include "dsp/fx/Effect.h"
#include "dsp/fx/Presets.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/EffectHelp.h"
#include "ui/Scaling.h"
#include "ui/Translations.h"
#include "i18n/LanguageSetup.h"
#include "support/AppLog.h"
#include "support/ErrorReportDialog.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt
{
    /** Teclas de tamaño de la interfaz y de la letra. Las atienden las ventanas, para que valgan en cualquier página. */
    static bool handleSizeKey (const juce::KeyPress& key, juce::PropertiesFile& settings)
    {
        namespace scaling = ui::scaling;
        const auto command = keys::find ("program", key);
        const bool up = command == "size.larger" || command == "text.larger";
        if (up ? command == "size.larger" : command == "size.smaller")
            scaling::setInterfaceSize (scaling::step (scaling::interfaceSizes(), scaling::interfaceSize(), up), settings);
        else if (up || command == "text.smaller")
            scaling::setTextSize (scaling::step (scaling::textSizes(), scaling::textSize(), up), settings);
        else if (command == "size.reset")
        {
            scaling::setTextSize (100, settings);
            scaling::setInterfaceSize (100, settings);
        }
        else
            return false;
        return true;
    }

    class MainWindow final : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, AudioEngine& engine, DeviceHub& devices, library::LibraryManager& libraryManager,
                    juce::PropertiesFile& settings, const juce::String& startupError, bool reopenLastSong)
            : DocumentWindow (name, ui::Colours::background, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (engine, devices, libraryManager, settings, startupError, reopenLastSong), true);
            setResizable (true, true);
            setResizeLimits (ui::scaling::minWindowWidth, ui::scaling::minWindowHeight, 8192, 8192);

            if (! restoreWindowStateFromString (settings.getValue ("ui.window")))
                centreWithSize (getWidth(), getHeight());

            setVisible (true);
            windowSettings = &settings;
        }

        ~MainWindow() override
        {
            if (windowSettings != nullptr)
                windowSettings->setValue ("ui.window", getWindowStateAsString());
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }

        bool keyPressed (const juce::KeyPress& key) override
        {
            return (windowSettings != nullptr && handleSizeKey (key, *windowSettings)) || DocumentWindow::keyPressed (key);
        }

        MainComponent* getMainComponent() const
        {
            return dynamic_cast<MainComponent*> (getContentComponent());
        }

    private:
        juce::PropertiesFile* windowSettings = nullptr;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

    // =========================================================================
    /** La pantalla de arranque. Se abre antes que el programa y, después, cuando se pide. */
    class StartWindow final : public juce::DocumentWindow
    {
    public:
        StartWindow (const juce::String& name, juce::PropertiesFile& s, std::function<void()> onClose)
            : DocumentWindow (name, ui::Colours::background, DocumentWindow::closeButton | DocumentWindow::minimiseButton),
              settings (s), closed (std::move (onClose))
        {
            setUsingNativeTitleBar (true);
        }

        app::StartComponent* getStart() const { return dynamic_cast<app::StartComponent*> (getContentComponent()); }

        void setStart (std::unique_ptr<app::StartComponent> start)
        {
            const bool first = getContentComponent() == nullptr;
            setContentOwned (start.release(), first);
            if (! first)
                return;
            setResizable (true, true);
            setResizeLimits (900, 600, 1800, 1300);
            centreWithSize (getWidth(), getHeight());
        }

        void closeButtonPressed() override { closed(); }

        bool keyPressed (const juce::KeyPress& key) override { return handleSizeKey (key, settings) || DocumentWindow::keyPressed (key); }

    private:
        juce::PropertiesFile& settings;
        std::function<void()> closed;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StartWindow)
    };

    // =========================================================================
    class AudioMasterToolApplication final : public juce::JUCEApplication
    {
    public:
        const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
        const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
        // Al reiniciar (para cambiar de idioma) el programa nuevo convive un momento con el anterior
        bool moreThanOneInstanceAllowed() override          { return getCommandLineParameters().contains (restartedArgument) || plugins::isWorkerCommand (getCommandLineParameters()); }

        void initialise (const juce::String&) override
        {
            // Este mismo programa, arrancado por otro para alojar un plugin: ni ventanas, ni audio, ni ajustes
            if (plugins::isWorkerCommand (getCommandLineParameters()))
            {
                pluginProcess = true;
                if (! plugins::startWorker (getCommandLineParameters()))
                    quit();
                return;
            }

            // Si viene de un reinicio, espera a que el programa anterior suelte el audio y los ajustes
            runningLock = std::make_unique<juce::InterProcessLock> ("AudioMasterTool.running");
            runningLock->enter (getCommandLineParameters().contains (restartedArgument) ? 10000 : 0);

            juce::PropertiesFile::Options options;
            options.applicationName     = "AudioMasterTool";
            options.filenameSuffix      = ".settings";
            options.folderName          = "AudioMasterTool";
            options.osxLibrarySubFolder = "Application Support";
            options.millisecondsBeforeSaving = 1500;
            properties.setStorageParameters (options);

            auto& settings = *properties.getUserSettings();

            // Idioma: el de los ajustes (la primera vez, el del sistema) o --lang es|en (capturas y manuales)
            const auto args = getCommandLineParameterArray();
            if (const int lang = args.indexOf ("--lang"); lang >= 0 && lang + 1 < args.size())
                i18n::applyLanguage (i18n::languageFromCode (args[lang + 1].toStdString()));
            else
                i18n::setupLanguage (&settings);
            if (! i18n::isEnglish())
                ui::installSpanishTranslations();   // textos propios de JUCE (en inglés de serie)
            juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
            ui::scaling::load (settings);

            // Registro para los informes de errores (no en las ejecuciones de capturas y exportación)
            toolRun = args.contains ("--snapshot") || args.contains ("--export-pedals") || args.contains ("--export-icons");
            if (! toolRun)
                support::AppLog::start (settings.getFile().getParentDirectory(), getApplicationVersion(),
                                        i18n::isEnglish() ? "en" : "es");

            plugins::RemotePlugin::setWanted (settings.getBoolValue (plugins::separateProcessSetting, true));
            plugins::RemotePlugin::setTroubleHandler ([] (const juce::String& plugin, const juce::String& what)
            {
                support::AppLog::write ("Plugin " + plugin + ": " + what);
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, plugin,
                                                        juce::String::fromUTF8 (amt::i18n::tr ("El plugin ")) + what);
            });

            shortcuts = std::make_unique<keys::Shortcuts> (settings);
            keys::setShortcuts (shortcuts.get());

            app::shell().showStart = [this] { showStart (false); };
            app::shell().runSetup = [this] { showStart (true); };
            app::shell().chooseTools = [this] (juce::Component* parent)
            {
                app::ToolPicker::show (app::chosenTools (*properties.getUserSettings()), parent, [this] (const juce::StringArray& ids)
                {
                    app::setChosenTools (*properties.getUserSettings(), ids);
                    toolsChanged();
                });
            };

            // La pantalla de arranque, salvo al reiniciar (ya se sabe a qué se viene) o si se ha quitado
            const bool restarted = args.contains (restartedArgument);
            if (! toolRun && ! restarted && (app::showStartScreen (settings) || ! app::setupDone (settings)))
            {
                showStart (! app::setupDone (settings));
                // El audio se abre con la pantalla ya a la vista: con algunas tarjetas tarda
                juce::Timer::callAfterDelay (150, [this] { if (! closing) ensureEngine(); });
            }
            else
                openProgram (true);

            if (! toolRun)
                app::warnIfDataFolderMissing();
            handleSnapshotArgument();
        }

        void shutdown() override
        {
            if (pluginProcess)
                return;
            closing = true;
            keys::ShortcutsPanel::destroyWindow();
            startWindow = nullptr;
            if (devices != nullptr)
                if (auto state = devices->createPreferredAudioStateXml())
                    properties.getUserSettings()->setValue ("audioDeviceState", state.get());

            plugins::RemotePlugin::setTroubleHandler ({});
            app::shell() = {};
            mainWindow = nullptr;   // los módulos guardan sus ajustes y se desconectan del motor
            libraryManager = nullptr;
            devices = nullptr;
            engine = nullptr;       // cierra el dispositivo de audio
            keys::setShortcuts (nullptr);
            shortcuts = nullptr;
            properties.saveIfNeeded();
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
            juce::LocalisedStrings::setCurrentMappings (nullptr);
            if (! toolRun)
                support::AppLog::stop();
            if (restartRequested())
                juce::File::getSpecialLocation (juce::File::currentExecutableFile).startAsProcess (restartedArgument);
            runningLock = nullptr;
        }

        void unhandledException (const std::exception* e, const juce::String& sourceFilename, int lineNumber) override
        {
            support::AppLog::writeCrash (juce::String::fromUTF8 ("Excepción sin capturar: ") + juce::String (e != nullptr ? e->what() : "desconocida")
                                         + " (" + juce::File (sourceFilename).getFileName() + ":" + juce::String (lineNumber) + ")");
        }

        void systemRequestedQuit() override
        {
            auto* main = mainWindow != nullptr ? mainWindow->getMainComponent() : nullptr;
            if (main == nullptr || ! main->hasUnsavedWork())
            {
                quit();
                return;
            }
            if (askingToQuit)
                return;
            askingToQuit = true;
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                                                   .withTitle (juce::String::fromUTF8 (amt::i18n::tr ("Cambios sin guardar")))
                                                                   .withMessage (juce::String::fromUTF8 (amt::i18n::tr ("Hay cambios sin guardar (en el editor de audio, en las etiquetas o en las teclas de un instrumento). ¿Salir sin guardarlos?")))
                                                                   .withButton (juce::String::fromUTF8 (amt::i18n::tr ("Salir sin guardar")))
                                                                   .withButton (juce::String::fromUTF8 (amt::i18n::tr ("Cancelar")))
                                                                   .withAssociatedComponent (main),
                                          [this] (int r)
                                          {
                                              askingToQuit = false;
                                              if (r == 1)
                                                  quit();
                                              else
                                                  cancelRestart();
                                          });
        }

        void anotherInstanceStarted (const juce::String&) override
        {
            if (startWindow != nullptr && startWindow->isVisible())
                startWindow->toFront (true);
            else if (mainWindow != nullptr)
                mainWindow->toFront (true);
        }

    private:
        /** Enciende el audio y los dispositivos (una vez). */
        AudioEngine& ensureEngine()
        {
            if (engine != nullptr)
                return *engine;
            auto& settings = *properties.getUserSettings();
            const auto savedAudioState = settings.getXmlValue ("audioDeviceState");
            engine = std::make_unique<AudioEngine>();
            audioError = engine->initialise (savedAudioState.get());
            devices = std::make_unique<DeviceHub> (*engine, settings, savedAudioState.get());
            if (audioError.isNotEmpty())
                support::AppLog::write ("No se pudo abrir el dispositivo de audio: " + audioError);
            return *engine;
        }

        /** Abre la ventana principal si no lo está. */
        void openProgram (bool reopenLastSong)
        {
            if (mainWindow != nullptr)
                return;
            auto& settings = *properties.getUserSettings();
            ensureEngine();
            // En la configuración inicial se ha podido elegir otra tarjeta
            if (audioError.isNotEmpty() && engine->getDeviceManager().getCurrentAudioDevice() != nullptr)
                audioError.clear();
            libraryManager = std::make_unique<library::LibraryManager> (settings.getFile().getParentDirectory());
            mainWindow = std::make_unique<MainWindow> (getApplicationName(), *engine, *devices, *libraryManager, settings, audioError, reopenLastSong);
            if (audioError.isNotEmpty())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                        "Audio",
                                                        ui::utf8 ("No se pudo abrir el dispositivo de audio:\n\n")
                                                            + audioError
                                                            + ui::utf8 ("\n\nElige otro en \"Ajustes\"."));

            // La sesión anterior se cerró de forma inesperada: se ofrece enviar el informe
            if (! toolRun && support::AppLog::previous().unexpectedClose)
                juce::Timer::callAfterDelay (1500, [this]
                {
                    if (engine != nullptr && mainWindow != nullptr)
                        support::ErrorReportDialog::show (*engine, true);
                });
        }

        void toolsChanged()
        {
            if (mainWindow != nullptr)
                if (auto* main = mainWindow->getMainComponent())
                    main->toolsChanged();
            if (startWindow != nullptr)
                if (auto* start = startWindow->getStart())
                    start->refresh();
        }

        std::unique_ptr<app::StartComponent> createStart (bool runSetup)
        {
            app::StartHost host { *properties.getUserSettings(),
                                  [this] () -> AudioEngine& { return ensureEngine(); },
                                  [this] { return mainWindow != nullptr; },
                                  [this] (const app::LaunchRequest& request) { launch (request); },
                                  [this] (i18n::Language language) { changeLanguage (language); },
                                  [this]
                                  {
                                      if (mainWindow != nullptr)
                                          if (auto* main = mainWindow->getMainComponent())
                                              main->toolsChanged();
                                  } };
            return std::make_unique<app::StartComponent> (std::move (host), runSetup);
        }

        void showStart (bool runSetup)
        {
            if (startWindow == nullptr)
            {
                startWindow = std::make_unique<StartWindow> (getApplicationName(), *properties.getUserSettings(), [this]
                {
                    // Con el programa abierto es una ventana más; antes, cerrarla es salir
                    if (mainWindow != nullptr) startWindow->setVisible (false);
                    else                       systemRequestedQuit();
                });
                startWindow->setStart (createStart (runSetup));
            }
            else if (auto* start = startWindow->getStart())
            {
                if (runSetup) start->startSetup();
                else          start->showSongs();
            }
            startWindow->setVisible (true);
            startWindow->toFront (true);
        }

        /** Antes de abrir el programa se puede cambiar de idioma sin reiniciar: se rehace la pantalla. */
        void changeLanguage (i18n::Language language)
        {
            if (mainWindow != nullptr)
                return;
            // Lo pide un botón de la pantalla que se va a rehacer
            juce::MessageManager::callAsync ([this, language]
            {
                if (closing || startWindow == nullptr || mainWindow != nullptr)
                    return;
                auto& settings = *properties.getUserSettings();
                settings.setValue (i18n::languageSettingKey, juce::String (i18n::languageCode (language)));
                i18n::applyLanguage (language);
                juce::LocalisedStrings::setCurrentMappings (nullptr);
                if (! i18n::isEnglish())
                    ui::installSpanishTranslations();
                keys::ShortcutsPanel::destroyWindow();
                startWindow->setStart (createStart (true));
            });
        }

        void launch (const app::LaunchRequest& request)
        {
            if (closing)
                return;
            if (startWindow != nullptr && mainWindow == nullptr)
                if (auto* start = startWindow->getStart())
                    start->setBusy (true);
            // Que dé tiempo a pintar «Abriendo...»
            juce::Timer::callAfterDelay (mainWindow == nullptr ? 60 : 1, [this, request]
            {
                if (closing)
                    return;
                openProgram (request.kind == app::LaunchRequest::Kind::continueLast);
                if (startWindow != nullptr)
                {
                    startWindow->setVisible (false);
                    if (auto* start = startWindow->getStart())
                        start->setBusy (false);
                }
                mainWindow->toFront (true);
                if (auto* main = mainWindow->getMainComponent())
                    main->perform (request);
            });
        }

        /**
            --export-pedals <archivo.json>: escribe el catálogo de pedales (mandos, rangos, explicación)
            y los presets de fábrica, para generar el manual con los datos reales del programa.
        */
        static bool exportPedals (const juce::File& file)
        {
            auto u = [] (const char* t) { return juce::String::fromUTF8 (i18n::tr (t)); };
            auto fxText = [] (const char* t) { return juce::String::fromUTF8 (i18n::trc ("efecto", t)); };
            juce::Array<juce::var> pedals;
            for (const auto& d : dsp::fx::effectCatalog())
            {
                auto* pedal = new juce::DynamicObject();
                pedal->setProperty ("id", d.id);
                pedal->setProperty ("name", u (d.name));
                pedal->setProperty ("category", fxText (d.category));
                pedal->setProperty ("colour", juce::String::toHexString (static_cast<int> (d.colour)));
                pedal->setProperty ("help", ui::effectHelp (d.id).upToFirstOccurrenceOf ("\n", false, false));
                juce::Array<juce::var> params;
                for (const auto& p : d.params)
                {
                    auto* param = new juce::DynamicObject();
                    param->setProperty ("id", p.id);
                    param->setProperty ("name", fxText (p.name));
                    param->setProperty ("min", p.min);
                    param->setProperty ("max", p.max);
                    param->setProperty ("default", p.defaultValue);
                    param->setProperty ("unit", u (p.unit));
                    param->setProperty ("toggle", p.toggle);
                    juce::Array<juce::var> choices;
                    for (const auto* c : p.choices)
                        choices.add (u (c));
                    param->setProperty ("choices", choices);
                    param->setProperty ("help", ui::paramHelp (d.id, p.id));
                    params.add (juce::var (param));
                }
                pedal->setProperty ("params", params);
                pedals.add (juce::var (pedal));
            }
            juce::Array<juce::var> presets;
            for (const auto& p : dsp::fx::factoryPresets())
            {
                auto* preset = new juce::DynamicObject();
                preset->setProperty ("name", u (p.name.c_str()));
                preset->setProperty ("category", u (p.category.c_str()));
                preset->setProperty ("group", u (p.group.c_str()));
                preset->setProperty ("description", u (p.description.c_str()));
                juce::Array<juce::var> chain;
                for (const auto& pedal : p.pedals)
                    if (const auto* d = dsp::fx::findEffect (pedal.effectId))
                        chain.add (u (d->name));
                preset->setProperty ("pedals", chain);
                presets.add (juce::var (preset));
            }
            auto* root = new juce::DynamicObject();
            root->setProperty ("version", JUCE_APPLICATION_VERSION_STRING);
            root->setProperty ("pedals", pedals);
            root->setProperty ("presets", presets);
            return file.replaceWithText (juce::JSON::toString (juce::var (root)), false, false, "\n");
        }

        /** --snapshot <carpeta>: guarda capturas de cada pantalla y sale (pruebas). */
        void handleSnapshotArgument()
        {
            const auto args = getCommandLineParameterArray();
            if (const int pedals = args.indexOf ("--export-pedals"); pedals >= 0 && pedals + 1 < args.size())
            {
                const juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (args[pedals + 1]));
                juce::MessageManager::callAsync ([this, file]
                {
                    setApplicationReturnValue (exportPedals (file) ? 0 : 1);
                    quit();
                });
                return;
            }
            if (const int icons = args.indexOf ("--export-icons"); icons >= 0 && icons + 1 < args.size())
            {
                const juce::File folder (juce::File::getCurrentWorkingDirectory().getChildFile (args[icons + 1]));
                juce::Timer::callAfterDelay (800, [this, folder]
                {
                    bool ok = false;
                    if (mainWindow != nullptr)
                        if (auto* mc = mainWindow->getMainComponent())
                            ok = mc->saveModuleIcons (folder, 128);
                    setApplicationReturnValue (ok ? 0 : 1);
                    quit();
                });
                return;
            }
            const int index = args.indexOf ("--snapshot");
            if (index < 0 || index + 1 >= args.size())
                return;

            const juce::File folder (juce::File::getCurrentWorkingDirectory().getChildFile (args[index + 1]));
            juce::Timer::callAfterDelay (800, [this, folder]
            {
                bool ok = false;
                if (mainWindow != nullptr)
                    if (auto* mc = mainWindow->getMainComponent())
                        ok = mc->saveSnapshots (folder);

                setApplicationReturnValue (ok ? 0 : 1);
                quit();
            });
        }

        std::unique_ptr<juce::InterProcessLock> runningLock;
        bool toolRun = false, pluginProcess = false;            // --snapshot, --export-pedals o --export-icons: sin registro de sesión
        ui::AmtLookAndFeel lookAndFeel;
        juce::ApplicationProperties properties;
        std::unique_ptr<keys::Shortcuts> shortcuts;      // lo usan todas las ventanas: se destruye después
        std::unique_ptr<AudioEngine> engine;
        std::unique_ptr<DeviceHub> devices;
        std::unique_ptr<library::LibraryManager> libraryManager;
        std::unique_ptr<MainWindow> mainWindow;
        std::unique_ptr<StartWindow> startWindow;
        juce::String audioError;
        bool closing = false;
        bool askingToQuit = false;
    };
}

START_JUCE_APPLICATION (amt::AudioMasterToolApplication)
