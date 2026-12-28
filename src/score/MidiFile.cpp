#include "score/MidiFile.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace amt::score
{
    namespace
    {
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

        void put16 (std::vector<std::uint8_t>& out, std::uint32_t v)
        {
            out.push_back (static_cast<std::uint8_t> ((v >> 8) & 0xff));
            out.push_back (static_cast<std::uint8_t> (v & 0xff));
        }

        struct TimedEvent
        {
            int tick;
            int order;                       // a igual tick: metas, apagados y luego encendidos
            std::vector<std::uint8_t> bytes;
        };

        void appendTrack (std::vector<std::uint8_t>& file, std::vector<TimedEvent> events)
        {
            std::stable_sort (events.begin(), events.end(), [] (const TimedEvent& a, const TimedEvent& b)
            {
                return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
            });
            std::vector<std::uint8_t> data;
            int last = 0;
            for (const auto& e : events)
            {
                putVlq (data, static_cast<std::uint32_t> (std::max (0, e.tick - last)));
                data.insert (data.end(), e.bytes.begin(), e.bytes.end());
                last = std::max (last, e.tick);
            }
            putVlq (data, 0);
            data.insert (data.end(), { 0xff, 0x2f, 0x00 });
            file.insert (file.end(), { 'M', 'T', 'r', 'k' });
            put32 (file, static_cast<std::uint32_t> (data.size()));
            file.insert (file.end(), data.begin(), data.end());
        }

        TimedEvent meta (int tick, std::uint8_t type, const std::vector<std::uint8_t>& payload)
        {
            TimedEvent e { tick, 0, { 0xff, type } };
            putVlq (e.bytes, static_cast<std::uint32_t> (payload.size()));
            e.bytes.insert (e.bytes.end(), payload.begin(), payload.end());
            return e;
        }

        TimedEvent textMeta (int tick, std::uint8_t type, const std::string& text)
        {
            return meta (tick, type, std::vector<std::uint8_t> (text.begin(), text.begin() + static_cast<long> (std::min<size_t> (text.size(), 200))));
        }

        int log2Exact (int v)
        {
            int r = 0;
            while (v > 1) { v >>= 1; ++r; }
            return r;
        }

        // ---------------------------------------------------------------- lectura
        struct Reader
        {
            const std::uint8_t* p;
            const std::uint8_t* end;
            bool ok = true;

            std::uint32_t byte()
            {
                if (p >= end) { ok = false; return 0; }
                return *p++;
            }
            std::uint32_t be (int n)
            {
                std::uint32_t v = 0;
                for (int i = 0; i < n; ++i)
                    v = (v << 8) | byte();
                return v;
            }
            std::uint32_t vlq()
            {
                std::uint32_t v = 0;
                for (int i = 0; i < 4; ++i)
                {
                    const auto b = byte();
                    v = (v << 7) | (b & 0x7f);
                    if ((b & 0x80) == 0)
                        return v;
                }
                ok = false;
                return v;
            }
        };
    }

    std::vector<std::uint8_t> writeMidiFile (const Score& score)
    {
        std::vector<std::uint8_t> file { 'M', 'T', 'h', 'd' };
        put32 (file, 6);
        put16 (file, 1);
        put16 (file, static_cast<std::uint32_t> (score.parts.size() + 1));
        put16 (file, ticksPerQuarter);

        // Pista de tempo
        {
            std::vector<TimedEvent> events;
            events.push_back (textMeta (0, 0x03, score.title));
            for (const auto& p : tempoMap (score).points)
            {
                const auto us = static_cast<std::uint32_t> (std::lround (60000000.0 / p.bpm));
                events.push_back (meta (p.tick, 0x51, { static_cast<std::uint8_t> (us >> 16), static_cast<std::uint8_t> (us >> 8), static_cast<std::uint8_t> (us) }));
            }
            int tick = 0;
            for (int m = 0; m < score.numMeasures(); ++m)
            {
                const auto& info = score.measures[static_cast<size_t> (m)];
                const bool first = m == 0;
                const auto* prev = first ? nullptr : &score.measures[static_cast<size_t> (m - 1)];
                if (first || prev->beats != info.beats || prev->beatType != info.beatType)
                    events.push_back (meta (tick, 0x58, { static_cast<std::uint8_t> (info.beats), static_cast<std::uint8_t> (log2Exact (info.beatType)), 24, 8 }));
                if (first || prev->keyFifths != info.keyFifths)
                    events.push_back (meta (tick, 0x59, { static_cast<std::uint8_t> (static_cast<std::int8_t> (info.keyFifths)), 0 }));
                tick += score.measureLength (m);
            }
            appendTrack (file, std::move (events));
        }

        // Una pista por parte
        const auto notes = playNotes (score);
        int nextChannel = 0;
        for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
        {
            const auto& part = score.parts[static_cast<size_t> (p)];
            static constexpr int melodicChannels[15] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 15 };
            const int channel = part.kind == StaffKind::percussion ? 9 : melodicChannels[nextChannel++ % 15];
            std::vector<TimedEvent> events;
            events.push_back (textMeta (0, 0x03, part.name));
            if (channel != 9)
                events.push_back ({ 0, 1, { static_cast<std::uint8_t> (0xc0 | channel), static_cast<std::uint8_t> (part.midiProgram & 0x7f) } });
            const auto volume = static_cast<std::uint8_t> (std::lround (part.volume * 127.0f));
            const auto pan = static_cast<std::uint8_t> (std::clamp (static_cast<int> (std::lround ((part.pan + 1.0f) * 63.5f)), 0, 127));
            events.push_back ({ 0, 1, { static_cast<std::uint8_t> (0xb0 | channel), 7, volume } });
            events.push_back ({ 0, 1, { static_cast<std::uint8_t> (0xb0 | channel), 10, pan } });
            for (const auto& n : notes)
            {
                if (n.part != p)
                    continue;
                events.push_back ({ n.start, 3, { static_cast<std::uint8_t> (0x90 | channel), static_cast<std::uint8_t> (n.midi), static_cast<std::uint8_t> (std::clamp (n.velocity, 1, 127)) } });
                events.push_back ({ n.start + std::max (1, n.length), 2, { static_cast<std::uint8_t> (0x80 | channel), static_cast<std::uint8_t> (n.midi), 0 } });
            }
            appendTrack (file, std::move (events));
        }
        return file;
    }

    bool readMidiFile (const std::uint8_t* data, std::size_t size, MidiImport& out, std::string& error, bool allowEmpty)
    {
        out = {};
        Reader r { data, data + size };
        if (size < 14 || r.be (4) != 0x4d546864u)
        {
            error = amt::i18n::tr (std::string ("No es un archivo MIDI."));
            return false;
        }
        const auto headerLen = r.be (4);
        const auto format = r.be (2);
        const auto numTracks = r.be (2);
        const auto division = r.be (2);
        if (! r.ok || headerLen < 6 || format > 1)
        {
            error = format == 2 ? amt::i18n::tr (std::string ("Los MIDI de tipo 2 no están admitidos.")) : amt::i18n::tr (std::string ("Cabecera MIDI no válida."));
            return false;
        }
        if ((division & 0x8000) != 0 || division == 0)
        {
            error = amt::i18n::tr (std::string ("El MIDI usa tiempo SMPTE; solo se admiten archivos con pulsos por negra."));
            return false;
        }
        r.p = data + 8 + headerLen;
        out.ppq = static_cast<int> (division);

        for (std::uint32_t t = 0; t < numTracks && r.p + 8 <= r.end; ++t)
        {
            const auto id = r.be (4);
            const auto len = r.be (4);
            if (! r.ok || r.p + len > r.end)
            {
                error = amt::i18n::tr (std::string ("Archivo MIDI cortado."));
                return false;
            }
            const auto* trackEnd = r.p + len;
            if (id != 0x4d54726bu)
            {
                r.p = trackEnd;
                continue;
            }
            Reader tr { r.p, trackEnd };
            r.p = trackEnd;

            std::string trackName;
            std::map<int, MidiImport::TrackNotes> byChannel;
            std::map<std::pair<int, int>, std::vector<std::pair<int, int>>> pending;   // (canal, nota) -> (tick, vel)
            std::uint32_t tick = 0;
            std::uint32_t status = 0;
            while (tr.ok && tr.p < tr.end)
            {
                tick += tr.vlq();
                if (tick > 0x7fffffffu / 2)
                    break;
                std::uint32_t b = tr.byte();
                if (b == 0xff)
                {
                    const auto type = tr.byte();
                    const auto l = tr.vlq();
                    if (tr.p + l > tr.end) { tr.ok = false; break; }
                    const auto* payload = tr.p;
                    tr.p += l;
                    if (type == 0x2f)
                        break;
                    if (type == 0x03 && l > 0)
                        trackName.assign (reinterpret_cast<const char*> (payload), std::min<std::uint32_t> (l, 200));
                    else if (type == 0x51 && l == 3)
                    {
                        const auto us = (static_cast<std::uint32_t> (payload[0]) << 16) | (static_cast<std::uint32_t> (payload[1]) << 8) | payload[2];
                        if (us > 0)
                            out.tempos.push_back ({ static_cast<int> (tick), 60000000.0 / us });
                    }
                    else if (type == 0x58 && l >= 2 && payload[1] <= 5)
                        out.timeSigs.push_back ({ static_cast<int> (tick), std::max (1, static_cast<int> (payload[0])), 1 << payload[1] });
                    else if (type == 0x59 && l >= 1)
                        out.keySigs.push_back ({ static_cast<int> (tick), std::clamp (static_cast<int> (static_cast<std::int8_t> (payload[0])), -7, 7) });
                    continue;
                }
                if (b == 0xf0 || b == 0xf7)
                {
                    const auto l = tr.vlq();
                    tr.p = std::min (tr.end, tr.p + l);
                    continue;
                }
                std::uint32_t d1 = 0;
                if ((b & 0x80) != 0)
                {
                    status = b;
                    d1 = tr.byte();
                }
                else
                {
                    if (status == 0) { tr.ok = false; break; }
                    d1 = b;
                }
                const int type = static_cast<int> (status & 0xf0);
                const int channel = static_cast<int> (status & 0x0f);
                const bool twoBytes = type != 0xc0 && type != 0xd0;
                const std::uint32_t d2 = twoBytes ? tr.byte() : 0;
                auto& tn = byChannel[channel];
                tn.channel = channel;
                if (type == 0xc0)
                    tn.program = static_cast<int> (d1 & 0x7f);
                else if (type == 0x90 && d2 > 0)
                    pending[{ channel, static_cast<int> (d1) }].push_back ({ static_cast<int> (tick), static_cast<int> (d2) });
                else if (type == 0x80 || (type == 0x90 && d2 == 0))
                {
                    auto& list = pending[{ channel, static_cast<int> (d1) }];
                    if (! list.empty())
                    {
                        const auto [start, vel] = list.front();
                        list.erase (list.begin());
                        tn.notes.push_back ({ start, static_cast<int> (tick) - start, static_cast<int> (d1 & 0x7f), vel });
                    }
                }
            }
            if (! tr.ok)
            {
                error = amt::i18n::tr (std::string ("Pista MIDI no válida."));
                return false;
            }
            // Notas sin apagar: hasta el final de la pista
            for (auto& [key, list] : pending)
                for (const auto& [start, vel] : list)
                    byChannel[key.first].notes.push_back ({ start, std::max (1, static_cast<int> (tick) - start), key.second, vel });

            if (t == 0 && format == 1 && byChannel.empty())
                out.title = trackName;
            for (auto& [channel, tn] : byChannel)
            {
                if (tn.notes.empty())
                    continue;
                tn.name = trackName;
                out.tracks.push_back (std::move (tn));
            }
        }
        if (out.tracks.empty() && ! allowEmpty)
        {
            error = amt::i18n::tr (std::string ("El archivo MIDI no tiene notas."));
            return false;
        }
        return true;
    }

    Score scoreFromMidi (const MidiImport& midi)
    {
        const double scale = static_cast<double> (ticksPerQuarter) / std::max (1, midi.ppq);
        auto conv = [scale] (int t) { return static_cast<int> (std::lround (t * scale)); };

        std::vector<Part> parts;
        for (const auto& t : midi.tracks)
        {
            if (static_cast<int> (parts.size()) >= maxParts)
                break;
            Part p;
            if (t.channel == 9)
                p = makePart (PartPreset::drums);
            else if (t.program >= 24 && t.program <= 31)
                p = makePart (PartPreset::guitar);
            else if (t.program >= 32 && t.program <= 39)
                p = makePart (PartPreset::bass);
            else
            {
                p = makePart (PartPreset::piano);
                long sum = 0;
                for (const auto& n : t.notes)
                    sum += n.midi;
                if (! t.notes.empty() && sum / static_cast<long> (t.notes.size()) < 57)
                    p.clef = Clef::bass;
            }
            if (t.channel != 9)
                p.midiProgram = t.program;
            if (! t.name.empty())
                p.name = t.name;
            p.transpose = 0;   // el MIDI trae lo que suena
            parts.push_back (p);
        }

        int lastTick = 0;
        for (const auto& t : midi.tracks)
            for (const auto& n : t.notes)
                lastTick = std::max (lastTick, conv (n.start + n.length));

        // Compases según los cambios de compás del archivo
        auto timeSigs = midi.timeSigs;
        std::stable_sort (timeSigs.begin(), timeSigs.end(), [] (const auto& a, const auto& b) { return a.tick < b.tick; });
        Score score;
        score.title = midi.title.empty() ? amt::i18n::tr (std::string ("MIDI importado")) : midi.title;
        score.parts = parts;
        score.measures.clear();
        int tick = 0;
        int beats = 4, beatType = 4;
        size_t tsIndex = 0;
        while ((tick < lastTick || score.measures.empty()) && score.numMeasures() < maxMeasures)
        {
            while (tsIndex < timeSigs.size() && conv (timeSigs[tsIndex].tick) <= tick)
            {
                beats = std::clamp (timeSigs[tsIndex].beats, 1, 32);
                beatType = std::clamp (timeSigs[tsIndex].beatType, 1, 32);
                ++tsIndex;
            }
            MeasureInfo info;
            info.beats = beats;
            info.beatType = beatType;
            score.measures.push_back (info);
            tick += beats * ticksPerWhole / beatType;
        }
        for (const auto& k : midi.keySigs)
        {
            const int m = score.measureAt (conv (k.tick));
            for (int i = m; i < score.numMeasures(); ++i)
                score.measures[static_cast<size_t> (i)].keyFifths = k.fifths;
        }
        score.tempo = midi.tempos.empty() ? 120.0 : std::clamp (midi.tempos.front().bpm, 20.0, 400.0);
        for (size_t i = 1; i < midi.tempos.size(); ++i)
        {
            const int m = score.measureAt (conv (midi.tempos[i].tick));
            if (m > 0)
                score.measures[static_cast<size_t> (m)].tempo = std::clamp (midi.tempos[i].bpm, 20.0, 400.0);
        }
        for (auto& p : score.parts)
            p.measures.clear();
        normalizeAll (score);

        for (int p = 0; p < static_cast<int> (midi.tracks.size()) && p < static_cast<int> (score.parts.size()); ++p)
        {
            std::vector<RawNote> notes;
            for (const auto& n : midi.tracks[static_cast<size_t> (p)].notes)
                notes.push_back ({ conv (n.start), std::max (1, conv (n.length)), n.midi, n.velocity });
            placeNotes (score, p, std::move (notes), 0, true);
        }
        return score;
    }
}
