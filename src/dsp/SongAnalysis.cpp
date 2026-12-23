#include "dsp/SongAnalysis.h"

#include "dsp/BeatTracker.h"
#include "dsp/Loudness.h"
#include "dsp/TempoEstimator.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp
{
    namespace
    {
        /** Un segmento por pulso (o cada medio segundo si no hay pulso), con su cromagrama y nivel. */
        void buildSegments (SongAnalysis& a)
        {
            a.segments.clear();
            a.beatAccent.clear();
            const auto& ch = a.chromagram;
            if (ch.numFrames() == 0 || a.duration <= 0.0)
                return;

            std::vector<double> bounds;
            if (a.beats.size() >= 2)
            {
                if (a.beats.front() > 0.1)
                    bounds.push_back (0.0);
                bounds.insert (bounds.end(), a.beats.begin(), a.beats.end());
            }
            else
                for (double t = 0.0; t < a.duration; t += 0.5)
                    bounds.push_back (t);
            bounds.push_back (a.duration);

            for (size_t i = 0; i + 1 < bounds.size(); ++i)
            {
                ChromaSegment seg;
                seg.start = bounds[i];
                seg.end = bounds[i + 1];
                if (seg.end - seg.start < 1e-3)
                    continue;
                seg.treble = averageChroma (ch.treble, ch.framesPerSecond, seg.start, seg.end);
                seg.bass = averageChroma (ch.bass, ch.framesPerSecond, seg.start, seg.end);

                // Nivel: la mediana de las tramas (las ventanas largas "ven" el golpe siguiente)
                const auto last = static_cast<long long> (ch.numFrames()) - 1;
                const auto from = std::clamp (static_cast<long long> (std::ceil (seg.start * ch.framesPerSecond)), 0LL, last);
                const auto to = std::clamp (static_cast<long long> (std::ceil (seg.end * ch.framesPerSecond)), from + 1, last + 1);
                std::vector<float> levels (ch.levelDb.begin() + from, ch.levelDb.begin() + to);
                std::nth_element (levels.begin(), levels.begin() + static_cast<std::ptrdiff_t> (levels.size() / 2), levels.end());
                seg.levelDb = levels[levels.size() / 2];
                a.segments.push_back (seg);
            }

            // Acento de cada pulso: el máximo de la envolvente de inicios a ±30 ms
            if (a.onsetFps > 0.0)
                for (double b : a.beats)
                {
                    const auto centre = static_cast<long long> (std::llround (b * a.onsetFps));
                    const auto radius = static_cast<long long> (std::llround (0.03 * a.onsetFps));
                    double best = 0.0;
                    for (auto f = centre - radius; f <= centre + radius; ++f)
                        if (f >= 0 && f < static_cast<long long> (a.onset.size()))
                            best = std::max (best, a.onset[static_cast<size_t> (f)]);
                    a.beatAccent.push_back (best);
                }
        }

        double silenceThreshold (const SongAnalysis& a)
        {
            float loudest = -120.0f;
            for (float l : a.chromagram.levelDb)
                loudest = std::max (loudest, l);
            return std::min (-50.0, static_cast<double> (loudest) - 40.0);
        }

        bool sameScale (const Key& a, const Key& b)
        {
            return a == b || a == b.relative();
        }

        /** Tonalidad, acordes y compás a partir de los segmentos. */
        void harmonize (SongAnalysis& a, const std::optional<Key>& expected = {})
        {
            a.meanChroma = {};
            double total = 0.0;
            for (const auto& s : a.segments)
            {
                const double w = s.end - s.start;
                for (size_t pc = 0; pc < 12; ++pc)
                    a.meanChroma[pc] += static_cast<float> (w * (s.treble[pc] + 0.5 * s.bass[pc]));
                total += w;
            }
            if (total > 0.0)
                for (auto& v : a.meanChroma)
                    v = static_cast<float> (v / total);

            ChordOptions options;
            options.detail = a.detail;
            options.silenceDb = silenceThreshold (a);

            const auto firstGuess = estimateKey (a.meanChroma);
            a.chords = recognizeChords (a.segments, expected ? &*expected : &firstGuess.key, options);
            a.key = estimateKey (a.meanChroma, a.chords);
            a.heardKey = a.key;
            if (expected)
            {
                if (! (a.key.key == *expected))
                    a.key = { *expected, a.key.key, 0.0 };       // la oída queda como alternativa
            }
            else if (! sameScale (a.key.key, firstGuess.key))
                a.chords = recognizeChords (a.segments, &a.key.key, options);

            if (a.beats.size() >= 8)
                a.meter = estimateMeter (a.beats, a.chords, a.beatAccent);
            else
                a.meter = {};
        }
    }

    double SongAnalysis::referenceA4() const noexcept
    {
        return 440.0 * std::pow (2.0, tuningCents / 1200.0);
    }

    SongAnalysis analyseSong (const float* const* channels, int numChannels, std::size_t length, double sampleRate,
                              const SongAnalysisOptions& options, const std::function<bool (double)>& progress)
    {
        SongAnalysis a;
        if (channels == nullptr || numChannels < 1 || channels[0] == nullptr || length == 0 || sampleRate < 4000.0)
            return a;
        auto report = [&progress] (double from, double to)
        {
            return [&progress, from, to] (double p) { return ! progress || progress (from + (to - from) * p); };
        };
        a.sampleRate = sampleRate;
        a.duration = static_cast<double> (length) / sampleRate;
        a.detail = options.detail;

        // 1. Sonoridad (a la frecuencia original; mono = un solo canal, como dice BS.1770)
        {
            const auto measured = measureLoudness (channels, numChannels, length, sampleRate, report (0.0, 0.12));
            if (! measured)
                return {};
            a.integratedLufs = measured->integratedLufs;
            a.truePeakDb = measured->truePeakDb;
            a.samplePeakDb = measured->samplePeakDb;
            a.loudnessRangeLu = measured->rangeLu;
            a.maxShortTermLufs = measured->maxShortTermLufs;
        }

        // 2. Mono diezmado
        std::vector<float> mono (length);
        for (std::size_t i = 0; i < length; ++i)
        {
            double s = 0.0;
            int used = 0;
            for (int c = 0; c < numChannels; ++c)
                if (channels[c] != nullptr)
                {
                    s += channels[c][i];
                    ++used;
                }
            mono[i] = static_cast<float> (s / std::max (1, used));
        }
        double rate = 0.0;
        const auto signal = decimateForAnalysis (mono.data(), mono.size(), sampleRate, rate);
        mono = {};
        if (! report (0.12, 0.15) (1.0))
            return {};

        // 3. Afinación y cromagrama
        a.tuningCents = estimateTuning (signal, rate);
        if (! report (0.15, 0.22) (1.0))
            return {};
        a.chromagram = computeChroma (signal, rate, a.tuningCents, report (0.22, 0.75));
        if (a.chromagram.numFrames() == 0)
            return {};

        // 4. Tempo y pulsos
        a.onset = onsetEnvelope (signal.data(), signal.size(), rate, a.onsetFps);
        a.tempoCandidates = tempoCandidates (a.onset, a.onsetFps, 3);
        TempoOptions tempoOptions;
        if (options.expectedBpm > 0.0)
        {
            tempoOptions.minBpm = options.expectedBpm * 0.92;
            tempoOptions.maxBpm = options.expectedBpm * 1.08;
            tempoOptions.centreBpm = options.expectedBpm;
            tempoOptions.octaveDeviation = 0.05;
        }
        const auto tempo = estimateTempoFromEnvelope (a.onset, a.onsetFps, tempoOptions);
        if (! report (0.75, 0.85) (1.0))
            return {};
        if (tempo.bpm > 0.0)
        {
            const auto tracked = trackBeats (a.onset, a.onsetFps, tempo.bpm);
            if (tracked.size() >= 4)
            {
                a.beats = extendBeatGrid (tracked, a.duration);
                a.bpm = beatsTempo (tracked);
                // Con el tempo esperado se afina con el ritmo entero: en música sincopada los pulsos bailan
                if (options.expectedBpm > 0.0)
                    a.bpm = refineTempo (a.onset, a.onsetFps, tempo.bpm);
                a.tempoConfidence = tempo.confidence;
            }
        }
        if (! report (0.85, 0.92) (1.0))
            return {};

        // 5. Armonía y compás
        buildSegments (a);
        harmonize (a, options.expectedKey);
        if (! report (0.92, 1.0) (1.0))
            return {};
        a.valid = true;
        return a;
    }

    void reanalyseChords (SongAnalysis& a, ChordDetail detail)
    {
        if (! a.valid)
            return;
        a.detail = detail;
        harmonize (a);
    }

    void rescaleTempo (SongAnalysis& a, double factor)
    {
        if (! a.valid || a.beats.size() < 4)
            return;
        if (std::abs (factor - 0.5) < 1e-9)
        {
            // De los dos posibles, el que cae en pulsos más marcados
            double even = 0.0, odd = 0.0;
            for (size_t i = 0; i < a.beatAccent.size(); ++i)
                (i % 2 == 0 ? even : odd) += a.beatAccent[i];
            a.beats = rescaleBeats (a.beats, 0.5, odd > even ? 1 : 0);
        }
        else
            a.beats = rescaleBeats (a.beats, factor);
        a.beats = extendBeatGrid (a.beats, a.duration);
        a.bpm = beatsTempo (a.beats);
        buildSegments (a);
        harmonize (a);
    }
}
