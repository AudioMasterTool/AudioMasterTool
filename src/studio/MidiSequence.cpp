#include "studio/MidiSequence.h"
#include "i18n/I18n.h"

#include "score/MidiFile.h"

#include <algorithm>
#include <numbers>
#include <iterator>
#include <array>
#include <charconv>
#include <cmath>
#include <string_view>
#include <utility>

namespace amt::studio
{
    namespace
    {
        bool before (const MidiNote& a, const MidiNote& b)
        {
            return a.start != b.start ? a.start < b.start : a.pitch < b.pitch;
        }

        template <typename Fn>
        void forSelected (MidiSequence& seq, const std::vector<std::size_t>& indices, Fn&& fn)
        {
            if (indices.empty())
            {
                for (auto& n : seq.notes)
                    fn (n);
                return;
            }
            for (auto i : indices)
                if (i < seq.notes.size())
                    fn (seq.notes[i]);
        }

        void putVlq (std::vector<std::uint8_t>& out, std::uint32_t value)
        {
            std::uint8_t bytes[5];
            int n = 0;
            bytes[n++] = static_cast<std::uint8_t> (value & 0x7f);
            while ((value >>= 7) != 0)
                bytes[n++] = static_cast<std::uint8_t> ((value & 0x7f) | 0x80);
            while (n > 0)
                out.push_back (bytes[--n]);
        }

        /** Cada cuánto se manda un paso de una rampa o de una inflexión. */
        constexpr double expressionStepSeconds = 0.002;
        /** Marca del texto que guarda las inflexiones y los controladores tal como se escribieron. */
        constexpr std::string_view expressionTag = "AMT-EXPR 1\n";

        void put32 (std::vector<std::uint8_t>& out, std::uint32_t v)
        {
            for (int s = 24; s >= 0; s -= 8)
                out.push_back (static_cast<std::uint8_t> ((v >> s) & 0xff));
        }
    }

    // =====================================================================================
    void MidiSequence::sort()
    {
        std::stable_sort (notes.begin(), notes.end(), before);
    }

    double MidiSequence::endOfNotes() const noexcept
    {
        double end = 0.0;
        for (const auto& n : notes)
            end = std::max (end, n.start + n.length);
        return end;
    }

    double bendAt (const std::vector<PitchPoint>& bend, double seconds) noexcept
    {
        PitchPoint from;
        for (const auto& p : bend)
        {
            if (p.seconds > seconds)
                return from.semitones + (p.semitones - from.semitones) * (seconds - from.seconds) / (p.seconds - from.seconds);
            from = p;
        }
        return from.semitones;
    }

    std::uint8_t defaultControlValue (int number) noexcept
    {
        switch (number)
        {
            case 7:  return 100;        // volumen
            case 8:
            case 10: return 64;         // balance y panorama
            case 11: return 127;        // expresión
            default: return 0;
        }
    }

    std::vector<ControlPoint> controlCurve (const std::vector<ControlPoint>& controls, int number)
    {
        std::vector<ControlPoint> curve;
        std::copy_if (controls.begin(), controls.end(), std::back_inserter (curve), [number] (const ControlPoint& c) { return c.number == number; });
        std::stable_sort (curve.begin(), curve.end(), [] (const ControlPoint& a, const ControlPoint& b) { return a.seconds < b.seconds; });
        return curve;
    }

    double controlAt (const std::vector<ControlPoint>& controls, int number, double seconds) noexcept
    {
        const ControlPoint* from = nullptr;
        for (const auto& c : controls)              // ordenados por tiempo
        {
            if (c.number != number)
                continue;
            if (c.seconds > seconds)
                return from == nullptr ? defaultControlValue (number)
                     : from->ramp ? from->value + (c.value - from->value) * (seconds - from->seconds) / (c.seconds - from->seconds) : from->value;
            from = &c;
        }
        return from != nullptr ? from->value : defaultControlValue (number);
    }

    void setControlCurve (std::vector<ControlPoint>& controls, int number, const std::vector<ControlPoint>& curve)
    {
        std::erase_if (controls, [number] (const ControlPoint& c) { return c.number == number; });
        for (auto c : curve)
        {
            c.number = number;
            controls.push_back (c);
        }
        std::stable_sort (controls.begin(), controls.end(), [] (const ControlPoint& a, const ControlPoint& b) { return a.seconds < b.seconds; });
    }

    void drawStroke (std::vector<ControlPoint>& curve, ControlPoint a, ControlPoint b)
    {
        if (b.seconds < a.seconds)
            std::swap (a, b);
        // Dentro de un trazo más largo, el extremo que enlaza con lo ya dibujado sigue en recta
        const auto next = std::find_if (curve.begin(), curve.end(), [&b] (const ControlPoint& c) { return std::abs (c.seconds - b.seconds) < 1.0e-9; });
        const bool joined = next != curve.end() && next->ramp;
        std::erase_if (curve, [&] (const ControlPoint& c) { return c.seconds >= a.seconds - 1.0e-9 && c.seconds <= b.seconds + 1.0e-9; });
        a.ramp = true;
        b.ramp = joined;
        const auto at = std::find_if (curve.begin(), curve.end(), [&a] (const ControlPoint& c) { return c.seconds > a.seconds; });
        if (b.seconds - a.seconds < 1.0e-9)
            curve.insert (at, b);
        else
            curve.insert (at, { a, b });
    }

    void drawStroke (std::vector<PitchPoint>& bend, PitchPoint a, PitchPoint b)
    {
        if (b.seconds < a.seconds)
            std::swap (a, b);
        std::erase_if (bend, [&] (const PitchPoint& p) { return p.seconds >= a.seconds - 1.0e-9 && p.seconds <= b.seconds + 1.0e-9; });
        const auto at = std::find_if (bend.begin(), bend.end(), [&a] (const PitchPoint& p) { return p.seconds > a.seconds; });
        if (b.seconds - a.seconds < 1.0e-9)
            bend.insert (at, b);
        else
            bend.insert (at, { a, b });
    }

    std::vector<PitchPoint> bendShape (BendShape shape, double length)
    {
        const double quick = std::min (0.18, length * 0.4);
        switch (shape)
        {
            case BendShape::slideUp:   return { { 0.0, -2.0 }, { quick, 0.0 } };
            case BendShape::slideDown: return { { 0.0, 2.0 }, { quick, 0.0 } };
            case BendShape::fall:      return { { std::max (0.0, length - std::min (0.35, length * 0.5)), 0.0 }, { length, -4.0 } };
            case BendShape::vibrato:
            {
                // Entra cuando la nota ya está puesta y va creciendo, como al cantar
                constexpr double rate = 5.5, depth = 0.35, step = 1.0 / (rate * 8.0);
                const double start = std::min (0.3, length * 0.35);
                std::vector<PitchPoint> bend { { start, 0.0 } };
                for (int i = 1; start + i * step <= std::min (length, start + 60.0); ++i)
                    bend.push_back ({ start + i * step, depth * std::min (1.0, i * step / 0.4) * std::sin (2.0 * std::numbers::pi * i / 8.0) });
                return bend;
            }
        }
        return {};
    }

    void MidiSequence::normalise()
    {
        std::vector<MidiNote> clean;
        clean.reserve (std::min (notes.size(), maxNotes));
        for (auto n : notes)
        {
            if (! std::isfinite (n.start) || ! std::isfinite (n.length))
                continue;
            n.start = std::clamp (n.start, 0.0, maxSequenceSeconds);
            n.length = std::clamp (n.length, minNoteLength, maxSequenceSeconds - n.start + minNoteLength);
            n.pitch = std::clamp (n.pitch, 0, 127);
            n.velocity = std::clamp (n.velocity, 1, 127);
            std::erase_if (n.bend, [] (const PitchPoint& p) { return ! std::isfinite (p.seconds) || ! std::isfinite (p.semitones) || p.seconds < 0.0; });
            for (auto& p : n.bend)
                p.semitones = std::clamp (p.semitones, -maxBend, maxBend);
            std::stable_sort (n.bend.begin(), n.bend.end(), [] (const PitchPoint& a, const PitchPoint& b) { return a.seconds < b.seconds; });
            if (std::all_of (n.bend.begin(), n.bend.end(), [] (const PitchPoint& p) { return std::abs (p.semitones) < 1.0e-6; }))
                n.bend.clear();
            clean.push_back (n);
            if (clean.size() >= maxNotes)
                break;
        }
        std::stable_sort (clean.begin(), clean.end(), before);
        // La misma nota empezando a la vez (p. ej. tras cuantizar) suena como una sola: se queda la más larga
        std::vector<MidiNote> unique;
        unique.reserve (clean.size());
        for (const auto& n : clean)
        {
            if (! unique.empty() && unique.back().pitch == n.pitch && std::abs (unique.back().start - n.start) < 1.0e-9)
            {
                unique.back().length = std::max (unique.back().length, n.length);
                unique.back().velocity = std::max (unique.back().velocity, n.velocity);
                continue;
            }
            unique.push_back (n);
        }
        notes = std::move (unique);
        std::erase_if (controls, [] (const ControlPoint& c)
                       { return ! std::isfinite (c.seconds) || ! std::isfinite (c.value) || c.seconds < 0.0 || c.seconds > maxSequenceSeconds || c.number < 0 || c.number > 119; });
        for (auto& c : controls)
            c.value = std::clamp (c.value, 0.0, 127.0);
        std::stable_sort (controls.begin(), controls.end(), [] (const ControlPoint& a, const ControlPoint& b) { return a.seconds < b.seconds; });
        if (! std::isfinite (length))
            length = 0.0;
        length = std::clamp (std::max (length, endOfNotes()), 0.0, maxSequenceSeconds + 1.0);
    }

    // =====================================================================================
    /** Controladores que son parte de la interpretación: no el pedal (alarga las notas), ni bancos, ni ajustes del instrumento. */
    static bool isPerformanceControl (int number) noexcept
    {
        return number != 0 && number != 32 && number != 64 && number != 6 && number != 38 && ! (number >= 96 && number <= 101) && number < 120;
    }

    MidiSequence sequenceFromMessages (const std::vector<TimedMidiMessage>& messages, double length)
    {
        MidiSequence seq;
        seq.length = std::max (0.0, length);
        struct Held { double start = -1.0; int velocity = 0; bool released = false; std::vector<PitchPoint> bend {}; };
        std::array<Held, 128> held {};
        bool sustain = false;
        double wheel = 0.0;                         // semitonos
        std::array<int, 128> lastControl;
        lastControl.fill (-1);

        auto close = [&] (int pitch, double at)
        {
            auto& h = held[static_cast<size_t> (pitch)];
            if (h.start < 0.0)
                return;
            seq.notes.push_back ({ h.start, std::max (minNoteLength, at - h.start), pitch, h.velocity, std::move (h.bend) });
            h = {};
        };

        for (const auto& m : messages)
        {
            const int type = m.status & 0xf0;
            const int pitch = m.data1 & 0x7f;
            const double t = std::max (0.0, m.seconds);
            if (type == 0x90 && m.data2 > 0)
            {
                close (pitch, t);           // la misma nota otra vez: termina la anterior
                held[static_cast<size_t> (pitch)] = { t, m.data2 & 0x7f, false, {} };
                if (std::abs (wheel) > 1.0e-6)
                    held[static_cast<size_t> (pitch)].bend.push_back ({ 0.0, wheel });
            }
            else if (type == 0x80 || (type == 0x90 && m.data2 == 0))
            {
                if (sustain)
                    held[static_cast<size_t> (pitch)].released = true;
                else
                    close (pitch, t);
            }
            else if (type == 0xb0 && m.data1 == 64)
            {
                sustain = m.data2 >= 64;
                if (! sustain)
                    for (int p = 0; p < 128; ++p)
                        if (held[static_cast<size_t> (p)].released)
                            close (p, t);
            }
            else if (type == 0xb0 && (m.data1 == 123 || m.data1 == 120))
            {
                for (int p = 0; p < 128; ++p)
                    close (p, t);
            }
            else if (type == 0xe0)
            {
                // La rueda de tono, en las notas que suenan (±2 semitonos, lo habitual)
                const double before = wheel;
                wheel = std::round (((m.data1 & 0x7f) + 128 * (m.data2 & 0x7f) - 8192) / 8192.0 * 2.0 * 100.0) / 100.0;
                for (auto& h : held)
                    if (h.start >= 0.0)
                    {
                        const double at = t - h.start;
                        // La rueda estaba quieta: el tono se mantiene hasta ahora en vez de ir cambiando en recta
                        if (at - (h.bend.empty() ? 0.0 : h.bend.back().seconds) > 0.03)
                            h.bend.push_back ({ at - 0.001, before });
                        h.bend.push_back ({ at, wheel });
                    }
            }
            else if (type == 0xb0 && isPerformanceControl (pitch) && lastControl[static_cast<size_t> (pitch)] != m.data2)
            {
                lastControl[static_cast<size_t> (pitch)] = m.data2;
                seq.controls.push_back ({ t, pitch, static_cast<double> (m.data2 & 0x7f), false });
            }
        }
        for (int p = 0; p < 128; ++p)
            close (p, std::max (seq.length, held[static_cast<size_t> (p)].start + minNoteLength));
        seq.normalise();
        return seq;
    }

    // =====================================================================================
    void quantize (MidiSequence& seq, const std::vector<std::size_t>& indices, double grid, double gridOrigin,
                   double strength, bool ends)
    {
        if (! (grid > 1.0e-4) || ! std::isfinite (gridOrigin))
            return;
        quantize (seq, indices, [=] (double t) { return gridOrigin + std::round ((t - gridOrigin) / grid) * grid; },
                  [grid] (double) { return grid; }, strength, ends);
    }

    MidiSequence atSongTempo (const MidiSequence& seq, double bpm, const TempoMap& tempoMap, double startBeat)
    {
        const double origin = tempoMap.secondsAtBeat (startBeat);
        auto moved = [&] (double seconds) { return tempoMap.secondsAtBeat (startBeat + seconds * bpm / 60.0) - origin; };
        MidiSequence out;
        out.length = moved (seq.length);
        for (const auto& n : seq.notes)
        {
            const double start = moved (n.start);
            auto bend = n.bend;
            for (auto& p : bend)
                p.seconds = moved (n.start + p.seconds) - start;
            out.notes.push_back ({ start, std::max (minNoteLength, moved (n.start + n.length) - start), n.pitch, n.velocity, std::move (bend) });
        }
        for (auto c : seq.controls)
        {
            c.seconds = moved (c.seconds);
            out.controls.push_back (c);
        }
        out.normalise();
        return out;
    }

    void quantize (MidiSequence& seq, const std::vector<std::size_t>& indices, const std::function<double (double)>& snap,
                   const std::function<double (double)>& cell, double strength, bool ends)
    {
        strength = std::clamp (strength, 0.0, 1.0);
        forSelected (seq, indices, [&] (MidiNote& n)
        {
            const double end = n.start + n.length;
            const double target = std::max (0.0, snap (n.start));
            n.start = std::max (0.0, n.start + (target - n.start) * strength);
            if (ends)
            {
                const double endTarget = std::max (target + cell (target), snap (end));
                const double newEnd = end + (endTarget - end) * strength;
                n.length = std::max (minNoteLength, newEnd - n.start);
            }
            else
            {
                n.length = std::max (minNoteLength, end - n.start);
            }
        });
        seq.normalise();
    }

    void transpose (MidiSequence& seq, const std::vector<std::size_t>& indices, int semitones)
    {
        forSelected (seq, indices, [&] (MidiNote& n) { n.pitch = std::clamp (n.pitch + semitones, 0, 127); });
        seq.normalise();
    }

    void changeVelocity (MidiSequence& seq, const std::vector<std::size_t>& indices, double scale, int add)
    {
        if (! std::isfinite (scale))
            return;
        forSelected (seq, indices, [&] (MidiNote& n)
        {
            n.velocity = std::clamp (static_cast<int> (std::lround (n.velocity * scale)) + add, 1, 127);
        });
    }

    // =====================================================================================
    void appendSegmentEvents (std::vector<ScheduledMidi>& out, const MidiSequence& seq, double sampleRate,
                              std::int64_t segmentStart, std::int64_t segmentOffset, std::int64_t segmentLength,
                              int channel, float velocityScale)
    {
        if (sampleRate <= 0.0 || segmentLength <= 0)
            return;
        const auto ch = static_cast<std::uint8_t> (std::clamp (channel, 0, 15));
        const std::int64_t segmentEnd = segmentOffset + segmentLength;    // en muestras de la toma
        const auto step = std::max<std::int64_t> (1, static_cast<std::int64_t> (sampleRate * expressionStepSeconds));

        // Controladores: el valor con el que se entra en el trozo y, en las rampas, un paso cada pocas milésimas
        std::array<bool, 128> seen {};
        for (const auto& first : seq.controls)
        {
            if (std::exchange (seen[static_cast<std::size_t> (first.number)], true))
                continue;
            int last = -1;
            const auto put = [&] (std::int64_t at, double value)
            {
                const int rounded = std::clamp (static_cast<int> (std::lround (value)), 0, 127);
                if (at < segmentOffset || at >= segmentEnd || rounded == last)
                    return;
                last = rounded;
                out.push_back ({ segmentStart + (at - segmentOffset), static_cast<std::uint8_t> (0xb0 | ch),
                                 static_cast<std::uint8_t> (first.number), static_cast<std::uint8_t> (rounded) });
            };
            const ControlPoint* from = nullptr;
            const auto walk = [&] (const ControlPoint* to)          // de 'from' a 'to' (nullptr: hasta el final del trozo)
            {
                const auto a = static_cast<std::int64_t> (std::llround (from->seconds * sampleRate));
                const auto b = to != nullptr ? static_cast<std::int64_t> (std::llround (to->seconds * sampleRate)) : segmentEnd;
                const auto start = std::max (a, segmentOffset);
                if (start >= std::min (b, segmentEnd))
                    return;
                const auto valueAt = [&] (std::int64_t at)
                {
                    return to != nullptr && from->ramp ? from->value + (to->value - from->value) * static_cast<double> (at - a) / static_cast<double> (b - a) : from->value;
                };
                put (start, valueAt (start));
                if (to != nullptr && from->ramp)
                    for (auto at = start + step; at < std::min (b, segmentEnd); at += step)
                        put (at, valueAt (at));
            };
            for (const auto& c : seq.controls)
            {
                if (c.number != first.number)
                    continue;
                if (from != nullptr)
                    walk (&c);
                from = &c;
            }
            walk (nullptr);
        }

        std::array<bool, 128> bent {};          // teclas que se han quedado fuera de su tono
        for (const auto& n : seq.notes)
        {
            const auto on = static_cast<std::int64_t> (std::llround (n.start * sampleRate));
            if (on < segmentOffset)
                continue;
            if (on >= segmentEnd)
                break;            // ordenadas por inicio
            auto off = static_cast<std::int64_t> (std::llround ((n.start + n.length) * sampleRate));
            off = std::clamp (off, on + 1, segmentEnd);
            const int velocity = std::clamp (static_cast<int> (std::lround (static_cast<float> (n.velocity) * velocityScale)), 1, 127);
            const auto key = static_cast<std::size_t> (n.pitch & 0x7f);
            if (! n.bend.empty() || bent[key])
            {
                int lastCents = bent[key] ? 32767 : 0;
                for (auto at = on; at < off; at += step)
                {
                    const int cents = static_cast<int> (std::lround (100.0 * bendAt (n.bend, static_cast<double> (at - on) / sampleRate)));
                    if (cents != lastCents)
                        out.push_back ({ segmentStart + (at - segmentOffset), noteBendStatus, static_cast<std::uint8_t> (n.pitch), 0, static_cast<std::int16_t> (cents) });
                    lastCents = cents;
                    if (n.bend.empty())
                        break;
                }
                bent[key] = lastCents != 0;
            }
            out.push_back ({ segmentStart + (on - segmentOffset), static_cast<std::uint8_t> (0x90 | ch),
                             static_cast<std::uint8_t> (n.pitch), static_cast<std::uint8_t> (velocity) });
            out.push_back ({ segmentStart + (off - segmentOffset), static_cast<std::uint8_t> (0x80 | ch),
                             static_cast<std::uint8_t> (n.pitch), 0 });
        }
    }

    void sortScheduled (std::vector<ScheduledMidi>& events)
    {
        std::stable_sort (events.begin(), events.end(), [] (const ScheduledMidi& a, const ScheduledMidi& b)
        {
            if (a.position != b.position)
                return a.position < b.position;
            // Primero lo que se suelta; luego, controladores e inflexiones, para que la nota nazca ya con ellos
            const auto rank = [] (const ScheduledMidi& e) { const int type = e.status & 0xf0; return type == 0x80 ? 0 : type == 0x90 ? 2 : 1; };
            return rank (a) < rank (b);
        });
    }

    // =====================================================================================
    namespace
    {
        /** "B inicio nota t:st t:st..." por cada nota con inflexión y "C número t:valor[r]..." por controlador. Vacío si no hay nada. */
        std::string expressionText (const MidiSequence& seq)
        {
            std::string text;
            const auto add = [&text] (double v)
            {
                char buffer[32];
                const auto r = std::to_chars (buffer, buffer + sizeof (buffer), std::round (v * 1.0e6) / 1.0e6);
                text.append (buffer, r.ptr);
            };
            for (const auto& n : seq.notes)
            {
                if (n.bend.empty())
                    continue;
                text += "B ";
                add (n.start);
                text += ' ' + std::to_string (n.pitch);
                for (const auto& p : n.bend)
                {
                    text += ' ';
                    add (p.seconds);
                    text += ':';
                    add (p.semitones);
                }
                text += '\n';
            }
            for (int number = 0; number < 120; ++number)
            {
                bool started = false;
                for (const auto& c : seq.controls)
                {
                    if (c.number != number)
                        continue;
                    if (! std::exchange (started, true))
                        text += "C " + std::to_string (number);
                    text += ' ';
                    add (c.seconds);
                    text += ':';
                    add (c.value);
                    if (c.ramp)
                        text += 'r';
                }
                if (started)
                    text += '\n';
            }
            return text.empty() ? text : std::string (expressionTag) + text;
        }

        /** Lo contrario. Lo que no se entienda se ignora. */
        void applyExpressionText (std::string_view text, MidiSequence& seq)
        {
            if (! text.starts_with (expressionTag))
                return;
            text.remove_prefix (expressionTag.size());
            const auto number = [] (std::string_view& s, double& v)
            {
                const auto r = std::from_chars (s.data(), s.data() + s.size(), v);
                if (r.ec != std::errc() || ! std::isfinite (v))
                    return false;
                s.remove_prefix (static_cast<std::size_t> (r.ptr - s.data()));
                return true;
            };
            const auto skip = [] (std::string_view& s, char c)
            {
                if (s.empty() || s.front() != c)
                    return false;
                s.remove_prefix (1);
                return true;
            };
            while (! text.empty())
            {
                const auto end = std::min (text.find ('\n'), text.size());
                auto line = text.substr (0, end);
                text.remove_prefix (std::min (text.size(), end + 1));
                const char kind = line.empty() ? ' ' : line.front();
                if ((kind != 'B' && kind != 'C') || line.size() < 3)
                    continue;
                line.remove_prefix (2);
                double start = 0.0, key = 0.0, at = 0.0, value = 0.0;
                if (kind == 'B')
                {
                    if (! number (line, start) || ! skip (line, ' ') || ! number (line, key))
                        continue;
                    MidiNote* note = nullptr;           // la de esa tecla que empieza más cerca (el archivo redondea a tics)
                    for (auto& n : seq.notes)
                        if (n.pitch == static_cast<int> (key) && std::abs (n.start - start) < 0.003
                            && (note == nullptr || std::abs (n.start - start) < std::abs (note->start - start)))
                            note = &n;
                    while (note != nullptr && skip (line, ' ') && number (line, at) && skip (line, ':') && number (line, value))
                        note->bend.push_back ({ at, value });
                    continue;
                }
                if (! number (line, key))
                    continue;
                while (skip (line, ' ') && number (line, at) && skip (line, ':') && number (line, value))
                {
                    const bool ramp = skip (line, 'r');
                    seq.controls.push_back ({ at, static_cast<int> (key), value, ramp });
                }
            }
        }

        /** El texto propio de un archivo escrito por writeSequenceMidi (va el primero de la pista, con tempo y compás). */
        std::string_view findExpressionText (const std::uint8_t* data, std::size_t size)
        {
            const std::string_view file (reinterpret_cast<const char*> (data), size);
            const auto at = file.find (expressionTag);
            if (at == std::string_view::npos)
                return {};
            // Delante está su largo en base 128: se busca el que cuadra con 0xff 0x7f
            for (std::size_t digits = 1; digits <= 4 && at >= digits + 2; ++digits)
                if (data[at - digits - 2] == 0xff && data[at - digits - 1] == 0x7f)
                {
                    std::size_t length = 0;
                    for (std::size_t i = at - digits; i < at; ++i)
                        length = (length << 7) | (data[i] & 0x7fu);
                    return file.substr (at, length);
                }
            return {};
        }
    }

    std::vector<std::uint8_t> writeSequenceMidi (const MidiSequence& seq, double bpm, int beatsPerBar, int channel)
    {
        return writeSequenceMidi (seq, TempoMap (bpm, beatsPerBar), 0.0, channel);
    }

    std::vector<std::uint8_t> writeSequenceMidi (const MidiSequence& seq, const TempoMap& tempoMap, double originSeconds, int channel)
    {
        constexpr int ppq = 960;
        const double originBeat = tempoMap.beatAtSeconds (originSeconds);
        auto tickAt = [&] (double seconds)
        {
            return static_cast<std::int64_t> (std::llround ((tempoMap.beatAtSeconds (originSeconds + seconds) - originBeat) * ppq));
        };
        const auto ch = static_cast<std::uint8_t> (std::clamp (channel, 0, 15));

        struct Ev { std::int64_t tick; int order; std::vector<std::uint8_t> bytes; };
        std::vector<Ev> events;
        events.reserve (seq.notes.size() * 2 + 2);
        auto addTempo = [&events] (std::int64_t tick, double bpm, int beatsPerBar)
        {
            const auto us = static_cast<std::uint32_t> (std::llround (60000000.0 / bpm));
            events.push_back ({ tick, -1, { 0xff, 0x51, 0x03, static_cast<std::uint8_t> ((us >> 16) & 0xff),
                                            static_cast<std::uint8_t> ((us >> 8) & 0xff), static_cast<std::uint8_t> (us & 0xff) } });
            events.push_back ({ tick, -1, { 0xff, 0x58, 0x04, static_cast<std::uint8_t> (beatsPerBar), 2, 24, 8 } });
        };
        addTempo (0, tempoMap.bpmAtSeconds (originSeconds), tempoMap.beatsPerBarAtSeconds (originSeconds));
        for (const auto& c : tempoMap.getChanges())
            if (const double at = tempoMap.secondsOfBar (c.bar) - originSeconds; at > 1.0e-6 && at < seq.length)
                addTempo (tickAt (at), c.bpm, c.beatsPerBar);

        // Las inflexiones y los controladores van dos veces: como mensajes normales, para otros programas, y tal como
        // se escribieron en un texto propio (los mensajes no dicen de qué nota es cada inflexión)
        if (const auto expression = expressionText (seq); ! expression.empty())
        {
            Ev meta { 0, -1, { 0xff, 0x7f } };
            putVlq (meta.bytes, static_cast<std::uint32_t> (expression.size()));
            meta.bytes.insert (meta.bytes.end(), expression.begin(), expression.end());
            events.push_back (std::move (meta));
            std::vector<ScheduledMidi> plain;
            constexpr double rate = 1000.0;
            appendSegmentEvents (plain, seq, rate, 0, 0, static_cast<std::int64_t> (std::ceil (seq.length * rate)) + 1, channel);
            if (std::any_of (plain.begin(), plain.end(), [] (const ScheduledMidi& e) { return e.status == noteBendStatus; }))
                for (const auto& [number, value] : std::array<std::pair<int, int>, 4> { { { 101, 0 }, { 100, 0 }, { 6, static_cast<int> (maxBend) }, { 38, 0 } } })
                    events.push_back ({ 0, 0, { static_cast<std::uint8_t> (0xb0 | ch), static_cast<std::uint8_t> (number), static_cast<std::uint8_t> (value) } });
            for (const auto& e : plain)
            {
                const auto tick = tickAt (static_cast<double> (e.position) / rate);
                if (e.status == noteBendStatus)
                {
                    const int wheel = std::clamp (8192 + static_cast<int> (std::lround (e.cents / (100.0 * maxBend) * 8191.0)), 0, 16383);
                    events.push_back ({ tick, 1, { static_cast<std::uint8_t> (0xe0 | ch), static_cast<std::uint8_t> (wheel & 0x7f), static_cast<std::uint8_t> (wheel >> 7) } });
                }
                else if ((e.status & 0xf0) == 0xb0)
                {
                    events.push_back ({ tick, 1, { e.status, e.data1, e.data2 } });
                }
            }
        }

        for (const auto& n : seq.notes)
        {
            const auto on = tickAt (n.start);
            const auto off = std::max (on + 1, tickAt (n.start + n.length));
            const auto pitch = static_cast<std::uint8_t> (std::clamp (n.pitch, 0, 127));
            events.push_back ({ on, 2, { static_cast<std::uint8_t> (0x90 | ch), pitch, static_cast<std::uint8_t> (std::clamp (n.velocity, 1, 127)) } });
            events.push_back ({ off, 0, { static_cast<std::uint8_t> (0x80 | ch), pitch, 0 } });
        }
        std::stable_sort (events.begin(), events.end(), [] (const Ev& a, const Ev& b)
        {
            return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
        });

        std::vector<std::uint8_t> track;
        std::int64_t last = 0;
        for (const auto& e : events)
        {
            putVlq (track, static_cast<std::uint32_t> (std::clamp<std::int64_t> (e.tick - last, 0, 0x0fffffff)));
            track.insert (track.end(), e.bytes.begin(), e.bytes.end());
            last = std::max (last, e.tick);
        }
        // Fin de pista en el final de la toma (que el largo se conserve al leerla)
        const auto endTick = std::max (last, tickAt (seq.length));
        putVlq (track, static_cast<std::uint32_t> (std::clamp<std::int64_t> (endTick - last, 0, 0x0fffffff)));
        track.insert (track.end(), { 0xff, 0x2f, 0x00 });

        std::vector<std::uint8_t> file { 'M', 'T', 'h', 'd' };
        put32 (file, 6);
        file.insert (file.end(), { 0, 0, 0, 1, static_cast<std::uint8_t> (ppq >> 8), static_cast<std::uint8_t> (ppq & 0xff) });
        file.insert (file.end(), { 'M', 'T', 'r', 'k' });
        put32 (file, static_cast<std::uint32_t> (track.size()));
        file.insert (file.end(), track.begin(), track.end());
        return file;
    }

    namespace
    {
        /** Tick del archivo a segundos con el mapa de tempos. */
        struct TickToSeconds
        {
            struct Point { std::int64_t tick; double seconds; double secondsPerTick; };
            std::vector<Point> points;

            TickToSeconds (const score::MidiImport& m)
            {
                const double ppq = std::max (1, m.ppq);
                auto tempos = m.tempos;
                std::stable_sort (tempos.begin(), tempos.end(), [] (const auto& a, const auto& b) { return a.tick < b.tick; });
                double spt = 60.0 / (120.0 * ppq);
                points.push_back ({ 0, 0.0, spt });
                for (const auto& t : tempos)
                {
                    const double bpm = std::clamp (t.bpm, 1.0, 1000.0);
                    const auto& p = points.back();
                    const auto tick = std::max<std::int64_t> (p.tick, t.tick);
                    const double seconds = p.seconds + static_cast<double> (tick - p.tick) * p.secondsPerTick;
                    spt = 60.0 / (bpm * ppq);
                    if (tick == p.tick)
                        points.back().secondsPerTick = spt;
                    else
                        points.push_back ({ tick, seconds, spt });
                }
            }

            double operator() (std::int64_t tick) const
            {
                auto it = std::upper_bound (points.begin(), points.end(), tick, [] (std::int64_t t, const Point& p) { return t < p.tick; });
                const auto& p = *(it - 1);
                return p.seconds + static_cast<double> (tick - p.tick) * p.secondsPerTick;
            }
        };
    }

    namespace
    {
        /** Tick más alto de cualquier evento (incluido el fin de pista): el largo real de la toma. */
        std::int64_t lastEventTick (const std::uint8_t* data, std::size_t size)
        {
            std::int64_t maxTick = 0;
            std::size_t p = 14;
            while (p + 8 <= size)
            {
                const auto chunkLength = (std::uint32_t (data[p + 4]) << 24) | (std::uint32_t (data[p + 5]) << 16)
                                       | (std::uint32_t (data[p + 6]) << 8) | std::uint32_t (data[p + 7]);
                const bool isTrack = data[p] == 'M' && data[p + 1] == 'T' && data[p + 2] == 'r' && data[p + 3] == 'k';
                std::size_t q = p + 8;
                const std::size_t end = std::min<std::size_t> (size, q + chunkLength);
                std::int64_t tick = 0;
                std::uint8_t running = 0;
                auto vlq = [&] (std::uint32_t& v)
                {
                    v = 0;
                    for (int i = 0; i < 4 && q < end; ++i)
                    {
                        const auto b = data[q++];
                        v = (v << 7) | (b & 0x7fu);
                        if ((b & 0x80) == 0)
                            return true;
                    }
                    return false;
                };
                while (isTrack && q < end)
                {
                    std::uint32_t delta = 0;
                    if (! vlq (delta))
                        break;
                    tick += delta;
                    maxTick = std::max (maxTick, tick);
                    if (q >= end)
                        break;
                    std::uint8_t status = data[q];
                    if (status & 0x80)
                        ++q;
                    else
                        status = running;
                    if (status == 0xff || status == 0xf0 || status == 0xf7)
                    {
                        if (status == 0xff && q < end)
                            ++q;              // tipo de meta
                        std::uint32_t len = 0;
                        if (! vlq (len))
                            break;
                        q += len;
                        continue;
                    }
                    if ((status & 0x80) == 0)
                        break;            // estado corrido sin estado previo
                    running = status;
                    const int type = status & 0xf0;
                    q += (type == 0xc0 || type == 0xd0) ? 1u : 2u;
                }
                if (chunkLength > size - p - 8)
                    break;
                p += 8 + chunkLength;
            }
            return maxTick;
        }
    }

    bool readSequenceMidi (const std::uint8_t* data, std::size_t size, MidiSequence& out, std::string& error, bool* channel10, bool allowEmpty)
    {
        out = {};
        score::MidiImport m;
        if (! score::readMidiFile (data, size, m, error, allowEmpty))
            return false;
        const TickToSeconds toSeconds (m);
        std::size_t drums = 0, total = 0;
        std::int64_t lastTick = 0;
        for (const auto& t : m.tracks)
            for (const auto& n : t.notes)
            {
                const double start = toSeconds (n.start);
                const double end = toSeconds (static_cast<std::int64_t> (n.start) + std::max (1, n.length));
                out.notes.push_back ({ start, end - start, n.midi, n.velocity });
                lastTick = std::max (lastTick, static_cast<std::int64_t> (n.start) + n.length);
                ++total;
                if (t.channel == 9)
                    ++drums;
                if (out.notes.size() > maxNotes)
                {
                    error = amt::i18n::tr (std::string ("El archivo tiene demasiadas notas."));
                    out = {};
                    return false;
                }
            }
        if (out.notes.empty() && ! allowEmpty)
        {
            error = amt::i18n::tr (std::string ("El archivo MIDI no tiene notas."));
            return false;
        }
        out.length = toSeconds (std::max (lastTick, lastEventTick (data, size)));
        applyExpressionText (findExpressionText (data, size), out);
        out.normalise();
        if (channel10 != nullptr)
            *channel10 = drums * 2 > total;
        return true;
    }
}
