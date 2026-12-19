#include "dsp/PitchEdit.h"

#include "dsp/PitchDetector.h"
#include "dsp/fx/Filters.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amt::dsp
{
    namespace
    {
        double toMidi (double hz) noexcept { return 69.0 + 12.0 * std::log2 (hz / 440.0); }

        double median (std::vector<float> v)
        {
            if (v.empty())
                return 0.0;
            const auto mid = v.begin() + static_cast<std::ptrdiff_t> (v.size() / 2);
            std::nth_element (v.begin(), mid, v.end());
            return *mid;
        }
    }

    double PitchTrack::midiAt (double sample) const noexcept
    {
        if (midi.empty() || hop <= 0)
            return -1.0;
        const double f = sample / hop;
        const auto i0 = static_cast<std::int64_t> (std::floor (f));
        if (i0 < 0 || i0 >= static_cast<std::int64_t> (midi.size()))
            return -1.0;
        const float a = midi[static_cast<size_t> (i0)];
        const auto i1 = std::min<std::int64_t> (i0 + 1, static_cast<std::int64_t> (midi.size()) - 1);
        const float b = midi[static_cast<size_t> (i1)];
        if (a < 0.0f)
            return -1.0;
        if (b < 0.0f)
            return a;
        return a + (b - a) * (f - static_cast<double> (i0));
    }

    // =====================================================================================
    // Análisis
    // =====================================================================================
    PitchTrack analysePitch (const float* audio, std::size_t n, double sr, VoiceType voice)
    {
        PitchTrack track;
        track.sampleRate = sr;
        track.hop = std::max (16, static_cast<int> (std::lround (sr * 0.005)));
        if (audio == nullptr || n == 0 || sr <= 0.0)
            return track;

        // Filtrado y submuestreo a ~11 kHz (el tono de la voz no pasa de ~1,4 kHz)
        const int decimation = std::max (1, static_cast<int> (std::floor (sr / 11025.0)));
        const double rate = sr / decimation;
        fx::Biquad aa1, aa2;
        aa1.set (fx::Biquad::Kind::lowPass, sr, rate * 0.4, 0.5412);
        aa2.set (fx::Biquad::Kind::lowPass, sr, rate * 0.4, 1.3066);
        std::vector<float> low ((n + static_cast<std::size_t> (decimation) - 1) / static_cast<std::size_t> (decimation));
        for (std::size_t i = 0, j = 0; i < n; ++i)
        {
            const float y = aa2.process (aa1.process (audio[i]));
            if (i % static_cast<std::size_t> (decimation) == 0 && j < low.size())
                low[j++] = y;
        }

        PitchDetector detector;
        detector.prepare (rate, voiceMinHz (voice) * 0.9, std::min (voiceMaxHz (voice) * 1.1, rate * 0.45));
        detector.setThreshold (0.15);
        detector.setSilenceThresholdDb (-50.0);
        const int window = detector.getWindowSize();

        const auto frames = static_cast<std::size_t> (n / static_cast<std::size_t> (track.hop)) + 1;
        track.midi.assign (frames, -1.0f);
        std::vector<float> buffer (static_cast<std::size_t> (window), 0.0f);
        for (std::size_t k = 0; k < frames; ++k)
        {
            // Ventana centrada en k * hop
            const auto centre = static_cast<std::int64_t> (k) * track.hop / decimation;
            const auto first = centre - window / 2;
            for (int w = 0; w < window; ++w)
            {
                const auto idx = first + w;
                buffer[static_cast<std::size_t> (w)] = (idx >= 0 && idx < static_cast<std::int64_t> (low.size())) ? low[static_cast<std::size_t> (idx)] : 0.0f;
            }
            const auto r = detector.process (buffer.data());
            if (r.valid && r.frequency >= voiceMinHz (voice) && r.frequency <= voiceMaxHz (voice))
                track.midi[k] = static_cast<float> (toMidi (r.frequency));
        }

        // Fuera saltos aislados (un solo valor muy distinto de sus vecinos: error de octava)
        for (std::size_t k = 1; k + 1 < frames; ++k)
        {
            const float a = track.midi[k - 1], b = track.midi[k], c = track.midi[k + 1];
            if (a >= 0.0f && b >= 0.0f && c >= 0.0f && std::abs (b - a) > 5.0f && std::abs (b - c) > 5.0f)
                track.midi[k] = 0.5f * (a + c);
        }
        return track;
    }

    // =====================================================================================
    // Notas
    // =====================================================================================
    std::vector<SungNote> segmentNotes (const PitchTrack& track)
    {
        std::vector<SungNote> notes;
        const auto& m = track.midi;
        const auto frames = m.size();
        if (frames == 0)
            return notes;

        // Tono suavizado (mediana de 7) para decidir dónde cambia la nota
        std::vector<float> smooth (frames, -1.0f);
        for (std::size_t k = 0; k < frames; ++k)
        {
            if (m[k] < 0.0f)
                continue;
            std::vector<float> around;
            for (std::size_t j = (k >= 3 ? k - 3 : 0); j <= std::min (frames - 1, k + 3); ++j)
                if (m[j] >= 0.0f)
                    around.push_back (m[j]);
            smooth[k] = static_cast<float> (median (around));
        }

        const int minFrames = std::max (2, static_cast<int> (std::lround (0.05 * track.sampleRate / track.hop)));      // 50 ms
        const int changeFrames = std::max (2, static_cast<int> (std::lround (0.03 * track.sampleRate / track.hop)));   // 30 ms
        const int gapFrames = std::max (2, static_cast<int> (std::lround (0.04 * track.sampleRate / track.hop)));      // 40 ms

        auto close = [&] (std::size_t from, std::size_t to)   // [from, to)
        {
            if (to <= from || static_cast<int> (to - from) < minFrames)
                return;
            std::vector<float> values;
            for (std::size_t k = from; k < to; ++k)
                if (m[k] >= 0.0f)
                    values.push_back (m[k]);
            if (values.empty())
                return;
            SungNote note;
            // Los bordes de la nota caen a medio camino entre tramas
            note.start = std::max<std::int64_t> (0, static_cast<std::int64_t> (from) * track.hop - track.hop / 2);
            note.end = static_cast<std::int64_t> (to) * track.hop - track.hop / 2;
            note.midi = median (values);
            notes.push_back (note);
        };

        std::size_t start = 0;
        bool inNote = false;
        double reference = 0.0;
        int unvoiced = 0, away = 0;
        std::size_t awayStart = 0;
        for (std::size_t k = 0; k < frames; ++k)
        {
            if (smooth[k] < 0.0f)
            {
                if (inNote && ++unvoiced >= gapFrames)
                {
                    close (start, k - static_cast<std::size_t> (unvoiced) + 1);
                    inNote = false;
                }
                continue;
            }
            unvoiced = 0;
            if (! inNote)
            {
                inNote = true;
                start = k;
                reference = smooth[k];
                away = 0;
                continue;
            }
            if (std::abs (smooth[k] - reference) > 0.75)
            {
                if (away++ == 0)
                    awayStart = k;
                if (away >= changeFrames)
                {
                    close (start, awayStart);
                    start = awayStart;
                    reference = smooth[k];
                    away = 0;
                }
            }
            else
            {
                away = 0;
                // La referencia sigue despacio a la nota (deriva lenta, no vibrato)
                reference += 0.05 * (smooth[k] - reference);
            }
        }
        if (inNote)
            close (start, frames);
        return notes;
    }

    double shiftToNearestSemitone (const SungNote& note) noexcept
    {
        return std::round (note.midi) - note.midi;
    }

    // =====================================================================================
    // Síntesis
    // =====================================================================================
    namespace
    {
        /** Periodo real a partir de una marca (correlación cerca de la estimación). 0 si no se puede medir. */
        double measurePeriod (const float* x, std::int64_t n, double mark, double estimate)
        {
            const int length = static_cast<int> (std::lround (estimate));
            const int minLag = static_cast<int> (std::floor (estimate * 0.8));
            const int maxLag = static_cast<int> (std::ceil (estimate * 1.2));
            const auto start = static_cast<std::int64_t> (std::floor (mark));
            if (length < 8 || start < 0 || start + maxLag + length + 1 >= n)
                return 0.0;
            double ea = 0.0;
            for (int i = 0; i < length; ++i)
                ea += static_cast<double> (x[start + i]) * x[start + i];
            if (ea <= 1.0e-9)
                return 0.0;
            double best = -2.0;
            int bestLag = 0;
            std::vector<double> r (static_cast<size_t> (maxLag + 2), -2.0);
            for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
            {
                double cross = 0.0, eb = 0.0;
                for (int i = 0; i < length; ++i)
                {
                    const double b = x[start + lag + i];
                    cross += static_cast<double> (x[start + i]) * b;
                    eb += b * b;
                }
                r[static_cast<size_t> (lag)] = cross / std::sqrt (ea * std::max (eb, 1.0e-12));
                if (lag >= minLag && lag <= maxLag && r[static_cast<size_t> (lag)] > best)
                {
                    best = r[static_cast<size_t> (lag)];
                    bestLag = lag;
                }
            }
            if (best < 0.6)
                return 0.0;
            const double a = r[static_cast<size_t> (bestLag - 1)], c = r[static_cast<size_t> (bestLag + 1)];
            const double d = a - 2.0 * best + c;
            return bestLag + (d < 0.0 ? std::clamp (0.5 * (a - c) / d, -0.5, 0.5) : 0.0);
        }
    }

    std::vector<float> renderPitchEdit (const float* x, std::size_t numSamples, double sr, const PitchTrack& track,
                                        const std::vector<SungNote>& notes, const std::vector<NoteEdit>& edits)
    {
        std::vector<float> out (x, x + numSamples);
        const auto n = static_cast<std::int64_t> (numSamples);
        if (n == 0 || notes.empty() || track.midi.empty())
            return out;

        // Por trama: desplazamiento de la nota, cuánto se aplana y la altura de su nota
        const auto frames = track.midi.size();
        std::vector<double> step (frames, 0.0), flat (frames, 0.0), noteMidi (frames, 0.0);
        std::vector<char> edited (frames, 0);
        for (size_t k = 0; k < frames; ++k)
            noteMidi[k] = track.midi[k];
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& note = notes[i];
            const auto e = i < edits.size() ? edits[i] : NoteEdit {};
            const auto f0 = static_cast<size_t> (std::max<std::int64_t> (0, (note.start + track.hop / 2) / track.hop));
            const auto f1 = std::min (frames, static_cast<size_t> ((note.end + track.hop / 2) / track.hop) + 1);
            for (auto k = f0; k < f1; ++k)
            {
                noteMidi[k] = note.midi;
                if (e.isNeutral() || track.midi[k] < 0.0f)
                    continue;
                step[k] = e.shift;
                flat[k] = std::clamp (e.flatten, 0.0, 1.0);
                edited[k] = 1;
            }
        }

        // Suavizado de 15 ms del salto de una nota a otra (el aplanado sigue al tono medido, sin suavizar)
        const int smoothFrames = std::max (1, static_cast<int> (std::lround (0.015 * sr / track.hop)));
        auto smoothed = [&] (const std::vector<double>& v)
        {
            std::vector<double> o (frames, 0.0);
            for (size_t k = 0; k < frames; ++k)
            {
                double sum = 0.0;
                int count = 0;
                for (int d = -smoothFrames; d <= smoothFrames; ++d)
                {
                    const auto j = static_cast<std::int64_t> (k) + d;
                    if (j < 0 || j >= static_cast<std::int64_t> (frames))
                        continue;
                    sum += v[static_cast<size_t> (j)];
                    ++count;
                }
                o[k] = count > 0 ? sum / count : 0.0;
            }
            return o;
        };
        const auto smoothStep = smoothed (step);
        const auto smoothFlat = smoothed (flat);
        auto frameValue = [&] (const std::vector<double>& v, double sample)
        {
            const double f = std::clamp (sample / track.hop, 0.0, static_cast<double> (frames - 1));
            const auto i0 = static_cast<size_t> (f);
            const auto i1 = std::min (frames - 1, i0 + 1);
            return v[i0] + (v[i1] - v[i0]) * (f - static_cast<double> (i0));
        };
        auto noteAt = [&] (double sample)
        {
            const auto k = static_cast<size_t> (std::clamp (std::lround (sample / track.hop), 0L, static_cast<long> (frames - 1)));
            return noteMidi[k];
        };

        // Tramos con tono que tienen algún cambio: se rehacen con PSOLA; el resto se queda como está
        size_t k = 0;
        while (k < frames)
        {
            if (track.midi[k] < 0.0f)
            {
                ++k;
                continue;
            }
            size_t end = k;
            bool any = false;
            while (end < frames && track.midi[end] >= 0.0f)
            {
                any = any || edited[end] != 0;
                ++end;
            }
            if (! any)
            {
                k = end;
                continue;
            }

            // Tramo [a, b) en muestras, con un margen para las transiciones
            const auto a = std::max<std::int64_t> (0, static_cast<std::int64_t> (k) * track.hop - track.hop / 2);
            const auto b = std::min<std::int64_t> (n, static_cast<std::int64_t> (end) * track.hop - track.hop / 2);
            if (b - a < 64)
            {
                k = end;
                continue;
            }

            auto periodAt = [&] (double s)
            {
                double midi = track.midiAt (s);
                if (midi < 0.0)
                    midi = track.midi[k];
                return sr / (440.0 * std::pow (2.0, (midi - 69.0) / 12.0));
            };

            // Marcas de análisis sincronizadas con el periodo real
            std::vector<double> marks;
            std::vector<double> periods;
            double mark = static_cast<double> (a);
            while (mark < static_cast<double> (b))
            {
                const double estimate = periodAt (mark);
                const double measured = measurePeriod (x, n, mark, estimate);
                const double period = measured > 0.0 ? measured : estimate;
                marks.push_back (mark);
                periods.push_back (period);
                mark += period;
            }

            // Síntesis: granos de dos periodos en marcas de salida separadas por el nuevo periodo
            const auto length = static_cast<size_t> (b - a);
            std::vector<double> acc (length, 0.0), weight (length, 0.0);
            double s = static_cast<double> (a);
            size_t before = 0;   // última marca antes de s: su periodo es el del tramo donde cae s
            while (s < static_cast<double> (b))
            {
                while (before + 1 < marks.size() && marks[before + 1] <= s)
                    ++before;
                const size_t nearest = (before + 1 < marks.size() && marks[before + 1] - s < s - marks[before]) ? before + 1 : before;
                const double period = periods[before];
                // Aplanar con el periodo medido (exacto): lo que se aparta de la nota se quita entero
                const double measuredMidi = 69.0 + 12.0 * std::log2 (sr / period / 440.0);
                const double shiftNow = frameValue (smoothStep, s) - frameValue (smoothFlat, s) * (measuredMidi - noteAt (s));
                const double ratio = std::pow (2.0, shiftNow / 12.0);
                const double spacing = std::max (4.0, period / ratio);
                const double half = std::max (period, spacing);   // dos periodos y solape de la mitad como mínimo
                const double m = marks[nearest];
                const auto from = static_cast<std::int64_t> (std::ceil (s - half));
                const auto to = static_cast<std::int64_t> (std::floor (s + half));
                for (auto p = std::max<std::int64_t> (from, a); p < std::min<std::int64_t> (to + 1, b); ++p)
                {
                    const double u = static_cast<double> (p) - s;
                    const double w = 0.5 + 0.5 * std::cos (std::numbers::pi * u / half);
                    const double src = m + u;
                    const auto i0 = static_cast<std::int64_t> (std::floor (src));
                    if (i0 < 0 || i0 + 1 >= n)
                        continue;
                    const double frac = src - static_cast<double> (i0);
                    const double v = x[i0] + (x[i0 + 1] - x[i0]) * frac;
                    acc[static_cast<size_t> (p - a)] += w * v;
                    weight[static_cast<size_t> (p - a)] += w;
                }
                s += spacing;
            }

            // Mezcla con el original en los bordes del tramo (5 ms) para que no haya saltos
            const auto fade = std::min<std::int64_t> (static_cast<std::int64_t> (0.005 * sr), (b - a) / 4);
            for (std::int64_t p = a; p < b; ++p)
            {
                const auto i = static_cast<size_t> (p - a);
                const double y = weight[i] > 0.0 ? acc[i] / std::max (weight[i], 0.5) : x[p];
                double g = 1.0;
                if (p - a < fade)
                    g = static_cast<double> (p - a) / static_cast<double> (fade);
                else if (b - p <= fade)
                    g = static_cast<double> (b - p) / static_cast<double> (fade);
                out[static_cast<size_t> (p)] = static_cast<float> (g * y + (1.0 - g) * x[p]);
            }
            k = end;
        }
        return out;
    }
}
