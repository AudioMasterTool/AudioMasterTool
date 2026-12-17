#include "MainComponent.h"

#include "modules/metronome/MetronomeComponent.h"
#include "modules/settings/AudioSettingsComponent.h"
#include "modules/tuner/TunerComponent.h"
#include "ui/AmtLookAndFeel.h"

namespace amt
{
    namespace
    {
        constexpr int sidebarWidth = 200;
        constexpr int statusHeight = 28;
        constexpr int radioGroup = 1001;
        constexpr const char* lastPageKey = "ui.lastPage";
    }

    MainComponent::MainComponent (AudioEngine& audioEngine, juce::PropertiesFile& settingsFile,
                                  const juce::String& startupError)
        : engine (audioEngine),
          settings (settingsFile)
    {
        appTitle.setText ("AudioMasterTool", juce::dontSendNotification);
        appTitle.setFont (ui::makeFont (19.0f, true));
        appTitle.setColour (juce::Label::textColourId, ui::Colours::accentStrong);
        addAndMakeVisible (appTitle);

        versionLabel.setText ("v" JUCE_APPLICATION_VERSION_STRING, juce::dontSendNotification);
        versionLabel.setFont (ui::makeFont (12.0f));
        versionLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        addAndMakeVisible (versionLabel);

        statusLabel.setFont (ui::makeFont (13.0f));
        statusLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        addAndMakeVisible (statusLabel);

        addModule ("metronome", ui::utf8 ("Metrónomo"),
                   std::make_unique<modules::MetronomeComponent> (engine, settings));
        addModule ("tuner", "Afinador",
                   std::make_unique<modules::TunerComponent> (engine, settings));
        addModule ("audio", "Ajustes de audio",
                   std::make_unique<modules::AudioSettingsComponent> (engine));

        // Si el audio no pudo abrirse, se abre directamente la página de ajustes.
        const int start = startupError.isNotEmpty() ? indexOf ("audio")
                                                    : juce::jmax (0, indexOf (settings.getValue (lastPageKey, "metronome")));
        showModule (start);

        setSize (1100, 720);
        timerCallback();
        startTimerHz (2);
    }

    MainComponent::~MainComponent()
    {
        stopTimer();
        // Los módulos se destruyen antes que el motor (que es propiedad de la aplicación).
        modules.clear();
    }

    void MainComponent::addModule (const juce::String& id, const juce::String& label,
                                   std::unique_ptr<juce::Component> content)
    {
        Module m;
        m.id = id;
        m.button = std::make_unique<juce::TextButton> (label);
        m.button->setRadioGroupId (radioGroup);
        m.button->setClickingTogglesState (true);
        m.button->setWantsKeyboardFocus (false);

        const int index = static_cast<int> (modules.size());
        m.button->onClick = [this, index] { showModule (index); };

        m.content = std::move (content);
        addAndMakeVisible (*m.button);
        addChildComponent (*m.content);

        modules.push_back (std::move (m));
    }

    int MainComponent::indexOf (const juce::String& id) const
    {
        for (size_t i = 0; i < modules.size(); ++i)
            if (modules[i].id == id)
                return static_cast<int> (i);
        return -1;
    }

    void MainComponent::showModule (int index)
    {
        if (index < 0 || index >= static_cast<int> (modules.size()))
            return;

        for (size_t i = 0; i < modules.size(); ++i)
            modules[i].content->setVisible (static_cast<int> (i) == index);

        current = index;
        modules[static_cast<size_t> (index)].button->setToggleState (true, juce::dontSendNotification);
        settings.setValue (lastPageKey, modules[static_cast<size_t> (index)].id);
        resized();
    }

    void MainComponent::timerCallback()
    {
        auto& dm = engine.getDeviceManager();
        juce::String text;

        if (auto* device = dm.getCurrentAudioDevice())
        {
            const double sr = device->getCurrentSampleRate();
            const int buffer = device->getCurrentBufferSizeSamples();
            const double latencyMs = sr > 0.0 ? 1000.0 * (buffer + device->getOutputLatencyInSamples()) / sr : 0.0;

            const auto sep = ui::utf8 ("  ·  ");
            text << dm.getCurrentAudioDeviceType() << sep << device->getName()
                 << sep << juce::String (sr / 1000.0, 1) << " kHz"
                 << sep << juce::String (buffer) << " muestras (" << juce::String (latencyMs, 1) << " ms)"
                 << sep << "CPU " << juce::String (dm.getCpuUsage() * 100.0, 1) << " %";
            statusLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        }
        else
        {
            text = "Sin dispositivo de audio. Ve a \"Ajustes de audio\" para elegir uno.";
            statusLabel.setColour (juce::Label::textColourId, ui::Colours::warning);
        }

        statusLabel.setText (text, juce::dontSendNotification);
    }

    void MainComponent::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);

        g.setColour (ui::Colours::sidebar);
        g.fillRect (0, 0, sidebarWidth, getHeight());

        g.setColour (ui::Colours::panel);
        g.fillRect (sidebarWidth, getHeight() - statusHeight, getWidth() - sidebarWidth, statusHeight);
    }

    void MainComponent::resized()
    {
        auto area = getLocalBounds();

        auto sidebar = area.removeFromLeft (sidebarWidth).reduced (12, 16);
        appTitle.setBounds (sidebar.removeFromTop (28));
        versionLabel.setBounds (sidebar.removeFromTop (18));
        sidebar.removeFromTop (18);

        for (auto& m : modules)
        {
            m.button->setBounds (sidebar.removeFromTop (40));
            sidebar.removeFromTop (6);
        }

        statusLabel.setBounds (area.removeFromBottom (statusHeight).reduced (12, 0));

        for (auto& m : modules)
            if (m.content->isVisible())
                m.content->setBounds (area);
    }

    bool MainComponent::saveSnapshots (const juce::File& folder)
    {
        if (! folder.createDirectory())
            return false;

        const int previous = current;
        bool ok = true;

        for (size_t i = 0; i < modules.size(); ++i)
        {
            showModule (static_cast<int> (i));
            const auto image = createComponentSnapshot (getLocalBounds());
            const auto file = folder.getChildFile (modules[i].id + ".png");
            file.deleteFile();

            juce::FileOutputStream out (file);
            juce::PNGImageFormat png;
            ok = out.openedOk() && png.writeImageToStream (image, out) && ok;
        }

        showModule (previous);
        return ok;
    }
}
