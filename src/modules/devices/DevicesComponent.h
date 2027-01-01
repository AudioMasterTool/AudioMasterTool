#pragma once

#include "core/AudioEngine.h"
#include "i18n/I18n.h"
#include "core/DeviceHub.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Instrumentos y controladores conectados al PC:
        - Teclados y controladores MIDI (USB, Bluetooth, DIN por interfaz) con su actividad.
        - Entradas de la interfaz de audio (guitarras, bajos, micrófonos por jack o XLR)
          con un medidor por entrada para ver dónde está enchufado cada instrumento.
    */
    class DevicesComponent final : public juce::Component,
                                   private juce::ChangeListener,
                                   private juce::Timer
    {
    public:
        DevicesComponent (AudioEngine& engine, DeviceHub& hub, std::function<void()> openAudioSettings);
        ~DevicesComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void visibilityChanged() override;

    private:
        /** Fila de un dispositivo MIDI de entrada. */
        class MidiRow final : public juce::Component
        {
        public:
            MidiRow (DeviceHub& hub, const DeviceHub::MidiDevice& device);
            void update();
            void paint (juce::Graphics&) override;
            void resized() override;

            const juce::String identifier;

        private:
            DeviceHub& hub;
            juce::String name;
            juce::ToggleButton enabledToggle { juce::String::fromUTF8 (amt::i18n::tr ("Activo")) };
            juce::uint32 lastCount = 0;
            float flash = 0.0f;
            juce::String lastMessage;
        };

        /** Fila de una salida MIDI: si por ella va el reloj de la canción. */
        class OutputRow final : public juce::Component
        {
        public:
            OutputRow (DeviceHub& hub, const juce::MidiDeviceInfo& device, bool failed);
            void paint (juce::Graphics&) override;
            void resized() override;

        private:
            juce::MidiDeviceInfo device;
            bool failed;
            juce::ToggleButton clockToggle { juce::String::fromUTF8 (amt::i18n::tr ("Reloj MIDI")) };
        };

        /** Fila de una entrada de audio. */
        class InputRow final : public juce::Component
        {
        public:
            InputRow (int index, const juce::String& name);
            void setLevel (float peak);
            void paint (juce::Graphics&) override;

            const int index;

        private:
            juce::String name;
            float level = 0.0f;   // pico suavizado (lineal)
            float hold = 0.0f;    // brillo del piloto de señal
        };

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;
        void rebuild();
        void layoutRows();

        AudioEngine& engine;
        DeviceHub& hub;

        juce::Label midiHeader, audioHeader, midiHint, audioHint, interfaceLabel, interfaceDetail,
                    midiOutputsLabel, detectedLabel;
        juce::ToggleButton autoEnableToggle;
        ui::IconTextButton audioSettingsButton;

        juce::Component midiRowsHolder, inputRowsHolder, outputRowsHolder;
        juce::Viewport midiViewport, inputViewport, outputViewport;
        juce::Slider offsetSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::Label offsetLabel;
        std::vector<std::unique_ptr<OutputRow>> outputRows;
        juce::StringArray shownProblems;
        std::vector<std::unique_ptr<MidiRow>> midiRows;
        std::vector<std::unique_ptr<InputRow>> inputRows;

        juce::Rectangle<int> midiPlate, audioPlate;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DevicesComponent)
    };
}
