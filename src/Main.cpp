#include "MainComponent.h"
#include "core/AudioEngine.h"
#include "ui/AmtLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt
{
    class MainWindow final : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, AudioEngine& engine, juce::PropertiesFile& settings,
                    const juce::String& startupError)
            : DocumentWindow (name, ui::Colours::background, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent (engine, settings, startupError), true);
            setResizable (true, true);
            setResizeLimits (960, 640, 8192, 8192);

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

            juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

            auto& settings = *properties.getUserSettings();
            const auto savedAudioState = settings.getXmlValue ("audioDeviceState");

            engine = std::make_unique<AudioEngine>();
            const auto audioError = engine->initialise (savedAudioState.get());

            mainWindow = std::make_unique<MainWindow> (getApplicationName(), *engine, settings, audioError);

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
            if (engine != nullptr)
                if (auto state = engine->createStateXml())
                    properties.getUserSettings()->setValue ("audioDeviceState", state.get());

            mainWindow = nullptr;   // los módulos guardan sus ajustes y se desconectan del motor
            engine = nullptr;       // cierra el dispositivo de audio
            properties.saveIfNeeded();
            juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        }

        void systemRequestedQuit() override
        {
            quit();
        }

        void anotherInstanceStarted (const juce::String&) override
        {
            if (mainWindow != nullptr)
                mainWindow->toFront (true);
        }

    private:
        /** --snapshot <carpeta>: guarda capturas de cada pantalla y sale (pruebas). */
        void handleSnapshotArgument()
        {
            const auto args = getCommandLineParameterArray();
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
        std::unique_ptr<MainWindow> mainWindow;
    };
}

START_JUCE_APPLICATION (amt::AudioMasterToolApplication)
