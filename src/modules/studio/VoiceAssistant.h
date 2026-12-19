#pragma once

#include "studio/StudioEngine.h"
#include "transcription/Transcription.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace amt::modules
{
    /**
        "Voz fácil": tratamiento de voz en tres pasos para quien no quiere tocar pedales.
        1) estilo (natural, afinación natural, pop, efecto Cher, coro, podcast...),
        2) tonalidad (no la sé / detectarla en la toma / elegirla),
        3) cuánto se nota la afinación y tipo de voz.
        Lo aplica como una pedalera normal (luego se puede retocar pedal a pedal) y suena al momento.
    */
    class VoiceAssistant final : public juce::Component
    {
    public:
        VoiceAssistant (studio::StudioEngine& studio, int track);
        ~VoiceAssistant() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Aplica una pedalera (XML "CHAIN") a la pista. */
        std::function<void (const juce::XmlElement&)> onApply;
        std::function<void()> onClose;

        // Para el anfitrión y las pruebas
        void selectStyle (int index);
        int getStyle() const noexcept { return style; }
        int getNumStyles() const noexcept;
        /** Nombre del estilo (el del preset de voz en el que se basa). */
        juce::String getStyleName (int index) const;
        /** Pedalera que se aplicaría con lo elegido. */
        std::unique_ptr<juce::XmlElement> buildChain() const;
        void apply();
        void detectKey();
        bool isDetecting() const noexcept { return detecting; }
        /** Tonalidad elegida: -1 = no se sabe (corrige a cualquier nota). */
        int getKey() const noexcept;
        bool isMinor() const noexcept;
        void setKey (int pitchClass, bool minor);

        /** Tonalidad de una grabación de voz (seguimiento del tono + Krumhansl). */
        static transcription::KeyEstimate detectKeyInAudio (const juce::AudioBuffer<float>& audio, double sampleRate, double& voicedSeconds);

    private:
        class StyleCard;
        class StyleGrid;

        void refresh();

        studio::StudioEngine& studio;
        int track;
        int style = 1;
        bool detecting = false;
        bool amountTouched = false;   // el usuario movió "cuánto se nota": manda sobre el preset
        std::unique_ptr<juce::XmlElement> previous;   // la pedalera de antes, para deshacer

        juce::Label title, step1, step2, step3, keyInfo, amountLow, amountHigh, voiceLabel, note;
        std::vector<std::unique_ptr<StyleCard>> cards;
        std::unique_ptr<StyleGrid> grid;
        juce::Viewport gridView;
        juce::ComboBox keyBox, voiceBox;
        juce::TextButton detectButton, applyButton, undoButton, closeButton;
        juce::Slider amountSlider;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoiceAssistant)
    };
}
