#include "core/AudioEngine.h"

#include <algorithm>
#include <cmath>

namespace amt
{
    namespace
    {
        constexpr int scratchSize = 8192;
    }

    AudioEngine::AudioEngine()
        : monoScratch (static_cast<size_t> (scratchSize), 0.0f)
    {
    }

    AudioEngine::~AudioEngine()
    {
        deviceManager.removeAudioCallback (this);
        deviceManager.closeAudioDevice();
    }

    juce::String AudioEngine::initialise (const juce::XmlElement* savedState)
    {
        // Hasta 2 entradas (afinador / grabación) y 2 salidas estéreo.
        auto error = deviceManager.initialise (2, 2, savedState, true);

        // Si el estado guardado ya no es válido (dispositivo desconectado),
        // se vuelve a intentar con el dispositivo por defecto.
        if (error.isNotEmpty() && savedState != nullptr)
            error = deviceManager.initialise (2, 2, nullptr, true);

        deviceManager.addAudioCallback (this);
        return error;
    }

    std::unique_ptr<juce::XmlElement> AudioEngine::createStateXml() const
    {
        return deviceManager.createStateXml();
    }

    void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
    {
        const double sampleRate = device != nullptr ? device->getCurrentSampleRate() : 44100.0;
        metronome.prepare (sampleRate);
        inputTap.setSampleRate (sampleRate);
        inputPeak.store (0.0f);
    }

    void AudioEngine::audioDeviceStopped()
    {
        inputTap.setSampleRate (0.0);
    }

    void AudioEngine::audioDeviceError (const juce::String& errorMessage)
    {
        DBG ("Error del dispositivo de audio: " << errorMessage);
        juce::ignoreUnused (errorMessage);
    }

    void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* inputs,
                                                       int numInputs,
                                                       float* const* outputs,
                                                       int numOutputs,
                                                       int numSamples,
                                                       const juce::AudioIODeviceCallbackContext&)
    {
        const juce::ScopedNoDenormals noDenormals;

        for (int ch = 0; ch < numOutputs; ++ch)
            if (outputs[ch] != nullptr)
                juce::FloatVectorOperations::clear (outputs[ch], numSamples);

        if (numInputs > 0 && inputs != nullptr)
            processInput (inputs, numInputs, numSamples);

        metronome.process (outputs, numOutputs, numSamples);
    }

    void AudioEngine::processInput (const float* const* inputs, int numInputs, int numSamples) noexcept
    {
        float peak = 0.0f;
        int offset = 0;

        // Se procesa por trozos por si el dispositivo entrega bloques mayores
        // que el búfer reservado (no se reserva memoria en el hilo de audio).
        while (offset < numSamples)
        {
            const int chunk = std::min (scratchSize, numSamples - offset);
            float* mono = monoScratch.data();
            juce::FloatVectorOperations::clear (mono, chunk);

            int activeInputs = 0;
            for (int ch = 0; ch < numInputs; ++ch)
            {
                if (inputs[ch] == nullptr)
                    continue;
                juce::FloatVectorOperations::add (mono, inputs[ch] + offset, chunk);
                ++activeInputs;
            }

            if (activeInputs > 1)
                juce::FloatVectorOperations::multiply (mono, 1.0f / static_cast<float> (activeInputs), chunk);

            const auto range = juce::FloatVectorOperations::findMinAndMax (mono, chunk);
            peak = std::max ({ peak, std::abs (range.getStart()), std::abs (range.getEnd()) });

            inputTap.write (mono, chunk);
            offset += chunk;
        }

        // Máximo atómico: la interfaz lo lee y lo reinicia con consumeInputPeak().
        float previous = inputPeak.load();
        while (peak > previous && ! inputPeak.compare_exchange_weak (previous, peak))
        {
        }
    }
}
