#pragma once

#include <cstddef>
#include <functional>
#include <vector>

namespace amt::transcription
{
    /**
        Pulsos y primeros tiempos de compás con el modelo Beat This (Foscarin, Schlüter y
        Widmer, ISMIR 2024; código y pesos MIT, JKU Linz). C++ puro: el espectrograma de
        entrada, los trozos, la selección de picos (portados de beat_this/preprocessing.py,
        inference.py y model/postprocessor.py, commit b95c8ab0) y, propio, el paso de esos
        picos a una rejilla continua con su compás. El modelo lo ejecuta BeatTracker
        (Transcriber.h).
    */
    namespace beatmodel
    {
        constexpr int sampleRate = 22050;
        constexpr int fftSize = 1024;
        constexpr int hop = 441;                  // 50 tramas por segundo
        constexpr double framesPerSecond = 50.0;
        constexpr int bands = 128;
        constexpr int chunkFrames = 1500;         // 30 s
        constexpr int borderFrames = 6;           // tramas que se tiran en cada borde de un trozo

        /** Espectrograma mel logarítmico (tramas × 128). Vacío si hay menos audio que una ventana. */
        std::vector<float> spectrogram (const float* mono, std::size_t length);

        /** Salida del modelo por trama (logits: > 0 es más probable que sí). */
        struct Activations
        {
            std::vector<float> beat, downbeat;
        };

        /** Ejecuta el modelo con un trozo (frames × 128) y rellena las dos salidas (frames). */
        using RunChunk = std::function<bool (const std::vector<float>& input, int frames, std::vector<float>& beat, std::vector<float>& downbeat)>;
        /** Trocea, ejecuta y une. Falso si RunChunk falla o se cancela. */
        bool predict (const std::vector<float>& spectrogram, const RunChunk& run, Activations& out);

        struct Peaks
        {
            std::vector<double> beats, downbeats;   // segundos; cada primer tiempo es también un pulso
        };
        Peaks pickPeaks (const Activations& activations);
    }

    /** Rejilla de pulsos con su compás. */
    struct MeterGrid
    {
        double bpm = 0.0;                 // 0 = sin pulso claro
        double confidence = 0.0;          // 0..1: cuántos pulsos detectados encajan en la rejilla
        std::vector<double> beats;        // segundos, cubriendo toda la grabación
        int beatsPerBar = 0;              // 0 = no se sabe
        double meterConfidence = 0.0;     // 0..1: acuerdo de los primeros tiempos con ese compás
        double firstDownbeat = 0.0;       // primer principio de compás dentro de la grabación (segundos)
    };

    /**
        De los picos del modelo a una rejilla sin huecos: rellena los pulsos que faltan, quita los
        que sobran, suaviza el redondeo a 20 ms, la alarga hasta los extremos y busca el compás (2 a 7
        pulsos) y la fase que mejor explican los primeros tiempos. Un compás de dos pulsos por debajo
        de 80 se da como 4/4 al doble de tempo. Con menos de 8 pulsos, vacía.
    */
    MeterGrid buildMeterGrid (const beatmodel::Peaks& peaks, double durationSeconds);
}
