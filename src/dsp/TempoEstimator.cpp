#include "dsp/TempoEstimator.h"

#include "dsp/Fft.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace amt::dsp
{
    namespace
    {
        /** Resta la media local (medio segundo) y quita los negativos. */
        std::vector<double> removeLocalMean (const std::vector<double>& envelope, double framesPerSecond)
        {
            const int radius = std::max (1, static_cast<int> (std::lround (framesPerSecond * 0.25)));
            std::vector<double> prefix (envelope.size() + 1, 0.0);
            for (size_t i = 0; i < envelope.size(); ++i)
                prefix[i + 1] = prefix[i] + envelope[i];
            std::vector<double> out (envelope.size());
            for (size_t i = 0; i < envelope.size(); ++i)
            {
                const size_t from = i >= static_cast<size_t> (radius) ? i - static_cast<size_t> (radius) : 0;
                const size_t to = std::min (envelope.size(), i + static_cast<size_t> (radius) + 1);
                const double mean = (prefix[to] - prefix[from]) / static_cast<double> (to - from);
                out[i] = std::max (0.0, envelope[i] - mean);
            }
            return out;
        }
    }

    std::vector<double> onsetEnvelope (const float* mono, std::size_t length, double sampleRate, double& framesPerSecond)
    {
        framesPerSecond = 0.0;
        std::vector<double> envelope;
        if (mono == nullptr || length == 0 || sampleRate < 1000.0)
            return envelope;

        const int hop = std::max (1, static_cast<int> (std::lround (sampleRate / 100.0)));
        // Ventana corta (unos 23 ms): una más larga "ve" los golpes antes de que lleguen y adelanta la fase
        const int size = Fft::nextPowerOfTwo (static_cast<int> (std::lround (sampleRate * 0.0232)));
        framesPerSecond = sampleRate / hop;
        const Fft fft (size);
        const double pi = std::acos (-1.0);
        std::vector<double> window (static_cast<size_t> (size));
        for (int i = 0; i < size; ++i)
            window[static_cast<size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * pi * i / size);

        const auto frames = static_cast<std::size_t> (length / static_cast<std::size_t> (hop)) + 1;
        envelope.assign (frames, 0.0);
        std::vector<double> input (static_cast<size_t> (size)), magnitude, previous;
        for (std::size_t t = 0; t < frames; ++t)
        {
            // Trama centrada en t·hop
            const auto centre = static_cast<std::int64_t> (t) * hop;
            for (int i = 0; i < size; ++i)
            {
                const std::int64_t s = centre - size / 2 + i;
                const double x = (s >= 0 && s < static_cast<std::int64_t> (length)) ? mono[s] : 0.0;
                input[static_cast<size_t> (i)] = x * window[static_cast<size_t> (i)];
            }
            fft.magnitudes (input, magnitude);
            for (auto& m : magnitude)
                m = std::log1p (100.0 * m);
            if (! previous.empty())
            {
                double flux = 0.0;
                for (size_t k = 0; k < magnitude.size(); ++k)
                    flux += std::max (0.0, magnitude[k] - previous[k]);
                envelope[t] = flux;
            }
            previous.swap (magnitude);
        }

        return removeLocalMean (envelope, framesPerSecond);
    }

    TempoEstimate estimateTempoFromEnvelope (const std::vector<double>& env, double fps, const TempoOptions& options)
    {
        TempoEstimate result;
        if (fps <= 0.0 || env.size() < 8 || options.minBpm <= 0.0 || options.maxBpm <= options.minBpm)
            return result;
        const int minLag = std::max (1, static_cast<int> (std::floor (60.0 * fps / options.maxBpm)));
        const int maxLag = static_cast<int> (std::ceil (60.0 * fps / options.minBpm));
        const int n = static_cast<int> (env.size());
        if (maxLag + 2 >= n)
            return result;

        double energy = 0.0;
        for (double v : env)
            energy += v * v;
        if (energy <= 0.0)
            return result;

        // Autocorrelación normalizada por el número de productos
        std::vector<double> ac (static_cast<size_t> (maxLag + 2), 0.0);
        for (int lag = std::max (1, minLag - 1); lag <= maxLag + 1; ++lag)
        {
            double sum = 0.0;
            for (int t = 0; t + lag < n; ++t)
                sum += env[static_cast<size_t> (t)] * env[static_cast<size_t> (t + lag)];
            ac[static_cast<size_t> (lag)] = sum / static_cast<double> (n - lag);
        }
        const double ac0 = energy / n;

        auto weighted = [&] (int lag)
        {
            const double bpm = 60.0 * fps / lag;
            const double octaves = std::log2 (bpm / options.centreBpm) / options.octaveDeviation;
            return ac[static_cast<size_t> (lag)] * std::exp (-0.5 * octaves * octaves);
        };
        int best = minLag;
        for (int lag = minLag; lag <= maxLag; ++lag)
            if (weighted (lag) > weighted (best))
                best = lag;
        if (ac[static_cast<size_t> (best)] <= 0.0)
            return result;

        // Interpolación parabólica sobre la autocorrelación ponderada
        double lag = best;
        if (best > minLag && best < maxLag)
        {
            const double a = weighted (best - 1), b = weighted (best), c = weighted (best + 1);
            const double denom = a - 2.0 * b + c;
            if (denom < 0.0)
                lag = best + std::clamp (0.5 * (a - c) / denom, -0.5, 0.5);
        }
        result.bpm = 60.0 * fps / lag;
        result.confidence = std::clamp (ac[static_cast<size_t> (best)] / ac0, 0.0, 1.0);

        // Tempo y fase juntos: el peine de pulsos (sobre la envolvente suavizada e interpolada)
        // que más energía de inicios recoge por pulso, buscando el periodo a ±2 % con pasos
        // finos. Un periodo con error de una trama acumula deriva y desplaza la fase.
        std::vector<double> smooth (env.size(), 0.0);
        {
            constexpr int radius = 3;
            double kernel[2 * radius + 1];
            double ksum = 0.0;
            for (int d = -radius; d <= radius; ++d)
                ksum += kernel[d + radius] = std::exp (-0.5 * (d / 1.5) * (d / 1.5));
            for (int t = 0; t < n; ++t)
            {
                double v = 0.0;
                for (int d = -radius; d <= radius; ++d)
                    if (t + d >= 0 && t + d < n)
                        v += env[static_cast<size_t> (t + d)] * kernel[d + radius];
                smooth[static_cast<size_t> (t)] = v / ksum;
            }
        }
        auto comb = [&smooth, n] (double period, double phase)
        {
            double sum = 0.0;
            int count = 0;
            for (double pos = phase; pos < n - 1; pos += period, ++count)
            {
                const auto i = static_cast<size_t> (pos);
                const double frac = pos - static_cast<double> (i);
                sum += smooth[i] * (1.0 - frac) + smooth[i + 1] * frac;
            }
            return count > 0 ? sum / count : 0.0;
        };
        double bestPeriod = lag, bestPhase = 0.0, bestScore = -1.0;
        for (int step = -40; step <= 40; ++step)
        {
            const double period = lag * (1.0 + step * 0.0005);
            for (double phase = 0.0; phase < period; phase += 0.25)
            {
                const double score = comb (period, phase);
                if (score > bestScore)
                {
                    bestScore = score;
                    bestPeriod = period;
                    bestPhase = phase;
                }
            }
        }
        result.bpm = 60.0 * fps / bestPeriod;
        const double period = bestPeriod;
        result.firstBeat = std::fmod (bestPhase + period, period) / fps;
        return result;
    }

    std::vector<TempoEstimate> tempoCandidates (const std::vector<double>& env, double fps, int count, const TempoOptions& options)
    {
        std::vector<TempoEstimate> list;
        const int n = static_cast<int> (env.size());
        if (fps <= 0.0 || options.minBpm <= 0.0 || options.maxBpm <= options.minBpm)
            return list;
        const int minLag = std::max (2, static_cast<int> (std::floor (60.0 * fps / options.maxBpm)));
        const int maxLag = static_cast<int> (std::ceil (60.0 * fps / options.minBpm));
        if (maxLag + 2 >= n)
            return list;
        double energy = 0.0;
        for (const double v : env)
            energy += v * v;
        if (energy <= 0.0)
            return list;
        std::vector<double> ac (static_cast<size_t> (maxLag + 2), 0.0);
        for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
        {
            double sum = 0.0;
            for (int t = 0; t + lag < n; ++t)
                sum += env[static_cast<size_t> (t)] * env[static_cast<size_t> (t + lag)];
            ac[static_cast<size_t> (lag)] = sum / static_cast<double> (n - lag) / (energy / n);
        }
        struct Peak { TempoEstimate tempo; double score; };
        std::vector<Peak> peaks;
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            const double a = ac[static_cast<size_t> (lag - 1)], b = ac[static_cast<size_t> (lag)], c = ac[static_cast<size_t> (lag + 1)];
            if (b < a || b < c || b <= 0.0)
                continue;
            const double bend = a - 2.0 * b + c;
            const double exact = lag + (bend < 0.0 ? std::clamp (0.5 * (a - c) / bend, -0.5, 0.5) : 0.0);
            TempoEstimate t;
            t.bpm = 60.0 * fps / exact;
            t.confidence = std::clamp (b, 0.0, 1.0);
            const double octaves = std::log2 (t.bpm / options.centreBpm) / options.octaveDeviation;
            peaks.push_back ({ t, b * std::exp (-0.5 * octaves * octaves) });
        }
        std::sort (peaks.begin(), peaks.end(), [] (const Peak& x, const Peak& y) { return x.score > y.score; });
        for (const auto& peak : peaks)
        {
            if (static_cast<int> (list.size()) >= count)
                break;
            if (std::none_of (list.begin(), list.end(), [&peak] (const TempoEstimate& t) { return std::abs (std::log2 (t.bpm / peak.tempo.bpm)) < 0.06; }))
                list.push_back (peak.tempo);
        }
        return list;
    }

    TempoEstimate estimateTempo (const float* mono, std::size_t length, double sampleRate, const TempoOptions& options)
    {
        double fps = 0.0;
        const auto env = onsetEnvelope (mono, length, sampleRate, fps);
        return estimateTempoFromEnvelope (env, fps, options);
    }

    double refineTempo (const std::vector<double>& envelope, double fps, double bpm)
    {
        const auto n = envelope.size();
        if (bpm <= 0.0 || fps <= 0.0 || n < 16)
            return bpm;
        double mean = 0.0;
        for (const double x : envelope)
            mean += x;
        mean /= static_cast<double> (n);
        const auto correlation = [&] (std::size_t lag)
        {
            double sum = 0.0;
            for (std::size_t i = 0; i + lag < n; ++i)
                sum += (envelope[i] - mean) * (envelope[i + lag] - mean);
            return sum / static_cast<double> (n - lag);
        };
        const double energy = correlation (0);
        double period = 60.0 * fps / bpm;
        for (int beats = 2; beats <= 64; beats *= 2)
        {
            // Lo que puede fallar todavía: una trama repartida entre los pulsos de la vuelta anterior
            const double centre = period * beats;
            const auto from = static_cast<std::size_t> (std::max (1.0, std::floor (centre - 3.0))), to = static_cast<std::size_t> (std::ceil (centre + 3.0));
            if (to + 1 >= n / 2)
                break;
            std::size_t best = from;
            double top = -1.0e30;
            for (std::size_t lag = from; lag <= to; ++lag)
                if (const double c = correlation (lag); c > top)
                {
                    top = c;
                    best = lag;
                }
            if (top < 0.1 * energy || best == from || best == to)
                break;
            const double a = correlation (best - 1), b = correlation (best + 1), curve = a - 2.0 * top + b;
            period = (static_cast<double> (best) + (curve < 0.0 ? 0.5 * (a - b) / curve : 0.0)) / beats;
        }
        const double refined = 60.0 * fps / period;
        return std::abs (refined / bpm - 1.0) < 0.03 ? refined : bpm;
    }
}
