#include "dsp/PitchDetector.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace amt::dsp
{
    void PitchDetector::prepare (double newSampleRate, double minFreqHz, double maxFreqHz)
    {
        if (newSampleRate <= 0.0 || minFreqHz <= 0.0 || maxFreqHz <= minFreqHz)
            throw std::invalid_argument ("PitchDetector::prepare: parámetros no válidos");

        sampleRate = newSampleRate;
        tauMax = static_cast<int> (std::ceil (sampleRate / minFreqHz)) + 1;
        tauMin = std::max (2, static_cast<int> (std::floor (sampleRate / maxFreqHz)));

        // La ventana de integración debe cubrir al menos un periodo completo de
        // la nota más grave; la ventana total es integración + tauMax.
        integrationLength = tauMax;
        windowSize = integrationLength + tauMax + 1;

        difference.assign (static_cast<size_t> (tauMax) + 2, 0.0);
    }

    PitchDetector::Result PitchDetector::process (const float* x) noexcept
    {
        Result result;

        if (windowSize == 0 || x == nullptr)
            return result;

        // --- Nivel RMS (puerta de silencio) ----------------------------------
        double energy = 0.0;
        for (int i = 0; i < windowSize; ++i)
            energy += static_cast<double> (x[i]) * x[i];

        const double rms = std::sqrt (energy / windowSize);
        result.rmsDb = rms > 1.0e-9 ? 20.0 * std::log10 (rms) : -120.0;

        if (result.rmsDb < silenceDb)
            return result;

        // --- Paso 2: función de diferencia ----------------------------------
        const int last = std::min (tauMax, windowSize - integrationLength - 1);

        difference[0] = 0.0;
        for (int tau = 1; tau <= last; ++tau)
        {
            double sum = 0.0;
            const float* a = x;
            const float* b = x + tau;
            for (int j = 0; j < integrationLength; ++j)
            {
                const double d = static_cast<double> (a[j]) - static_cast<double> (b[j]);
                sum += d * d;
            }
            difference[static_cast<size_t> (tau)] = sum;
        }

        // --- Paso 3: diferencia media acumulada normalizada ------------------
        double runningSum = 0.0;
        difference[0] = 1.0;
        for (int tau = 1; tau <= last; ++tau)
        {
            const auto t = static_cast<size_t> (tau);
            runningSum += difference[t];
            difference[t] = runningSum > 0.0 ? difference[t] * tau / runningSum : 1.0;
        }

        // --- Paso 4: umbral absoluto ----------------------------------------
        int bestTau = -1;
        for (int tau = tauMin; tau <= last; ++tau)
        {
            if (difference[static_cast<size_t> (tau)] < threshold)
            {
                while (tau + 1 <= last
                       && difference[static_cast<size_t> (tau + 1)] < difference[static_cast<size_t> (tau)])
                    ++tau;

                bestTau = tau;
                break;
            }
        }

        if (bestTau < 0)
            return result;

        // --- Paso 4 bis: error de octava hacia arriba -------------------------
        // Con un armónico muy reforzado (la "i" o la "u" de una voz grave tienen el primer
        // formante sobre el segundo armónico) el primer mínimo que pasa el umbral puede ser
        // medio periodo. Si en el doble (o el triple) hay un mínimo mucho más hondo, el periodo
        // es ese. En una nota de verdad aguda el mínimo del doble es igual de hondo, no más.
        {
            int chosen = bestTau;
            double chosenValue = difference[static_cast<size_t> (bestTau)];
            for (int multiple = 2; multiple <= 3; ++multiple)
            {
                const int centre = multiple * bestTau;
                const int radius = std::max (2, centre / 50);
                if (centre + radius > last)
                    break;
                int local = centre;
                for (int tau = centre - radius; tau <= centre + radius; ++tau)
                    if (difference[static_cast<size_t> (tau)] < difference[static_cast<size_t> (local)])
                        local = tau;
                const double value = difference[static_cast<size_t> (local)];
                if (value < 0.25 * difference[static_cast<size_t> (bestTau)] && value < chosenValue
                    && chosenValue > 0.02 && local > 1 && local < last)
                {
                    chosen = local;
                    chosenValue = value;
                }
            }
            bestTau = chosen;
        }

        // --- Paso 5: interpolación parabólica -------------------------------
        double refinedTau = bestTau;
        if (bestTau > 1 && bestTau < last)
        {
            const double s0 = difference[static_cast<size_t> (bestTau - 1)];
            const double s1 = difference[static_cast<size_t> (bestTau)];
            const double s2 = difference[static_cast<size_t> (bestTau + 1)];
            const double denom = s0 - 2.0 * s1 + s2;

            if (std::abs (denom) > 1.0e-12)
                refinedTau = bestTau + 0.5 * (s0 - s2) / denom;
        }

        // --- Paso 6: refinamiento con un múltiplo del periodo -----------------
        // En notas agudas el periodo dura pocas muestras y la interpolación
        // parabólica pierde precisión. Buscando el mínimo cerca de k periodos
        // y dividiendo entre k el error se reduce aproximadamente k veces.
        const auto interpolateAt = [this, last] (int tau, double& out) noexcept
        {
            if (tau <= 1 || tau >= last)
                return false;
            const double s0 = difference[static_cast<size_t> (tau - 1)];
            const double s1 = difference[static_cast<size_t> (tau)];
            const double s2 = difference[static_cast<size_t> (tau + 1)];
            const double denom = s0 - 2.0 * s1 + s2;
            out = std::abs (denom) > 1.0e-12 ? tau + 0.5 * (s0 - s2) / denom : tau;
            return true;
        };

        // Se duplica k en cada paso para que el error acumulado nunca supere
        // la ventana de búsqueda de ±2 muestras.
        for (int multiple = 2; multiple * refinedTau < last - 2; multiple *= 2)
        {
            const int centre = static_cast<int> (std::lround (multiple * refinedTau));
            int bestMultipleTau = centre;
            for (int tau = std::max (2, centre - 2); tau <= std::min (last - 1, centre + 2); ++tau)
                if (difference[static_cast<size_t> (tau)] < difference[static_cast<size_t> (bestMultipleTau)])
                    bestMultipleTau = tau;

            double interpolated = 0.0;
            if (difference[static_cast<size_t> (bestMultipleTau)] >= 2.0 * threshold
                || ! interpolateAt (bestMultipleTau, interpolated))
                break;

            const double candidate = interpolated / multiple;
            // Solo se acepta si confirma la estimación anterior (±0.5 %).
            if (std::abs (candidate - refinedTau) >= 0.005 * refinedTau)
                break;

            refinedTau = candidate;
        }

        if (refinedTau <= 0.0)
            return result;

        result.valid      = true;
        result.frequency  = sampleRate / refinedTau;
        result.confidence = std::clamp (1.0 - difference[static_cast<size_t> (bestTau)], 0.0, 1.0);
        return result;
    }
}
