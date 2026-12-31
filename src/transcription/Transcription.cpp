#include "transcription/Transcription.h"
#include "i18n/I18n.h"
#include "dsp/BeatTracker.h"

#include <algorithm>
#include <map>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <queue>
#include <tuple>

namespace amt::transcription
{
    namespace
    {
        constexpr int energyTolerance = 11;           // ENERGY_TOLERANCE
        constexpr int maxFreqIndex = numPitches - 1;  // MAX_FREQ_IDX
        constexpr double magicAlignmentOffset = 0.0018;
        constexpr int pitchBendTolerance = 25;        // n_bins_tolerance
        constexpr int keptFrames = framesPerWindow - overlapFrames;   // 142

        double hzToMidi (double hz) { return 12.0 * (std::log2 (hz) - std::log2 (440.0)) + 69.0; }
        double midiToHz (double midi) { return 440.0 * std::pow (2.0, (midi - 69.0) / 12.0); }
        /** np.round: al par más cercano. */
        double roundHalfEven (double x) { return std::nearbyint (x); }
    }

    // =====================================================================================
    std::int64_t numWindows (std::int64_t length) noexcept
    {
        const std::int64_t padded = std::max<std::int64_t> (0, length) + overlapSamples / 2;
        return (padded + hopSamples - 1) / hopSamples;
    }

    void fillWindow (const float* mono, std::int64_t length, std::int64_t index, float* dest) noexcept
    {
        const std::int64_t start = index * hopSamples - overlapSamples / 2;   // en la señal original
        for (int i = 0; i < windowSamples; ++i)
        {
            const std::int64_t s = start + i;
            dest[i] = (s >= 0 && s < length) ? mono[s] : 0.0f;
        }
    }

    Unwrapper::Unwrapper (std::int64_t length) : originalLength (std::max<std::int64_t> (0, length)) {}

    void Unwrapper::add (const float* note, const float* onset, const float* contour)
    {
        const int first = overlapFrames / 2;
        acts.note.insert (acts.note.end(), note + first * numPitches, note + (first + keptFrames) * numPitches);
        acts.onset.insert (acts.onset.end(), onset + first * numPitches, onset + (first + keptFrames) * numPitches);
        acts.contour.insert (acts.contour.end(), contour + first * contourBins, contour + (first + keptFrames) * contourBins);
        acts.frames += keptFrames;
    }

    Activations Unwrapper::finish()
    {
        const double expectedWindows = static_cast<double> (originalLength) / hopSamples;
        const int keep = std::min (acts.frames, static_cast<int> (expectedWindows * keptFrames));
        acts.frames = keep;
        acts.note.resize (static_cast<size_t> (keep) * numPitches);
        acts.onset.resize (static_cast<size_t> (keep) * numPitches);
        acts.contour.resize (static_cast<size_t> (keep) * contourBins);
        return std::move (acts);
    }

    // =====================================================================================
    DecodeOptions decodeOptionsFor (Instrument instrument, double sensitivity, double attacks, double minNoteMs)
    {
        DecodeOptions o;
        o.frameThreshold = 0.6 - 0.5 * std::clamp (sensitivity, 0.0, 100.0) / 100.0;
        o.onsetThreshold = 0.8 - 0.6 * std::clamp (attacks, 0.0, 100.0) / 100.0;
        o.minNoteMs = std::clamp (minNoteMs, 10.0, 1000.0);
        switch (instrument)
        {
            case Instrument::guitar: o.minFrequency = 75.0;  o.maxFrequency = 1400.0; break;   // Mi2..Fa6
            case Instrument::bass:   o.minFrequency = 28.0;  o.maxFrequency = 420.0;  break;   // La0 (5 cuerdas) ..
            case Instrument::voice:  o.minFrequency = 75.0;  o.maxFrequency = 1100.0; break;
            case Instrument::piano:
            case Instrument::other:  break;
        }
        return o;
    }

    int minNoteFrames (double ms) noexcept
    {
        return static_cast<int> (roundHalfEven (ms / 1000.0 * (static_cast<double> (sampleRate) / fftHop)));
    }

    double frameTime (int frame) noexcept
    {
        const double windowOffset = (static_cast<double> (fftHop) / sampleRate)
                                        * (framesPerWindow - static_cast<double> (windowSamples) / fftHop)
                                    + magicAlignmentOffset;
        const double windowNumber = std::floor (static_cast<double> (frame) / framesPerWindow);
        return static_cast<double> (frame) * fftHop / sampleRate - windowOffset * windowNumber;
    }

    std::vector<NoteEvent> decodeNotes (const Activations& acts, const DecodeOptions& options)
    {
        const int n = acts.frames;
        std::vector<NoteEvent> result;
        if (n <= 0 || acts.note.size() < static_cast<size_t> (n) * numPitches || acts.onset.size() < static_cast<size_t> (n) * numPitches)
            return result;
        auto at = [] (int t, int f) { return static_cast<size_t> (t) * numPitches + static_cast<size_t> (f); };

        std::vector<float> frames (acts.note.begin(), acts.note.begin() + static_cast<std::ptrdiff_t> (at (n, 0)));
        std::vector<double> onsets (at (n, 0));
        for (size_t i = 0; i < onsets.size(); ++i)
            onsets[i] = acts.onset[i];

        // constrain_frequency
        int minIndex = 0, maxIndex = numPitches;
        if (options.minFrequency > 0.0)
            minIndex = std::clamp (static_cast<int> (roundHalfEven (hzToMidi (options.minFrequency) - midiOffset)), 0, numPitches);
        if (options.maxFrequency > 0.0)
            maxIndex = std::clamp (static_cast<int> (roundHalfEven (hzToMidi (options.maxFrequency) - midiOffset)), 0, numPitches);
        for (int t = 0; t < n; ++t)
            for (int f = 0; f < numPitches; ++f)
                if (f < minIndex || f >= maxIndex)
                {
                    onsets[at (t, f)] = 0.0;
                    frames[at (t, f)] = 0.0f;
                }

        // get_infered_onsets (n_diff = 2)
        if (options.inferOnsets)
        {
            std::vector<double> diff (onsets.size(), 0.0);
            double maxDiff = 0.0, maxOnset = 0.0;
            for (size_t i = 0; i < onsets.size(); ++i)
                maxOnset = std::max (maxOnset, onsets[i]);
            for (int t = 2; t < n; ++t)
                for (int f = 0; f < numPitches; ++f)
                {
                    const double cur = frames[at (t, f)];
                    const double d1 = cur - static_cast<double> (frames[at (t - 1, f)]);
                    const double d2 = cur - static_cast<double> (frames[at (t - 2, f)]);
                    const double d = std::max (0.0, std::min (d1, d2));
                    diff[at (t, f)] = d;
                    maxDiff = std::max (maxDiff, d);
                }
            // (el original divide entre 0 si no hay subidas y lo deja todo en NaN; aquí se conservan los inicios)
            if (maxDiff > 0.0)
                for (size_t i = 0; i < onsets.size(); ++i)
                    onsets[i] = std::max (onsets[i], maxOnset * diff[i] / maxDiff);
        }

        // Picos en el tiempo (argrelmax, orden 1) por encima del umbral, del final al principio
        std::vector<std::pair<int, int>> peaks;
        for (int t = 1; t + 1 < n; ++t)
            for (int f = 0; f < numPitches; ++f)
            {
                const double v = onsets[at (t, f)];
                if (v > onsets[at (t - 1, f)] && v > onsets[at (t + 1, f)] && v >= options.onsetThreshold)
                    peaks.push_back ({ t, f });
            }
        std::reverse (peaks.begin(), peaks.end());

        const int minLength = minNoteFrames (options.minNoteMs);
        const double thresh = options.frameThreshold;
        std::vector<float> remaining = frames;
        auto mean = [&frames, &at] (int from, int to, int f)
        {
            double sum = 0.0;
            for (int t = from; t < to; ++t)
                sum += frames[at (t, f)];
            return static_cast<float> (sum / std::max (1, to - from));
        };
        struct FrameNote { int start, end, pitch; float amplitude; };
        std::vector<FrameNote> events;

        for (const auto& [startIndex, f] : peaks)
        {
            if (startIndex >= n - 1)
                continue;
            int i = startIndex + 1;
            int k = 0;
            while (i < n - 1 && k < energyTolerance)
            {
                if (static_cast<double> (remaining[at (i, f)]) < thresh)
                    ++k;
                else
                    k = 0;
                ++i;
            }
            i -= k;
            if (i - startIndex <= minLength)
                continue;
            for (int t = startIndex; t < i; ++t)
            {
                remaining[at (t, f)] = 0.0f;
                if (f < maxFreqIndex) remaining[at (t, f + 1)] = 0.0f;
                if (f > 0)            remaining[at (t, f - 1)] = 0.0f;
            }
            events.push_back ({ startIndex, i, f + midiOffset, mean (startIndex, i, f) });
        }

        if (options.melodiaTrick)
        {
            // Montículo con las casillas por encima del umbral: mayor valor primero y, a igualdad,
            // la primera en orden fila-columna (como np.argmax). Las casillas solo bajan (a 0),
            // así que una entrada cuyo valor ya no coincide está obsoleta.
            using Entry = std::pair<float, std::int64_t>;
            auto cmp = [] (const Entry& a, const Entry& b) { return a.first < b.first || (a.first == b.first && a.second > b.second); };
            std::priority_queue<Entry, std::vector<Entry>, decltype (cmp)> heap (cmp);
            for (size_t idx = 0; idx < remaining.size(); ++idx)
                if (static_cast<double> (remaining[idx]) > thresh)
                    heap.push ({ remaining[idx], static_cast<std::int64_t> (idx) });

            while (! heap.empty())
            {
                const auto [value, index] = heap.top();
                heap.pop();
                if (remaining[static_cast<size_t> (index)] != value)
                    continue;
                const int mid = static_cast<int> (index / numPitches);
                const int f = static_cast<int> (index % numPitches);
                remaining[static_cast<size_t> (index)] = 0.0f;
                auto clear = [&] (int t)
                {
                    remaining[at (t, f)] = 0.0f;
                    if (f < maxFreqIndex) remaining[at (t, f + 1)] = 0.0f;
                    if (f > 0)            remaining[at (t, f - 1)] = 0.0f;
                };

                int i = mid + 1;
                int k = 0;
                while (i < n - 1 && k < energyTolerance)
                {
                    if (static_cast<double> (remaining[at (i, f)]) < thresh) ++k; else k = 0;
                    clear (i);
                    ++i;
                }
                const int end = i - 1 - k;
                i = mid - 1;
                k = 0;
                while (i > 0 && k < energyTolerance)
                {
                    if (static_cast<double> (remaining[at (i, f)]) < thresh) ++k; else k = 0;
                    clear (i);
                    --i;
                }
                const int start = i + 1 + k;
                if (end - start <= minLength)
                    continue;
                events.push_back ({ start, end, f + midiOffset, mean (start, end, f) });
            }
        }

        // get_pitch_bends y paso a segundos
        std::array<double, 2 * pitchBendTolerance + 1> gaussian {};
        for (int i = 0; i < static_cast<int> (gaussian.size()); ++i)
        {
            const double x = (i - pitchBendTolerance) / 5.0;
            gaussian[static_cast<size_t> (i)] = std::exp (-0.5 * x * x);
        }
        const bool haveContours = acts.contour.size() >= static_cast<size_t> (n) * contourBins;
        result.reserve (events.size());
        for (const auto& e : events)
        {
            NoteEvent ev;
            ev.start = frameTime (e.start);
            ev.end = frameTime (e.end);
            ev.pitch = e.pitch;
            ev.amplitude = e.amplitude;
            if (options.pitchBends && haveContours)
            {
                const int freqIndex = static_cast<int> (roundHalfEven (12.0 * 3.0 * std::log2 (midiToHz (e.pitch) / 27.5)));
                const int from = std::max (freqIndex - pitchBendTolerance, 0);
                const int to = std::min (contourBins, freqIndex + pitchBendTolerance + 1);
                const int gaussStart = std::max (0, pitchBendTolerance - freqIndex);
                const int shift = pitchBendTolerance - std::max (0, pitchBendTolerance - freqIndex);
                for (int t = e.start; t < e.end; ++t)
                {
                    int best = 0;
                    double bestValue = -1.0;
                    for (int c = from; c < to; ++c)
                    {
                        const double v = static_cast<double> (acts.contour[static_cast<size_t> (t) * contourBins + static_cast<size_t> (c)])
                                         * gaussian[static_cast<size_t> (gaussStart + c - from)];
                        if (v > bestValue)
                        {
                            bestValue = v;
                            best = c - from;
                        }
                    }
                    ev.bends.push_back (best - shift);
                }
            }
            result.push_back (std::move (ev));
        }
        return result;
    }

    // =====================================================================================
    std::vector<NoteEvent> keepHighestLine (std::vector<NoteEvent> notes, double minLength)
    {
        std::vector<NoteEvent> result;
        if (notes.empty())
            return result;
        std::stable_sort (notes.begin(), notes.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.start < b.start; });
        std::vector<double> bounds;
        for (const auto& n : notes)
        {
            bounds.push_back (n.start);
            bounds.push_back (n.end);
        }
        std::sort (bounds.begin(), bounds.end());
        bounds.erase (std::unique (bounds.begin(), bounds.end()), bounds.end());

        // Dueño de cada tramo: la nota más aguda que suena (a igualdad, la que empezó antes)
        std::vector<int> owner (bounds.size(), -1);
        size_t next = 0;
        std::vector<int> active;
        for (size_t b = 0; b + 1 < bounds.size(); ++b)
        {
            const double t = bounds[b];
            while (next < notes.size() && notes[next].start <= t)
                active.push_back (static_cast<int> (next++));
            active.erase (std::remove_if (active.begin(), active.end(), [&] (int i) { return notes[static_cast<size_t> (i)].end <= t; }),
                          active.end());
            int best = -1;
            for (int i : active)
                if (best < 0 || notes[static_cast<size_t> (i)].pitch > notes[static_cast<size_t> (best)].pitch)
                    best = i;
            owner[b] = best;
        }
        // Cada nota se queda con los tramos seguidos que posee desde su inicio
        for (size_t i = 0; i < notes.size(); ++i)
        {
            auto b = static_cast<size_t> (std::lower_bound (bounds.begin(), bounds.end(), notes[i].start) - bounds.begin());
            if (b + 1 >= bounds.size() || owner[b] != static_cast<int> (i))
                continue;
            while (b + 1 < bounds.size() && owner[b] == static_cast<int> (i))
                ++b;
            NoteEvent n = notes[i];
            const double end = bounds[b];
            if (end < n.end)
            {
                // Se ha acortado: se recortan también sus inflexiones
                const double ratio = (end - n.start) / std::max (1.0e-9, n.end - n.start);
                n.bends.resize (static_cast<size_t> (std::floor (static_cast<double> (n.bends.size()) * ratio)));
                n.end = end;
            }
            if (n.end - n.start >= minLength)
                result.push_back (std::move (n));
        }
        return result;
    }

    // =====================================================================================
    std::vector<NoteEvent> cleanNotes (std::vector<NoteEvent> notes, const CleanOptions& options)
    {
        // 1. Notas partidas: misma altura, hueco muy corto y sin un ataque nuevo
        std::sort (notes.begin(), notes.end(), [] (const NoteEvent& a, const NoteEvent& b)
        {
            return a.pitch != b.pitch ? a.pitch < b.pitch : a.start < b.start;
        });
        std::vector<NoteEvent> merged;
        merged.reserve (notes.size());
        for (auto& n : notes)
        {
            if (! merged.empty())
            {
                auto& last = merged.back();
                if (last.pitch == n.pitch && n.start - last.end <= options.mergeGap
                    && n.amplitude <= last.amplitude * static_cast<float> (options.mergeAttack))
                {
                    if (! n.bends.empty() || ! last.bends.empty())
                        last.bends.clear();     // las inflexiones van por tramas desde el inicio: ya no encajan
                    last.end = std::max (last.end, n.end);
                    last.amplitude = std::max (last.amplitude, n.amplitude);
                    continue;
                }
            }
            merged.push_back (std::move (n));
        }

        // 2. Armónicos: mucho más débiles que una nota 12, 19 o 24 semitonos más grave que los contiene
        // Índice por altura: solo se miran las notas de las tres alturas candidatas
        std::map<int, std::vector<size_t>> byPitch;
        for (size_t i = 0; i < merged.size(); ++i)
            byPitch[merged[i].pitch].push_back (i);
        std::vector<bool> ghost (merged.size(), false);
        for (size_t i = 0; i < merged.size(); ++i)
        {
            const auto& g = merged[i];
            const double length = g.end - g.start;
            if (length <= 0.0)
                continue;
            for (const int interval : { 12, 19, 24 })
            {
                const auto found = byPitch.find (g.pitch - interval);
                if (found == byPitch.end())
                    continue;
                for (const auto j : found->second)
                {
                    if (ghost[i])
                        break;
                    const auto& b = merged[j];
                    if (g.start < b.start - 0.03 || static_cast<double> (g.amplitude) >= options.ghostRatio * static_cast<double> (b.amplitude))
                        continue;
                    const double inside = std::min (g.end, b.end) - std::max (g.start, b.start);
                    if (inside >= options.ghostOverlap * length)
                        ghost[i] = true;
                }
            }
        }
        std::vector<NoteEvent> out;
        out.reserve (merged.size());
        for (size_t i = 0; i < merged.size(); ++i)
            if (! ghost[i])
                out.push_back (std::move (merged[i]));

        std::sort (out.begin(), out.end(), [] (const NoteEvent& a, const NoteEvent& b)
        {
            return a.start != b.start ? a.start < b.start : a.pitch < b.pitch;
        });
        return out;
    }

    KeyEstimate estimateKey (const std::vector<NoteEvent>& notes)
    {
        static constexpr std::array<double, 12> majorProfile { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static constexpr std::array<double, 12> minorProfile { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        static constexpr std::array<int, 12> majorFifths { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };

        std::array<double, 12> histogram {};
        double total = 0.0;
        for (const auto& n : notes)
        {
            const double d = std::max (0.0, n.end - n.start);
            histogram[static_cast<size_t> (((n.pitch % 12) + 12) % 12)] += d;
            total += d;
        }
        KeyEstimate best;
        if (total <= 0.0)
            return best;

        auto correlation = [&histogram] (const std::array<double, 12>& profile, int tonic)
        {
            double mx = 0.0, my = 0.0;
            for (int i = 0; i < 12; ++i)
            {
                mx += histogram[static_cast<size_t> (i)];
                my += profile[static_cast<size_t> ((i - tonic + 12) % 12)];
            }
            mx /= 12.0;
            my /= 12.0;
            double sxy = 0.0, sxx = 0.0, syy = 0.0;
            for (int i = 0; i < 12; ++i)
            {
                const double x = histogram[static_cast<size_t> (i)] - mx;
                const double y = profile[static_cast<size_t> ((i - tonic + 12) % 12)] - my;
                sxy += x * y;
                sxx += x * x;
                syy += y * y;
            }
            return sxx > 0.0 && syy > 0.0 ? sxy / std::sqrt (sxx * syy) : 0.0;
        };

        best.confidence = -2.0;
        for (int tonic = 0; tonic < 12; ++tonic)
            for (int mode = 0; mode < 2; ++mode)
            {
                const double r = correlation (mode == 0 ? majorProfile : minorProfile, tonic);
                if (r > best.confidence)
                {
                    best.confidence = r;
                    best.tonic = tonic;
                    best.minor = mode == 1;
                }
            }
        best.fifths = best.minor ? majorFifths[static_cast<size_t> ((best.tonic + 3) % 12)]
                                 : majorFifths[static_cast<size_t> (best.tonic)];
        return best;
    }

    std::string keyName (const KeyEstimate& key)
    {
        static const char* const majorNames[] { "Dob", "Solb", "Reb", "Lab", "Mib", "Sib", "Fa", "Do", "Sol", "Re", "La", "Mi", "Si", "Fa#", "Do#" };
        static const char* const minorNames[] { "Lab", "Mib", "Sib", "Fa", "Do", "Sol", "Re", "La", "Mi", "Si", "Fa#", "Do#", "Sol#", "Re#", "La#" };
        const auto index = static_cast<size_t> (std::clamp (key.fifths, -7, 7) + 7);
        static const char* const majorLetters[] { "Cb", "Gb", "Db", "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#", "C#" };
        static const char* const minorLetters[] { "Ab", "Eb", "Bb", "F", "C", "G", "D", "A", "E", "B", "F#", "C#", "G#", "D#", "A#" };
        const bool letters = i18n::isEnglish();
        const char* name = key.minor ? (letters ? minorLetters[index] : minorNames[index]) : (letters ? majorLetters[index] : majorNames[index]);
        return std::string (name) + i18n::tr (key.minor ? " menor" : " mayor");
    }

    // =====================================================================================
    double TickMapper::quarters (double seconds) const noexcept
    {
        if (beatTimes.size() >= 2)
            return dsp::beatIndexAt (beatTimes, seconds) - dsp::beatIndexAt (beatTimes, firstBeat);
        return (seconds - firstBeat) * bpm / 60.0;
    }

    int TickMapper::ticks (double seconds) const noexcept
    {
        const double q = quarters (seconds) + leadQuarters;
        return std::max (0, static_cast<int> (std::lround (q * score::ticksPerQuarter)));
    }

    std::vector<double> alignBeats (const std::vector<double>& detected, double bpm, double firstBeat)
    {
        std::vector<double> out;
        if (detected.size() < 4 || bpm <= 0.0)
            return out;
        const double detectedBpm = dsp::beatsTempo (detected);
        if (detectedBpm <= 0.0)
            return out;
        const double ratio = bpm / detectedBpm;
        auto near = [ratio] (double factor) { return std::abs (ratio / factor - 1.0) <= 0.03; };
        if (near (1.0))
            out = detected;
        else if (near (2.0))
            out = dsp::rescaleBeats (detected, 2.0);
        else if (near (0.5))
        {
            // De las dos mitades, la que tiene un pulso más cerca del primer tiempo elegido
            auto distance = [&detected, firstBeat] (size_t phase)
            {
                double best = 1.0e9;
                for (size_t i = phase; i < detected.size(); i += 2)
                    best = std::min (best, std::abs (detected[i] - firstBeat));
                return best;
            };
            out = dsp::rescaleBeats (detected, 0.5, distance (1) < distance (0) ? 1 : 0);
        }
        else if (near (1.5) || near (0.75) || near (3.0))
        {
            // Compases compuestos: el pulso es la negra con puntillo y la rejilla va en negras. Se
            // cuenta desde el pulso más cercano al primer tiempo, que tiene que caer en una negra
            const double step = near (1.5) ? 2.0 / 3.0 : near (0.75) ? 4.0 / 3.0 : 1.0 / 3.0;
            const double origin = std::round (dsp::beatIndexAt (detected, firstBeat));
            const double last = static_cast<double> (detected.size() - 1);
            for (double k = std::ceil (-origin / step - 1.0e-9); origin + k * step <= last + 1.0e-9; k += 1.0)
                out.push_back (dsp::beatTimeAt (detected, origin + k * step));
        }
        else
            return out;
        if (out.size() < 2)
            return {};

        // Desplazamiento (menos de medio pulso) para que un pulso caiga en firstBeat
        const auto nearest = std::min_element (out.begin(), out.end(),
                                               [firstBeat] (double a, double b) { return std::abs (a - firstBeat) < std::abs (b - firstBeat); });
        const size_t k = static_cast<size_t> (nearest - out.begin());
        const double local = k + 1 < out.size() ? out[k + 1] - out[k] : out[k] - out[k - 1];
        const double shift = firstBeat - *nearest;
        if (std::abs (shift) > 0.5 * local)
            return {};
        for (auto& b : out)
            b += shift;
        return out;
    }

    TickMapper makeTickMapper (const std::vector<NoteEvent>& notes, const ScoreOptions& options)
    {
        double earliest = std::max (0.0, options.firstBeat);
        for (const auto& n : notes)
            earliest = std::min (earliest, n.start);
        return makeTickMapper (earliest, options);
    }

    TickMapper makeTickMapper (double earliestSound, const ScoreOptions& options)
    {
        TickMapper m;
        m.bpm = std::clamp (options.bpm, 20.0, 400.0);
        m.firstBeat = std::max (0.0, options.firstBeat);
        if (options.beatTimes.size() >= 2 && std::is_sorted (options.beatTimes.begin(), options.beatTimes.end())
            && std::adjacent_find (options.beatTimes.begin(), options.beatTimes.end()) == options.beatTimes.end())
            m.beatTimes = options.beatTimes;
        const double measureQuarters = std::max (1, options.beats) * 4.0 / std::max (1, options.beatType);
        const double earliest = std::min (m.firstBeat, std::max (0.0, earliestSound));
        // Notas antes del primer tiempo (más de un cuarto de pulso): compases de entrada
        const double before = -m.quarters (earliest);                   // en negras
        if (before > 0.25)
            m.leadQuarters = measureQuarters * std::ceil ((before - 0.25) / measureQuarters);
        return m;
    }

    namespace
    {
        constexpr double chordWindow = 0.035;   // s: lo que empieza dentro de esta ventana es un mismo acorde

        /** Índices de las notas ordenados por inicio y, dentro, los grupos que empiezan a la vez. */
        std::vector<std::vector<size_t>> onsetGroups (const std::vector<NoteEvent>& notes)
        {
            std::vector<size_t> order (notes.size());
            for (size_t i = 0; i < order.size(); ++i)
                order[i] = i;
            std::stable_sort (order.begin(), order.end(), [&notes] (size_t a, size_t b) { return notes[a].start < notes[b].start; });
            std::vector<std::vector<size_t>> groups;
            for (size_t i : order)
            {
                const bool joins = ! groups.empty() && notes[i].start - notes[groups.back().front()].start < chordWindow
                                   && std::none_of (groups.back().begin(), groups.back().end(),
                                                    [&] (size_t j) { return notes[j].pitch == notes[i].pitch; });
                if (joins)
                    groups.back().push_back (i);
                else
                    groups.push_back ({ i });
            }
            return groups;
        }
    }

    std::vector<bool> assignHands (const std::vector<NoteEvent>& notes, int splitPitch)
    {
        std::vector<bool> right (notes.size());
        if (splitPitch > automaticSplit)
        {
            for (size_t i = 0; i < notes.size(); ++i)
                right[i] = notes[i].pitch >= splitPitch;
            return right;
        }

        // Camino de menor coste de los cortes posibles (Viterbi): uno por cada grupo de notas
        constexpr int lowest = 41, highest = 79, count = highest - lowest + 1;
        constexpr double holdLimit = 1.0;       // s: con pedal, lo que suena desde hace más ya no lo sujeta la mano
        const auto groups = onsetGroups (notes);
        if (groups.empty())
            return right;
        std::array<double, count> cost {};
        std::vector<std::array<std::int8_t, count>> from (groups.size());
        std::vector<size_t> held;
        for (size_t g = 0; g < groups.size(); ++g)
        {
            const double now = notes[groups[g].front()].start;
            held.erase (std::remove_if (held.begin(), held.end(),
                                        [&] (size_t i) { return notes[i].end <= now + 0.05 || now - notes[i].start > holdLimit; }),
                        held.end());
            std::array<double, count> next {};
            for (int c = 0; c < count; ++c)
            {
                const int split = lowest + c;
                struct Hand { int low = 128, high = -1, fingers = 0; } left, rightHand;
                const int away = std::abs (split - 60);
                double local = 0.05 * away + 0.6 * std::max (0, away - 10);
                auto take = [&] (size_t i, double nearWeight)
                {
                    const int p = notes[i].pitch;
                    auto& h = p >= split ? rightHand : left;
                    h.low = std::min (h.low, p);
                    h.high = std::max (h.high, p);
                    ++h.fingers;
                    // Mejor cortar por un hueco que al lado de una nota
                    const double distance = p >= split ? p - split + 0.5 : split - p - 0.5;
                    local += nearWeight * std::max (0.0, 4.0 - distance);
                };
                for (size_t i : groups[g])
                    take (i, 0.5);
                for (size_t i : held)
                    take (i, 0.25);
                for (const auto* h : { &left, &rightHand })
                {
                    if (h->fingers == 0)
                        continue;
                    local += 2.0 * std::max (0, h->high - h->low - 9);   // más de una sexta cuesta
                    local += 3.0 * std::max (0, h->fingers - 5);
                }
                double best = std::numeric_limits<double>::max();
                int source = c;
                for (int k = 0; k < count; ++k)
                    if (const double v = cost[static_cast<size_t> (k)] + 0.6 * std::abs (k - c); v < best)
                    {
                        best = v;
                        source = k;
                    }
                next[static_cast<size_t> (c)] = best + local;
                from[g][static_cast<size_t> (c)] = static_cast<std::int8_t> (source);
            }
            cost = next;
            held.insert (held.end(), groups[g].begin(), groups[g].end());
        }
        int c = static_cast<int> (std::min_element (cost.begin(), cost.end()) - cost.begin());
        for (size_t g = groups.size(); g > 0; --g)
        {
            for (size_t i : groups[g - 1])
                right[i] = notes[i].pitch >= lowest + c;
            c = from[g - 1][static_cast<size_t> (c)];
        }
        return right;
    }

    std::vector<score::Part> partsFor (Instrument instrument, const std::vector<NoteEvent>& notes, int splitPitch)
    {
        using score::PartPreset;
        std::vector<score::Part> parts;
        switch (instrument)
        {
            case Instrument::piano:
            {
                bool high = false, low = false;
                for (const bool right : assignHands (notes, splitPitch))
                    (right ? high : low) = true;
                if (high || ! low)
                {
                    auto p = score::makePart (PartPreset::piano);
                    p.name = i18n::tr (low ? "Piano (mano derecha)" : "Piano");
                    p.clef = score::Clef::treble;
                    parts.push_back (p);
                }
                if (low)
                {
                    auto p = score::makePart (PartPreset::piano);
                    p.name = i18n::tr (high ? "Piano (mano izquierda)" : "Piano");
                    // Si la izquierda también toca por encima del Do central, en clave de sol se lee mejor
                    const auto hands = assignHands (notes, splitPitch);
                    std::vector<int> pitches;
                    for (size_t i = 0; i < notes.size(); ++i)
                        if (! hands[i])
                            pitches.push_back (notes[i].pitch);
                    const auto middle = pitches.begin() + static_cast<std::ptrdiff_t> (pitches.size() / 2);
                    std::nth_element (pitches.begin(), middle, pitches.end());
                    p.clef = *middle > 62 ? score::Clef::treble : score::Clef::bass;
                    parts.push_back (p);
                }
                break;
            }
            case Instrument::guitar: parts.push_back (score::makePart (PartPreset::guitar)); break;
            case Instrument::bass:   parts.push_back (score::makePart (PartPreset::bass)); break;
            case Instrument::voice:  parts.push_back (score::makePart (PartPreset::voice)); break;
            case Instrument::other:
            {
                auto p = score::makePart (PartPreset::piano);
                p.name = i18n::tr ("Transcripción");
                long sum = 0;
                for (const auto& n : notes)
                    sum += n.pitch;
                if (! notes.empty() && sum / static_cast<long> (notes.size()) < 57)
                    p.clef = score::Clef::bass;
                parts.push_back (p);
                break;
            }
        }
        return parts;
    }

    std::vector<std::vector<score::RawNote>> rawNotesFor (Instrument instrument, const std::vector<NoteEvent>& notes,
                                                          const TickMapper& mapper, int splitPitch)
    {
        const auto parts = partsFor (instrument, notes, splitPitch);
        std::vector<std::vector<score::RawNote>> raw (parts.size());
        const int limit = score::maxMeasures * score::ticksPerWhole;   // tope prudente (compás de 4/4)
        std::vector<bool> right;
        if (instrument == Instrument::piano && parts.size() == 2)
            right = assignHands (notes, splitPitch);
        // Las notas de un acorde nunca empiezan en el mismo instante exacto: se igualan al del medio
        // para que la cuantización no las reparta en dos sitios
        std::vector<double> starts (notes.size());
        for (const auto& group : onsetGroups (notes))
            for (size_t i : group)
                starts[i] = notes[group[group.size() / 2]].start;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            const size_t index = ! right.empty() && ! right[i] ? 1 : 0;
            const auto& part = parts[index];
            const int start = mapper.ticks (starts[i]);
            const int end = mapper.ticks (n.end);
            if (start >= limit)
                continue;
            const int velocity = std::clamp (static_cast<int> (std::lround (127.0 * n.amplitude)), 1, 127);
            raw[index].push_back ({ start, std::max (1, end - start), std::clamp (n.pitch - part.transpose, 0, 127), velocity });
        }
        return raw;
    }

    score::Score notesToScore (const std::vector<NoteEvent>& notes, const ScoreOptions& options)
    {
        const auto mapper = makeTickMapper (notes, options);
        const auto parts = partsFor (options.instrument, notes, options.splitPitch);
        const auto raw = rawNotesFor (options.instrument, notes, mapper, options.splitPitch);
        const int beats = std::clamp (options.beats, 1, 32);
        const int beatType = std::clamp (options.beatType, 1, 32);
        auto s = score::makeScore (parts, 1, beats, beatType, std::clamp (options.keyFifths, -7, 7), mapper.bpm);
        s.title = options.title;
        for (size_t p = 0; p < raw.size(); ++p)
            score::placeNotes (s, static_cast<int> (p), raw[p], 0, score::PlaceOptions { options.allowTriplets, true });
        return s;
    }

    // =====================================================================================
    score::Part drumPart()
    {
        return score::makePart (score::PartPreset::drums);
    }

    std::vector<score::RawNote> drumRawNotes (const std::vector<DrumHit>& hits, const TickMapper& mapper)
    {
        std::vector<score::RawNote> raw;
        const int limit = score::maxMeasures * score::ticksPerWhole;
        for (const auto& h : hits)
        {
            const int start = mapper.ticks (h.time);
            if (start >= limit)
                continue;
            const int velocity = std::clamp (static_cast<int> (std::lround (127.0 * h.velocity)), 1, 127);
            // Corchea: placeNotes la corta en el golpe siguiente
            raw.push_back ({ start, score::ticksPerQuarter / 2, drumClassNote (h.type), velocity });
        }
        return raw;
    }

    double earliestSound (const std::vector<SourceNotes>& sources)
    {
        double earliest = -1.0;
        auto take = [&earliest] (double t) { earliest = earliest < 0.0 ? t : std::min (earliest, t); };
        for (const auto& s : sources)
        {
            for (const auto& n : s.notes) take (n.start);
            for (const auto& h : s.hits) take (h.time);
        }
        return std::max (0.0, earliest);
    }

    KeyEstimate estimateKey (const std::vector<SourceNotes>& sources)
    {
        std::vector<NoteEvent> all;
        for (const auto& s : sources)
            if (! s.drums)
                all.insert (all.end(), s.notes.begin(), s.notes.end());
        return estimateKey (all);
    }

    SourceParts partsForSources (const std::vector<SourceNotes>& sources, const TickMapper& mapper, int splitPitch, int maxParts)
    {
        SourceParts out;
        for (const auto& s : sources)
        {
            if (s.drums ? s.hits.empty() : s.notes.empty())
                continue;
            std::vector<score::Part> parts;
            std::vector<std::vector<score::RawNote>> notes;
            if (s.drums)
            {
                parts.push_back (drumPart());
                notes.push_back (drumRawNotes (s.hits, mapper));
            }
            else
            {
                parts = partsFor (s.instrument, s.notes, splitPitch);
                notes = rawNotesFor (s.instrument, s.notes, mapper, splitPitch);
            }
            if (static_cast<int> (out.parts.size() + parts.size()) > maxParts)
            {
                ++out.skippedSources;
                continue;
            }
            for (size_t i = 0; i < parts.size(); ++i)
            {
                out.parts.push_back (std::move (parts[i]));
                out.notes.push_back (i < notes.size() ? std::move (notes[i]) : std::vector<score::RawNote>());
            }
        }
        return out;
    }

    score::Score sourcesToScore (const std::vector<SourceNotes>& sources, const ScoreOptions& options, int* skippedSources)
    {
        const auto mapper = makeTickMapper (earliestSound (sources), options);
        auto built = partsForSources (sources, mapper, options.splitPitch);
        if (skippedSources != nullptr)
            *skippedSources = built.skippedSources;
        if (built.parts.empty())
            built.parts.push_back (score::makePart (score::PartPreset::piano));
        const int beats = std::clamp (options.beats, 1, 32);
        const int beatType = std::clamp (options.beatType, 1, 32);
        auto s = score::makeScore (built.parts, 1, beats, beatType, std::clamp (options.keyFifths, -7, 7), mapper.bpm);
        s.title = options.title;
        for (size_t p = 0; p < built.notes.size(); ++p)
            score::placeNotes (s, static_cast<int> (p), built.notes[p], 0, score::PlaceOptions { options.allowTriplets, true });
        return s;
    }

    int generalMidiProgram (Instrument instrument) noexcept
    {
        switch (instrument)
        {
            case Instrument::guitar: return 25;   // guitarra acústica (acero)
            case Instrument::bass:   return 33;   // bajo eléctrico (dedos)
            case Instrument::voice:  return 53;   // voz "oh"
            case Instrument::piano:
            case Instrument::other:  return 0;
        }
        return 0;
    }

    // =====================================================================================
    namespace
    {
        void writeVarLen (std::vector<std::uint8_t>& out, std::uint32_t v)
        {
            std::uint8_t bytes[5];
            int count = 0;
            bytes[count++] = static_cast<std::uint8_t> (v & 0x7f);
            while ((v >>= 7) != 0)
                bytes[count++] = static_cast<std::uint8_t> ((v & 0x7f) | 0x80);
            while (count > 0)
                out.push_back (bytes[--count]);
        }

        void writeBE (std::vector<std::uint8_t>& out, std::uint32_t v, int bytes)
        {
            for (int i = bytes - 1; i >= 0; --i)
                out.push_back (static_cast<std::uint8_t> ((v >> (8 * i)) & 0xff));
        }
    }

    std::vector<std::uint8_t> writeNotesMidi (const std::vector<NoteEvent>& notes, double bpm, int program, bool pitchBends)
    {
        constexpr int ppq = 480;
        bpm = std::clamp (bpm, 20.0, 400.0);
        auto toTicks = [bpm] (double seconds) { return static_cast<std::int64_t> (std::lround (std::max (0.0, seconds) * bpm / 60.0 * ppq)); };

        // drop_overlapping_pitch_bends: ordenadas, sin inflexiones si se solapan con otra
        auto sorted = notes;
        std::sort (sorted.begin(), sorted.end(), [] (const NoteEvent& a, const NoteEvent& b)
        {
            return std::tie (a.start, a.end, a.pitch, a.amplitude) < std::tie (b.start, b.end, b.pitch, b.amplitude);
        });
        std::vector<bool> keepBends (sorted.size(), pitchBends);
        for (size_t i = 0; i + 1 < sorted.size(); ++i)
            for (size_t j = i + 1; j < sorted.size(); ++j)
            {
                if (sorted[j].start >= sorted[i].end)
                    break;
                keepBends[i] = false;
                keepBends[j] = false;
            }

        // Eventos: (tick, orden, bytes). Orden: fin de nota y vuelta a 0 antes que inicios en el mismo tick.
        struct Event { std::int64_t tick; int order; std::array<std::uint8_t, 3> data; };
        std::vector<Event> events;
        for (size_t i = 0; i < sorted.size(); ++i)
        {
            const auto& n = sorted[i];
            const int pitch = std::clamp (n.pitch, 0, 127);
            const int velocity = std::clamp (static_cast<int> (roundHalfEven (127.0 * n.amplitude)), 1, 127);
            const auto start = toTicks (n.start);
            const auto end = std::max (start + 1, toTicks (n.end));
            events.push_back ({ start, 2, { 0x90, static_cast<std::uint8_t> (pitch), static_cast<std::uint8_t> (velocity) } });
            events.push_back ({ end, 0, { 0x80, static_cast<std::uint8_t> (pitch), 0 } });
            if (keepBends[i] && ! n.bends.empty())
            {
                const size_t count = n.bends.size();
                for (size_t b = 0; b < count; ++b)
                {
                    const double t = count == 1 ? n.start : n.start + (n.end - n.start) * static_cast<double> (b) / static_cast<double> (count - 1);
                    const int value = std::clamp (static_cast<int> (roundHalfEven (n.bends[b] * 4096.0 / 3.0)), -8192, 8191) + 8192;
                    events.push_back ({ toTicks (t), 1, { 0xE0, static_cast<std::uint8_t> (value & 0x7f), static_cast<std::uint8_t> ((value >> 7) & 0x7f) } });
                }
                events.push_back ({ end, 0, { 0xE0, 0x00, 0x40 } });   // vuelve al centro
            }
        }
        std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b)
        {
            return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
        });

        std::vector<std::uint8_t> track;
        // Tempo y programa
        const auto microsPerQuarter = static_cast<std::uint32_t> (std::lround (60000000.0 / bpm));
        writeVarLen (track, 0);
        track.insert (track.end(), { 0xFF, 0x51, 0x03 });
        writeBE (track, microsPerQuarter, 3);
        writeVarLen (track, 0);
        track.insert (track.end(), { 0xFF, 0x58, 0x04, 0x04, 0x02, 0x18, 0x08 });
        writeVarLen (track, 0);
        track.push_back (0xC0);
        track.push_back (static_cast<std::uint8_t> (std::clamp (program, 0, 127)));
        // Rango de inflexión ±2 semitonos (RPN 0)
        for (const auto& cc : std::array<std::array<std::uint8_t, 2>, 4> { { { 101, 0 }, { 100, 0 }, { 6, 2 }, { 38, 0 } } })
        {
            writeVarLen (track, 0);
            track.insert (track.end(), { 0xB0, cc[0], cc[1] });
        }
        std::int64_t last = 0;
        for (const auto& e : events)
        {
            writeVarLen (track, static_cast<std::uint32_t> (std::min<std::int64_t> (e.tick - last, 0x0FFFFFFF)));
            last = e.tick;
            track.insert (track.end(), e.data.begin(), e.data.end());
        }
        writeVarLen (track, 0);
        track.insert (track.end(), { 0xFF, 0x2F, 0x00 });

        std::vector<std::uint8_t> out { 'M', 'T', 'h', 'd' };
        writeBE (out, 6, 4);
        writeBE (out, 0, 2);
        writeBE (out, 1, 2);
        writeBE (out, ppq, 2);
        out.insert (out.end(), { 'M', 'T', 'r', 'k' });
        writeBE (out, static_cast<std::uint32_t> (track.size()), 4);
        out.insert (out.end(), track.begin(), track.end());
        return out;
    }

    // =====================================================================================
    std::vector<std::uint8_t> writeSourcesMidi (const std::vector<SourceNotes>& sources, double bpm, bool pitchBends)
    {
        constexpr int ppq = 480;
        bpm = std::clamp (bpm, 20.0, 400.0);
        auto toTicks = [bpm] (double seconds) { return static_cast<std::int64_t> (std::lround (std::max (0.0, seconds) * bpm / 60.0 * ppq)); };
        struct Event { std::int64_t tick; int order; std::array<std::uint8_t, 3> data; };

        auto finishTrack = [] (std::vector<std::uint8_t>& track, std::vector<Event>& events)
        {
            std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b)
            {
                return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
            });
            std::int64_t last = 0;
            for (const auto& e : events)
            {
                writeVarLen (track, static_cast<std::uint32_t> (std::min<std::int64_t> (e.tick - last, 0x0FFFFFFF)));
                last = e.tick;
                track.insert (track.end(), e.data.begin(), e.data.end());
            }
            writeVarLen (track, 0);
            track.insert (track.end(), { 0xFF, 0x2F, 0x00 });
        };
        auto trackName = [] (std::vector<std::uint8_t>& track, const std::string& name)
        {
            const auto bytes = name.substr (0, 120);
            writeVarLen (track, 0);
            track.insert (track.end(), { 0xFF, 0x03 });
            writeVarLen (track, static_cast<std::uint32_t> (bytes.size()));
            track.insert (track.end(), bytes.begin(), bytes.end());
        };

        std::vector<std::vector<std::uint8_t>> tracks;
        {
            // Pista 0: tempo y compás
            std::vector<std::uint8_t> conductor;
            const auto microsPerQuarter = static_cast<std::uint32_t> (std::lround (60000000.0 / bpm));
            writeVarLen (conductor, 0);
            conductor.insert (conductor.end(), { 0xFF, 0x51, 0x03 });
            writeBE (conductor, microsPerQuarter, 3);
            writeVarLen (conductor, 0);
            conductor.insert (conductor.end(), { 0xFF, 0x58, 0x04, 0x04, 0x02, 0x18, 0x08 });
            writeVarLen (conductor, 0);
            conductor.insert (conductor.end(), { 0xFF, 0x2F, 0x00 });
            tracks.push_back (std::move (conductor));
        }

        int nextChannel = 0;
        for (const auto& s : sources)
        {
            if (s.drums ? s.hits.empty() : s.notes.empty())
                continue;
            std::vector<std::uint8_t> track;
            std::vector<Event> events;
            trackName (track, s.name);
            if (s.drums)
            {
                const std::uint8_t ch = 9;
                for (const auto& h : s.hits)
                {
                    const auto start = toTicks (h.time);
                    const auto note = static_cast<std::uint8_t> (drumClassNote (h.type));
                    const auto velocity = static_cast<std::uint8_t> (std::clamp (static_cast<int> (std::lround (127.0 * h.velocity)), 1, 127));
                    events.push_back ({ start, 2, { static_cast<std::uint8_t> (0x90 | ch), note, velocity } });
                    events.push_back ({ start + ppq / 8, 0, { static_cast<std::uint8_t> (0x80 | ch), note, 0 } });
                }
            }
            else
            {
                if (nextChannel == 9)
                    ++nextChannel;
                const auto ch = static_cast<std::uint8_t> (std::min (nextChannel++, 15));
                writeVarLen (track, 0);
                track.push_back (static_cast<std::uint8_t> (0xC0 | ch));
                track.push_back (static_cast<std::uint8_t> (generalMidiProgram (s.instrument)));
                for (const auto& cc : std::array<std::array<std::uint8_t, 2>, 4> { { { 101, 0 }, { 100, 0 }, { 6, 2 }, { 38, 0 } } })
                {
                    writeVarLen (track, 0);
                    track.insert (track.end(), { static_cast<std::uint8_t> (0xB0 | ch), cc[0], cc[1] });
                }
                auto sorted = s.notes;
                std::sort (sorted.begin(), sorted.end(), [] (const NoteEvent& a, const NoteEvent& b)
                {
                    return std::tie (a.start, a.end, a.pitch, a.amplitude) < std::tie (b.start, b.end, b.pitch, b.amplitude);
                });
                std::vector<bool> keepBends (sorted.size(), pitchBends);
                for (size_t i = 0; i + 1 < sorted.size(); ++i)
                    for (size_t j = i + 1; j < sorted.size(); ++j)
                    {
                        if (sorted[j].start >= sorted[i].end)
                            break;
                        keepBends[i] = false;
                        keepBends[j] = false;
                    }
                for (size_t i = 0; i < sorted.size(); ++i)
                {
                    const auto& n = sorted[i];
                    const auto pitch = static_cast<std::uint8_t> (std::clamp (n.pitch, 0, 127));
                    const auto velocity = static_cast<std::uint8_t> (std::clamp (static_cast<int> (roundHalfEven (127.0 * n.amplitude)), 1, 127));
                    const auto start = toTicks (n.start);
                    const auto end = std::max (start + 1, toTicks (n.end));
                    events.push_back ({ start, 2, { static_cast<std::uint8_t> (0x90 | ch), pitch, velocity } });
                    events.push_back ({ end, 0, { static_cast<std::uint8_t> (0x80 | ch), pitch, 0 } });
                    if (keepBends[i] && ! n.bends.empty())
                    {
                        const size_t count = n.bends.size();
                        for (size_t b = 0; b < count; ++b)
                        {
                            const double t = count == 1 ? n.start : n.start + (n.end - n.start) * static_cast<double> (b) / static_cast<double> (count - 1);
                            const int value = std::clamp (static_cast<int> (roundHalfEven (n.bends[b] * 4096.0 / 3.0)), -8192, 8191) + 8192;
                            events.push_back ({ toTicks (t), 1, { static_cast<std::uint8_t> (0xE0 | ch), static_cast<std::uint8_t> (value & 0x7f),
                                                                  static_cast<std::uint8_t> ((value >> 7) & 0x7f) } });
                        }
                        events.push_back ({ end, 0, { static_cast<std::uint8_t> (0xE0 | ch), 0x00, 0x40 } });
                    }
                }
            }
            finishTrack (track, events);
            tracks.push_back (std::move (track));
        }

        std::vector<std::uint8_t> out { 'M', 'T', 'h', 'd' };
        writeBE (out, 6, 4);
        writeBE (out, 1, 2);
        writeBE (out, static_cast<std::uint32_t> (tracks.size()), 2);
        writeBE (out, ppq, 2);
        for (const auto& track : tracks)
        {
            out.insert (out.end(), { 'M', 'T', 'r', 'k' });
            writeBE (out, static_cast<std::uint32_t> (track.size()), 4);
            out.insert (out.end(), track.begin(), track.end());
        }
        return out;
    }
}
