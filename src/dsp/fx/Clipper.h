#pragma once

#include "dsp/fx/Effect.h"
#include "dsp/fx/Oversampler4x.h"

#include <array>
#include <atomic>

namespace amt::dsp::fx
{
    /**
        Recortador de picos: corta lo que pasa del techo en vez de bajar el volumen, como hace un
        limitador. Un golpe de caja pierde la punta y no se nota ningún bombeo.

        El recorte se calcula con sobremuestreo x4 y solo toca lo que pasa del codo: lo demás sale
        exacto. Al volver a la frecuencia normal, los filtros pueden pasarse un poco del techo: esos
        restos se bajan con una ganancia suave y anticipada (cortarlos otra vez plegaría armónicos).
        Ninguna muestra supera el techo.
    */
    class Clipper final : public Effect
    {
    public:
        // Índices de los parámetros (el orden del catálogo)
        enum Param { input, ceiling, hardness, numParameters };

        Clipper();

        void prepare (double sampleRate, int maxBlockSize) override;
        void reset() noexcept override;
        void process (float* left, float* right, int numSamples) noexcept override;
        int latencySamples() const noexcept override { return Oversampler4x::latency + window - 1; }

        /** Lo más que ha recortado (dB, positivo) desde la última lectura. Cualquier hilo. */
        float consumeReductionDb() const noexcept { return reduction.exchange (0.0f, std::memory_order_relaxed); }

        /** Curva: recta hasta el codo (dureza x techo) y desde ahí se dobla hasta el techo. */
        static float clip (float x, float top, float knee) noexcept;

    private:
        static constexpr int window = 17;
        static const std::array<float, window>& weights() noexcept;

        struct Channel
        {
            Oversampler4x oversampler;
            DryDelay dry;
            // Restos por encima del techo: mínimo de la ganancia en una ventana y media con otra igual
            std::array<float, window> signal {}, needed {}, lowest {};
            int pos = 0, idle = 2 * window;                       // muestras seguidas sin nada que bajar
            float keepUnder (float x, float top) noexcept;
        };

        double sampleRate = 48000.0;
        bool first = true;
        float smoothing = 0.001f;
        float gainNow = 1.0f, topNow = 1.0f, hardNow = 1.0f;
        std::array<Channel, 2> channels {};
        mutable std::atomic<float> reduction { 0.0f };
    };
}
