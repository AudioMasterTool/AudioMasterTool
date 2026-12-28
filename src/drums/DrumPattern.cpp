#include "drums/DrumPattern.h"
#include "i18n/I18n.h"

#include "dsp/DrumSynth.h"

#include <algorithm>
#include <cstring>

namespace amt::drums
{
    std::uint8_t nextVelocity (std::uint8_t current) noexcept
    {
        if (current == 0)              return velocityNormal;
        if (current == velocityNormal) return velocityAccent;
        if (current == velocityAccent) return velocityGhost;
        return 0;
    }

    // =====================================================================================
    double PatternShape::stepTime (int step) const noexcept
    {
        double t = step * stepQuarters();
        if (swing > 50 && stepsPerBeat % 2 == 0 && (step % 2) == 1)
            t += (static_cast<double> (swing) - 50.0) / 50.0 * stepQuarters();
        return t;
    }

    bool PatternShape::isValid() const noexcept
    {
        const bool unitOk = beatUnit == 2 || beatUnit == 4 || beatUnit == 8 || beatUnit == 16;
        const bool stepsOk = stepsPerBeat == 1 || stepsPerBeat == 2 || stepsPerBeat == 3 || stepsPerBeat == 4
                          || stepsPerBeat == 6 || stepsPerBeat == 8;
        return unitOk && stepsOk && beatsPerBar >= 1 && beatsPerBar <= maxBeatsPerBar
               && bars >= 1 && bars <= maxBars && swing >= 50 && swing <= 75;
    }

    void PatternShape::clamp() noexcept
    {
        beatsPerBar = std::clamp (beatsPerBar, 1, maxBeatsPerBar);
        bars = std::clamp (bars, 1, maxBars);
        swing = std::clamp (swing, 50, 75);
        if (! (beatUnit == 2 || beatUnit == 4 || beatUnit == 8 || beatUnit == 16))
            beatUnit = 4;
        if (! (stepsPerBeat == 1 || stepsPerBeat == 2 || stepsPerBeat == 3 || stepsPerBeat == 4 || stepsPerBeat == 6 || stepsPerBeat == 8))
            stepsPerBeat = 4;
    }

    // =====================================================================================
    Pattern::Pattern() : steps (static_cast<size_t> (maxLanes * maxStepsPerPattern), 0) {}

    std::uint8_t Pattern::get (int lane, int step) const noexcept
    {
        if (lane < 0 || lane >= maxLanes || step < 0 || step >= maxStepsPerPattern)
            return 0;
        return steps[static_cast<size_t> (lane * maxStepsPerPattern + step)];
    }

    void Pattern::set (int lane, int step, std::uint8_t velocity) noexcept
    {
        if (lane < 0 || lane >= maxLanes || step < 0 || step >= maxStepsPerPattern)
            return;
        steps[static_cast<size_t> (lane * maxStepsPerPattern + step)] = std::min<std::uint8_t> (velocity, 127);
    }

    void Pattern::clear() noexcept
    {
        std::fill (steps.begin(), steps.end(), std::uint8_t { 0 });
    }

    bool Pattern::isEmpty() const noexcept
    {
        return std::all_of (steps.begin(), steps.end(), [] (std::uint8_t v) { return v == 0; });
    }

    void Pattern::reshape (const PatternShape& requested)
    {
        auto next = requested;
        next.clamp();
        if (next == shape)
            return;

        // Se conserva cada golpe que cae exactamente en un paso de la nueva rejilla (sin contar el swing).
        std::vector<std::uint8_t> old = steps;
        const auto oldShape = shape;
        clear();
        shape = next;

        const double newStep = next.stepQuarters();
        const double newLength = next.lengthQuarters();
        for (int lane = 0; lane < maxLanes; ++lane)
        {
            for (int s = 0; s < oldShape.numSteps(); ++s)
            {
                const auto v = old[static_cast<size_t> (lane * maxStepsPerPattern + s)];
                if (v == 0)
                    continue;
                const double t = s * oldShape.stepQuarters();
                if (t >= newLength - 1.0e-9)
                    continue;
                const double idx = t / newStep;
                const auto nearest = std::llround (idx);
                if (std::abs (idx - static_cast<double> (nearest)) < 1.0e-6)
                    set (lane, static_cast<int> (nearest), v);
            }
        }
    }

    // =====================================================================================
    Song::Song()
        : lanes (defaultLanes()), patterns (static_cast<size_t> (maxPatterns))
    {
        static const char* names[] = { "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P" };
        for (size_t i = 0; i < patterns.size(); ++i)
            patterns[i].name = names[i];
        sequence.push_back ({ 0, 1 });
    }

    std::vector<Lane> Song::defaultLanes()
    {
        using S = dsp::DrumSound;
        const S order[] = { S::kick, S::snare, S::rim, S::clap, S::hatClosed, S::hatPedal, S::hatOpen,
                            S::tomLow, S::tomMid, S::tomHigh, S::crash, S::ride };
        std::vector<Lane> result;
        for (auto s : order)
        {
            Lane lane;
            lane.name = i18n::tr (dsp::drumSoundName (s));
            lane.sound = static_cast<int> (s);
            lane.note = dsp::generalMidiNote (s);
            result.push_back (lane);
        }
        return result;
    }

    bool Song::laneAudible (int lane) const noexcept
    {
        if (lane < 0 || lane >= static_cast<int> (lanes.size()))
            return false;
        const bool anySolo = std::any_of (lanes.begin(), lanes.end(), [] (const Lane& l) { return l.solo; });
        const auto& l = lanes[static_cast<size_t> (lane)];
        return ! l.mute && (! anySolo || l.solo);
    }

    std::vector<Segment> timeline (const Song& song)
    {
        std::vector<Segment> segs;
        const int current = std::clamp (song.currentPattern, 0, maxPatterns - 1);

        if (song.songMode && ! song.sequence.empty())
        {
            double t = 0.0;
            for (const auto& e : song.sequence)
            {
                if (e.pattern < 0 || e.pattern >= static_cast<int> (song.patterns.size()))
                    continue;
                const double len = song.patterns[static_cast<size_t> (e.pattern)].shape.lengthQuarters();
                for (int r = 0; r < std::clamp (e.repeats, 1, 16); ++r)
                {
                    segs.push_back ({ e.pattern, t, len });
                    t += len;
                }
            }
        }

        if (segs.empty() && current < static_cast<int> (song.patterns.size()))
            segs.push_back ({ current, 0.0, song.patterns[static_cast<size_t> (current)].shape.lengthQuarters() });
        return segs;
    }

    double Song::lengthQuarters() const noexcept
    {
        double total = 0.0;
        for (const auto& s : timeline (*this))
            total = std::max (total, s.start + s.length);
        return total;
    }

    std::vector<PatternShape> shapesOf (const Song& song)
    {
        std::vector<PatternShape> shapes;
        for (const auto& p : song.patterns)
            shapes.push_back (p.shape);
        return shapes;
    }

    // =====================================================================================
    // Ritmos de fábrica
    // =====================================================================================
    const std::vector<RhythmPreset>& rhythmPresets()
    {
        // Notas General MIDI: 36 bombo, 37 aro, 38 caja, 39 palmas, 42 charles cerrado, 44 pedal,
        // 46 charles abierto, 43/47/50 toms, 49 crash, 51 ride, 56 cencerro, 70 shaker
        // Tempos: valores habituales de cada estilo, como punto de partida.
        static const std::vector<RhythmPreset> presets {
            { "Rock básico", "Rock", 112.0, { 4, 4, 4, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 38, "....X.......X..." }, { 36, "x.......x.x....." } } },
            { "Rock con crash", "Rock", 120.0, { 4, 4, 4, 2, 50 }, {
                { 49, "X..............................." }, { 42, "..x.x.x.x.x.x.x.x.x.x.x.x.x.x.x." }, { 38, "....X.......X.......X.......X..." }, { 36, "x.......x.x.....x.......x.x..x.." } } },
            { "Rock a medio tiempo", "Rock", 80.0, { 4, 4, 4, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 38, "........X......." }, { 36, "x.........x....." } } },
            { "Hard rock con ride", "Rock", 126.0, { 4, 4, 4, 1, 50 }, {
                { 51, "x.x.x.x.x.x.x.x." }, { 38, "....X.......X..." }, { 36, "x.x.....x.x....." } } },
            { "Punk", "Rock", 180.0, { 4, 4, 4, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 38, "..X...X...X...X." }, { 36, "x...x...x...x..." } } },
            { "Metal (doble bombo)", "Metal", 160.0, { 4, 4, 4, 1, 50 }, {
                { 51, "x.x.x.x.x.x.x.x." }, { 38, "....X.......X..." }, { 36, "xxxxxxxxxxxxxxxx" } } },
            { "Metal galope", "Metal", 150.0, { 4, 4, 4, 1, 50 }, {
                { 49, "X..............." }, { 42, "..x.x.x.x.x.x.x." }, { 38, "....X.......X..." }, { 36, "x.xxx.xxx.xxx.xx" } } },
            { "Pop", "Pop", 100.0, { 4, 4, 4, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 38, "....X.......X..." }, { 36, "x......xx.x....." } } },
            { "Balada", "Pop", 72.0, { 4, 4, 2, 1, 50 }, {
                { 42, "xxxxxxxx" }, { 37, "..x...x." }, { 36, "x....x.." } } },
            { "Motown", "Pop", 120.0, { 4, 4, 4, 1, 50 }, {
                { 54, "....x.......x..." }, { 42, "x.x.x.x.x.x.x.x." }, { 38, "X...X...X...X..." }, { 36, "x.......x.x....." } } },
            { "Soul / R&B", "Soul", 92.0, { 4, 4, 4, 1, 58 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 38, "....X..o....X..." }, { 36, "x.....x...x....." } } },
            { "Funk", "Funk", 100.0, { 4, 4, 4, 1, 50 }, {
                { 42, "xoxoxoxoxoxoxoxo" }, { 38, "....X..o.o..X..o" }, { 36, "x.x...x...x....x" } } },
            { "Shuffle / blues", "Blues", 100.0, { 4, 4, 3, 1, 50 }, {
                { 51, "x.xx.xx.xx.x" }, { 38, "...X.....X.." }, { 36, "x.....x....." } } },
            { "Blues lento 12/8", "Blues", 70.0, { 12, 8, 1, 1, 50 }, {
                { 42, "xxxxxxxxxxxx" }, { 38, "...X.....X.." }, { 36, "x.....x....." } } },
            { "Swing de jazz", "Jazz", 140.0, { 4, 4, 3, 1, 50 }, {
                { 51, "x..x.xx..x.x" }, { 44, "...x.....x.." }, { 36, "o..o..o..o.." } } },
            { "Hip hop", "Urbano", 90.0, { 4, 4, 4, 1, 58 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 38, "....X.......X..." }, { 36, "x......x..x....." } } },
            { "Trap", "Urbano", 140.0, { 4, 4, 4, 1, 50 }, {
                { 42, "xxxxxxxxxxxxxxxx" }, { 39, "........X......." }, { 36, "x......x..x....x" } } },
            { "Reguetón (dembow)", "Urbano", 95.0, { 4, 4, 4, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 38, "...x..x....x..x." }, { 36, "x...x...x...x..." } } },
            { "House", "Electrónica", 124.0, { 4, 4, 4, 1, 50 }, {
                { 70, "oxoxoxoxoxoxoxox" }, { 46, "..x...x...x...x." }, { 39, "....X.......X..." }, { 36, "x...x...x...x..." } } },
            { "Techno", "Electrónica", 132.0, { 4, 4, 4, 1, 50 }, {
                { 42, "..x...x...x...x." }, { 39, "....x.......x..." }, { 51, "x.x.x.x.x.x.x.x." }, { 36, "x...x...x...x..." } } },
            { "Disco", "Electrónica", 120.0, { 4, 4, 4, 1, 50 }, {
                { 46, "..x...x...x...x." }, { 42, "x...x...x...x..." }, { 38, "....X.......X..." }, { 36, "x...x...x...x..." } } },
            { "Breakbeat", "Electrónica", 130.0, { 4, 4, 4, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 38, "....X..o.o..X..." }, { 36, "x.x.......xx...." } } },
            { "Drum and bass", "Electrónica", 174.0, { 4, 4, 4, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 38, "....X.......X..." }, { 36, "x.........x....." } } },
            { "Dubstep (medio tiempo)", "Electrónica", 140.0, { 4, 4, 4, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 38, "........X......." }, { 36, "x.........x....." } } },
            { "Reggae (one drop)", "Reggae", 75.0, { 4, 4, 4, 1, 58 }, {
                { 42, "x.x.x.x.x.x.x.x." }, { 37, "........X......." }, { 36, "........x......." } } },
            { "Son clave 3-2", "Latino", 100.0, { 4, 4, 4, 2, 50 }, {
                { 37, "x.....x.....x.......x...x......." }, { 56, "x...x...x...x...x...x...x...x..." }, { 36, "...x..x....x..x....x..x....x..x." } } },
            { "Bossa nova", "Latino", 130.0, { 4, 4, 2, 2, 50 }, {
                { 37, "x..x..x...x..x.." }, { 42, "xxxxxxxxxxxxxxxx" }, { 36, "x..xx..xx..xx..x" } } },
            { "Samba", "Latino", 100.0, { 4, 4, 4, 1, 50 }, {
                { 42, "XoxoXoxoXoxoXoxo" }, { 37, "..x..x.x..x..x.x" }, { 36, "x..xx..xx..xx..x" } } },
            { "Cumbia", "Latino", 95.0, { 4, 4, 4, 1, 50 }, {
                { 70, "..x...x...x...x." }, { 37, "....x.......x..." }, { 36, "x.......x......." } } },
            { "Rumba flamenca", "Latino", 110.0, { 4, 4, 4, 1, 50 }, {
                { 39, "x..x..x.x..x..x." }, { 37, "....x.......x..." }, { 36, "x.......x......." } } },
            { "Country (train beat)", "Country", 110.0, { 4, 4, 4, 1, 50 }, {
                { 38, "ooooXoooooooXooo" }, { 36, "x.......x......." } } },
            { "Marcha (pasodoble) 2/4", "Compases", 120.0, { 2, 4, 4, 1, 50 }, {
                { 49, "x......." }, { 38, "..x.x.x." }, { 36, "x...x..." } } },
            { "Polka 2/4", "Compases", 120.0, { 2, 4, 4, 1, 50 }, {
                { 38, "..X...X." }, { 36, "x...x..." } } },
            { "Vals 3/4", "Compases", 150.0, { 3, 4, 2, 1, 50 }, {
                { 42, "x.x.x." }, { 38, "..x.x." }, { 36, "x....." } } },
            { "Balada 6/8", "Compases", 60.0, { 6, 8, 2, 1, 50 }, {
                { 42, "x.x.x.x.x.x." }, { 38, "......X....." }, { 36, "x.........x." } } },
            { "Rock en 5/4", "Compases", 140.0, { 5, 4, 4, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x.x.x.x." }, { 38, "....X.......X.....X." }, { 36, "x.......x.x...x....." } } },
            { "7/8 (2+2+3)", "Compases", 160.0, { 7, 8, 2, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x." }, { 38, "....X.....X..." }, { 36, "x.......x....." } } },
            { "9/8 (2+2+2+3)", "Compases", 180.0, { 9, 8, 2, 1, 50 }, {
                { 42, "x.x.x.x.x.x.x.x.x." }, { 38, "....X.......X....." }, { 36, "x.......x........." } } },
            { "Cuenta con baquetas", "Rellenos", 100.0, { 4, 4, 4, 1, 50 }, {
                { 37, "X...x...x...x..." } } },
            { "Redoble de toms", "Rellenos", 110.0, { 4, 4, 4, 1, 50 }, {
                { 38, "XxXx............" }, { 50, "....XxXx........" }, { 47, "........XxXx...." }, { 43, "............XxX." }, { 36, "...............x" } } },
            { "Redoble de caja", "Rellenos", 110.0, { 4, 4, 4, 1, 50 }, {
                { 38, "ooooooooxxxxXXXX" }, { 36, "...............x" } } },
            { "Final con crash", "Rellenos", 110.0, { 4, 4, 4, 1, 50 }, {
                { 49, "X..............." }, { 38, "X..............." }, { 36, "X..............." } } },
        };
        return presets;
    }

    bool applyPreset (const RhythmPreset& preset, std::vector<Lane>& lanes, Pattern& pattern)
    {
        pattern.clear();
        pattern.shape = preset.shape;
        pattern.shape.clamp();
        bool added = false;

        for (const auto& [note, text] : preset.lines)
        {
            auto it = std::find_if (lanes.begin(), lanes.end(), [note] (const Lane& l) { return l.note == note; });
            if (it == lanes.end())
            {
                const auto sound = dsp::soundForGeneralMidiNote (note);
                if (! sound.has_value() || lanes.size() >= static_cast<size_t> (maxLanes))
                    continue;
                Lane lane;
                lane.name = i18n::tr (dsp::drumSoundName (*sound));
                lane.sound = static_cast<int> (*sound);
                lane.note = note;
                lanes.push_back (lane);
                added = true;
                it = lanes.end() - 1;
            }
            const int lane = static_cast<int> (it - lanes.begin());
            const int n = std::min (static_cast<int> (std::strlen (text)), pattern.shape.numSteps());
            for (int s = 0; s < n; ++s)
            {
                const char c = text[s];
                pattern.set (lane, s, c == 'X' ? velocityAccent : (c == 'x' ? velocityNormal : (c == 'o' ? velocityGhost : 0)));
            }
        }
        return added;
    }

    // =====================================================================================
    // MIDI
    // =====================================================================================
    namespace
    {
        void writeVarLen (std::vector<std::uint8_t>& out, std::uint32_t value)
        {
            std::uint8_t buffer[5];
            int n = 0;
            buffer[n++] = static_cast<std::uint8_t> (value & 0x7f);
            while ((value >>= 7) != 0)
                buffer[n++] = static_cast<std::uint8_t> ((value & 0x7f) | 0x80);
            while (n > 0)
                out.push_back (buffer[--n]);
        }

        void write32 (std::vector<std::uint8_t>& out, std::uint32_t v)
        {
            for (int s = 24; s >= 0; s -= 8)
                out.push_back (static_cast<std::uint8_t> ((v >> s) & 0xff));
        }

        void write16 (std::vector<std::uint8_t>& out, std::uint32_t v)
        {
            out.push_back (static_cast<std::uint8_t> ((v >> 8) & 0xff));
            out.push_back (static_cast<std::uint8_t> (v & 0xff));
        }

        struct Event
        {
            std::uint32_t tick;
            int order;                       // 0 meta, 1 nota apagada, 2 nota encendida
            std::vector<std::uint8_t> data;
        };
    }

    std::vector<std::uint8_t> writeMidiFile (const Song& song, int patternRepeats)
    {
        constexpr std::uint32_t ppq = 480;
        const auto segments = timeline (song);
        std::vector<Event> events;

        // Tempo
        const auto microsPerQuarter = static_cast<std::uint32_t> (std::llround (60000000.0 / std::clamp (song.tempo, 20.0, 400.0)));
        events.push_back ({ 0, 0, { 0xff, 0x51, 0x03, static_cast<std::uint8_t> (microsPerQuarter >> 16),
                                    static_cast<std::uint8_t> (microsPerQuarter >> 8), static_cast<std::uint8_t> (microsPerQuarter) } });

        // Línea de tiempo: la canción una vez, o el patrón repetido
        std::vector<Segment> full;
        double total = 0.0;
        const int repeats = song.songMode ? 1 : std::clamp (patternRepeats, 1, 64);
        for (int r = 0; r < repeats; ++r)
        {
            const double from = total;          // cada vez, detrás de la anterior
            for (const auto& s : segments)
            {
                full.push_back ({ s.pattern, from + s.start, s.length });
                total = std::max (total, from + s.start + s.length);
            }
        }

        // Cambios de compás
        const PatternShape* previous = nullptr;
        for (const auto& s : full)
        {
            const auto& shape = song.patterns[static_cast<size_t> (s.pattern)].shape;
            if (previous != nullptr && previous->beatsPerBar == shape.beatsPerBar && previous->beatUnit == shape.beatUnit)
                continue;
            previous = &shape;
            std::uint8_t power = 0;
            for (int u = shape.beatUnit; u > 1; u >>= 1)
                ++power;
            const auto clocks = static_cast<std::uint8_t> (std::clamp (96 / shape.beatUnit, 1, 127));
            events.push_back ({ static_cast<std::uint32_t> (std::llround (s.start * ppq)), 0,
                                { 0xff, 0x58, 0x04, static_cast<std::uint8_t> (shape.beatsPerBar), power, clocks, 8 } });
        }

        // Notas
        const auto shapes = shapesOf (song);
        forEachHit (full, total, false, shapes, SongSteps { song }, 0.0, total,
            [&] (double t, int lane, int velocity, double stepLen)
            {
                const auto note = static_cast<std::uint8_t> (std::clamp (song.lanes[static_cast<size_t> (lane)].note, 0, 127));
                const auto on = static_cast<std::uint32_t> (std::llround (t * ppq));
                const auto duration = static_cast<std::uint32_t> (std::max<long long> (1, std::llround (stepLen * ppq * 0.5)));
                events.push_back ({ on, 2, { 0x99, note, static_cast<std::uint8_t> (std::clamp (velocity, 1, 127)) } });
                events.push_back ({ on + duration, 1, { 0x89, note, 0 } });
            });

        std::stable_sort (events.begin(), events.end(), [] (const Event& a, const Event& b)
        {
            return a.tick != b.tick ? a.tick < b.tick : a.order < b.order;
        });

        std::vector<std::uint8_t> track;
        // Nombre de la pista
        const char name[] = "AudioMasterTool - Caja de ritmos";
        writeVarLen (track, 0);
        track.insert (track.end(), { 0xff, 0x03 });
        writeVarLen (track, static_cast<std::uint32_t> (sizeof (name) - 1));
        track.insert (track.end(), name, name + sizeof (name) - 1);

        std::uint32_t lastTick = 0;
        for (const auto& e : events)
        {
            writeVarLen (track, e.tick - lastTick);
            lastTick = e.tick;
            track.insert (track.end(), e.data.begin(), e.data.end());
        }
        const auto endTick = std::max (lastTick, static_cast<std::uint32_t> (std::llround (total * ppq)));
        writeVarLen (track, endTick - lastTick);
        track.insert (track.end(), { 0xff, 0x2f, 0x00 });

        std::vector<std::uint8_t> file { 'M', 'T', 'h', 'd' };
        write32 (file, 6);
        write16 (file, 0);       // tipo 0
        write16 (file, 1);       // una pista
        write16 (file, ppq);
        file.insert (file.end(), { 'M', 'T', 'r', 'k' });
        write32 (file, static_cast<std::uint32_t> (track.size()));
        file.insert (file.end(), track.begin(), track.end());
        return file;
    }
}
