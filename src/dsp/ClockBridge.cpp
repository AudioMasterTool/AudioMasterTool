#include "dsp/ClockBridge.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp
{
    namespace
    {
        constexpr double maxCorrection = 0.004;        // 0,4 %: unos 7 cents, y solo mientras dura el ajuste

        float hermite (float a, float b, float c, float d, float t) noexcept
        {
            const float m0 = 0.5f * (c - a), m1 = 0.5f * (d - b), t2 = t * t, t3 = t2 * t;
            return (2.0f * t3 - 3.0f * t2 + 1.0f) * b + (t3 - 2.0f * t2 + t) * m0 + (3.0f * t2 - 2.0f * t3) * c + (t3 - t2) * m1;
        }
    }

    ClockBridge::ClockBridge()
    {
        for (auto& d : data)
            d.assign (capacity, 0.0f);
    }

    void ClockBridge::setTarget (int samples) noexcept
    {
        target.store (std::clamp (samples, 64, static_cast<int> (capacity / 4)));
    }

    void ClockBridge::push (const float* left, const float* right, int n) noexcept
    {
        const auto at = written.load (std::memory_order_relaxed);
        // Nadie lee: se pierde lo nuevo, y quien lea después empezará de cero
        const auto room = capacity - 8 - static_cast<std::size_t> (std::min<std::uint64_t> (capacity - 8, at - consumed.load (std::memory_order_acquire)));
        n = static_cast<int> (std::min<std::size_t> (static_cast<std::size_t> (std::max (0, n)), room));
        for (int i = 0; i < n; ++i)
        {
            const auto slot = static_cast<std::size_t> (at + static_cast<std::uint64_t> (i)) & mask;
            data[0][slot] = left != nullptr ? left[i] : 0.0f;
            data[1][slot] = right != nullptr ? right[i] : 0.0f;
        }
        written.store (at + static_cast<std::uint64_t> (n), std::memory_order_release);
    }

    void ClockBridge::pull (float* left, float* right, int n) noexcept
    {
        std::fill_n (left, n, 0.0f);
        std::fill_n (right, n, 0.0f);
        const auto end = written.load (std::memory_order_acquire);
        auto at = consumed.load (std::memory_order_relaxed);
        if (resetRequested.exchange (false))
        {
            at = end;
            primed = false;
        }
        const double wanted = target.load();
        auto available = static_cast<double> (end - at);

        if (! primed)
        {
            // Se espera a tener el margen entero; si se ha acumulado de más, se empieza por lo último
            if (available < wanted + n)
            {
                consumed.store (at, std::memory_order_release);
                return;
            }
            at = end - static_cast<std::uint64_t> (wanted) - static_cast<std::uint64_t> (n);
            available = wanted + n;
            primed = true;
            correcting = false;
            fraction = 0.0;
            level = wanted;
        }
        else if (available > static_cast<double> (capacity) * 0.6)
        {
            at = end - static_cast<std::uint64_t> (wanted) - static_cast<std::uint64_t> (n);      // la salida estuvo parada
            available = wanted + n;
            level = wanted;
        }

        // Lo que queda después de este bloque, sin el vaivén de los paquetes
        level += (available - n - level) * std::min (1.0, n / 48000.0);
        const double error = level - wanted;
        if (std::abs (error) > wanted * 0.4)
            correcting = true;
        const double step = correcting ? 1.0 + std::clamp (error / wanted * 0.01, -maxCorrection, maxCorrection) : 1.0;

        for (int i = 0; i < n; ++i)
        {
            if (fraction <= 0.0 && ! correcting)
            {
                if (at >= end)
                {
                    primed = false;           // se ha acabado: silencio hasta volver a tener margen
                    break;
                }
                left[i] = data[0][static_cast<std::size_t> (at) & mask];
                right[i] = data[1][static_cast<std::size_t> (at) & mask];
                ++at;
                continue;
            }
            if (at + 3 > end)
            {
                primed = false;
                break;
            }
            const auto t = static_cast<float> (fraction);
            const auto value = [&] (const std::vector<float>& d)
            {
                const auto s = static_cast<std::size_t> (at);
                return hermite (d[(s - 1) & mask], d[s & mask], d[(s + 1) & mask], d[(s + 2) & mask], t);
            };
            left[i] = value (data[0]);
            right[i] = value (data[1]);
            fraction += step;
            while (fraction >= 1.0)
            {
                fraction -= 1.0;
                ++at;
            }
            // De vuelta en su sitio: se deja de corregir justo al pasar por una muestra entera, para que no se note
            if (correcting && std::abs (error) < wanted * 0.08 && std::min (fraction, 1.0 - fraction) <= maxCorrection)
            {
                if (fraction > 0.5)
                    ++at;
                fraction = 0.0;
                correcting = false;
            }
        }
        consumed.store (at, std::memory_order_release);
    }
}
