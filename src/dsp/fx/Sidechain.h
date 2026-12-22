#pragma once

#include "dsp/fx/Effect.h"
#include "dsp/fx/MatchedFilters.h"

#include <array>
#include <atomic>

namespace amt::dsp::fx
{
    /**
        Compresor con sidechain: baja el volumen de lo que pasa por él siguiendo otra señal (la
        «clave»: el bombo, la voz...). Sin clave externa escucha su propia entrada.

        Detector: clave filtrada (paso altos y paso bajos de 12 dB/octava), pico con caída corta
        para que un bombo grave no haga vibrar la ganancia, codo suave de 6 dB y tope de reducción.
        Después, ataque, retención y suelta en dB.
    */
    class SidechainCompressor final : public Effect
    {
    public:
        // Índices de los parámetros (el orden del catálogo)
        enum Param { threshold, ratio, attack, hold, release, range, keyLowCut, keyHighCut, mix, listen, numParameters };

        SidechainCompressor();

        void prepare (double sampleRate, int maxBlockSize) override;
        void reset() noexcept override;
        void process (float* left, float* right, int numSamples) noexcept override;

        bool hasKeyInput() const noexcept override { return true; }
        void setKeyInput (const float* left, const float* right) noexcept override { keyLeft = left; keyRight = right; }

        /** Lo que está bajando ahora mismo (dB, 0 = nada), para el medidor. Cualquier hilo. */
        float currentReductionDb() const noexcept { return meter.load (std::memory_order_relaxed); }

        /** Reducción (dB) que pide un nivel de clave, con el codo suave y el tope. */
        static float reductionFor (float levelDb, float thresholdDb, float ratio, float rangeDb) noexcept;
        static constexpr float kneeDb = 6.0f;

    private:
        void updateKeyFilters() noexcept;

        double sampleRate = 48000.0;
        const float* keyLeft = nullptr;      // válidos solo durante el process() siguiente
        const float* keyRight = nullptr;

        BiquadCoeffs lowCut, highCut;
        bool lowCutOn = false, highCutOn = false;
        float designedLow = -1.0f, designedHigh = -1.0f;
        std::array<BiquadState, 2> lowCutState {}, highCutState {};

        float envelope = 0.0f;               // pico de la clave (lineal)
        float reduction = 0.0f;              // dB
        int holdLeft = 0;
        float mixNow = 1.0f, listenNow = 0.0f;
        bool first = true;
        std::atomic<float> meter { 0.0f };
    };
}
