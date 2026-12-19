#pragma once

#include "dsp/PitchDetector.h"
#include "dsp/fx/Filters.h"

#include <array>
#include <cstdint>
#include <vector>

namespace amt::dsp
{
    // --- Escalas -----------------------------------------------------------------------------
    enum class ScaleType { chromatic, major, naturalMinor, harmonicMinor, majorPentatonic, minorPentatonic, blues };
    constexpr int numScaleTypes = 7;
    /** Nombre en español (UTF-8). */
    const char* scaleTypeName (ScaleType scale) noexcept;

    using PitchClassSet = std::array<bool, 12>;
    /** Clases de nota (0 = Do) de la escala con tónica 'key'. */
    PitchClassSet scalePitchClasses (int key, ScaleType scale) noexcept;

    /**
        Nota MIDI de la escala más cercana a 'midi'. Con histéresis: si 'previous' (o -1) sigue
        estando a menos de 'hysteresis' semitonos de ser la más cercana, se mantiene (evita que
        una nota afinada justo entre dos salte de una a otra).
    */
    int nearestScaleNote (double midi, const PitchClassSet& allowed, int previous, double hysteresis) noexcept;

    /** Sube (steps > 0) o baja grados dentro de la escala a partir de 'note'. */
    int moveInScale (int note, int steps, const PitchClassSet& allowed) noexcept;

    enum class VoiceType { low, medium, high };
    double voiceMinHz (VoiceType voice) noexcept;
    double voiceMaxHz (VoiceType voice) noexcept;

    /**
        Corrector de tono en tiempo real para una voz (o un instrumento monofónico). C++ puro.

        - Detección: YIN sobre la señal filtrada y submuestreada a unos 11 kHz, cada ~2,7 ms.
        - Corrección: la nota de la escala más cercana; la diferencia con lo cantado se suaviza
          con la velocidad elegida (0 = salto instantáneo, el efecto "Cher"; más lento deja pasar
          el vibrato y las inflexiones). Intensidad, transposición y armonía se suman encima.
        - Cambio de tono: PSOLA (granos de dos periodos sincronizados con el tono), que mantiene
          el timbre; el formante se mueve aparte remuestreando cada grano.

        Retardo fijo de unos 2,5-3 periodos de la nota más grave del tipo de voz (latencySamples):
        el estudio lo compensa al reproducir. process() no reserva memoria ni bloquea.
    */
    class PitchCorrector
    {
    public:
        struct Settings
        {
            int key = 0;                                  // 0 = Do ... 11 = Si
            ScaleType scale = ScaleType::chromatic;
            double speedMs = 50.0;                        // 0 = instantáneo
            double amount = 1.0;                          // 0..1 de la corrección
            double transpose = 0.0;                       // semitonos (-12..12)
            double formant = 0.0;                         // semitonos (-6..6)
            int harmonySteps = 0;                         // grados de la escala (0 = la propia voz)
            int harmonySemitones = 0;                     // intervalo fijo si harmonySteps == 0
            VoiceType voice = VoiceType::medium;
        };

        void prepare (double sampleRate, int maxBlockSize);
        void reset() noexcept;

        /** Hilo de audio, antes de process(). Cambiar el tipo de voz cambia el retardo. */
        void setSettings (const Settings& s) noexcept;

        /**
            Procesa (in y out pueden ser el mismo búfer). Si dryDelayed no es nulo, recibe la
            entrada retrasada lo mismo que la salida (para mezclar sin desfase).
        */
        void process (const float* in, float* out, int numSamples, float* dryDelayed = nullptr) noexcept;

        int latencySamples() const noexcept { return latency; }
        static int latencyFor (double sampleRate, VoiceType voice) noexcept;

        /** Último tono detectado y el que se aplica (Hz, 0 = sin tono). Para la interfaz y las pruebas. */
        double detectedHz() const noexcept { return lastDetected; }
        double outputHz() const noexcept { return lastOutput; }

    private:
        struct Estimate
        {
            std::int64_t time = 0;        // muestra (de entrada) a la que corresponde
            double period = 0.0;          // muestras
            double ratio = 1.0;           // tono de salida / tono de entrada
            bool voiced = false;
        };

        void analyse() noexcept;
        /** Tono interpolado entre las dos estimaciones que rodean 'time'. */
        Estimate estimateAt (double time) const noexcept;
        PitchDetector& currentDetector() noexcept { return detectors[static_cast<size_t> (settings.voice)]; }
        void placeGrains() noexcept;
        float inputAt (double position) const noexcept;
        /** Periodo real de la entrada a partir de una marca (correlación cerca de la estimación); 0 si no se puede medir. */
        double measurePeriod (double mark, double estimate) const noexcept;

        double sampleRate = 0.0;
        int decimation = 1;
        int hop = 128;
        int latency = 0;
        double maxPeriod = 0.0;

        Settings settings;
        PitchClassSet allowed {};

        // Entrada (anillo) y salida con sus pesos (anillo)
        std::vector<float> input, output, weights;
        std::int64_t mask = 0;
        std::int64_t written = 0;         // muestras de entrada recibidas

        // Detección
        fx::Biquad antiAlias1, antiAlias2;
        std::array<PitchDetector, 3> detectors;   // uno por tipo de voz (ventanas más cortas para voces agudas)
        std::vector<float> decimated, window;
        std::int64_t decimatedWritten = 0;
        int sinceAnalysis = 0;
        int phase = 0;
        std::array<Estimate, 64> estimates {};
        int estimateCount = 0, estimateHead = 0;
        int previousNote = -1;
        double correction = 0.0;          // semitonos, suavizada
        bool wasVoiced = false;

        // Síntesis
        double nextSynthesis = 0.0;       // tiempo de salida del próximo grano
        double analysisMark = 0.0;
        double markPeriod = 0.0;          // distancia medida de analysisMark a la marca siguiente
        bool marksStarted = false;

        double lastDetected = 0.0, lastOutput = 0.0;
    };
}
