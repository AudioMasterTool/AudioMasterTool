#include "dsp/Resampler.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amt::dsp
{
    namespace
    {
        constexpr double kaiserBeta = 10.0;
        constexpr double passFraction = 0.9;       // borde de la banda plana (fracción de la mitad de la frecuencia baja)

        /** Bessel modificada de primera especie, orden 0 (serie). */
        double besselI0 (double x) noexcept
        {
            double sum = 1.0, term = 1.0;
            const double q = x * x / 4.0;
            for (int k = 1; k < 200; ++k)
            {
                term *= q / (static_cast<double> (k) * static_cast<double> (k));
                sum += term;
                if (term < sum * 1.0e-17)
                    break;
            }
            return sum;
        }
    }

    Resampler::Resampler (double fromRate, double toRate)
    {
        if (! (fromRate > 0.0) || ! (toRate > 0.0) || std::abs (fromRate - toRate) < 1.0e-9)
            return;

        identity = false;
        step = fromRate / toRate;
        // Corte en el centro de la banda de transición: plano hasta el 90 % de la mitad de la
        // frecuencia más baja y rechazado desde el 110 %, que al plegarse queda por encima del 90 %.
        const double band = 0.5 * (passFraction + 1.0);   // 0,95
        scale = std::min (1.0, toRate / fromRate) * band;
        halfWidth = static_cast<double> (zeroCrossings) / scale;

        table.resize (static_cast<std::size_t> (zeroCrossings * resolution + 2));
        const double norm = besselI0 (kaiserBeta);
        for (std::size_t i = 0; i < table.size(); ++i)
        {
            const double x = static_cast<double> (i) / resolution;          // en pasos del filtro
            const double r = x / zeroCrossings;
            const double window = r >= 1.0 ? 0.0 : besselI0 (kaiserBeta * std::sqrt (1.0 - r * r)) / norm;
            const double sinc = x == 0.0 ? 1.0 : std::sin (std::numbers::pi * x) / (std::numbers::pi * x);
            table[i] = static_cast<float> (sinc * window);
        }
    }

    std::int64_t Resampler::outputLength (std::int64_t inputLength) const noexcept
    {
        if (identity)
            return inputLength;
        return std::max<std::int64_t> (0, static_cast<std::int64_t> (std::llround (static_cast<double> (inputLength) / step)));
    }

    float Resampler::kernel (double x) const noexcept
    {
        x = std::abs (x) * resolution;
        const auto i = static_cast<std::size_t> (x);
        if (i + 1 >= table.size())
            return 0.0f;
        const auto frac = static_cast<float> (x - static_cast<double> (i));
        return table[i] + (table[i + 1] - table[i]) * frac;
    }

    void Resampler::process (const float* in, std::int64_t inLength, float* out, std::int64_t outLength) const noexcept
    {
        if (identity)
        {
            for (std::int64_t k = 0; k < outLength; ++k)
                out[k] = k < inLength ? in[k] : 0.0f;
            return;
        }

        for (std::int64_t k = 0; k < outLength; ++k)
        {
            const double pos = static_cast<double> (k) * step;
            const auto first = std::max<std::int64_t> (0, static_cast<std::int64_t> (std::ceil (pos - halfWidth)));
            const auto last = std::min<std::int64_t> (inLength - 1, static_cast<std::int64_t> (std::floor (pos + halfWidth)));
            double sum = 0.0;
            for (auto i = first; i <= last; ++i)
                sum += static_cast<double> (in[i]) * static_cast<double> (kernel ((pos - static_cast<double> (i)) * scale));
            out[k] = static_cast<float> (sum * scale);
        }
    }

    std::vector<float> Resampler::process (const float* in, std::int64_t inLength) const
    {
        std::vector<float> out (static_cast<std::size_t> (outputLength (inLength)));
        process (in, inLength, out.data(), static_cast<std::int64_t> (out.size()));
        return out;
    }
}
