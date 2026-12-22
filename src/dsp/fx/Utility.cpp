#include "dsp/fx/Utility.h"
#include "dsp/fx/Filters.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp::fx
{
    Utility::Utility() : Effect (descriptorFor (EffectType::utility)) {}

    void Utility::prepare (double sr, int)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        smoothing = static_cast<float> (1.0 - std::exp (-1.0 / (0.005 * sampleRate)));
        fadeLength = std::max (1, static_cast<int> (std::lround (0.010 * sampleRate)));
        levelCoeff = std::exp (-1.0 / (0.300 * sampleRate));
        const auto size = static_cast<size_t> (std::ceil (maxDelayMs * 0.001 * sampleRate)) + 2;
        for (auto& l : line)
            l.assign (size, 0.0f);
        designedMono = -1.0f;
        reset();
    }

    void Utility::reset() noexcept
    {
        for (auto& l : line)
            std::fill (l.begin(), l.end(), 0.0f);
        sideState.reset();
        writePos = 0;
        fadeLeft = 0;
        first = true;
        sumLeft = sumRight = sumCross = 0.0;
        correlation.store (silentCorrelation, std::memory_order_relaxed);
    }

    void Utility::process (float* left, float* right, int numSamples) noexcept
    {
        const int size = static_cast<int> (line[0].size());
        if (size < 2)
            return;
        const bool mono = left == right;

        const float level = dbToGain (param (gain));
        const float l = param (invertLeft) >= 0.5f ? -level : level;
        const float r = param (invertRight) >= 0.5f ? -level : level;
        const bool swapped = param (swapSides) >= 0.5f && ! mono;
        // Salida = matriz x entrada; la polaridad es la de cada entrada
        const std::array<float, 4> target = swapped ? std::array<float, 4> { 0.0f, r, l, 0.0f } : std::array<float, 4> { l, 0.0f, 0.0f, r };
        const float widthTarget = param (width);
        const float monoHz = param (monoBelow);
        const float sideTarget = monoHz > 20.5f ? 1.0f : 0.0f;
        if (monoHz != designedMono)
        {
            designedMono = monoHz;
            sideFilter = designMatched (EqShape::highPass, sampleRate, std::max (20.0f, monoHz), 0.70710678, 0.0);
        }
        const int tap = std::clamp (static_cast<int> (std::lround (param (delay) * 0.001 * sampleRate)), 0, size - 1);

        if (first)
        {
            matrix = target;
            widthNow = widthTarget;
            sideMix = sideTarget;
            tapNow = tapBefore = tap;
            first = false;
        }
        const auto approach = [this] (float& now, float wanted)
        {
            now += (wanted - now) * smoothing;
            if (std::abs (now - wanted) < 1.0e-5f)
                now = wanted;
        };

        const auto measure = [this] (float leftOut, float rightOut)
        {
            const double p = leftOut, q = rightOut;
            sumLeft = p * p + levelCoeff * (sumLeft - p * p);
            sumRight = q * q + levelCoeff * (sumRight - q * q);
            sumCross = p * q + levelCoeff * (sumCross - p * q);
        };

        for (int i = 0; i < numSamples; ++i)
        {
            if (fadeLeft == 0 && tap != tapNow)         // otro retardo: se cruza del punto de lectura viejo al nuevo
            {
                tapBefore = tapNow;
                tapNow = tap;
                fadeLeft = fadeLength;
            }
            line[0][static_cast<size_t> (writePos)] = left[i];
            line[1][static_cast<size_t> (writePos)] = right[i];
            const auto read = [this, size] (size_t channel, int delaySamples)
            {
                const int at = writePos - delaySamples;
                return line[channel][static_cast<size_t> (at < 0 ? at + size : at)];
            };
            float a = read (0, tapNow), b = read (1, tapNow);
            if (fadeLeft > 0)
            {
                const float old = static_cast<float> (fadeLeft) / static_cast<float> (fadeLength);
                a += (read (0, tapBefore) - a) * old;
                b += (read (1, tapBefore) - b) * old;
                --fadeLeft;
            }
            if (++writePos >= size)
                writePos = 0;

            for (size_t k = 0; k < matrix.size(); ++k)
                approach (matrix[k], target[k]);
            if (mono)
            {
                left[i] = a * matrix[0];
                measure (left[i], left[i]);
                continue;
            }
            approach (widthNow, widthTarget);
            approach (sideMix, sideTarget);

            const float x = matrix[0] * a + matrix[1] * b;
            const float y = matrix[2] * a + matrix[3] * b;
            const float side = 0.5f * (x - y);
            const float high = sideState.process (sideFilter, side);
            // Escrito como corrección: con la anchura al 100 % y sin graves en mono, sale justo lo que entra
            const float change = (side + (high - side) * sideMix) * widthNow - side;
            left[i] = x + change;
            right[i] = y - change;
            measure (left[i], right[i]);
        }

        // Por debajo de unos -90 dB no hay nada que medir
        const bool heard = sumLeft + sumRight > 1.0e-9;
        const double scale = std::sqrt (sumLeft * sumRight);
        correlation.store (! heard ? silentCorrelation : scale > 1.0e-12 ? static_cast<float> (std::clamp (sumCross / scale, -1.0, 1.0)) : 0.0f,
                           std::memory_order_relaxed);
    }
}
