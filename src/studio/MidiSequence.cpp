#include "studio/MidiSequence.h"
#include "i18n/I18n.h"

#include "score/MidiFile.h"

#include <algorithm>
#include <array>
#include <cmath>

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
        if (! std::isfinite (length))
            length = 0.0;
        length = std::clamp (std::max (length, endOfNotes()), 0.0, maxSequenceSeconds + 1.0);
    }

    // =====================================================================================
    MidiSequence sequenceFromMessages (const std::vector<TimedMidiMessage>& messages, double length)
    {
        MidiSequence seq;
        seq.length = std::max (0.0, length);
        struct Held { double start = -1.0; int velocity = 0; bool released = false; };
        std::array<Held, 128> held {};
        bool sustain = false;

        auto close = [&] (int pitch, double at)
        {
            auto& h = held[static_cast<size_t> (pitch)];
            if (h.start < 0.0)
                return;
            seq.notes.push_back ({ h.start, std::max (minNoteLength, at - h.start), pitch, h.velocity });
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
                held[static_cast<size_t> (pitch)] = { t, m.data2 & 0x7f, false };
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
            out.notes.push_back ({ start, std::max (minNoteLength, moved (n.start + n.length) - start), n.pitch, n.velocity });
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
            const bool aOff = (a.status & 0xf0) == 0x80, bOff = (b.status & 0xf0) == 0x80;
            return aOff && ! bOff;
        });
    }

    // =====================================================================================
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

        for (const auto& n : seq.notes)
        {
            const auto on = tickAt (n.start);
            const auto off = std::max (on + 1, tickAt (n.start + n.length));
            const auto pitch = static_cast<std::uint8_t> (std::clamp (n.pitch, 0, 127));
            events.push_back ({ on, 1, { static_cast<std::uint8_t> (0x90 | ch), pitch, static_cast<std::uint8_t> (std::clamp (n.velocity, 1, 127)) } });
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

    bool readSequenceMidi (const std::uint8_t* data, std::size_t size, MidiSequence& out, std::string& error, bool* channel10)
    {
        out = {};
        score::MidiImport m;
        if (! score::readMidiFile (data, size, m, error))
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
        if (out.notes.empty())
        {
            error = amt::i18n::tr (std::string ("El archivo MIDI no tiene notas."));
            return false;
        }
        out.length = toSeconds (std::max (lastTick, lastEventTick (data, size)));
        out.normalise();
        if (channel10 != nullptr)
            *channel10 = drums * 2 > total;
        return true;
    }
}
