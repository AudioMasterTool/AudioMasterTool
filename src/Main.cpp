#include "MainComponent.h"
#include "core/AudioEngine.h"
#include "core/DeviceHub.h"
#include "library/LibraryManager.h"
#include "dsp/fx/Effect.h"
#include "dsp/fx/Presets.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/EffectHelp.h"
#include "ui/Translations.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt
{
    class MainWindow final : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, AudioEngine& engine, DeviceHub& devices, library::LibraryManager& libraryManager,
                    juce::PropertiesFile& settings, const juce::String& startupError)
            : DocumentWindow (name, ui::Colours::background, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (engine, devices, libraryManager, settings, startupError), true);
            setResizable (true, true);
            setResizeLimits (980, 660, 8192, 8192);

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

        MainComponent* getMainComponent() const
        {
            return dynamic_cast<MainComponent*> (getContentComponent());
        }

    private:
        juce::PropertiesFile* windowSettings = nullptr;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

    // =========================================================================
    class AudioMasterToolApplication final : public juce::JUCEApplication
    {
    public:
        const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
        const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
        bool moreThanOneInstanceAllowed() override          { return false; }

        void initialise (const juce::String&) override
        {
            juce::PropertiesFile::Options options;
            options.applicationName     = "AudioMasterTool";
            options.filenameSuffix      = ".settings";
            options.folderName          = "AudioMasterTool";
            options.osxLibrarySubFolder = "Application Support";
            options.millisecondsBeforeSaving = 1500;
            properties.setStorageParameters (options);

            ui::installSpanishTranslations();
            juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

            auto& settings = *properties.getUserSettings();
            const auto savedAudioState = settings.getXmlValue ("audioDeviceState");

            engine = std::make_unique<AudioEngine>();
            const auto audioError = engine->initialise (savedAudioState.get());

            devices = std::make_unique<DeviceHub> (*engine, settings, savedAudioState.get());
            libraryManager = std::make_unique<library::LibraryManager> (settings.getFile().getParentDirectory());

            mainWindow = std::make_unique<MainWindow> (getApplicationName(), *engine, *devices, *libraryManager, settings, audioError);

            if (audioError.isNotEmpty())
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                        "Audio",
                                                        ui::utf8 ("No se pudo abrir el dispositivo de audio:\n\n")
                                                            + audioError
                                                            + ui::utf8 ("\n\nElige otro en \"Ajustes de audio\"."));

            handleSnapshotArgument();
        }

        void shutdown() override
        {
            if (devices != nullptr)
                if (auto state = devices->createPreferredAudioStateXml())
                    properties.getUserSettings()->setValue ("audioDeviceState", state.get());

            mainWindow = nullptr;   // los módulos guardan sus ajustes y se desconectan del motor
            libraryManager = nullptr;
            devices = nullptr;
            engine = nullptr;       // cierra el dispositivo de audio
            properties.saveIfNeeded();
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
            juce::LocalisedStrings::setCurrentMappings (nullptr);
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
                                                                   .withTitle (juce::String::fromUTF8 ("Cambios sin guardar"))
                                                                   .withMessage (juce::String::fromUTF8 ("Hay cambios sin guardar (en el editor de audio o en las etiquetas). ¿Salir sin guardarlos?"))
                                                                   .withButton (juce::String::fromUTF8 ("Salir sin guardar"))
                                                                   .withButton (juce::String::fromUTF8 ("Cancelar"))
                                                                   .withAssociatedComponent (main),
                                          [this] (int r)
                                          {
                                              askingToQuit = false;
                                              if (r == 1)
                                                  quit();
                                          });
        }

        void anotherInstanceStarted (const juce::String&) override
        {
            if (mainWindow != nullptr)
                mainWindow->toFront (true);
        }

    private:
        /**
            --export-pedals <archivo.json>: escribe el catálogo de pedales (mandos, rangos, explicación)
            y los presets de fábrica, para generar el manual con los datos reales del programa.
        */
        static bool exportPedals (const juce::File& file)
        {
            auto u = [] (const char* t) { return juce::String::fromUTF8 (t); };
            juce::Array<juce::var> pedals;
            for (const auto& d : dsp::fx::effectCatalog())
            {
                auto* pedal = new juce::DynamicObject();
                pedal->setProperty ("id", d.id);
                pedal->setProperty ("name", u (d.name));
                pedal->setProperty ("category", u (d.category));
                pedal->setProperty ("colour", juce::String::toHexString (static_cast<int> (d.colour)));
                pedal->setProperty ("help", ui::effectHelp (d.id).upToFirstOccurrenceOf ("\n", false, false));
                juce::Array<juce::var> params;
                for (const auto& p : d.params)
                {
                    auto* param = new juce::DynamicObject();
                    param->setProperty ("id", p.id);
                    param->setProperty ("name", u (p.name));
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
                preset->setProperty ("name", juce::String::fromUTF8 (p.name.c_str()));
                preset->setProperty ("category", juce::String::fromUTF8 (p.category.c_str()));
                preset->setProperty ("group", juce::String::fromUTF8 (p.group.c_str()));
                preset->setProperty ("description", juce::String::fromUTF8 (p.description.c_str()));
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

        ui::AmtLookAndFeel lookAndFeel;
        juce::ApplicationProperties properties;
        std::unique_ptr<AudioEngine> engine;
        std::unique_ptr<DeviceHub> devices;
        std::unique_ptr<library::LibraryManager> libraryManager;
        std::unique_ptr<MainWindow> mainWindow;
        bool askingToQuit = false;
    };
}

START_JUCE_APPLICATION (amt::AudioMasterToolApplication)
