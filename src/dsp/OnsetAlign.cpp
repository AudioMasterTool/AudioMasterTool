#include "dsp/OnsetAlign.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace amt::dsp
{
    namespace
    {
        constexpr double hopSeconds = 0.0025;

        /** Subidas de energía (en decibelios) sumadas en graves, medios y agudos, sin la media. */
        std::vector<double> onsets (const std::vector<float>& x, double rate)
        {
            const auto hop = static_cast<std::size_t> (std::max (1.0, std::round (rate * hopSeconds)));
            const std::size_t frames = x.size() / hop;
            std::vector<double> flux (frames, 0.0);
            // Dos paso-bajos de un polo parten la señal en tres bandas
            const double lowA = 1.0 - std::exp (-2.0 * 3.14159265358979 * 200.0 / rate);
            const double midA = 1.0 - std::exp (-2.0 * 3.14159265358979 * 2500.0 / rate);
            double low = 0.0, mid = 0.0;
            double previous[3] { -70.0, -70.0, -70.0 };
            double smooth[3] { 0.0, 0.0, 0.0 };
            for (std::size_t f = 0; f < frames; ++f)
            {
                double energy[3] { 0.0, 0.0, 0.0 };
                for (std::size_t i = f * hop; i < (f + 1) * hop; ++i)
                {
                    const double v = std::isfinite (x[i]) ? static_cast<double> (x[i]) : 0.0;
                    low += lowA * (v - low);
                    mid += midA * (v - mid);
                    const double bands[3] { low, mid - low, v - mid };
                    for (int b = 0; b < 3; ++b)
                        energy[b] += bands[b] * bands[b];
                }
                for (int b = 0; b < 3; ++b)
                {
                    smooth[b] += 0.35 * (energy[b] / static_cast<double> (hop) - smooth[b]);    // unos 7 ms
                    const double db = 10.0 * std::log10 (smooth[b] + 1.0e-7);
                    flux[f] += std::max (0.0, db - previous[b]);
                    previous[b] = db;
                }
            }
            // Un ataque tocado de otra manera no cae en la misma casilla: se ensancha unos 10 ms a cada lado
            constexpr int width = 5;
            std::vector<double> wide (frames, 0.0);
            for (std::size_t f = 0; f < frames; ++f)
                for (int d = -width + 1; d < width; ++d)
                    if (const auto j = static_cast<long long> (f) + d; j >= 0 && j < static_cast<long long> (frames))
                        wide[f] += flux[static_cast<std::size_t> (j)] * (1.0 - std::abs (d) / static_cast<double> (width));
            flux = std::move (wide);
            double mean = 0.0;
            for (const double v : flux)
                mean += v;
            mean /= std::max<double> (1.0, static_cast<double> (frames));
            for (double& v : flux)
                v -= mean;
            return flux;
        }

        struct Peak { double lag = 0.0, value = 0.0; };

        /** Correlación normalizada de [from, to) de 'a' con 'b' desplazada; el máximo, con parábola entre casillas. */
        Peak best (const std::vector<double>& a, const std::vector<double>& b, std::size_t from, std::size_t to, int maxLag)
        {
            std::vector<double> scores (static_cast<std::size_t> (2 * maxLag + 1), 0.0);
            for (int lag = -maxLag; lag <= maxLag; ++lag)
            {
                double ab = 0.0, aa = 0.0, bb = 0.0;
                for (std::size_t i = from; i < to; ++i)
                {
                    const auto j = static_cast<long long> (i) + lag;
                    if (j < 0 || j >= static_cast<long long> (b.size()))
                        continue;
                    const double y = b[static_cast<std::size_t> (j)];
                    ab += a[i] * y;
                    aa += a[i] * a[i];
                    bb += y * y;
                }
                scores[static_cast<std::size_t> (lag + maxLag)] = aa > 0.0 && bb > 0.0 ? ab / std::sqrt (aa * bb) : 0.0;
            }
            const auto it = std::max_element (scores.begin(), scores.end());
            const auto k = static_cast<std::size_t> (it - scores.begin());
            Peak p { static_cast<double> (k) - maxLag, *it };
            if (k > 0 && k + 1 < scores.size())
            {
                const double l = scores[k - 1], c = scores[k], r = scores[k + 1];
                if (const double d = l - 2.0 * c + r; d < 0.0)
                    p.lag += std::clamp (0.5 * (l - r) / d, -0.5, 0.5);
            }
            return p;
        }
    }

    OnsetOffset measureOnsetOffset (const std::vector<float>& reference, const std::vector<float>& version, double sampleRate, double maxSeconds)
    {
        OnsetOffset out;
        if (sampleRate <= 0.0 || maxSeconds <= 0.0)
            return out;
        const auto a = onsets (reference, sampleRate), b = onsets (version, sampleRate);
        const auto frames = std::min (a.size(), b.size());
        const int maxLag = static_cast<int> (std::ceil (maxSeconds / hopSeconds));
        if (frames < static_cast<std::size_t> (4 * maxLag))
            return out;
        const auto whole = best (a, b, 0, frames, maxLag);
        out.seconds = whole.lag * hopSeconds;
        out.confidence = std::clamp (whole.value, 0.0, 1.0);
        if (frames >= static_cast<std::size_t> (12 * maxLag))
        {
            const auto first = best (a, b, 0, frames / 3, maxLag), last = best (a, b, frames - frames / 3, frames, maxLag);
            if (first.value > 0.25 && last.value > 0.25)
                out.driftSeconds = (last.lag - first.lag) * hopSeconds;
        }
        return out;
    }
}
