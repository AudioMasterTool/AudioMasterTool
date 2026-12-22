#pragma once

#include "dsp/fx/Effect.h"
#include "dsp/fx/MatchedFilters.h"

#include <array>
#include <atomic>
#include <vector>

namespace amt::dsp::fx
{
    /**
        Herramientas de canal: ganancia, polaridad por lado, cambio de lados, anchura estéreo, graves
        en mono y retardo fino para alinear micrófonos. Con todo en su valor inicial no toca la señal.
        El retardo es del sonido (a propósito): no se declara como latencia.
    */
    class Utility final : public Effect
    {
    public:
        // Índices de los parámetros (el orden del catálogo)
        enum Param { gain, delay, width, monoBelow, invertLeft, invertRight, swapSides, numParameters };

        static constexpr double maxDelayMs = 100.0;

        Utility();

        void prepare (double sampleRate, int maxBlockSize) override;
        void reset() noexcept override;
        void process (float* left, float* right, int numSamples) noexcept override;

        /**
            Correlación entre los lados de lo que sale (media de unos 300 ms): 1 = mono, 0 = muy abierto,
            por debajo de 0 se cancela al pasarlo a mono. En silencio devuelve 'silentCorrelation'.
        */
        float currentCorrelation() const noexcept { return correlation.load (std::memory_order_relaxed); }
        static constexpr float silentCorrelation = 2.0f;

    private:
        double sampleRate = 48000.0;
        bool first = true;
        float smoothing = 0.01f;
        // Matriz de 2x2 (polaridad, lados y ganancia) y anchura, suavizadas: ningún cambio chasquea
        std::array<float, 4> matrix { 1.0f, 0.0f, 0.0f, 1.0f };
        float widthNow = 1.0f;

        // Graves en mono: paso altos en la señal lateral
        BiquadCoeffs sideFilter;
        BiquadState sideState;
        float designedMono = -1.0f, sideMix = 0.0f;

        std::array<std::vector<float>, 2> line;
        int writePos = 0;
        int tapNow = 0, tapBefore = 0;
        int fadeLeft = 0, fadeLength = 1;

        double levelCoeff = 0.0, sumLeft = 0.0, sumRight = 0.0, sumCross = 0.0;
        std::atomic<float> correlation { silentCorrelation };
    };
}
