#pragma once

#include "core/AudioEngine.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace amt::modules
{
    /** Selección de controlador, dispositivo, canales, frecuencia y búfer. */
    class AudioSettingsComponent final : public juce::Component
    {
    public:
        explicit AudioSettingsComponent (AudioEngine& engine);

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        juce::Label title, help;
        juce::AudioDeviceSelectorComponent selector;
        juce::Viewport viewport;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioSettingsComponent)
    };
}
