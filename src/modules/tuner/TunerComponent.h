#pragma once

#include "core/AudioEngine.h"
#include "dsp/NoteUtils.h"
#include "modules/tuner/TunerAnalyzer.h"
#include "modules/tuner/TunerMeter.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt::modules
{
    /**
        Afinador cromático y por instrumento. El análisis solo corre mientras
        la pantalla del afinador está visible.
    */
    class TunerComponent final : public juce::Component,
                                 private juce::Timer
    {
    public:
        TunerComponent (AudioEngine& engine, juce::PropertiesFile& settings);
        ~TunerComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void visibilityChanged() override;

    private:
        /** Fila de cuerdas del instrumento seleccionado. */
        class StringsRow final : public juce::Component
        {
        public:
            void setStrings (juce::StringArray names);
            void setActive (int index, juce::Colour colour);
            void paint (juce::Graphics&) override;

        private:
            juce::StringArray names;
            int active = -1;
            juce::Colour activeColour;
        };

        void timerCallback() override;
        void refreshStrings();
        dsp::NoteNaming naming() const;
        juce::Rectangle<int> levelBarBounds() const;

        AudioEngine& engine;
        juce::PropertiesFile& settings;
        TunerAnalyzer analyzer;

        TunerMeter meter;
        StringsRow stringsRow;

        void refreshInputs();

        juce::Label presetCaption, referenceCaption, namingCaption, inputCaption, levelCaption, statusLabel;
        juce::ComboBox presetBox, namingBox, inputBox;
        int knownInputCount = -1;
        juce::Slider referenceSlider;

        juce::Rectangle<int> controlsBounds;
        double displayedCents = 0.0;
        float  displayedLevel = 0.0f;
        int    presetIndex = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunerComponent)
    };
}
