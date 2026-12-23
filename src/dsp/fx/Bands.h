#pragma once

#include "dsp/fx/Effect.h"
#include "dsp/fx/MatchedFilters.h"

#include <array>

namespace amt::dsp::fx
{
    /** Cruce Linkwitz-Riley de 4.º orden (24 dB/oct): grave y agudo suman plano (un paso todo). */
    struct Crossover
    {
        struct Channel { std::array<BiquadState, 2> low {}, high {}; };
        BiquadCoeffs low, high;
        std::array<Channel, 2> state {};
        double designed = -1.0;

        void design (double sampleRate, double frequency) noexcept;
        void split (std::size_t channel, double x, double& lowOut, double& highOut) noexcept;
        void reset() noexcept { state = {}; }
    };

    /**
        Compresor de tres bandas con cruces Linkwitz-Riley: con las tres en reposo la suma es plana. El detector de cada
        banda va enlazado en estéreo, con codo de 6 dB.
    */
    class MultibandCompressor final : public Effect
    {
    public:
        enum Param { lowFreq, highFreq, lowThreshold, lowRatio, lowGain, midThreshold, midRatio, midGain, highThreshold, highRatio, highGain,
                     attack, release, mix, output, numParameters };
        MultibandCompressor();
        void prepare (double sampleRate, int maxBlockSize) override;
        void reset() noexcept override;
        void process (float* left, float* right, int numSamples) noexcept override;

    private:
        double sampleRate = 48000.0;
        Crossover lower, upper, align;            // 'align' retrasa la fase del grave lo mismo que el cruce agudo
        std::array<float, 3> reduction {};        // dB
    };

    /**
        EQ dinámico: dos campanas que solo actúan cuando su zona pasa del umbral. Con «Cambio» negativo bajan (una
        resonancia, una voz que pincha en las notas fuertes); con positivo, realzan los golpes.
    */
    class DynamicEq final : public Effect
    {
    public:
        enum Param { aFreq, aQ, aThreshold, aRange, bFreq, bQ, bThreshold, bRange, attack, release, output, numParameters };
        DynamicEq();
        void prepare (double sampleRate, int maxBlockSize) override;
        void reset() noexcept override;
        void process (float* left, float* right, int numSamples) noexcept override;

    private:
        struct Band
        {
            std::array<BiquadState, 2> listen {}, bell {};
            float envelope = 0.0f, amount = 0.0f;       // nivel (lineal) y cuánto actúa (0..1)
        };
        double sampleRate = 48000.0;
        std::array<Band, 2> bands {};
    };

    /** EQ con el centro (lo igual en los dos lados) y los lados (lo distinto) por separado. En mono solo queda el centro. */
    class MidSideEq final : public Effect
    {
    public:
        enum Param { midLowFreq, midLowGain, midFreq, midGain, midQ, midHighFreq, midHighGain,
                     sideLowCut, sideFreq, sideGain, sideQ, sideHighFreq, sideHighGain, sideLevel, output, numParameters };
        MidSideEq();
        void prepare (double sampleRate, int maxBlockSize) override;
        void reset() noexcept override;
        void process (float* left, float* right, int numSamples) noexcept override;

    private:
        void design() noexcept;
        double sampleRate = 48000.0;
        std::array<float, numParameters> designed {};
        bool fresh = true;
        std::array<BiquadCoeffs, 7> filters {};         // tres del centro y cuatro de los lados
        std::array<BiquadState, 7> states {};
        std::array<bool, 7> active {};
        float sideGainNow = 1.0f, outputNow = 1.0f;
    };
}
