#include "dsp/fx/Clipper.h"
#include "dsp/fx/Filters.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amt::dsp::fx
{
    Clipper::Clipper() : Effect (descriptorFor (EffectType::clipper)) {}

    float Clipper::clip (float x, float top, float knee) noexcept
    {
        const float level = std::abs (x);
        if (level <= knee)
            return x;
        const float room = top - knee;
        const float y = room <= 1.0e-6f ? top : knee + room * std::tanh ((level - knee) / room);
        return x < 0.0f ? -y : y;
    }

    const std::array<float, Clipper::window>& Clipper::weights() noexcept
    {
        static const auto table = []
        {
            std::array<double, window> w {};
            double sum = 0.0;
            for (int i = 0; i < window; ++i)
                sum += w[static_cast<size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * (i + 1) / (window + 1));
            std::array<float, window> result {};
            for (size_t i = 0; i < result.size(); ++i)
                result[i] = static_cast<float> (w[i] / sum);
            return result;
        }();
        return table;
    }

    float Clipper::Channel::keepUnder (float x, float top) noexcept
    {
        const float level = std::abs (x);
        const float gain = level > top ? top / level : 1.0f;
        const auto at = static_cast<size_t> (pos);
        signal[at] = x;
        needed[at] = gain;
        pos = pos + 1 == window ? 0 : pos + 1;
        idle = gain < 1.0f ? 0 : std::min (idle + 1, 2 * window);
        const float delayed = signal[static_cast<size_t> (pos)];        // la de hace window - 1 muestras
        if (idle >= 2 * window)
        {
            lowest[at] = 1.0f;
            return delayed;
        }
        lowest[at] = *std::min_element (needed.begin(), needed.end());
        // La ventana de pesos es simétrica: da igual en qué sentido se recorra
        const auto& w = weights();
        float smooth = 0.0f;
        for (int k = 0, i = pos; k < window; ++k, i = i + 1 == window ? 0 : i + 1)
            smooth += w[static_cast<size_t> (k)] * lowest[static_cast<size_t> (i)];
        return std::clamp (delayed * smooth, -top, top);                // el tope solo recoge el redondeo
    }

    void Clipper::prepare (double sr, int)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        smoothing = static_cast<float> (1.0 - std::exp (-1.0 / (0.010 * sampleRate)));
        reset();
    }

    void Clipper::reset() noexcept
    {
        for (auto& c : channels)
        {
            c.oversampler.reset();
            c.dry.reset();
            c.signal.fill (0.0f);
            c.needed.fill (1.0f);
            c.lowest.fill (1.0f);
            c.pos = 0;
            c.idle = 2 * window;
        }
        reduction.store (0.0f, std::memory_order_relaxed);
        first = true;
    }

    void Clipper::process (float* left, float* right, int numSamples) noexcept
    {
        const int count = left == right ? 1 : 2;
        float* data[2] = { left, right };
        const float gainTarget = dbToGain (param (input));
        const float topTarget = dbToGain (param (ceiling));
        const float hardTarget = std::clamp (param (hardness), 0.0f, 1.0f);
        if (first)
        {
            gainNow = gainTarget;
            topNow = topTarget;
            hardNow = hardTarget;
            first = false;
        }
        const auto approach = [this] (float& now, float target)
        {
            now += (target - now) * smoothing;
            if (std::abs (now - target) < 1.0e-5f)
                now = target;
        };

        float worst = 1.0f;         // menor proporción entre lo que sale y lo que entra
        for (int i = 0; i < numSamples; ++i)
        {
            approach (gainNow, gainTarget);
            approach (topNow, topTarget);
            approach (hardNow, hardTarget);
            const float knee = topNow * hardNow;
            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[static_cast<size_t> (c)];
                const float x = data[c][i] * gainNow;
                std::array<float, Oversampler4x::factor> up {};
                ch.oversampler.up (x, up);
                for (auto& s : up)
                {
                    const float y = clip (s, topNow, knee);
                    if (y != s)
                        worst = std::min (worst, y / s);
                    s = y - s;                                   // solo lo que se quita
                }
                const float y = ch.dry.process (x) + ch.oversampler.down (up);
                data[c][i] = ch.keepUnder (y, topNow);
            }
        }
        const float db = worst < 1.0f ? -gainToDb (worst) : 0.0f;
        float shown = reduction.load (std::memory_order_relaxed);
        while (db > shown && ! reduction.compare_exchange_weak (shown, db, std::memory_order_relaxed))
        {
        }
    }
}
