#pragma once

#include "dsp/TempoEstimator.h"
#include "transcription/Transcription.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <functional>
#include <memory>

namespace amt::transcription
{
    /** Mezcla a mono y pasa a 22 050 Hz (lo que espera Basic Pitch). */
    std::vector<float> toModelInput (const juce::AudioBuffer<float>& audio, double rate);

    /**
        Ejecuta Basic Pitch (incluido en el programa) con ONNX Runtime en el procesador.
        El modelo es pequeño (230 KB): una canción de 3 minutos tarda unos segundos.
    */
    class Transcriber
    {
    public:
        Transcriber();
        ~Transcriber();

        /** Carga el modelo. Devuelve el error o vacío. */
        juce::String load();
        bool isLoaded() const noexcept;

        /**
            Pasa el audio (mono, 22 050 Hz) por el modelo. keepGoing (0..1) devuelve false
            para cancelar. Devuelve el error o vacío.
        */
        juce::String run (const std::vector<float>& mono22k, Activations& out, const std::function<bool (double)>& keepGoing);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        JUCE_DECLARE_NON_COPYABLE (Transcriber)
    };

    /** Todo lo que sale de analizar una grabación (lo que el panel necesita para decodificar). */
    struct Analysis
    {
        juce::String name;               // nombre de la grabación
        Activations activations;
        dsp::TempoEstimate tempo;
        double seconds = 0.0;            // duración
    };

    /** Analiza una grabación ya cargada (tempo + modelo). */
    juce::String analyse (const juce::AudioBuffer<float>& audio, double rate, Transcriber& transcriber, Analysis& out,
                          const std::function<bool (double)>& keepGoing);
}
