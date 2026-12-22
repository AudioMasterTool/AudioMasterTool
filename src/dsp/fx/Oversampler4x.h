#pragma once

#include <array>
#include <cstddef>

namespace amt::dsp::fx
{
    /**
        Sobremuestreo x4 con filtros FIR de fase lineal (sinc con ventana de Kaiser, unos 90 dB de
        rechazo), para que las saturaciones y los recortes no generen aliasing audible.

        El camino completo (subir y bajar) retrasa 'latency' muestras justas. Se usa con lo que la
        curva añade («residuo» = curva - entrada), no con la señal entera: el sonido limpio va por un
        retardo exacto y no pierde ni un agudo en los filtros.
    */
    class Oversampler4x
    {
    public:
        static constexpr int factor = 4;
        static constexpr int latency = 48;                       // muestras a la frecuencia normal (subir + bajar)
        static constexpr int taps = latency * factor + 1;

        /** Sube una muestra a cuatro. */
        void up (float x, std::array<float, factor>& out) noexcept;
        /** Baja cuatro muestras a una. */
        float down (const std::array<float, factor>& in) noexcept;
        void reset() noexcept;

    private:
        static const std::array<float, taps>& coefficients();
        const std::array<float, taps>& h = coefficients();

        static constexpr int upLength = latency + 1;             // muestras de entrada que ve el filtro de subida
        static constexpr int downLength = taps + factor - 1;     // y el de bajada (empieza en la primera de las cuatro)
        // Historiales dobles: la ventana siempre es un trozo seguido (sin módulos en el bucle)
        std::array<float, 2 * upLength> upHistory {};
        std::array<float, 2 * downLength> downHistory {};
        int upPos = 0, downPos = 0;
    };

    /** Retardo fijo que acompaña al sobremuestreo (la señal limpia espera a la procesada). */
    class DryDelay
    {
    public:
        float process (float x) noexcept
        {
            const float y = line[static_cast<std::size_t> (pos)];
            line[static_cast<std::size_t> (pos)] = x;
            pos = pos + 1 == Oversampler4x::latency ? 0 : pos + 1;
            return y;
        }
        void reset() noexcept { line.fill (0.0f); pos = 0; }

    private:
        std::array<float, Oversampler4x::latency> line {};
        int pos = 0;
    };
}
