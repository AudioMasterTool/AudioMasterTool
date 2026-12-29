#pragma once

#include "studio/StudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace amt::modules
{
    /** Escala, acordes y arpegiador de una pista MIDI. Los cambios se oyen al momento y se pueden deshacer. */
    class MidiEffectsPanel final : public juce::Component,
                                   private juce::Timer
    {
    public:
        MidiEffectsPanel (studio::StudioEngine& studio, int trackId);
        ~MidiEffectsPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Se ha pulsado «Escribir en las notas» y no se ha podido. */
        std::function<void (const juce::String& error)> onError;

    private:
        struct Choice { juce::Label caption; juce::ComboBox box; };
        struct Amount { juce::Label caption; juce::Slider slider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }; };

        void setup (Choice& c, const char* caption, const juce::StringArray& items, const char* help);
        void setup (Amount& a, const char* caption, double low, double high, double step, const char* suffix, const char* help);
        void setup (juce::ToggleButton& t, const char* text, const char* help);
        void show (const studio::MidiEffectSettings& s);
        void apply();
        studio::MidiEffectSettings read() const;
        void timerCallback() override;

        studio::StudioEngine& studio;
        const int trackId;
        studio::MidiEffectSettings shown;
        bool showing = false;

        juce::ToggleButton scaleOn, chordOn, arpOn, bass, latch;
        Choice key, scale, chord, inversion, pattern, rate, octaves;
        Amount strum, gate, swing;
        juce::Label note;
        juce::TextButton write;
        juce::Rectangle<int> scaleArea, chordArea, arpArea;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiEffectsPanel)
    };
}
