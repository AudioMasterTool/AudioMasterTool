#pragma once

#include "dsp/fx/Effect.h"
#include "dsp/fx/MatchedFilters.h"

#include <array>
#include <atomic>
#include <memory>

namespace amt::dsp::fx
{
    /**
        Ecualizador paramétrico de estudio: paso altos y paso bajos (12, 24 o 48 dB/octava,
        Butterworth), estantes de graves y agudos y cuatro campanas con frecuencia, ganancia y Q.

        - Respuesta como la analógica hasta arriba (filtros ajustados de Vicanek).
        - Los mandos se suavizan (unos 20 ms): moverlos sonando no hace ruido de «cremallera».
        - Guarda lo que sale para el analizador de espectro de la interfaz (sin bloqueos).
    */
    class ParametricEq final : public Effect
    {
    public:
        // Índices de los parámetros (el orden del catálogo)
        enum Param
        {
            hpSlope, hpFreq,
            lowFreq, lowGain,
            b1Freq, b1Gain, b1Q,
            b2Freq, b2Gain, b2Q,
            b3Freq, b3Gain, b3Q,
            b4Freq, b4Gain, b4Q,
            highFreq, highGain,
            lpSlope, lpFreq,
            output,
            numParameters
        };

        static constexpr int numBands = 8;         // paso altos, graves, 4 campanas, agudos, paso bajos
        static constexpr int maxSections = 4;      // 48 dB/octava = 4 biquads

        ParametricEq();

        void prepare (double sampleRate, int maxBlockSize) override;
        void reset() noexcept override;
        void process (float* left, float* right, int numSamples) noexcept override;

        /** Respuesta total (dB) a la frecuencia 'hz' con unos valores de los parámetros (para dibujar la curva). */
        static double responseDb (const std::array<float, numParameters>& values, double sampleRate, double hz) noexcept;
        /** Lo mismo para muchas frecuencias a la vez (los filtros se calculan una sola vez). */
        static void responseDb (const std::array<float, numParameters>& values, double sampleRate,
                                const double* hz, double* resultDb, int count) noexcept;
        std::array<float, numParameters> currentValues() const noexcept;
        double getSampleRate() const noexcept { return sampleRate; }

        // --- Analizador (cualquier hilo lee; solo el de audio escribe) -------------------------
        static constexpr int analyserSize = 8192;
        /** Copia las últimas 'count' muestras (mono, tras el ecualizador) en dest; devuelve las copiadas. */
        int readAnalyser (float* dest, int count) const noexcept;

    private:
        struct Band
        {
            EqShape shape = EqShape::bell;
            int sections = 1;
            std::array<BiquadCoeffs, maxSections> coeffs {};
            std::array<std::array<BiquadState, maxSections>, 2> state {};
            bool active = false;
        };

        /** Filtro de paso que se apaga mientras entra el de la pendiente nueva. */
        struct SlopeFade
        {
            Band old;
            int left = 0;       // muestras que faltan
        };

        void updateFilters() noexcept;
        static void designBand (Band& band, const std::array<float, numParameters>& v, int index, double sampleRate) noexcept;

        double sampleRate = 48000.0;
        std::array<float, numParameters> smoothed {};
        std::array<float, numParameters> designed {};
        bool first = true;
        float smoothing = 0.1f;
        std::array<Band, numBands> bands {};
        std::array<SlopeFade, 2> slopeFades {}; // paso altos y paso bajos
        int fadeLength = 480;
        float outputGain = 1.0f;

        std::unique_ptr<std::atomic<float>[]> analyser { new std::atomic<float>[analyserSize] {} };
        std::atomic<int> analyserWrite { 0 };
    };
}
