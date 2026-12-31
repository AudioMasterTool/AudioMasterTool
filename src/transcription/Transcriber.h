#pragma once

#include "dsp/TempoEstimator.h"
#include "transcription/BeatModel.h"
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

    /**
        Ejecuta Beat This (modelos/beat-this.onnx, junto al programa) en el procesador: pulsos y
        primeros tiempos de compás. Unos segundos por canción.
    */
    class BeatTracker
    {
    public:
        BeatTracker();
        ~BeatTracker();

        /** Dónde está el modelo: junto al programa o, para desarrollo, AMT_BEAT_MODEL. */
        static juce::File modelFile();
        /** Carga el modelo. Devuelve el error o vacío. */
        juce::String load();
        /** Rejilla con su compás (bpm = 0 si no hay pulso claro). mono: 22 050 Hz. */
        juce::String run (const std::vector<float>& mono22k, MeterGrid& out, const std::function<bool (double)>& keepGoing);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        JUCE_DECLARE_NON_COPYABLE (BeatTracker)
    };

    /** Tempo, pulsos y compás de una grabación. */
    struct Rhythm
    {
        dsp::TempoEstimate tempo;        // firstBeat: primer tiempo del primer compás (si se conoce el compás)
        std::vector<double> beats;       // pulsos detectados (segundos); vacío si no hay tempo
        int beatsPerBar = 0;             // pulsos por compás; 0 = no se sabe
        double meterConfidence = 0.0;    // 0..1
    };

    /** Compás y primer tiempo de los que fiarse sin comprobarlos. */
    inline bool isMeterReliable (const Rhythm& r) noexcept { return r.beatsPerBar > 0 && r.meterConfidence >= 0.9; }

    /** Todo lo que sale de analizar una grabación (lo que el panel necesita para decodificar). */
    struct Analysis
    {
        juce::String name;               // nombre de la grabación
        Activations activations;
        Rhythm rhythm;
        double seconds = 0.0;            // duración
    };

    /** Una pista ya analizada (para transcribir varias a la vez). */
    struct SourceAnalysis
    {
        juce::String name;               // "Bajo", "Voz"...
        Instrument instrument = Instrument::piano;
        bool drums = false;
        Activations activations;         // si no es batería
        DrumActivations drumActivations; // si es batería
    };

    /** Varias pistas de la misma canción (las del separador) con un tempo común. */
    struct MultiAnalysis
    {
        juce::String name;               // nombre de la canción
        std::vector<SourceAnalysis> sources;
        Rhythm rhythm;                   // de la mezcla de todas
        double seconds = 0.0;
    };

    /**
        Ritmo de la entrada del modelo (mono a sampleRate): con Beat This y, si no está o no
        encuentra un pulso claro, con el detector clásico (que no da el compás).
    */
    Rhythm detectRhythm (const std::vector<float>& mono, const std::function<bool (double)>& keepGoing = {});

    /** Analiza una grabación ya cargada (tempo + modelo). */
    juce::String analyse (const juce::AudioBuffer<float>& audio, double rate, Transcriber& transcriber, Analysis& out,
                          const std::function<bool (double)>& keepGoing);
}
