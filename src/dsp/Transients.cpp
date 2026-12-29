#include "dsp/Transients.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp
{
    std::vector<Transient> findTransients (const float* mono, std::size_t length, double sampleRate, double sensitivity)
    {
        std::vector<Transient> found;
        const auto hop = static_cast<std::size_t> (std::max (1.0, std::round (sampleRate * 0.002)));
        if (mono == nullptr || sampleRate <= 0.0 || length < 8 * hop)
            return found;
        sensitivity = std::clamp (sensitivity, 0.0, 1.0);
        const std::size_t frames = length / hop;

        // Subida de cada banda (dB) entre lo de ahora y lo de hace un momento
        constexpr int bands = 4;
        const double edges[bands - 1] { 180.0, 1200.0, 5000.0 };
        double filter[bands - 1] {}, coefficient[bands - 1];
        for (int b = 0; b < bands - 1; ++b)
            coefficient[b] = 1.0 - std::exp (-2.0 * 3.14159265358979 * std::min (edges[b], 0.45 * sampleRate) / sampleRate);
        std::vector<std::vector<double>> level (bands, std::vector<double> (frames));
        double loudest = 0.0;
        for (std::size_t f = 0; f < frames; ++f)
        {
            double energy[bands] {};
            for (std::size_t i = f * hop; i < (f + 1) * hop; ++i)
            {
                const double v = std::isfinite (mono[i]) ? static_cast<double> (mono[i]) : 0.0;
                double previous = 0.0;
                for (int b = 0; b < bands - 1; ++b)
                {
                    filter[b] += coefficient[b] * (v - filter[b]);
                    const double band = filter[b] - previous;
                    energy[b] += band * band;
                    previous = filter[b];
                }
                energy[bands - 1] += (v - previous) * (v - previous);
            }
            for (int b = 0; b < bands; ++b)
            {
                level[static_cast<std::size_t> (b)][f] = energy[b] / static_cast<double> (hop);
                loudest = std::max (loudest, energy[b] / static_cast<double> (hop));
            }
        }
        if (loudest < 1.0e-9)
            return found;
        const double quiet = loudest * 1.0e-6;          // por debajo de -60 dB del pico no se escucha un ataque
        std::vector<double> rise (frames, 0.0);
        const std::size_t back = 4;                     // 8 ms
        for (std::size_t f = 1; f < frames; ++f)
            for (int b = 0; b < bands; ++b)
            {
                const auto& x = level[static_cast<std::size_t> (b)];
                double before = 0.0;
                const auto n = std::min (back, f);
                for (std::size_t k = 1; k <= n; ++k)
                    before = std::max (before, x[f - k]);
                const double now = 0.5 * (x[f] + x[std::min (frames - 1, f + 1)]);
                const double db = 10.0 * std::log10 ((now + quiet) / (before + quiet));
                // Una subida enorme desde el silencio no vale más que un golpe claro; una banda floja pesa menos
                const double weight = std::sqrt (std::sqrt (std::min (1.0, now / loudest)));
                rise[f] += std::clamp (db, 0.0, 18.0) * weight;
            }

        // Picos por encima de lo que se mueve la música alrededor
        const double threshold = 13.0 - 10.5 * sensitivity;
        const auto around = static_cast<std::size_t> (0.15 * sampleRate / static_cast<double> (hop));
        const auto apart = static_cast<std::size_t> (0.045 * sampleRate / static_cast<double> (hop));
        std::vector<double> sum (frames + 1, 0.0);
        for (std::size_t f = 0; f < frames; ++f)
            sum[f + 1] = sum[f] + rise[f];
        double strongest = 0.0;
        std::vector<std::pair<std::size_t, double>> peaks;
        for (std::size_t f = 0; f < frames; ++f)
        {
            const auto a = f > around ? f - around : 0, b = std::min (frames, f + around);
            const double local = (sum[b] - sum[a]) / static_cast<double> (b - a);
            if (rise[f] < threshold + 1.1 * local)
                continue;
            const auto from = f > apart / 2 ? f - apart / 2 : 0, to = std::min (frames, f + apart / 2 + 1);
            if (std::any_of (rise.begin() + static_cast<std::ptrdiff_t> (from), rise.begin() + static_cast<std::ptrdiff_t> (to), [&] (double v) { return v > rise[f]; }))
                continue;
            if (! peaks.empty() && f - peaks.back().first < apart)
            {
                if (rise[f] > peaks.back().second)
                    peaks.back() = { f, rise[f] };
                continue;
            }
            peaks.emplace_back (f, rise[f]);
        }
        for (const auto& p : peaks)
            strongest = std::max (strongest, p.second);

        for (const auto& [frame, value] : peaks)
        {
            // El sitio exacto: hacia atrás desde el máximo del golpe hasta donde la onda aún está en calma
            const auto centre = frame * hop;
            const auto from = centre > 6 * hop ? centre - 6 * hop : 0, to = std::min (length, centre + 5 * hop);
            float peak = 0.0f;
            std::size_t top = from;
            for (std::size_t i = from; i < to; ++i)
                if (std::abs (mono[i]) > peak)
                {
                    peak = std::abs (mono[i]);
                    top = i;
                }
            float before = 0.0f;
            for (std::size_t i = from; i < std::min (to, from + 2 * hop); ++i)
                before = std::max (before, std::abs (mono[i]));
            const float limit = std::max (peak * 0.12f, std::min (before * 1.15f, peak * 0.7f));
            std::size_t start = top;
            const auto calm = std::max<std::size_t> (1, hop / 2);
            std::size_t below = 0;
            for (std::size_t i = top + 1; i-- > from;)
            {
                if (std::abs (mono[i]) > limit)
                {
                    start = i;
                    below = 0;
                }
                else if (++below > calm)
                    break;
            }
            const auto at = static_cast<std::int64_t> (start);
            if (found.empty() || at - found.back().sample > static_cast<std::int64_t> (0.03 * sampleRate))
                found.push_back ({ at, value / strongest });
        }
        return found;
    }
}
