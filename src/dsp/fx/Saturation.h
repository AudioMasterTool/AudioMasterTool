#pragma once

#include "dsp/fx/Effect.h"
#include "dsp/fx/MatchedFilters.h"
#include "dsp/fx/Oversampler4x.h"

#include <array>

namespace amt::dsp::fx
{
    /**
        Saturación para mezclar (batería, bajo, voces, mezcla entera): añade armónicos sin quitar
        graves ni agudos, al revés que los pedales de guitarra.

        Lo que añade la curva (curva - entrada) se calcula con sobremuestreo x4 y se suma a la señal
        limpia, retrasada lo mismo. Por eso con cantidad 0 sale exactamente lo que entra, y lo que
        queda por debajo de «Respetar hasta» pasa intacto: la curva solo recibe lo de arriba.
    */
    class Saturation final : public Effect
    {
    public:
        // Índices de los parámetros (el orden del catálogo)
        enum Param { amount, character, keepBelow, mix, output, autoGain, numParameters };

        Saturation();

        void prepare (double sampleRate, int maxBlockSize) override;
        void reset() noexcept override;
        void process (float* left, float* right, int numSamples) noexcept override;
        int latencySamples() const noexcept override { return Oversampler4x::latency; }

        /** Curva (ganancia 1 en señales pequeñas): 0 cinta, 1 válvula, 2 transistor. */
        static float shape (int character, float x) noexcept;

    private:
        struct Channel
        {
            Oversampler4x oversampler;
            DryDelay dry;
            BiquadState lowCut;
            float dcIn = 0.0f, dcOut = 0.0f;
        };

        double sampleRate = 48000.0;
        bool first = true;
        float smoothing = 0.001f, dcCoeff = 0.999f;
        double levelCoeff = 0.0;
        float drive = 0.0f, mixNow = 1.0f, gainNow = 1.0f, filterMix = 0.0f, autoMix = 1.0f;
        int characterNow = 0, characterBefore = 0;
        int fadeLeft = 0, fadeLength = 1;
        float designedHz = -1.0f;
        BiquadCoeffs lowCutFilter;
        std::array<Channel, 2> channels {};
        // Potencia media de lo que entra y de lo que sale de la curva, para igualar el volumen
        double powerIn = 0.0, powerOut = 0.0;
    };
}
