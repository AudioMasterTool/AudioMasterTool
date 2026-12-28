#pragma once

#include "keys/Shortcuts.h"
#include "core/AudioEngine.h"
#include "dsp/TapTempo.h"
#include "modules/metronome/BeatStrip.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt::modules
{
    /**
        Metrónomo: tempo, compás, subdivisiones, acentos por tiempo, sonido,
        volumen y tap tempo. Los ajustes se guardan automáticamente.

        Atajos: Espacio = iniciar/parar · ↑/↓ = ±1 BPM · Re Pág/Av Pág = ±5 BPM · T = tap.
    */
    class MetronomeComponent final : public juce::Component,
                                     private juce::Timer
    {
    public:
        MetronomeComponent (AudioEngine& engine, juce::PropertiesFile& settings);
        ~MetronomeComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        void visibilityChanged() override;

        void toggleRunning();

    private:
        void timerCallback() override;

        void setTempo (double bpm);
        void tap();
        void applyBeatsPerBar (int beats);
        void loadSettings();
        void saveAccents();
        void updateTransportButton();

        static juce::String tempoMarking (double bpm);

        dsp::MetronomeEngine& metronome;
        juce::PropertiesFile& settings;
        dsp::TapTempo tapTempo;

        juce::String bpmText, tempoName;
        juce::Rectangle<int> displayBounds, stripBounds, settingsBounds;
        juce::Slider tempoSlider;
        juce::TextButton minus5 { ui::utf8 ("−5") },
                         minus1 { ui::utf8 ("−1") },
                         plus1 { "+1" }, plus5 { "+5" };
        ui::IconTextButton tapButton { "Tap", ui::Icon::tap };
        ui::IconTextButton transportButton { "Iniciar", ui::Icon::play };

        juce::Label beatsCaption, unitCaption, subdivisionCaption, soundCaption, volumeCaption;
        juce::ComboBox beatsBox, unitBox, subdivisionBox, soundBox;
        juce::Slider volumeSlider;

        BeatStrip beatStrip;
        juce::Label hintLabel;

        std::uint32_t lastBeatCounter = 0;

        keys::Watcher keyTexts;              // los textos que enseñan teclas

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MetronomeComponent)
    };
}
