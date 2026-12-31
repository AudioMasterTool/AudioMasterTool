#include "transcription/BeatModel.h"

#include "dsp/BeatTracker.h"
#include "dsp/Fft.h"

#include <algorithm>
#include <cmath>

namespace amt::transcription
{
    namespace beatmodel
    {
        namespace
        {
            constexpr int bins = fftSize / 2 + 1;
            constexpr float silent = -1000.0f;

            // Escala mel de Slaney: lineal hasta 1 kHz y logarítmica desde ahí
            constexpr double linearStep = 200.0 / 3.0, logFrom = 1000.0, logFromMel = logFrom / linearStep;
            const double logStep = std::log (6.4) / 27.0;
            double toMel (double hz) { return hz < logFrom ? hz / linearStep : logFromMel + std::log (hz / logFrom) / logStep; }
            double toHz (double mel) { return mel < logFromMel ? mel * linearStep : logFrom * std::exp (logStep * (mel - logFromMel)); }

            /** Filtros triangulares sin normalizar (torchaudio: mel_scale "slaney", norm None, 30..11000 Hz). */
            struct Filter { int first = 0; std::vector<double> weights; };
            std::vector<Filter> melFilters()
            {
                std::vector<double> edges (bands + 2);
                const double low = toMel (30.0), high = toMel (11000.0);
                for (size_t i = 0; i < edges.size(); ++i)
                    edges[i] = toHz (low + (high - low) * static_cast<double> (i) / (bands + 1));
                std::vector<Filter> filters (bands);
                for (size_t b = 0; b < filters.size(); ++b)
                {
                    auto& f = filters[b];
                    f.first = bins;
                    for (int k = 0; k < bins; ++k)
                    {
                        const double hz = static_cast<double> (k) * (sampleRate / 2) / (bins - 1);
                        const double w = std::min ((hz - edges[b]) / (edges[b + 1] - edges[b]),
                                                   (edges[b + 2] - hz) / (edges[b + 2] - edges[b + 1]));
                        if (w <= 0.0)
                            continue;
                        f.first = std::min (f.first, k);
                        f.weights.push_back (w);
                    }
                }
                return filters;
            }
        }

        std::vector<float> spectrogram (const float* mono, std::size_t length)
        {
            constexpr auto half = static_cast<std::ptrdiff_t> (fftSize / 2);
            const auto n = static_cast<std::ptrdiff_t> (length);
            if (mono == nullptr || n < fftSize)
                return {};
            const auto frames = static_cast<size_t> (1 + n / hop);
            static const auto filters = melFilters();
            std::vector<double> window (fftSize), frame (fftSize), magnitudes;
            for (int i = 0; i < fftSize; ++i)
                window[static_cast<size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * i / fftSize);
            const dsp::Fft fft (fftSize);
            const double scale = 1.0 / std::sqrt (static_cast<double> (fftSize));
            std::vector<float> out (frames * bands);
            for (size_t t = 0; t < frames; ++t)
            {
                const auto from = static_cast<std::ptrdiff_t> (t) * hop - half;
                for (int i = 0; i < fftSize; ++i)
                {
                    // Trama centrada; en los extremos, la señal en espejo
                    auto at = from + i;
                    if (at < 0)
                        at = -at;
                    if (at >= n)
                        at = 2 * (n - 1) - at;
                    frame[static_cast<size_t> (i)] = window[static_cast<size_t> (i)] * static_cast<double> (mono[at]);
                }
                fft.magnitudes (frame, magnitudes);
                for (size_t b = 0; b < filters.size(); ++b)
                {
                    double sum = 0.0;
                    for (size_t k = 0; k < filters[b].weights.size(); ++k)
                        sum += filters[b].weights[k] * magnitudes[static_cast<size_t> (filters[b].first) + k];
                    out[t * bands + b] = static_cast<float> (std::log1p (1000.0 * scale * sum));
                }
            }
            return out;
        }

        bool predict (const std::vector<float>& spec, const RunChunk& run, Activations& out)
        {
            const int frames = static_cast<int> (spec.size() / bands);
            if (frames <= 0)
                return false;
            constexpr int step = chunkFrames - 2 * borderFrames;
            std::vector<int> starts;
            for (int s = -borderFrames; s < frames - borderFrames; s += step)
                starts.push_back (s);
            if (starts.empty())
                starts.push_back (-borderFrames);
            if (frames > step)
                starts.back() = frames - (chunkFrames - borderFrames);   // el último, entero hasta el final

            out.beat.assign (static_cast<size_t> (frames), silent);
            out.downbeat.assign (static_cast<size_t> (frames), silent);
            std::vector<float> input, beat, downbeat;
            int written = 0;                                             // en los solapes manda el primer trozo
            for (const int start : starts)
            {
                const int from = std::max (start, 0), to = std::min (start + chunkFrames, frames);
                const int left = std::max (0, -start);
                const int right = std::max (0, std::min (borderFrames, start + chunkFrames - frames));
                const int count = left + (to - from) + right;
                input.assign (static_cast<size_t> (count) * bands, 0.0f);
                std::copy (spec.begin() + static_cast<std::ptrdiff_t> (from) * bands, spec.begin() + static_cast<std::ptrdiff_t> (to) * bands,
                           input.begin() + static_cast<std::ptrdiff_t> (left) * bands);
                if (! run (input, count, beat, downbeat) || beat.size() != static_cast<size_t> (count) || downbeat.size() != beat.size())
                    return false;
                for (int i = borderFrames; i < count - borderFrames; ++i)
                {
                    const int t = start + i;
                    if (t < written || t >= frames)
                        continue;
                    out.beat[static_cast<size_t> (t)] = beat[static_cast<size_t> (i)];
                    out.downbeat[static_cast<size_t> (t)] = downbeat[static_cast<size_t> (i)];
                    written = t + 1;
                }
            }
            return true;
        }

        namespace
        {
            /** Máximos en ±70 ms con probabilidad mayor que 0,5; los contiguos se promedian. En segundos. */
            std::vector<double> peaksOf (const std::vector<float>& x)
            {
                std::vector<double> out;
                const int n = static_cast<int> (x.size());
                double mean = 0.0;
                int count = 0;
                for (int i = 0; i < n; ++i)
                {
                    const float v = x[static_cast<size_t> (i)];
                    if (! (v > 0.0f))
                        continue;
                    bool top = true;
                    for (int k = std::max (0, i - 3); k <= std::min (n - 1, i + 3) && top; ++k)
                        top = x[static_cast<size_t> (k)] <= v;
                    if (! top)
                        continue;
                    if (count > 0 && i - mean <= 1.0)
                        mean += (i - mean) / ++count;
                    else
                    {
                        if (count > 0)
                            out.push_back (mean / framesPerSecond);
                        mean = i;
                        count = 1;
                    }
                }
                if (count > 0)
                    out.push_back (mean / framesPerSecond);
                return out;
            }
        }

        Peaks pickPeaks (const Activations& activations)
        {
            Peaks peaks;
            peaks.beats = peaksOf (activations.beat);
            if (peaks.beats.empty())
                return peaks;
            for (const double d : peaksOf (activations.downbeat))
                peaks.downbeats.push_back (*std::min_element (peaks.beats.begin(), peaks.beats.end(),
                                                              [d] (double a, double b) { return std::abs (a - d) < std::abs (b - d); }));
            peaks.downbeats.erase (std::unique (peaks.downbeats.begin(), peaks.downbeats.end()), peaks.downbeats.end());
            return peaks;
        }
    }

    // =====================================================================================
    MeterGrid buildMeterGrid (const beatmodel::Peaks& peaks, double duration)
    {
        MeterGrid out;
        const auto& detected = peaks.beats;
        if (detected.size() < 8 || duration <= 0.0)
            return out;
        std::vector<double> gaps;
        for (size_t i = 1; i < detected.size(); ++i)
            gaps.push_back (detected[i] - detected[i - 1]);
        auto middle = gaps.begin() + static_cast<std::ptrdiff_t> (gaps.size() / 2);
        std::nth_element (gaps.begin(), middle, gaps.end());
        const double median = *middle;
        if (median < 0.15 || median > 3.0)
            return out;

        // Sin huecos ni pulsos de más, siguiendo el tempo local
        std::vector<double> beats { detected.front() };
        double period = median;
        size_t kept = 1;
        for (size_t i = 1; i < detected.size(); ++i)
        {
            const double gap = detected[i] - beats.back();
            if (gap < 0.6 * period)
                continue;                                        // pulso de más
            const int steps = std::max (1, static_cast<int> (std::lround (gap / period)));
            const double from = beats.back();
            for (int k = 1; k <= steps; ++k)
                beats.push_back (from + gap * k / steps);
            if (steps == 1)
                ++kept;
            period = std::clamp (0.7 * period + 0.3 * gap / steps, median / 1.6, median * 1.6);
        }
        if (beats.size() < 8)
            return out;

        // El modelo da los pulsos redondeados a 20 ms: recta local por cada cinco
        auto smooth = beats;
        for (size_t i = 0; i < beats.size(); ++i)
        {
            const size_t reach = std::min<size_t> ({ 2, i, beats.size() - 1 - i });
            double sum = 0.0;
            for (size_t k = i - reach; k <= i + reach; ++k)
                sum += beats[k];
            const double mean = sum / static_cast<double> (2 * reach + 1);
            // Solo corrige el redondeo: un cambio de tempo de verdad se respeta
            smooth[i] = beats[i] + std::clamp (mean - beats[i], -0.012, 0.012);
        }
        out.beats = dsp::extendBeatGrid (smooth, duration);
        out.bpm = dsp::beatsTempo (smooth);
        out.confidence = std::clamp (static_cast<double> (kept) / static_cast<double> (std::max (beats.size(), detected.size())), 0.0, 1.0);
        if (out.beats.size() < 8 || out.bpm <= 0.0)
            return {};

        // Compás y fase: los que mejor coinciden con los primeros tiempos (medida F)
        std::vector<int> downbeats;
        for (const double d : peaks.downbeats)
        {
            const double index = dsp::beatIndexAt (out.beats, d);
            const int nearest = static_cast<int> (std::lround (index));
            if (std::abs (index - nearest) < 0.3 && (downbeats.empty() || downbeats.back() != nearest))
                downbeats.push_back (nearest);
        }
        if (downbeats.size() < 3)
            return out;
        const int first = downbeats.front(), last = downbeats.back();
        int phase = 0;
        for (int bar = 2; bar <= 7; ++bar)
        {
            std::vector<int> hits (static_cast<size_t> (bar), 0);
            for (const int d : downbeats)
                ++hits[static_cast<size_t> (((d % bar) + bar) % bar)];
            const int p = static_cast<int> (std::max_element (hits.begin(), hits.end()) - hits.begin());
            int expected = 0;
            for (int i = first; i <= last; ++i)
                expected += ((i % bar) + bar) % bar == p ? 1 : 0;
            const double score = 2.0 * hits[static_cast<size_t> (p)] / static_cast<double> (static_cast<int> (downbeats.size()) + std::max (1, expected));
            if (score > out.meterConfidence + 1.0e-9)
            {
                out.meterConfidence = score;
                out.beatsPerBar = bar;
                phase = p;
            }
        }
        // Dos pulsos lentos por compás: casi siempre es un 4/4 contado a la mitad
        constexpr double slowTwo = 80.0;
        if (out.beatsPerBar == 2 && out.bpm < slowTwo)
        {
            out.beats = dsp::rescaleBeats (out.beats, 2.0);
            out.bpm *= 2.0;
            out.beatsPerBar = 4;
            phase *= 2;
        }
        size_t index = static_cast<size_t> (phase);
        while (index + 1 < out.beats.size() && out.beats[index] < 0.0)
            index += static_cast<size_t> (out.beatsPerBar);
        out.firstDownbeat = std::max (0.0, out.beats[std::min (index, out.beats.size() - 1)]);
        return out;
    }
}
