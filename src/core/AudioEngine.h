#pragma once

#include "core/InputTap.h"
#include "dsp/MetronomeEngine.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <atomic>
#include <memory>
#include <vector>

namespace amt
{
    /**
        Motor de audio central. Es el único AudioIODeviceCallback de la
        aplicación: cada módulo aporta su parte al callback desde aquí.
    */
    class AudioEngine final : private juce::AudioIODeviceCallback
    {
    public:
        AudioEngine();
        ~AudioEngine() override;

        /**
            Abre el dispositivo de audio. Usa el estado guardado si existe.
            @returns Mensaje de error vacío si todo ha ido bien.
        */
        juce::String initialise (const juce::XmlElement* savedState);

        /** Estado del dispositivo para guardarlo en los ajustes (puede ser nullptr). */
        std::unique_ptr<juce::XmlElement> createStateXml() const;

        juce::AudioDeviceManager& getDeviceManager() noexcept { return deviceManager; }
        dsp::MetronomeEngine&     getMetronome() noexcept     { return metronome; }
        InputTap&                 getInputTap() noexcept      { return inputTap; }

        /** Pico de entrada desde la última llamada (0..1). Hilo de interfaz. */
        float consumeInputPeak() noexcept { return inputPeak.exchange (0.0f); }

    private:
        void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                               int numInputChannels,
                                               float* const* outputChannelData,
                                               int numOutputChannels,
                                               int numSamples,
                                               const juce::AudioIODeviceCallbackContext& context) override;
        void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
        void audioDeviceStopped() override;
        void audioDeviceError (const juce::String& errorMessage) override;

        void processInput (const float* const* inputs, int numInputs, int numSamples) noexcept;

        juce::AudioDeviceManager deviceManager;
        dsp::MetronomeEngine     metronome;
        InputTap                 inputTap;

        std::vector<float>  monoScratch;  // reservado en audioDeviceAboutToStart
        std::atomic<float>  inputPeak { 0.0f };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
    };
}
