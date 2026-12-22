#include "dsp/fx/Sidechain.h"
#include "dsp/fx/Filters.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp::fx
{
    namespace
    {
        /** Coeficiente de un suavizado exponencial con esa constante de tiempo. */
        float coefficient (double sampleRate, double milliseconds) noexcept
        {
            return static_cast<float> (std::exp (-1.0 / (std::max (milliseconds, 0.01) * 0.001 * sampleRate)));
        }

        constexpr float minKeyHz = 20.0f, maxKeyHz = 20000.0f;      // en los extremos, los filtros de la clave se apagan
    }

    SidechainCompressor::SidechainCompressor() : Effect (descriptorFor (EffectType::sidechain)) {}

    void SidechainCompressor::prepare (double sr, int)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        designedLow = designedHigh = -1.0f;
        reset();
    }

    void SidechainCompressor::reset() noexcept
    {
        for (auto* states : { &lowCutState, &highCutState })
            for (auto& s : *states)
                s.reset();
        envelope = 0.0f;
        reduction = 0.0f;
        holdLeft = 0;
        first = true;
        meter.store (0.0f, std::memory_order_relaxed);
    }

    float SidechainCompressor::reductionFor (float levelDb, float thresholdDb, float ratioValue, float rangeDb) noexcept
    {
        const float slope = 1.0f - 1.0f / std::max (1.0f, ratioValue);
        const float over = levelDb - thresholdDb;
        float wanted = 0.0f;
        if (over >= 0.5f * kneeDb)
            wanted = over * slope;
        else if (over > -0.5f * kneeDb)
            wanted = slope * (over + 0.5f * kneeDb) * (over + 0.5f * kneeDb) / (2.0f * kneeDb);
        return std::clamp (wanted, 0.0f, std::max (0.0f, rangeDb));
    }

    void SidechainCompressor::updateKeyFilters() noexcept
    {
        const float low = param (keyLowCut), high = param (keyHighCut);
        if (low != designedLow)
        {
            designedLow = low;
            lowCutOn = low > minKeyHz * 1.01f;
            if (lowCutOn)
                lowCut = designMatched (EqShape::highPass, sampleRate, low, 0.70710678, 0.0);
        }
        if (high != designedHigh)
        {
            designedHigh = high;
            highCutOn = high < maxKeyHz * 0.99f;
            if (highCutOn)
                highCut = designMatched (EqShape::lowPass, sampleRate, high, 0.70710678, 0.0);
        }
    }

    void SidechainCompressor::process (float* left, float* right, int numSamples) noexcept
    {
        updateKeyFilters();

        const bool mono = left == right;
        const float* keyL = keyLeft != nullptr ? keyLeft : left;
        const float* keyR = keyLeft != nullptr ? (keyRight != nullptr ? keyRight : keyLeft) : right;

        const float thresholdDb = param (threshold), ratioValue = param (ratio), rangeDb = param (range);
        const float attackCoeff = coefficient (sampleRate, param (attack));
        const float releaseCoeff = coefficient (sampleRate, param (release));
        const float envelopeCoeff = coefficient (sampleRate, 10.0);
        const float smoothing = coefficient (sampleRate, 10.0);
        const int holdSamples = static_cast<int> (param (hold) * 0.001 * sampleRate);
        const float mixTarget = param (mix), listenTarget = param (listen);
        if (first)
        {
            mixNow = mixTarget;
            listenNow = listenTarget;
            first = false;
        }

        float deepest = 0.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            // Clave (se lee antes de escribir la salida: puede ser la propia entrada)
            float kl = keyL[i], kr = keyR[i];
            if (lowCutOn)
            {
                kl = lowCutState[0].process (lowCut, kl);
                kr = lowCutState[1].process (lowCut, kr);
            }
            if (highCutOn)
            {
                kl = highCutState[0].process (highCut, kl);
                kr = highCutState[1].process (highCut, kr);
            }

            const float level = std::max (std::abs (kl), std::abs (kr));
            envelope = level > envelope ? level : level + envelopeCoeff * (envelope - level);

            const float wanted = reductionFor (gainToDb (envelope), thresholdDb, ratioValue, rangeDb);
            if (wanted >= reduction)
            {
                reduction = wanted + attackCoeff * (reduction - wanted);
                holdLeft = holdSamples;
            }
            else if (holdLeft > 0)
            {
                --holdLeft;
            }
            else
            {
                reduction = wanted + releaseCoeff * (reduction - wanted);
                if (reduction < 1.0e-4f)
                    reduction = 0.0f;
            }
            deepest = std::max (deepest, reduction);

            mixNow = mixTarget + smoothing * (mixNow - mixTarget);
            listenNow = listenTarget + smoothing * (listenNow - listenTarget);
            const float gain = (1.0f - mixNow + mixNow * dbToGain (-reduction)) * (1.0f - listenNow);

            if (mono)
            {
                left[i] = left[i] * gain + 0.5f * (kl + kr) * listenNow;
            }
            else
            {
                left[i] = left[i] * gain + kl * listenNow;
                right[i] = right[i] * gain + kr * listenNow;
            }
        }
        meter.store (deepest, std::memory_order_relaxed);
        keyLeft = keyRight = nullptr;
    }
}
