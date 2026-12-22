#include "dsp/fx/ParametricEq.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp::fx
{
    namespace
    {
        // Posición de cada filtro en la cadena (las campanas van de 2 a 5)
        constexpr int highPassBand = 0, lowShelfBand = 1, firstBell = 2, highShelfBand = 6, lowPassBand = 7;

        constexpr int updateInterval = 32;           // muestras entre recálculos de los filtros

        /** Q de cada biquad de un Butterworth de orden 2·secciones. */
        const std::array<double, 4>& butterworthQ (int sections) noexcept
        {
            static const std::array<double, 4> one { 0.70710678, 0, 0, 0 };
            static const std::array<double, 4> two { 0.54119610, 1.30656296, 0, 0 };
            static const std::array<double, 4> four { 0.50979558, 0.60134489, 0.89997622, 2.56291545 };
            return sections == 1 ? one : sections == 2 ? two : four;
        }

        int sectionsForSlope (float choice) noexcept
        {
            const int c = static_cast<int> (std::lround (choice));
            return c == 1 ? 1 : c == 2 ? 2 : c == 3 ? 4 : 0;          // 0 = apagado
        }

        bool isFrequency (int p) noexcept
        {
            using P = ParametricEq;
            return p == P::hpFreq || p == P::lowFreq || p == P::b1Freq || p == P::b2Freq || p == P::b3Freq || p == P::b4Freq
                || p == P::highFreq || p == P::lpFreq || p == P::b1Q || p == P::b2Q || p == P::b3Q || p == P::b4Q;
        }
    }

    ParametricEq::ParametricEq() : Effect (descriptorFor (EffectType::parametricEq)) {}

    void ParametricEq::prepare (double sr, int)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        // Suavizado de los mandos: constante de unos 20 ms, aplicada cada 'updateInterval' muestras
        smoothing = static_cast<float> (1.0 - std::exp (-updateInterval / (0.020 * sampleRate)));
        fadeLength = std::max (1, static_cast<int> (std::lround (0.010 * sampleRate)));
        first = true;
        reset();
    }

    void ParametricEq::reset() noexcept
    {
        for (auto& b : bands)
            for (auto& ch : b.state)
                for (auto& s : ch)
                    s.reset();
        for (auto& fade : slopeFades)
            fade.left = 0;
    }

    std::array<float, ParametricEq::numParameters> ParametricEq::currentValues() const noexcept
    {
        std::array<float, numParameters> v {};
        for (int i = 0; i < numParameters; ++i)
            v[static_cast<size_t> (i)] = getParam (i);
        return v;
    }

    void ParametricEq::designBand (Band& band, const std::array<float, numParameters>& v, int index, double sr) noexcept
    {
        auto at = [&v] (int p) { return static_cast<double> (v[static_cast<size_t> (p)]); };
        band.active = false;
        band.sections = 1;
        switch (index)
        {
            case highPassBand:
            case lowPassBand:
            {
                const bool high = index == highPassBand;
                band.sections = sectionsForSlope (v[high ? hpSlope : lpSlope]);
                band.shape = high ? EqShape::highPass : EqShape::lowPass;
                if (band.sections == 0)
                {
                    band.sections = 1;
                    return;
                }
                const auto& qs = butterworthQ (band.sections);
                for (int s = 0; s < band.sections; ++s)
                    band.coeffs[static_cast<size_t> (s)] = designMatched (band.shape, sr, at (high ? hpFreq : lpFreq), qs[static_cast<size_t> (s)], 0.0);
                band.active = true;
                return;
            }
            case lowShelfBand:
            case highShelfBand:
            {
                const bool low = index == lowShelfBand;
                const double gain = at (low ? lowGain : highGain);
                band.shape = low ? EqShape::lowShelf : EqShape::highShelf;
                if (std::abs (gain) < 0.01)
                    return;
                band.coeffs[0] = designMatched (band.shape, sr, at (low ? lowFreq : highFreq), 0.70710678, gain);
                band.active = true;
                return;
            }
            default:
            {
                const int f = b1Freq + 3 * (index - firstBell);
                const double gain = at (f + 1);
                band.shape = EqShape::bell;
                if (std::abs (gain) < 0.01)
                    return;
                band.coeffs[0] = designMatched (EqShape::bell, sr, at (f), at (f + 2), gain);
                band.active = true;
                return;
            }
        }
    }

    double ParametricEq::responseDb (const std::array<float, numParameters>& values, double sr, double hz) noexcept
    {
        double total = static_cast<double> (values[output]);
        for (int b = 0; b < numBands; ++b)
        {
            Band band;
            designBand (band, values, b, sr);
            if (! band.active)
                continue;
            for (int s = 0; s < band.sections; ++s)
                total += magnitudeDb (band.coeffs[static_cast<size_t> (s)], sr, hz);
        }
        return total;
    }

    void ParametricEq::responseDb (const std::array<float, numParameters>& values, double sr,
                                   const double* hz, double* resultDb, int count) noexcept
    {
        std::array<Band, numBands> designedBands {};
        for (int b = 0; b < numBands; ++b)
            designBand (designedBands[static_cast<size_t> (b)], values, b, sr);
        for (int i = 0; i < count; ++i)
        {
            double total = static_cast<double> (values[output]);
            for (const auto& band : designedBands)
                if (band.active)
                    for (int s = 0; s < band.sections; ++s)
                        total += magnitudeDb (band.coeffs[static_cast<size_t> (s)], sr, hz[i]);
            resultDb[i] = total;
        }
    }

    void ParametricEq::updateFilters() noexcept
    {
        bool changed = first;
        for (int p = 0; p < numParameters; ++p)
        {
            const float target = getParam (p);
            auto& v = smoothed[static_cast<size_t> (p)];
            if (first)
            {
                v = target;
            }
            else if (p == hpSlope || p == lpSlope)
            {
                if (slopeFades[p == hpSlope ? 0 : 1].left == 0)     // un cambio cada vez: el siguiente espera al fundido
                    v = target;
            }
            else if (v != target)
            {
                // Frecuencias y Q en escala logarítmica (se mueven igual en cada octava); ganancias en dB
                if (isFrequency (p) && v > 0.0f && target > 0.0f)
                    v = std::exp (std::log (v) + (std::log (target) - std::log (v)) * smoothing);
                else
                    v += (target - v) * smoothing;
                if (std::abs (v - target) <= 1.0e-4f * std::max (1.0f, std::abs (target)))
                    v = target;
            }
            if (v != designed[static_cast<size_t> (p)])
                changed = true;
        }
        const bool wasFirst = first;
        first = false;
        if (! changed)
            return;
        // Otra pendiente es otro filtro (otro número de etapas): el nuevo empieza limpio y entra con un fundido
        for (const bool high : { true, false })
        {
            const auto p = static_cast<size_t> (high ? hpSlope : lpSlope);
            if (wasFirst || smoothed[p] == designed[p])
                continue;
            auto& band = bands[high ? highPassBand : lowPassBand];
            auto& fade = slopeFades[high ? 0 : 1];
            fade.old = band;
            fade.left = fadeLength;
            for (auto& ch : band.state)
                for (auto& s : ch)
                    s.reset();
        }
        for (int b = 0; b < numBands; ++b)
        {
            auto& band = bands[static_cast<size_t> (b)];
            const bool wasActive = band.active;
            designBand (band, smoothed, b, sampleRate);
            // Una banda que vuelve a sonar no arrastra el estado de cuando se apagó
            if (band.active && ! wasActive && ! wasFirst)
                for (auto& ch : band.state)
                    for (auto& s : ch)
                        s.reset();
        }
        designed = smoothed;
        outputGain = std::pow (10.0f, smoothed[output] / 20.0f);
    }

    void ParametricEq::process (float* left, float* right, int numSamples) noexcept
    {
        const bool mono = left == right;
        float* channels[2] = { left, right };
        int write = analyserWrite.load (std::memory_order_relaxed);

        for (int offset = 0; offset < numSamples; offset += updateInterval)
        {
            const int n = std::min (updateInterval, numSamples - offset);
            const float previousGain = outputGain;
            updateFilters();

            for (int c = 0; c < (mono ? 1 : 2); ++c)
            {
                float* x = channels[c] + offset;
                const auto run = [c, n] (Band& band, float* d)
                {
                    if (! band.active)
                        return;
                    for (int s = 0; s < band.sections; ++s)
                    {
                        auto& st = band.state[static_cast<size_t> (c)][static_cast<size_t> (s)];
                        const auto& co = band.coeffs[static_cast<size_t> (s)];
                        for (int i = 0; i < n; ++i)
                            d[i] = st.process (co, d[i]);
                    }
                };
                for (size_t b = 0; b < bands.size(); ++b)
                {
                    auto* fade = b == highPassBand ? &slopeFades[0] : b == lowPassBand ? &slopeFades[1] : nullptr;
                    if (fade == nullptr || fade->left == 0)
                    {
                        run (bands[b], x);
                        continue;
                    }
                    std::array<float, updateInterval> before {};
                    std::copy (x, x + n, before.begin());
                    run (fade->old, before.data());
                    run (bands[b], x);
                    for (int i = 0; i < n; ++i)
                    {
                        const float g = static_cast<float> (std::max (0, fade->left - i)) / static_cast<float> (fadeLength);
                        x[i] += (before[static_cast<size_t> (i)] - x[i]) * g;
                    }
                }
                // Ganancia de salida con rampa dentro del trozo
                for (int i = 0; i < n; ++i)
                    x[i] *= previousGain + (outputGain - previousGain) * static_cast<float> (i + 1) / static_cast<float> (n);
            }

            for (auto& fade : slopeFades)
                fade.left = std::max (0, fade.left - n);

            for (int i = 0; i < n; ++i)
            {
                analyser[static_cast<size_t> (write)].store (mono ? left[offset + i] : 0.5f * (left[offset + i] + right[offset + i]),
                                                             std::memory_order_relaxed);
                write = (write + 1) % analyserSize;
            }
        }
        analyserWrite.store (write, std::memory_order_release);
    }

    int ParametricEq::readAnalyser (float* dest, int count) const noexcept
    {
        count = std::clamp (count, 0, analyserSize);
        const int end = analyserWrite.load (std::memory_order_acquire);
        int start = end - count;
        if (start < 0)
            start += analyserSize;
        for (int i = 0; i < count; ++i)
            dest[i] = analyser[static_cast<size_t> ((start + i) % analyserSize)].load (std::memory_order_relaxed);
        return count;
    }
}
