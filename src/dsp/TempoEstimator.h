#pragma once

#include <cstddef>
#include <vector>

namespace amt::dsp
{
    /**
        Tempo de una grabación (constante) y dónde cae el primer pulso. C++ puro.

        1. Envolvente de inicios: flujo espectral de la magnitud logarítmica (ventana Hann
           de unos 46 ms, unas 100 tramas por segundo), menos su media local.
        2. Tempo: autocorrelación de la envolvente ponderada con una preferencia
           log-normal centrada en 120 BPM (una octava de desviación), como librosa;
           pico afinado con interpolación parabólica.
        3. Fase: la posición del peine de pulsos que más energía de inicios recoge.
    */
    struct TempoEstimate
    {
        double bpm = 0.0;            // 0 = no se ha podido estimar
        double firstBeat = 0.0;      // segundos (0 <= firstBeat < periodo)
        double confidence = 0.0;     // 0..1 (autocorrelación normalizada en el pico)
    };

    struct TempoOptions
    {
        double minBpm = 40.0;
        double maxBpm = 240.0;
        double centreBpm = 120.0;    // preferencia
        double octaveDeviation = 1.0;
    };

    /** Envolvente de inicios (una muestra por trama) y tramas por segundo. */
    std::vector<double> onsetEnvelope (const float* mono, std::size_t length, double sampleRate, double& framesPerSecond);

    TempoEstimate estimateTempo (const float* mono, std::size_t length, double sampleRate, const TempoOptions& options = {});

    /**
        Los tempos que mejor encajan, de más a menos probable (la octava es ambigua: 71 y 142 pueden ser los dos).
        'confidence' es cuánto se repite el ritmo a ese intervalo (0..1); firstBeat no se calcula.
    */
    std::vector<TempoEstimate> tempoCandidates (const std::vector<double>& envelope, double framesPerSecond, int count, const TempoOptions& options = {});

    /**
        Afina un tempo conocido con centésimas: busca la repetición a 2, 4, 8... 64 pulsos, donde un error de una
        trama pesa cada vez menos. Si el ritmo no se repite tan lejos, se queda con lo afinado hasta ahí.
    */
    double refineTempo (const std::vector<double>& envelope, double framesPerSecond, double bpm);

    /** Lo mismo a partir de una envolvente ya calculada. */
    TempoEstimate estimateTempoFromEnvelope (const std::vector<double>& envelope, double framesPerSecond, const TempoOptions& options = {});
}
