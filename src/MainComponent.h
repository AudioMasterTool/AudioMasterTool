#pragma once

#include "core/AudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace amt
{
    /** Ventana principal: barra lateral con los módulos, contenido y barra de estado. */
    class MainComponent final : public juce::Component,
                                private juce::Timer
    {
    public:
        MainComponent (AudioEngine& engine, juce::PropertiesFile& settings, const juce::String& startupError);
        ~MainComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Guarda una captura PNG de cada módulo (uso de desarrollo: --snapshot <carpeta>). */
        bool saveSnapshots (const juce::File& folder);

    private:
        struct Module
        {
            juce::String id;
            std::unique_ptr<juce::TextButton> button;
            std::unique_ptr<juce::Component>  content;
        };

        void addModule (const juce::String& id, const juce::String& label, std::unique_ptr<juce::Component> content);
        void showModule (int index);
        int  indexOf (const juce::String& id) const;
        void timerCallback() override;

        AudioEngine& engine;
        juce::PropertiesFile& settings;

        juce::Label appTitle, versionLabel, statusLabel;
        std::vector<Module> modules;
        int current = -1;

        juce::TooltipWindow tooltips { this, 600 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
    };
}
