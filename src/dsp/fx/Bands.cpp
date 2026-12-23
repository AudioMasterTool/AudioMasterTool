#include "dsp/fx/Bands.h"
#include "dsp/fx/Filters.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace amt::dsp::fx
{
    namespace
    {
        constexpr double butterworth = 0.70710678118654752;
        constexpr int controlBlock = 16;

        float coefficient (double sampleRate, double milliseconds, int samples = 1) noexcept
        {
            return static_cast<float> (std::exp (-samples / (std::max (milliseconds, 0.01) * 0.001 * sampleRate)));
        }

        float kneeReduction (float levelDb, float thresholdDb, float ratio) noexcept
        {
            constexpr float knee = 6.0f;
            const float slope = 1.0f - 1.0f / std::max (1.0f, ratio), over = levelDb - thresholdDb;
            if (over >= 0.5f * knee)
                return over * slope;
            return over > -0.5f * knee ? slope * (over + 0.5f * knee) * (over + 0.5f * knee) / (2.0f * knee) : 0.0f;
        }
    }

    // =====================================================================================
    void Crossover::design (double sampleRate, double frequency) noexcept
    {
        frequency = std::clamp (frequency, 20.0, sampleRate * 0.45);
        if (std::abs (frequency - designed) < 1.0e-6)
            return;
        designed = frequency;
        // Bilineales a propósito: el grave y el agudo tienen que sumar un paso todo exacto
        low = designBilinear (EqShape::lowPass, sampleRate, frequency, butterworth, 0.0);
        high = designBilinear (EqShape::highPass, sampleRate, frequency, butterworth, 0.0);
    }

    void Crossover::split (std::size_t channel, double x, double& lowOut, double& highOut) noexcept
    {
        auto& s = state[channel];
        lowOut = s.low[1].step (low, s.low[0].step (low, x));
        highOut = s.high[1].step (high, s.high[0].step (high, x));
    }

    // =====================================================================================
    MultibandCompressor::MultibandCompressor() : Effect (descriptorFor (EffectType::multiband)) {}

    void MultibandCompressor::prepare (double sr, int)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        lower.designed = upper.designed = align.designed = -1.0;
        reset();
    }

    void MultibandCompressor::reset() noexcept
    {
        lower.reset();
        upper.reset();
        align.reset();
        reduction = {};
    }

    void MultibandCompressor::process (float* left, float* right, int numSamples) noexcept
    {
        const double f1 = static_cast<double> (param (lowFreq)), f2 = std::max (static_cast<double> (param (highFreq)), f1 * 1.5);
        lower.design (sampleRate, f1);
        upper.design (sampleRate, f2);
        align.design (sampleRate, f2);
        const std::array<float, 3> threshold { param (lowThreshold), param (midThreshold), param (highThreshold) };
        const std::array<float, 3> ratio { param (lowRatio), param (midRatio), param (highRatio) };
        const std::array<float, 3> gain { dbToGain (param (lowGain)), dbToGain (param (midGain)), dbToGain (param (highGain)) };
        const float attackCoeff = coefficient (sampleRate, static_cast<double> (param (attack)));
        const float releaseCoeff = coefficient (sampleRate, static_cast<double> (param (release)));
        const float amount = param (mix), level = dbToGain (param (output));
        const bool mono = left == right;

        for (int i = 0; i < numSamples; ++i)
        {
            std::array<std::array<double, 2>, 3> bands {};
            const std::array<double, 2> in { static_cast<double> (left[i]), static_cast<double> (right[i]) };
            for (std::size_t c = 0; c < (mono ? 1u : 2u); ++c)
            {
                double low = 0.0, rest = 0.0, alignedLow = 0.0, alignedHigh = 0.0;
                lower.split (c, in[c], low, rest);
                upper.split (c, rest, bands[1][c], bands[2][c]);
                align.split (c, low, alignedLow, alignedHigh);
                bands[0][c] = alignedLow + alignedHigh;
            }
            std::array<double, 2> wet {}, dry {};
            for (std::size_t b = 0; b < 3; ++b)
            {
                const auto peak = static_cast<float> (std::max (std::abs (bands[b][0]), std::abs (bands[b][1])));
                const float wanted = kneeReduction (gainToDb (peak), threshold[b], ratio[b]);
                auto& now = reduction[b];
                now = wanted + (wanted > now ? attackCoeff : releaseCoeff) * (now - wanted);
                const auto g = static_cast<double> (dbToGain (-now) * gain[b]);
                for (std::size_t c = 0; c < 2; ++c)
                {
                    wet[c] += bands[b][c] * g;
                    dry[c] += bands[b][c];          // con la misma fase que lo comprimido: mezclar no hace peine
                }
            }
            left[i] = static_cast<float> (dry[0] + static_cast<double> (amount) * (wet[0] - dry[0])) * level;
            if (! mono)
                right[i] = static_cast<float> (dry[1] + static_cast<double> (amount) * (wet[1] - dry[1])) * level;
        }
    }

    // =====================================================================================
    DynamicEq::DynamicEq() : Effect (descriptorFor (EffectType::dynamicEq)) {}

    void DynamicEq::prepare (double sr, int)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        reset();
    }

    void DynamicEq::reset() noexcept { bands = {}; }

    void DynamicEq::process (float* left, float* right, int numSamples) noexcept
    {
        const bool mono = left == right;
        const float level = dbToGain (param (output));
        const float decay = coefficient (sampleRate, 10.0);
        for (std::size_t b = 0; b < bands.size(); ++b)
        {
            auto& band = bands[b];
            const int first = static_cast<int> (b) * 4;
            const float range = param (first + 3), threshold = param (first + 2);
            const double frequency = static_cast<double> (param (first)), q = static_cast<double> (param (first + 1));
            if (std::abs (range) < 0.01f)
            {
                band = {};
                continue;
            }
            // Escucha solo su zona (paso banda de ganancia 1 en el centro)
            Biquad pass;
            pass.set (Biquad::Kind::bandPass, sampleRate, frequency, q);
            const BiquadCoeffs listen { static_cast<double> (pass.b0), static_cast<double> (pass.b1), static_cast<double> (pass.b2), static_cast<double> (pass.a1), static_cast<double> (pass.a2) };
            for (int done = 0; done < numSamples;)
            {
                const int n = std::min (controlBlock, numSamples - done);
                for (int i = done; i < done + n; ++i)
                {
                    const float l = std::abs (band.listen[0].process (listen, left[i]));
                    const float r = mono ? l : std::abs (band.listen[1].process (listen, right[i]));
                    const float peak = std::max (l, r);
                    band.envelope = peak > band.envelope ? peak : peak + decay * (band.envelope - peak);
                }
                // De 0 a todo el cambio en los 12 dB que hay por encima del umbral
                const float over = std::clamp ((gainToDb (band.envelope) - threshold) / 12.0f, 0.0f, 1.0f);
                band.amount = over + coefficient (sampleRate, static_cast<double> (param (over > band.amount ? attack : release)), n) * (band.amount - over);
                const auto bell = designMatched (EqShape::bell, sampleRate, frequency, q, static_cast<double> (range * band.amount));
                for (int i = done; i < done + n; ++i)
                {
                    left[i] = band.bell[0].process (bell, left[i]);
                    if (! mono)
                        right[i] = band.bell[1].process (bell, right[i]);
                }
                done += n;
            }
        }
        for (int i = 0; i < numSamples; ++i)
        {
            left[i] *= level;
            if (! mono)
                right[i] *= level;
        }
    }

    // =====================================================================================
    MidSideEq::MidSideEq() : Effect (descriptorFor (EffectType::midSideEq)) {}

    void MidSideEq::prepare (double sr, int)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        fresh = true;
        reset();
    }

    void MidSideEq::reset() noexcept
    {
        for (auto& s : states)
            s.reset();
        sideGainNow = dbToGain (param (sideLevel));
        outputNow = dbToGain (param (output));
    }

    void MidSideEq::design() noexcept
    {
        bool changed = std::exchange (fresh, false);
        for (int i = 0; i < numParameters; ++i)
            if (std::abs (designed[static_cast<std::size_t> (i)] - param (i)) > 1.0e-6f)
            {
                designed[static_cast<std::size_t> (i)] = param (i);
                changed = true;
            }
        if (! changed)
            return;
        const auto bell = [this] (std::size_t slot, EqShape shape, int frequency, double q, int gain)
        {
            active[slot] = std::abs (param (gain)) > 0.01f;
            filters[slot] = designMatched (shape, sampleRate, static_cast<double> (param (frequency)), q, static_cast<double> (param (gain)));
        };
        bell (0, EqShape::lowShelf, midLowFreq, butterworth, midLowGain);
        bell (1, EqShape::bell, midFreq, static_cast<double> (param (midQ)), midGain);
        bell (2, EqShape::highShelf, midHighFreq, butterworth, midHighGain);
        active[3] = param (sideLowCut) > 20.5f;
        filters[3] = designMatched (EqShape::highPass, sampleRate, static_cast<double> (param (sideLowCut)), butterworth, 0.0);
        bell (4, EqShape::bell, sideFreq, static_cast<double> (param (sideQ)), sideGain);
        bell (5, EqShape::highShelf, sideHighFreq, butterworth, sideHighGain);
        active[6] = active[3];          // segundo paso del corte: 24 dB por octava
        filters[6] = filters[3];
    }

    void MidSideEq::process (float* left, float* right, int numSamples) noexcept
    {
        design();
        const bool mono = left == right;
        const float smooth = coefficient (sampleRate, 10.0);
        const float sideTarget = dbToGain (param (sideLevel)), outputTarget = dbToGain (param (output));
        for (int i = 0; i < numSamples; ++i)
        {
            const float l = left[i], r = right[i];
            float mid = 0.5f * (l + r), side = 0.5f * (l - r);
            for (std::size_t f = 0; f < 3; ++f)
            {
                const float y = states[f].process (filters[f], mid);     // siempre: al encender un filtro ya tiene su estado
                mid = active[f] ? y : mid;
            }
            for (const std::size_t f : { std::size_t { 3 }, std::size_t { 6 }, std::size_t { 4 }, std::size_t { 5 } })
            {
                const float y = states[f].process (filters[f], side);
                side = active[f] ? y : side;
            }
            sideGainNow = sideTarget + smooth * (sideGainNow - sideTarget);
            outputNow = outputTarget + smooth * (outputNow - outputTarget);
            side *= sideGainNow;
            left[i] = (mid + side) * outputNow;
            if (! mono)
                right[i] = (mid - side) * outputNow;
        }
    }
}
