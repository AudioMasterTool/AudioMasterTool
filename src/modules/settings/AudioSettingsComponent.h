#pragma once

#include "core/AudioEngine.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace amt::modules
{
    /**
        Ajustes: idioma de la interfaz (se aplica al reiniciar) y selección de controlador,
        dispositivo, canales, frecuencia y búfer.
    */
    class AudioSettingsComponent final : public juce::Component
    {
    public:
        AudioSettingsComponent (AudioEngine& engine, juce::PropertiesFile& settings);

        void paint (juce::Graphics&) override;
        void resized() override;
        void visibilityChanged() override;

    private:
        void languageChanged();

        juce::PropertiesFile& settings;
        juce::Label languageCaption, languageNote;
        juce::ComboBox languageBox;
        juce::TextButton restartButton;
        juce::Label startCaption;
        juce::ToggleButton startToggle;
        juce::TextButton shortcutsButton, toolsButton, setupButton;
        juce::Label help;
        juce::Rectangle<int> languageBounds, startBounds, plateBounds, helpBounds;
        juce::AudioDeviceSelectorComponent selector;
        juce::Viewport viewport;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioSettingsComponent)
    };
}
