#include "dsp/fx/Oversampler4x.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amt::dsp::fx
{
    namespace
    {
        /** Función de Bessel modificada de orden 0 (para la ventana de Kaiser). */
        double bessel0 (double x) noexcept
        {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 60; ++k)
            {
                term *= (x * 0.5 / k) * (x * 0.5 / k);
                sum += term;
                if (term < 1.0e-14 * sum)
                    break;
            }
            return sum;
        }
    }

    const std::array<float, Oversampler4x::taps>& Oversampler4x::coefficients()
    {
        static const auto table = []
        {
            std::array<double, taps> h {};
            constexpr double beta = 9.0;
            constexpr int centre = (taps - 1) / 2;
            double sum = 0.0;
            for (int i = 0; i < taps; ++i)
            {
                const double t = static_cast<double> (i - centre) / factor;      // en muestras de la frecuencia normal
                const double sinc = i == centre ? 1.0 : std::sin (std::numbers::pi * t) / (std::numbers::pi * t);
                const double r = static_cast<double> (i - centre) / centre;
                h[static_cast<std::size_t> (i)] = sinc * bessel0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel0 (beta);
                sum += h[static_cast<std::size_t> (i)];
            }
            std::array<float, taps> result {};
            for (int i = 0; i < taps; ++i)
                result[static_cast<std::size_t> (i)] = static_cast<float> (h[static_cast<std::size_t> (i)] / sum);   // ganancia 1 en continua
            return result;
        }();
        return table;
    }

    void Oversampler4x::reset() noexcept
    {
        upHistory.fill (0.0f);
        downHistory.fill (0.0f);
        upPos = downPos = 0;
    }

    void Oversampler4x::up (float x, std::array<float, factor>& out) noexcept
    {
        upPos = upPos == 0 ? upLength - 1 : upPos - 1;
        upHistory[static_cast<std::size_t> (upPos)] = upHistory[static_cast<std::size_t> (upPos + upLength)] = x;
        const float* recent = upHistory.data() + upPos;          // recent[0] es la muestra más nueva
        for (int phase = 0; phase < factor; ++phase)
        {
            float sum = 0.0f;
            for (int k = 0, i = phase; i < taps; ++k, i += factor)
                sum += h[static_cast<std::size_t> (i)] * recent[k];
            out[static_cast<std::size_t> (phase)] = sum * static_cast<float> (factor);
        }
    }

    float Oversampler4x::down (const std::array<float, factor>& in) noexcept
    {
        for (const float x : in)
        {
            downPos = downPos == 0 ? downLength - 1 : downPos - 1;
            downHistory[static_cast<std::size_t> (downPos)] = downHistory[static_cast<std::size_t> (downPos + downLength)] = x;
        }
        // La salida corresponde a la primera de las cuatro: así subir y bajar suman 'latency' justas
        const float* recent = downHistory.data() + downPos + (factor - 1);
        float sum = 0.0f;
        for (int i = 0; i < taps; ++i)
            sum += h[static_cast<std::size_t> (i)] * recent[i];
        return sum;
    }
}
