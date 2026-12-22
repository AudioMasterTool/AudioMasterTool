#include "dsp/fx/Saturation.h"
#include "dsp/fx/Filters.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp::fx
{
    namespace
    {
        constexpr float minDrive = 1.0e-3f;         // por debajo, la curva es una recta: no se calcula
        constexpr float tubeBias = 0.4f;
        constexpr float offHz = 20.5f;              // «Respetar hasta» en su mínimo: apagado

        /** Cuánto empuja la señal contra la curva: 0 con la cantidad a 0, unos 25 dB al máximo. */
        float driveFor (float amount) noexcept
        {
            return amount <= 0.0f ? 0.0f : std::pow (10.0f, 1.25f * amount) - 1.0f;
        }
    }

    Saturation::Saturation() : Effect (descriptorFor (EffectType::saturation)) {}

    float Saturation::shape (int type, float x) noexcept
    {
        switch (type)
        {
            case 1:     // válvula: asimétrica, con armónicos pares
            {
                static const float offset = std::tanh (tubeBias);
                static const float slope = 1.0f - offset * offset;
                return (std::tanh (x + tubeBias) - offset) / slope;
            }
            case 2:     // transistor: limpia hasta cerca del tope y ahí dobla deprisa
            {
                const float x2 = x * x;
                return x / std::sqrt (std::sqrt (1.0f + x2 * x2));
            }
            default:    // cinta: simétrica y redonda, solo armónicos impares
                return std::tanh (x);
        }
    }

    void Saturation::prepare (double sr, int)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        smoothing = static_cast<float> (1.0 - std::exp (-1.0 / (0.010 * sampleRate)));
        dcCoeff = static_cast<float> (std::exp (-2.0 * 3.14159265358979 * 4.0 / sampleRate));
        levelCoeff = std::exp (-1.0 / (0.300 * sampleRate));
        fadeLength = std::max (1, static_cast<int> (std::lround (0.010 * sampleRate)));
        designedHz = -1.0f;
        reset();
    }

    void Saturation::reset() noexcept
    {
        for (auto& c : channels)
        {
            c.oversampler.reset();
            c.dry.reset();
            c.lowCut.reset();
            c.dcIn = c.dcOut = 0.0f;
        }
        powerIn = powerOut = 0.0;
        fadeLeft = 0;
        first = true;
    }

    void Saturation::process (float* left, float* right, int numSamples) noexcept
    {
        const int count = left == right ? 1 : 2;
        float* data[2] = { left, right };

        const float driveTarget = driveFor (param (amount));
        const float mixTarget = param (mix);
        const float gainTarget = dbToGain (param (output));
        const float autoTarget = param (autoGain) >= 0.5f ? 1.0f : 0.0f;
        const float hz = param (keepBelow);
        const float filterTarget = hz > offHz ? 1.0f : 0.0f;
        const int wanted = std::clamp (static_cast<int> (std::lround (param (character))), 0, 2);
        if (first)
        {
            drive = driveTarget;
            mixNow = mixTarget;
            gainNow = gainTarget;
            autoMix = autoTarget;
            filterMix = filterTarget;
            characterNow = characterBefore = wanted;
            first = false;
        }
        if (hz != designedHz)
        {
            designedHz = hz;
            lowCutFilter = designMatched (EqShape::highPass, sampleRate, std::max (20.0f, hz), 0.70710678, 0.0);
        }
        const auto approach = [this] (float& now, float target)
        {
            now += (target - now) * smoothing;
            if (std::abs (now - target) < 1.0e-5f)
                now = target;
        };

        for (int i = 0; i < numSamples; ++i)
        {
            if (fadeLeft == 0 && wanted != characterNow)        // otro carácter: se cruza de una curva a otra
            {
                characterBefore = characterNow;
                characterNow = wanted;
                fadeLeft = fadeLength;
            }
            approach (drive, driveTarget);
            approach (mixNow, mixTarget);
            approach (gainNow, gainTarget);
            approach (autoMix, autoTarget);
            approach (filterMix, filterTarget);
            const bool active = drive > minDrive;
            const float old = static_cast<float> (fadeLeft) / static_cast<float> (fadeLength);

            float clean[2] {}, wet[2] {};
            for (int c = 0; c < count; ++c)
            {
                auto& ch = channels[static_cast<size_t> (c)];
                const float x = data[c][i];
                const float above = ch.lowCut.process (lowCutFilter, x);
                std::array<float, Oversampler4x::factor> up {};
                ch.oversampler.up (x + (above - x) * filterMix, up);
                if (active)
                {
                    for (auto& s : up)
                    {
                        const float pushed = drive * s;
                        float y = shape (characterNow, pushed);
                        if (fadeLeft > 0)
                            y += (shape (characterBefore, pushed) - y) * old;
                        s = y / drive - s;                       // solo lo que añade la curva
                    }
                }
                else
                {
                    up.fill (0.0f);
                }
                const float added = ch.oversampler.down (up);
                // La válvula desplaza el centro de la onda: se quita (solo de lo añadido)
                float blocked = added - ch.dcIn + dcCoeff * ch.dcOut;
                if (std::abs (blocked) < 1.0e-15f)
                    blocked = 0.0f;
                ch.dcIn = added;
                ch.dcOut = blocked;
                clean[c] = ch.dry.process (x);
                wet[c] = clean[c] + blocked;
            }
            if (fadeLeft > 0)
                --fadeLeft;

            // Mismo volumen a la entrada y a la salida de la curva (medio, de unos 300 ms)
            double in = 0.0, out = 0.0;
            for (int c = 0; c < count; ++c)
            {
                in += static_cast<double> (clean[c]) * clean[c];
                out += static_cast<double> (wet[c]) * wet[c];
            }
            powerIn = in + levelCoeff * (powerIn - in);
            powerOut = out + levelCoeff * (powerOut - out);
            float match = 1.0f;
            if (powerIn != powerOut && powerOut > 1.0e-12)
                match = static_cast<float> (std::sqrt (std::clamp (powerIn / powerOut, 0.0631, 15.85)));   // ±12 dB
            const float level = 1.0f + (match - 1.0f) * autoMix;

            for (int c = 0; c < count; ++c)
                data[c][i] = (clean[c] + (wet[c] * level - clean[c]) * mixNow) * gainNow;
        }
    }
}
