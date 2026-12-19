#include "dsp/DjEq.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp
{
    namespace
    {
        constexpr double pi = 3.14159265358979323846;
        constexpr double butterworthQ = 0.70710678118654752;
        constexpr int smoothBlock = 32;          // los mandos se mueven cada 32 muestras

        double dbToGain (double db) noexcept
        {
            if (! std::isfinite (db))
                return 1.0;
            return db <= DjEq::killDb ? 0.0 : std::pow (10.0, std::min (6.0, db) / 20.0);
        }
    }

    void DjEq::Biquad::setLowPass (double sr, double f, double q) noexcept
    {
        const double w = 2.0 * pi * std::clamp (f, 10.0, sr * 0.49) / sr;
        const double cw = std::cos (w), alpha = std::sin (w) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        b0 = (1.0 - cw) * 0.5 / a0;
        b1 = (1.0 - cw) / a0;
        b2 = b0;
        a1 = -2.0 * cw / a0;
        a2 = (1.0 - alpha) / a0;
    }

    void DjEq::Biquad::setHighPass (double sr, double f, double q) noexcept
    {
        const double w = 2.0 * pi * std::clamp (f, 10.0, sr * 0.49) / sr;
        const double cw = std::cos (w), alpha = std::sin (w) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        b0 = (1.0 + cw) * 0.5 / a0;
        b1 = -(1.0 + cw) / a0;
        b2 = b0;
        a1 = -2.0 * cw / a0;
        a2 = (1.0 - alpha) / a0;
    }

    void DjEq::prepare (double sr, double lowCrossover, double highCrossover)
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
        for (auto* lr : { &lowLp, &midAllpassLp })
        {
            lr->a.setLowPass (sampleRate, lowCrossover, butterworthQ);
            lr->b.setLowPass (sampleRate, lowCrossover, butterworthQ);
        }
        lowHp.a.setHighPass (sampleRate, lowCrossover, butterworthQ);
        lowHp.b.setHighPass (sampleRate, lowCrossover, butterworthQ);
        highLp.a.setLowPass (sampleRate, highCrossover, butterworthQ);
        highLp.b.setLowPass (sampleRate, highCrossover, butterworthQ);
        highHp.a.setHighPass (sampleRate, highCrossover, butterworthQ);
        highHp.b.setHighPass (sampleRate, highCrossover, butterworthQ);
        // Compensación: el grave pasa también por el par del cruce alto (LP + HP = paso todo)
        midAllpassLp.a.setLowPass (sampleRate, highCrossover, butterworthQ);
        midAllpassLp.b.setLowPass (sampleRate, highCrossover, butterworthQ);
        midAllpassHp.a.setHighPass (sampleRate, highCrossover, butterworthQ);
        midAllpassHp.b.setHighPass (sampleRate, highCrossover, butterworthQ);
        reset();
    }

    void DjEq::reset() noexcept
    {
        for (auto* lr : { &lowLp, &lowHp, &highLp, &highHp, &midAllpassLp, &midAllpassHp })
            lr->clear();
        filterA.clear();
        filterB.clear();
        for (int i = 0; i < 3; ++i)
            gain[i] = targetGain[i];
        filterAmount = targetFilter;
        appliedFilter = 1e9;
    }

    void DjEq::setGains (double lowDb, double midDb, double highDb) noexcept
    {
        targetGain[0] = dbToGain (lowDb);
        targetGain[1] = dbToGain (midDb);
        targetGain[2] = dbToGain (highDb);
    }

    void DjEq::setFilter (double amount) noexcept
    {
        targetFilter = std::clamp (std::isfinite (amount) ? amount : 0.0, -1.0, 1.0);
    }

    double DjEq::filterCutoff (double amount) noexcept
    {
        if (std::abs (amount) < 0.02)
            return 0.0;
        const double t = (std::abs (amount) - 0.02) / 0.98;
        // Paso bajo: de 20 kHz a 60 Hz; paso alto: de 20 Hz a 10 kHz (en escala logarítmica)
        return amount < 0.0 ? 20000.0 * std::pow (60.0 / 20000.0, t) : 20.0 * std::pow (10000.0 / 20.0, t);
    }

    void DjEq::process (float* left, float* right, int numSamples) noexcept
    {
        const bool mono = left == right;
        for (int start = 0; start < numSamples; start += smoothBlock)
        {
            const int n = std::min (smoothBlock, numSamples - start);
            // Mandos suavizados (unos 5 ms para ir de un extremo a otro a 44,1 kHz)
            double from[3], step[3];
            for (int b = 0; b < 3; ++b)
            {
                from[b] = gain[b];
                const double next = gain[b] + std::clamp (targetGain[b] - gain[b], -0.15, 0.15);
                step[b] = (next - gain[b]) / n;
                gain[b] = next;
            }
            filterAmount += std::clamp (targetFilter - filterAmount, -0.05, 0.05);
            const double cutoff = filterCutoff (filterAmount);
            const bool filterOn = cutoff > 0.0;
            if (filterOn && std::abs (cutoff - appliedFilter) > 1e-6)
            {
                const double q = 0.85;     // un poco de resonancia, como en las mesas
                if (filterAmount < 0.0)
                {
                    filterA.setLowPass (sampleRate, cutoff, q);
                    filterB.setLowPass (sampleRate, cutoff, butterworthQ);
                }
                else
                {
                    filterA.setHighPass (sampleRate, cutoff, q);
                    filterB.setHighPass (sampleRate, cutoff, butterworthQ);
                }
                appliedFilter = cutoff;
            }
            if (filterOn && ! filterWasOn)
            {
                filterA.clear();
                filterB.clear();
            }
            if (! filterOn)
                appliedFilter = 1e9;
            filterWasOn = filterOn;

            for (int i = start; i < start + n; ++i)
            {
                const int k = i - start;
                const double g0 = from[0] + step[0] * k, g1 = from[1] + step[1] * k, g2 = from[2] + step[2] * k;
                for (int ch = 0; ch < (mono ? 1 : 2); ++ch)
                {
                    float* data = ch == 0 ? left : right;
                    const double x = data[i];
                    // Los filtros siempre en marcha: al mover un mando no hay saltos
                    const double low = lowLp.run (ch, x);
                    const double rest = lowHp.run (ch, x);
                    const double mid = highLp.run (ch, rest);
                    const double high = highHp.run (ch, rest);
                    const double lowAligned = midAllpassLp.run (ch, low) + midAllpassHp.run (ch, low);
                    double y = g0 * lowAligned + g1 * mid + g2 * high;
                    if (filterOn)
                        y = filterB.run (ch, filterA.run (ch, y));
                    data[i] = static_cast<float> (y);
                }
            }
        }
    }
}
