#include "dsp/BeatTracker.h"

#include "dsp/TempoEstimator.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace amt::dsp
{
    std::vector<double> trackBeats (const std::vector<double>& onset, double fps, double bpm, double tightness)
    {
        std::vector<double> times;
        const int n = static_cast<int> (onset.size());
        if (fps <= 0.0 || bpm <= 0.0 || n < 4)
            return times;
        const int period = static_cast<int> (std::lround (60.0 * fps / bpm));
        if (period < 2 || period * 2 >= n)
            return times;

        // 1. Envolvente normalizada (desviación típica) y suavizada con una gaussiana del periodo
        double mean = 0.0;
        for (double v : onset)
            mean += v;
        mean /= n;
        double var = 0.0;
        for (double v : onset)
            var += (v - mean) * (v - mean);
        const double sd = std::sqrt (var / (n - 1)) + 1e-12;

        std::vector<double> kernel (static_cast<size_t> (2 * period + 1));
        for (int d = -period; d <= period; ++d)
        {
            const double x = d * 32.0 / period;
            kernel[static_cast<size_t> (d + period)] = std::exp (-0.5 * x * x);
        }
        std::vector<double> local (static_cast<size_t> (n), 0.0);
        for (int t = 0; t < n; ++t)
        {
            double acc = 0.0;
            for (int d = -period; d <= period; ++d)
                if (t - d >= 0 && t - d < n)
                    acc += onset[static_cast<size_t> (t - d)] / sd * kernel[static_cast<size_t> (d + period)];
            local[static_cast<size_t> (t)] = acc;
        }
        const double localMax = *std::max_element (local.begin(), local.end());
        if (localMax <= 0.0)
            return times;

        // 2. Programación dinámica: el pulso anterior está entre 2 y 0,5 periodos antes
        const int from = 2 * period;
        const int to = static_cast<int> (std::lround (period / 2.0));
        std::vector<double> penalty;
        for (int back = from; back >= to; --back)
        {
            const double l = std::log (static_cast<double> (back) / period);
            penalty.push_back (-tightness * l * l);
        }
        std::vector<double> cumulative (static_cast<size_t> (n), 0.0);
        std::vector<int> backlink (static_cast<size_t> (n), -1);
        bool firstBeat = true;
        for (int i = 0; i < n; ++i)
        {
            double best = -1e300;
            int bestIndex = -1;
            for (size_t j = 0; j < penalty.size(); ++j)
            {
                const int prev = i - from + static_cast<int> (j);
                const double candidate = penalty[j] + (prev >= 0 ? cumulative[static_cast<size_t> (prev)] : 0.0);
                if (candidate > best)
                {
                    best = candidate;
                    bestIndex = prev;
                }
            }
            const double score = local[static_cast<size_t> (i)];
            cumulative[static_cast<size_t> (i)] = score + best;
            if (firstBeat && score < 0.01 * localMax)
                backlink[static_cast<size_t> (i)] = -1;
            else
            {
                backlink[static_cast<size_t> (i)] = bestIndex;
                firstBeat = false;
            }
        }

        // 3. Último pulso: el último máximo local que supera la mitad de la mediana de los máximos
        std::vector<double> maxima;
        std::vector<char> isMax (static_cast<size_t> (n), 0);
        for (int i = 0; i < n; ++i)
        {
            const double v = cumulative[static_cast<size_t> (i)];
            const bool left = i == 0 || v > cumulative[static_cast<size_t> (i - 1)];
            const bool right = i == n - 1 || v >= cumulative[static_cast<size_t> (i + 1)];
            if (left && right)
            {
                isMax[static_cast<size_t> (i)] = 1;
                maxima.push_back (v);
            }
        }
        if (maxima.empty())
            return times;
        std::nth_element (maxima.begin(), maxima.begin() + static_cast<std::ptrdiff_t> (maxima.size() / 2), maxima.end());
        const double median = maxima[maxima.size() / 2];
        int last = -1;
        for (int i = n - 1; i >= 0; --i)
            if (isMax[static_cast<size_t> (i)] != 0 && 2.0 * cumulative[static_cast<size_t> (i)] > median)
            {
                last = i;
                break;
            }
        if (last < 0)
            return times;

        std::vector<int> beats { last };
        while (backlink[static_cast<size_t> (beats.back())] >= 0)
            beats.push_back (backlink[static_cast<size_t> (beats.back())]);
        std::reverse (beats.begin(), beats.end());

        // 4. Fuera los pulsos flojos de los extremos
        const size_t count = beats.size();
        std::vector<double> smooth (count, 0.0);
        const double hannWeights[5] = { 0.0, 0.5, 1.0, 0.5, 0.0 };   // scipy.signal.hann(5)
        for (size_t b = 0; b < count; ++b)
            for (int d = -2; d <= 2; ++d)
            {
                const auto k = static_cast<std::int64_t> (b) - d;
                if (k >= 0 && k < static_cast<std::int64_t> (count))
                    smooth[b] += local[static_cast<size_t> (beats[static_cast<size_t> (k)])] * hannWeights[d + 2];
            }
        double sumSquares = 0.0;
        for (double v : smooth)
            sumSquares += v * v;
        const double threshold = 0.5 * std::sqrt (sumSquares / static_cast<double> (count));
        size_t first = 0, end = count;
        while (first < count && smooth[first] <= threshold)
            ++first;
        while (end > first && smooth[end - 1] <= threshold)
            --end;

        for (size_t b = first; b < end; ++b)
            times.push_back (beats[b] / fps);
        return times;
    }

    double beatsTempo (const std::vector<double>& beats)
    {
        if (beats.size() < 2)
            return 0.0;
        std::vector<double> d;
        for (size_t i = 1; i < beats.size(); ++i)
            d.push_back (beats[i] - beats[i - 1]);
        std::nth_element (d.begin(), d.begin() + static_cast<std::ptrdiff_t> (d.size() / 2), d.end());
        const double median = d[d.size() / 2];
        if (! (median > 0.0))
            return 0.0;

        // Con tempo estable, la recta ajustada a todos los pulsos da el tempo con centésimas
        // (la mediana de los intervalos tiene la resolución de las tramas del análisis, 10 ms)
        if (beats.size() >= 8)
        {
            const auto n = static_cast<double> (beats.size());
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            for (size_t k = 0; k < beats.size(); ++k)
            {
                const auto x = static_cast<double> (k);
                sx += x; sy += beats[k]; sxx += x * x; sxy += x * beats[k];
            }
            const double period = (n * sxy - sx * sy) / (n * sxx - sx * sx);
            const double intercept = (sy - period * sx) / n;
            double worst = 0.0;
            for (size_t k = 0; k < beats.size(); ++k)
                worst = std::max (worst, std::abs (beats[k] - (intercept + period * static_cast<double> (k))));
            if (period > 0.0 && worst < 0.035 && std::abs (period / median - 1.0) < 0.05)
                return 60.0 / period;
        }
        return 60.0 / median;
    }

    std::vector<double> extendBeatGrid (const std::vector<double>& beats, double duration)
    {
        if (beats.size() < 2 || duration <= 0.0)
            return beats;
        const double period = 60.0 / beatsTempo (beats);
        std::vector<double> before;
        for (double t = beats.front() - period; t >= -0.02 * period; t -= period)
            before.push_back (std::max (0.0, t));
        std::vector<double> out (before.rbegin(), before.rend());
        for (double b : beats)
            if (b < duration)
                out.push_back (b);
        for (double t = out.back() + period; t < duration - 0.02 * period; t += period)
            out.push_back (t);
        return out;
    }

    double beatIndexAt (const std::vector<double>& beats, double seconds) noexcept
    {
        const size_t n = beats.size();
        if (n < 2)
            return 0.0;
        if (seconds <= beats.front())
            return (seconds - beats.front()) / std::max (1.0e-6, beats[1] - beats[0]);
        if (seconds >= beats.back())
            return static_cast<double> (n - 1) + (seconds - beats.back()) / std::max (1.0e-6, beats[n - 1] - beats[n - 2]);
        const auto k = static_cast<size_t> (std::upper_bound (beats.begin(), beats.end(), seconds) - beats.begin()) - 1;
        return static_cast<double> (k) + (seconds - beats[k]) / std::max (1.0e-6, beats[k + 1] - beats[k]);
    }

    double beatTimeAt (const std::vector<double>& beats, double index) noexcept
    {
        const size_t n = beats.size();
        if (n < 2)
            return n == 1 ? beats.front() : 0.0;
        if (index <= 0.0)
            return beats.front() + index * (beats[1] - beats[0]);
        if (index >= static_cast<double> (n - 1))
            return beats.back() + (index - static_cast<double> (n - 1)) * (beats[n - 1] - beats[n - 2]);
        const auto k = static_cast<size_t> (index);
        return beats[k] + (index - static_cast<double> (k)) * (beats[k + 1] - beats[k]);
    }

    double phaseAlignedPosition (const std::vector<double>& otherBeats, double otherPosition,
                                 const std::vector<double>& ownBeats, double ownPosition, double ownBeatsPerOtherBeat)
    {
        if (otherBeats.size() < 2 || ownBeats.size() < 2 || ! (ownBeatsPerOtherBeat > 0.0))
            return ownPosition;
        // Fase que debe tener la canción propia: lo que lleva sonado la otra, en pulsos propios
        const double otherIndex = beatIndexAt (otherBeats, otherPosition);
        const double scaled = otherIndex * ownBeatsPerOtherBeat;
        const double phase = scaled - std::floor (scaled);
        const double ownIndex = beatIndexAt (ownBeats, ownPosition);
        const double base = std::floor (ownIndex);
        double best = ownPosition, bestDistance = 1.0e300;
        for (double k : { base - 1.0, base, base + 1.0 })
        {
            const double t = beatTimeAt (ownBeats, k + phase);
            if (std::abs (t - ownPosition) < bestDistance)
            {
                bestDistance = std::abs (t - ownPosition);
                best = t;
            }
        }
        return best;
    }

    BeatGrid detectBeats (const float* mono, std::size_t length, double sampleRate)
    {
        BeatGrid grid;
        if (mono == nullptr || length == 0 || sampleRate <= 0.0)
            return grid;
        double fps = 0.0;
        const auto envelope = onsetEnvelope (mono, length, sampleRate, fps);
        const auto tempo = estimateTempoFromEnvelope (envelope, fps);
        if (tempo.bpm <= 0.0)
            return grid;
        const auto tracked = trackBeats (envelope, fps, tempo.bpm);
        if (tracked.size() < 4)
            return grid;
        grid.bpm = beatsTempo (tracked);
        grid.confidence = tempo.confidence;
        grid.beats = extendBeatGrid (tracked, static_cast<double> (length) / sampleRate);
        return grid;
    }

    std::vector<double> rescaleBeats (const std::vector<double>& beats, double factor, int phase)
    {
        std::vector<double> out;
        if (beats.size() < 2)
        {
            out.assign (beats.begin(), beats.end());
            return out;
        }
        if (std::abs (factor - 2.0) < 1e-9)
        {
            for (size_t i = 0; i + 1 < beats.size(); ++i)
            {
                out.push_back (beats[i]);
                out.push_back (0.5 * (beats[i] + beats[i + 1]));
            }
            out.push_back (beats.back());
            return out;
        }
        if (std::abs (factor - 0.5) < 1e-9)
        {
            for (size_t i = static_cast<size_t> (std::clamp (phase, 0, 1)); i < beats.size(); i += 2)
                out.push_back (beats[i]);
            return out;
        }
        return beats;
    }
}
