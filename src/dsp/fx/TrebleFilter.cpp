#include "dsp/fx/TrebleFilter.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp::fx
{
    namespace
    {
        constexpr int updateInterval = 16;           // muestras entre recálculos de los filtros

        struct SlopeDesign { bool firstOrder; int biquads; std::array<double, 4> q; };

        /** Butterworth de orden 1, 2, 3, 4, 6 y 8 (6, 12, 18, 24, 36 y 48 dB por octava). La última Q es la más alta. */
        const SlopeDesign& designFor (float choice) noexcept
        {
            static const std::array<SlopeDesign, 7> designs { {
                { false, 0, {} },
                { true,  0, {} },
                { false, 1, { 0.70710678 } },
                { true,  1, { 1.0 } },
                { false, 2, { 0.54119610, 1.30656296 } },
                { false, 3, { 0.51763809, 0.70710678, 1.93185165 } },
                { false, 4, { 0.50979558, 0.60134489, 0.89997622, 2.56291545 } },
            } };
            return designs[static_cast<size_t> (std::clamp (static_cast<int> (std::lround (choice)), 0, 6))];
        }
    }

    TrebleFilter::TrebleFilter() : Effect (descriptorFor (EffectType::treble)) {}

    float TrebleFilter::Bank::process (int channel, float x) noexcept
    {
        auto& st = state[static_cast<size_t> (channel)];
        double y = x;
        for (int s = 0; s < sections; ++s)
            y = st[static_cast<size_t> (s)].process (coeffs[static_cast<size_t> (s)], y);
        return static_cast<float> (y);
    }

    void TrebleFilter::prepare (double sr, int)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        smoothing = static_cast<float> (1.0 - std::exp (-updateInterval / (0.020 * sampleRate)));
        listenCoeff = static_cast<float> (std::exp (-1.0 / (0.005 * sampleRate)));
        fadeLength = std::max (1, static_cast<int> (std::lround (0.010 * sampleRate)));
        reset();
    }

    void TrebleFilter::reset() noexcept
    {
        for (auto* bank : { &current, &previous })
            for (auto& channel : bank->state)
                for (auto& s : channel)
                    s.reset();
        fadeLeft = 0;
        first = true;
    }

    void TrebleFilter::design (Bank& bank, const Values& v, double sr) noexcept
    {
        // El estante va siempre (a 0 dB es neutro): así activarlo no cambia el número de etapas
        bank.sections = 1;
        bank.coeffs[0] = std::abs (v[shelfGain]) < 0.005f
                             ? BiquadCoeffs {}
                             : designMatched (EqShape::highShelf, sr, v[shelfFreq], 0.70710678, v[shelfGain]);
        const auto& d = designFor (v[cutSlope]);
        if (d.firstOrder)
            bank.coeffs[static_cast<size_t> (bank.sections++)] = designFirstOrderLowPass (sr, v[cutFreq]);
        for (int s = 0; s < d.biquads; ++s)
        {
            double q = d.q[static_cast<size_t> (s)];
            if (s == d.biquads - 1)
                q *= std::pow (10.0, static_cast<double> (v[cutPeak]) / 20.0);
            bank.coeffs[static_cast<size_t> (bank.sections++)] = designMatched (EqShape::lowPass, sr, v[cutFreq], q, 0.0);
        }
    }

    double TrebleFilter::responseDb (const Values& values, double sr, double hz) noexcept
    {
        Bank bank;
        design (bank, values, sr);
        double total = 0.0;
        for (int s = 0; s < bank.sections; ++s)
            total += magnitudeDb (bank.coeffs[static_cast<size_t> (s)], sr, hz);
        return total;
    }

    void TrebleFilter::updateFilters() noexcept
    {
        const bool wasFirst = first;
        bool changed = first;
        for (int p = 0; p < numParameters; ++p)
        {
            if (p == listen)
                continue;
            const float target = getParam (p);
            auto& v = smoothed[static_cast<size_t> (p)];
            if (first)
            {
                v = target;
            }
            else if (p == cutSlope)
            {
                if (fadeLeft == 0)          // un cambio de pendiente cada vez: el siguiente espera al fundido
                    v = target;
            }
            else if (v != target)
            {
                // Frecuencias en escala logarítmica (se mueven igual en cada octava); ganancias en dB
                if (p == cutFreq || p == shelfFreq)
                    v = std::exp (std::log (v) + (std::log (target) - std::log (v)) * smoothing);
                else
                    v += (target - v) * smoothing;
                if (std::abs (v - target) <= 1.0e-4f * std::max (1.0f, std::abs (target)))
                    v = target;
            }
            changed = changed || v != designed[static_cast<size_t> (p)];
        }
        first = false;
        if (! changed)
            return;

        if (! wasFirst && smoothed[cutSlope] != designed[cutSlope])
        {
            // El filtro anterior sigue sonando mientras entra el nuevo, que arranca limpio
            previous = current;
            for (auto& channel : current.state)
                for (size_t s = 1; s < channel.size(); ++s)      // el estante es el mismo: conserva su estado
                    channel[s].reset();
            fadeLeft = fadeLength;
        }
        design (current, smoothed, sampleRate);
        designed = smoothed;
    }

    void TrebleFilter::process (float* left, float* right, int numSamples) noexcept
    {
        const int channels = left == right ? 1 : 2;
        float* data[2] = { left, right };
        const float listenTarget = getParam (listen);
        if (first)
            listenNow = listenTarget;

        for (int offset = 0; offset < numSamples; offset += updateInterval)
        {
            const int n = std::min (updateInterval, numSamples - offset);
            updateFilters();
            for (int i = 0; i < n; ++i)
            {
                listenNow = listenTarget + listenCoeff * (listenNow - listenTarget);
                const float fade = static_cast<float> (fadeLeft) / static_cast<float> (fadeLength);
                for (int c = 0; c < channels; ++c)
                {
                    float& x = data[c][offset + i];
                    const float in = x;
                    float y = current.process (c, in);
                    if (fadeLeft > 0)
                        y += (previous.process (c, in) - y) * fade;
                    x = y + listenNow * (in - 2.0f * y);         // 0: lo filtrado; 1: lo que se ha quitado
                }
                if (fadeLeft > 0)
                    --fadeLeft;
            }
        }
    }
}
