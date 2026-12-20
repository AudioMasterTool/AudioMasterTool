#include "score/Score.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace amt::score
{
    namespace
    {
        constexpr int naturalSemitone[7] = { 0, 2, 4, 5, 7, 9, 11 };

        // Nombre por semitono: con sostenidos y con bemoles (paso, alteración)
        constexpr int sharpStep[12]  = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
        constexpr int sharpAlter[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
        constexpr int flatStep[12]   = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
        constexpr int flatAlter[12]  = { 0,-1, 0,-1, 0, 0,-1, 0,-1, 0,-1, 0 };

        int clampMidi (int v) noexcept { return std::clamp (v, 0, 127); }

        struct Candidate { int ticks; Duration duration; };

        const std::vector<Candidate>& candidates()
        {
            static const std::vector<Candidate> list = []
            {
                std::vector<Candidate> normal, triplet;
                for (int v = 0; v < numNoteValues; ++v)
                {
                    const auto value = static_cast<NoteValue> (v);
                    const int base = baseTicks (value);
                    for (int dots = 2; dots >= 0; --dots)
                    {
                        if ((dots == 1 && base % 2 != 0) || (dots == 2 && base % 4 != 0))
                            continue;
                        Duration d { value, dots, 1, 1 };
                        normal.push_back ({ d.ticks(), d });
                    }
                    if ((base * 2) % 3 == 0)
                    {
                        Duration d { value, 0, 3, 2 };
                        triplet.push_back ({ d.ticks(), d });
                    }
                }
                auto byTicks = [] (const Candidate& a, const Candidate& b) { return a.ticks > b.ticks; };
                std::stable_sort (normal.begin(), normal.end(), byTicks);
                std::stable_sort (triplet.begin(), triplet.end(), byTicks);
                normal.insert (normal.end(), triplet.begin(), triplet.end());
                return normal;
            }();
            return list;
        }

        bool decompose (int ticks, std::vector<Duration>& out, std::map<int, bool>& failed, int depth)
        {
            if (ticks == 0)
                return true;
            if (ticks < 0 || depth > 64 || failed.count (ticks) != 0)
                return false;
            for (const auto& c : candidates())
            {
                if (c.ticks > ticks)
                    continue;
                out.push_back (c.duration);
                if (decompose (ticks - c.ticks, out, failed, depth + 1))
                    return true;
                out.pop_back();
            }
            failed[ticks] = true;
            return false;
        }

        // Silencios para el hueco [from, to): figuras alineadas con su propia duración.
        std::vector<Event> restsFor (int from, int to)
        {
            std::vector<Event> out;
            int pos = from;
            while (pos < to)
            {
                bool placed = false;
                for (int v = 0; v < numNoteValues && ! placed; ++v)
                {
                    const int t = baseTicks (static_cast<NoteValue> (v));
                    if (pos % t == 0 && pos + t <= to)
                    {
                        Event e;
                        e.duration = { static_cast<NoteValue> (v), 0, 1, 1 };
                        out.push_back (e);
                        pos += t;
                        placed = true;
                    }
                }
                if (! placed)
                {
                    for (const auto& d : durationsForTicks (to - pos))
                    {
                        Event e;
                        e.duration = d;
                        out.push_back (e);
                    }
                    break;
                }
            }
            return out;
        }

        // Trozos (ligados) de un evento con 'ticks' de duración. Los grupos irregulares pasan a silencios.
        std::vector<Event> piecesOf (const Event& source, int ticks, bool keepFinalTie, bool trimming = true)
        {
            std::vector<Event> out;
            if (ticks <= 0)
                return out;
            if (source.rest || (trimming && source.duration.isTuplet()))
            {
                // Un tresillo partido no se puede escribir bien: queda en silencio
                for (const auto& d : durationsForTicks (ticks))
                {
                    Event e;
                    e.duration = d;
                    out.push_back (e);
                }
                return out;
            }
            const auto parts = durationsForTicks (ticks);
            for (size_t i = 0; i < parts.size(); ++i)
            {
                Event e = source;
                e.duration = parts[i];
                const bool last = i + 1 == parts.size();
                for (auto& n : e.notes)
                    n.tieToNext = last ? (keepFinalTie && n.tieToNext) : true;
                out.push_back (e);
            }
            return out;
        }

        void ensureMeasures (Score& score, int count)
        {
            count = std::min (count, maxMeasures);
            while (score.numMeasures() < count)
            {
                MeasureInfo info = score.measures.empty() ? MeasureInfo {} : score.measures.back();
                info.tempo = 0.0;
                score.measures.push_back (info);
            }
            for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
            {
                auto& part = score.parts[static_cast<size_t> (p)];
                if (static_cast<int> (part.measures.size()) < score.numMeasures())
                {
                    const int from = static_cast<int> (part.measures.size());
                    part.measures.resize (static_cast<size_t> (score.numMeasures()));
                    for (int m = from; m < score.numMeasures(); ++m)
                        normalizeMeasure (score, p, m);
                }
            }
        }

        bool validPosition (const Score& score, const Position& at) noexcept
        {
            return at.part >= 0 && at.part < static_cast<int> (score.parts.size())
                && at.measure >= 0 && at.measure < score.numMeasures()
                && at.voice >= 0 && at.voice < 2
                && at.tick >= 0 && at.tick < score.measureLength (at.measure);
        }

        int keyAt (const Score& score, int measure) noexcept
        {
            if (measure < 0 || measure >= score.numMeasures())
                return 0;
            return score.measures[static_cast<size_t> (measure)].keyFifths;
        }

        /** Sustituye [from, to) de la voz por 'inserted' (que dura exactamente to - from). */
        void overwrite (std::vector<Event>& voice, int length, int from, int to, const std::vector<Event>& inserted)
        {
            if (voice.empty())
                voice = restsFor (0, length);

            std::vector<Event> out;
            int pos = 0;
            bool insertedDone = false;
            for (const auto& e : voice)
            {
                const int s = pos;
                const int end = pos + e.ticks();
                pos = end;
                if (end <= from)
                {
                    out.push_back (e);
                    continue;
                }
                if (s >= to)
                {
                    if (! insertedDone)
                    {
                        out.insert (out.end(), inserted.begin(), inserted.end());
                        insertedDone = true;
                    }
                    out.push_back (e);
                    continue;
                }
                // Se solapa
                if (s < from)
                {
                    const auto head = piecesOf (e, from - s, false);
                    out.insert (out.end(), head.begin(), head.end());
                }
                if (! insertedDone)
                {
                    out.insert (out.end(), inserted.begin(), inserted.end());
                    insertedDone = true;
                }
                if (end > to)
                {
                    const auto tail = restsFor (to, end);
                    out.insert (out.end(), tail.begin(), tail.end());
                }
            }
            if (! insertedDone)
                out.insert (out.end(), inserted.begin(), inserted.end());
            voice = std::move (out);
        }

        Event* eventAt (Score& score, const Position& at)
        {
            if (! validPosition (score, at))
                return nullptr;
            auto& voice = score.parts[static_cast<size_t> (at.part)].measures[static_cast<size_t> (at.measure)]
                              .voices[static_cast<size_t> (at.voice)];
            const int idx = eventIndexAt (voice, at.tick);
            return idx >= 0 ? &voice[static_cast<size_t> (idx)] : nullptr;
        }

        void sortNotes (Event& e)
        {
            std::sort (e.notes.begin(), e.notes.end(), [] (const Note& a, const Note& b) { return a.midi < b.midi; });
            e.notes.erase (std::unique (e.notes.begin(), e.notes.end(),
                                        [] (const Note& a, const Note& b) { return a.midi == b.midi; }),
                           e.notes.end());
        }

        /** Escribe 'ticks' de notas (o silencio) desde 'at', partiendo por compases con ligaduras. */
        std::optional<Position> writeTicks (Score& score, Position at, int ticks, const Event& model)
        {
            if (! validPosition (score, at) || ticks <= 0)
                return std::nullopt;

            int remaining = ticks;
            Position pos = at;
            while (remaining > 0)
            {
                const int length = score.measureLength (pos.measure);
                const int chunk = std::min (remaining, length - pos.tick);
                const bool last = chunk == remaining;

                std::vector<Event> pieces;
                if (last && chunk == model.ticks())
                    pieces.push_back (model);
                else
                    pieces = piecesOf (model, chunk, last, false);
                if (pieces.empty())
                    return std::nullopt;
                if (! last)
                    for (auto& n : pieces.back().notes)
                        n.tieToNext = true;

                auto& voice = score.parts[static_cast<size_t> (pos.part)].measures[static_cast<size_t> (pos.measure)]
                                  .voices[static_cast<size_t> (pos.voice)];
                overwrite (voice, length, pos.tick, pos.tick + chunk, pieces);
                normalizeMeasure (score, pos.part, pos.measure);

                remaining -= chunk;
                pos.tick += chunk;
                if (pos.tick >= length)
                {
                    if (pos.measure + 1 >= maxMeasures)
                        return remaining > 0 ? std::nullopt : std::optional<Position> (Position { pos.part, pos.measure, pos.voice, 0 });
                    ensureMeasures (score, pos.measure + 2);
                    pos.measure += 1;
                    pos.tick = 0;
                }
            }
            return pos;
        }
    }

    // ------------------------------------------------------------------------------------
    int baseTicks (NoteValue value) noexcept
    {
        return ticksPerWhole >> static_cast<int> (value);
    }

    int Duration::ticks() const noexcept
    {
        const int base = baseTicks (value);
        int t = base;
        if (dots >= 1) t += base / 2;
        if (dots >= 2) t += base / 4;
        if (tupletActual > 0 && tupletNormal > 0 && tupletActual != tupletNormal)
            t = t * tupletNormal / tupletActual;
        return t;
    }

    std::vector<Duration> durationsForTicks (int ticks)
    {
        std::vector<Duration> out;
        if (ticks <= 0)
            return out;
        for (const auto& c : candidates())
            if (c.ticks == ticks)
                return { c.duration };
        std::map<int, bool> failed;
        if (! decompose (ticks, out, failed, 0))
            out.clear();
        return out;
    }

    int midiFromSpelling (int step, int alter, int octave) noexcept
    {
        return (octave + 1) * 12 + naturalSemitone[std::clamp (step, 0, 6)] + alter;
    }

    Note spell (int midi, int keyFifths)
    {
        midi = clampMidi (midi);
        Note n;
        n.midi = midi;
        const int pc = midi % 12;
        n.step  = keyFifths < 0 ? flatStep[pc] : sharpStep[pc];
        n.alter = keyFifths < 0 ? flatAlter[pc] : sharpAlter[pc];
        n.octave = (midi - naturalSemitone[n.step] - n.alter) / 12 - 1;
        return n;
    }

    int keyAlter (int keyFifths, int step) noexcept
    {
        static constexpr int sharpOrder[7] = { 3, 0, 4, 1, 5, 2, 6 };
        static constexpr int flatOrder[7]  = { 6, 2, 5, 1, 4, 0, 3 };
        for (int i = 0; i < std::min (7, std::abs (keyFifths)); ++i)
            if ((keyFifths > 0 ? sharpOrder[i] : flatOrder[i]) == step)
                return keyFifths > 0 ? 1 : -1;
        return 0;
    }

    int staffStep (Clef clef, int step, int octave) noexcept
    {
        const int d = octave * 7 + step;
        switch (clef)
        {
            case Clef::bass:      return d - 18;   // Sol2 en la 1.ª línea
            case Clef::alto:      return d - 24;   // Fa3
            case Clef::tenor:     return d - 22;   // Re3
            case Clef::treble8vb: return d - 23;   // Mi3
            case Clef::treble:
            case Clef::percussion:
            case Clef::tab:
            default:              return d - 30;   // Mi4
        }
    }

    void stepAtStaffPosition (Clef clef, int staffPosition, int& step, int& octave) noexcept
    {
        int base = 30;
        switch (clef)
        {
            case Clef::bass:      base = 18; break;
            case Clef::alto:      base = 24; break;
            case Clef::tenor:     base = 22; break;
            case Clef::treble8vb: base = 23; break;
            default:              base = 30; break;
        }
        const int d = base + staffPosition;
        octave = d >= 0 ? d / 7 : (d - 6) / 7;
        step = d - octave * 7;
    }

    // ------------------------------------------------------------------------------------
    int Score::measureLength (int measure) const noexcept
    {
        if (measure < 0 || measure >= numMeasures())
            return ticksPerWhole;
        const auto& m = measures[static_cast<size_t> (measure)];
        return std::max (1, m.beats) * ticksPerWhole / std::max (1, m.beatType);
    }

    int Score::measureStart (int measure) const noexcept
    {
        int t = 0;
        for (int i = 0; i < std::min (measure, numMeasures()); ++i)
            t += measureLength (i);
        return t;
    }

    int Score::totalTicks() const noexcept
    {
        return measureStart (numMeasures());
    }

    int Score::measureAt (int absoluteTick) const noexcept
    {
        int t = 0;
        for (int i = 0; i < numMeasures(); ++i)
        {
            t += measureLength (i);
            if (absoluteTick < t)
                return i;
        }
        return std::max (0, numMeasures() - 1);
    }

    // ------------------------------------------------------------------------------------
    const char* partPresetName (PartPreset preset) noexcept
    {
        switch (preset)
        {
            case PartPreset::piano:       return "Piano";
            case PartPreset::voice:       return "Voz";
            case PartPreset::violin:      return "Violín";
            case PartPreset::viola:       return "Viola";
            case PartPreset::cello:       return "Violonchelo";
            case PartPreset::flute:       return "Flauta";
            case PartPreset::clarinet:    return "Clarinete en Si♭";
            case PartPreset::trumpet:     return "Trompeta en Si♭";
            case PartPreset::saxophone:   return "Saxo alto en Mi♭";
            case PartPreset::guitar:      return "Guitarra";
            case PartPreset::guitarTab:   return "Guitarra (tablatura)";
            case PartPreset::bass:        return "Bajo eléctrico";
            case PartPreset::bassTab:     return "Bajo (tablatura)";
            case PartPreset::ukuleleTab:  return "Ukelele (tablatura)";
            case PartPreset::drums:       return "Batería";
            case PartPreset::strings:     return "Cuerdas";
            case PartPreset::organ:       return "Órgano";
        }
        return "Parte";
    }

    const std::vector<Tuning>& tuningPresets()
    {
        static const std::vector<Tuning> list = {
            { "Guitarra estándar (Mi La Re Sol Si Mi)", { 64, 59, 55, 50, 45, 40 } },
            { "Guitarra Drop D",                        { 64, 59, 55, 50, 45, 38 } },
            { "Guitarra medio tono abajo",              { 63, 58, 54, 49, 44, 39 } },
            { "Guitarra Open G",                        { 62, 59, 55, 50, 43, 38 } },
            { "Guitarra DADGAD",                        { 62, 57, 55, 50, 45, 38 } },
            { "Guitarra 7 cuerdas",                     { 64, 59, 55, 50, 45, 40, 35 } },
            { "Bajo 4 cuerdas",                         { 43, 38, 33, 28 } },
            { "Bajo 5 cuerdas",                         { 43, 38, 33, 28, 23 } },
            { "Bajo Drop D",                            { 43, 38, 33, 26 } },
            { "Ukelele (Sol Do Mi La)",                 { 69, 64, 60, 67 } },
        };
        return list;
    }

    Part makePart (PartPreset preset)
    {
        Part p;
        p.name = i18n::trc ("parte", partPresetName (preset));
        switch (preset)
        {
            case PartPreset::piano:     p.abbreviation = "Pno."; p.midiProgram = 0; break;
            case PartPreset::voice:     p.abbreviation = "Voz";  p.midiProgram = 52; break;
            case PartPreset::violin:    p.abbreviation = "Vn.";  p.midiProgram = 40; break;
            case PartPreset::viola:     p.abbreviation = "Va.";  p.midiProgram = 41; p.clef = Clef::alto; break;
            case PartPreset::cello:     p.abbreviation = "Vc.";  p.midiProgram = 42; p.clef = Clef::bass; break;
            case PartPreset::flute:     p.abbreviation = "Fl.";  p.midiProgram = 73; break;
            case PartPreset::clarinet:  p.abbreviation = "Cl.";  p.midiProgram = 71; p.transpose = -2; break;
            case PartPreset::trumpet:   p.abbreviation = "Tpt."; p.midiProgram = 56; p.transpose = -2; break;
            case PartPreset::saxophone: p.abbreviation = "Sax."; p.midiProgram = 65; p.transpose = -9; break;
            case PartPreset::strings:   p.abbreviation = "Cdas."; p.midiProgram = 48; break;
            case PartPreset::organ:     p.abbreviation = "Org."; p.midiProgram = 19; break;
            case PartPreset::guitar:
                p.abbreviation = "Gtr."; p.midiProgram = 25; p.clef = Clef::treble8vb;
                p.tuning = tuningPresets()[0].strings;
                break;
            case PartPreset::guitarTab:
                p.abbreviation = "Gtr."; p.midiProgram = 25; p.kind = StaffKind::tablature; p.clef = Clef::tab;
                p.tuning = tuningPresets()[0].strings;
                break;
            case PartPreset::bass:
                p.abbreviation = "Bj."; p.midiProgram = 33; p.clef = Clef::bass; p.transpose = -12;
                p.tuning = tuningPresets()[6].strings;
                break;
            case PartPreset::bassTab:
                p.abbreviation = "Bj."; p.midiProgram = 33; p.kind = StaffKind::tablature; p.clef = Clef::tab;
                p.transpose = -12;
                p.tuning = tuningPresets()[6].strings;
                break;
            case PartPreset::ukuleleTab:
                p.abbreviation = "Uk."; p.midiProgram = 24; p.kind = StaffKind::tablature; p.clef = Clef::tab;
                p.tuning = tuningPresets()[9].strings; p.maxFret = 15;
                break;
            case PartPreset::drums:
                p.abbreviation = "Bat."; p.midiProgram = 0; p.kind = StaffKind::percussion; p.clef = Clef::percussion;
                break;
        }
        p.abbreviation = i18n::trc ("abreviatura", p.abbreviation.c_str());
        return p;
    }

    Score makeScore (const std::vector<Part>& parts, int measures, int beats, int beatType, int keyFifths, double tempo)
    {
        Score s;
        s.tempo = std::clamp (tempo, 20.0, 400.0);
        MeasureInfo info;
        info.beats = std::clamp (beats, 1, 32);
        info.beatType = std::clamp (beatType, 1, 32);
        info.keyFifths = std::clamp (keyFifths, -7, 7);
        s.measures.assign (static_cast<size_t> (std::clamp (measures, 1, maxMeasures)), info);
        for (const auto& p : parts)
            if (static_cast<int> (s.parts.size()) < maxParts)
                s.parts.push_back (p);
        for (auto& p : s.parts)
            p.measures.clear();
        normalizeAll (s);
        return s;
    }

    // ------------------------------------------------------------------------------------
    void normalizeMeasure (Score& score, int part, int measure)
    {
        if (part < 0 || part >= static_cast<int> (score.parts.size()) || measure < 0 || measure >= score.numMeasures())
            return;
        auto& p = score.parts[static_cast<size_t> (part)];
        if (static_cast<int> (p.measures.size()) < score.numMeasures())
            p.measures.resize (static_cast<size_t> (score.numMeasures()));
        auto& pm = p.measures[static_cast<size_t> (measure)];
        const int length = score.measureLength (measure);

        for (int v = 0; v < 2; ++v)
        {
            auto& voice = pm.voices[static_cast<size_t> (v)];
            std::vector<Event> out;
            int pos = 0;
            bool anyNote = false;
            for (const auto& e : voice)
            {
                if (pos >= length)
                    break;
                const int t = e.ticks();
                if (t <= 0)
                    continue;
                if (pos + t <= length)
                {
                    out.push_back (e);
                    pos += t;
                }
                else
                {
                    const auto pieces = piecesOf (e, length - pos, false);
                    out.insert (out.end(), pieces.begin(), pieces.end());
                    pos = length;
                }
            }
            if (pos < length)
            {
                const auto rests = restsFor (pos, length);
                out.insert (out.end(), rests.begin(), rests.end());
            }
            for (const auto& e : out)
                anyNote = anyNote || ! e.rest;
            if (v == 1 && ! anyNote)
                out.clear();
            for (auto& e : out)
            {
                if (e.rest)
                    e.notes.clear();
                else
                    sortNotes (e);
                e.velocity = std::clamp (e.velocity, 1, 127);
            }
            voice = std::move (out);
        }

        std::vector<ChordSymbol> chords;
        for (const auto& c : pm.chords)
            if (c.tick >= 0 && c.tick < length && ! c.text.empty())
                chords.push_back (c);
        std::sort (chords.begin(), chords.end(), [] (const ChordSymbol& a, const ChordSymbol& b) { return a.tick < b.tick; });
        pm.chords = std::move (chords);
    }

    void normalizeAll (Score& score)
    {
        if (score.measures.empty())
            score.measures.push_back ({});
        if (static_cast<int> (score.measures.size()) > maxMeasures)
            score.measures.resize (maxMeasures);
        if (static_cast<int> (score.parts.size()) > maxParts)
            score.parts.resize (maxParts);
        for (auto& m : score.measures)
        {
            m.beats = std::clamp (m.beats, 1, 32);
            m.beatType = std::clamp (m.beatType, 1, 32);
            if (m.beatType != 1 && m.beatType != 2 && m.beatType != 4 && m.beatType != 8 && m.beatType != 16 && m.beatType != 32)
                m.beatType = 4;
            m.keyFifths = std::clamp (m.keyFifths, -7, 7);
            if (m.tempo != 0.0)
                m.tempo = std::clamp (m.tempo, 20.0, 400.0);
        }
        score.tempo = std::clamp (score.tempo, 20.0, 400.0);
        for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
        {
            auto& part = score.parts[static_cast<size_t> (p)];
            part.measures.resize (static_cast<size_t> (score.numMeasures()));
            part.volume = std::clamp (part.volume, 0.0f, 1.0f);
            part.pan = std::clamp (part.pan, -1.0f, 1.0f);
            part.midiProgram = std::clamp (part.midiProgram, 0, 127);
            part.transpose = std::clamp (part.transpose, -36, 36);
            part.maxFret = std::clamp (part.maxFret, 1, 36);
            if (part.tuning.size() > 10)
                part.tuning.resize (10);
            for (auto& t : part.tuning)
                t = clampMidi (t);
            if (part.kind == StaffKind::tablature && part.tuning.empty())
                part.tuning = tuningPresets()[0].strings;
            if (part.kind == StaffKind::tablature)
                part.clef = Clef::tab;
            else if (part.kind == StaffKind::percussion)
                part.clef = Clef::percussion;
            else if (part.clef == Clef::tab || part.clef == Clef::percussion)
                part.clef = Clef::treble;
            for (int m = 0; m < score.numMeasures(); ++m)
                normalizeMeasure (score, p, m);
        }
    }

    void insertMeasures (Score& score, int at, int count)
    {
        at = std::clamp (at, 0, score.numMeasures());
        count = std::clamp (count, 0, maxMeasures - score.numMeasures());
        if (count <= 0)
            return;
        MeasureInfo info = score.measures.empty() ? MeasureInfo {}
                         : score.measures[static_cast<size_t> (std::max (0, at - 1))];
        info.tempo = 0.0;
        score.measures.insert (score.measures.begin() + at, static_cast<size_t> (count), info);
        for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
        {
            auto& part = score.parts[static_cast<size_t> (p)];
            part.measures.insert (part.measures.begin() + std::min<int> (at, static_cast<int> (part.measures.size())),
                                  static_cast<size_t> (count), PartMeasure {});
            for (int m = at; m < at + count; ++m)
                normalizeMeasure (score, p, m);
        }
    }

    void deleteMeasures (Score& score, int from, int count)
    {
        from = std::clamp (from, 0, score.numMeasures());
        count = std::clamp (count, 0, score.numMeasures() - from);
        if (count <= 0)
            return;
        if (count >= score.numMeasures())
        {
            // Siempre queda al menos un compás
            const auto info = score.measures.front();
            score.measures.assign (1, info);
            for (auto& part : score.parts)
                part.measures.assign (1, PartMeasure {});
            normalizeAll (score);
            return;
        }
        // Conservar el compás y la armadura que regían el primer compás borrado si cambian ahí
        const auto first = score.measures[static_cast<size_t> (from)];
        score.measures.erase (score.measures.begin() + from, score.measures.begin() + from + count);
        if (from == 0 && ! score.measures.empty() && score.measures[0].tempo <= 0.0 && first.tempo > 0.0)
            score.tempo = first.tempo;
        for (auto& part : score.parts)
        {
            const int end = std::min<int> (from + count, static_cast<int> (part.measures.size()));
            if (from < end)
                part.measures.erase (part.measures.begin() + from, part.measures.begin() + end);
        }
        normalizeAll (score);
    }

    void setTimeSignature (Score& score, int measure, int beats, int beatType)
    {
        if (measure < 0 || measure >= score.numMeasures())
            return;
        const auto old = score.measures[static_cast<size_t> (measure)];
        for (int m = measure; m < score.numMeasures(); ++m)
        {
            auto& info = score.measures[static_cast<size_t> (m)];
            if (m > measure && (info.beats != old.beats || info.beatType != old.beatType))
                break;
            info.beats = beats;
            info.beatType = beatType;
        }
        normalizeAll (score);
    }

    void setKeySignature (Score& score, int measure, int fifths)
    {
        if (measure < 0 || measure >= score.numMeasures())
            return;
        fifths = std::clamp (fifths, -7, 7);
        const int old = score.measures[static_cast<size_t> (measure)].keyFifths;
        for (int m = measure; m < score.numMeasures(); ++m)
        {
            auto& info = score.measures[static_cast<size_t> (m)];
            if (m > measure && info.keyFifths != old)
                break;
            info.keyFifths = fifths;
        }
    }

    void setTempo (Score& score, int measure, double tempo)
    {
        if (measure == 0)
        {
            score.tempo = std::clamp (tempo, 20.0, 400.0);
            if (! score.measures.empty())
                score.measures[0].tempo = 0.0;
            return;
        }
        if (measure < 0 || measure >= score.numMeasures())
            return;
        score.measures[static_cast<size_t> (measure)].tempo = tempo > 0.0 ? std::clamp (tempo, 20.0, 400.0) : 0.0;
    }

    bool addPart (Score& score, Part part)
    {
        if (static_cast<int> (score.parts.size()) >= maxParts)
            return false;
        part.measures.clear();
        score.parts.push_back (std::move (part));
        const int p = static_cast<int> (score.parts.size()) - 1;
        score.parts.back().measures.resize (static_cast<size_t> (score.numMeasures()));
        for (int m = 0; m < score.numMeasures(); ++m)
            normalizeMeasure (score, p, m);
        return true;
    }

    void removePart (Score& score, int part)
    {
        if (part >= 0 && part < static_cast<int> (score.parts.size()))
            score.parts.erase (score.parts.begin() + part);
    }

    void movePart (Score& score, int from, int to)
    {
        const int n = static_cast<int> (score.parts.size());
        if (from < 0 || from >= n || to < 0 || to >= n || from == to)
            return;
        auto p = std::move (score.parts[static_cast<size_t> (from)]);
        score.parts.erase (score.parts.begin() + from);
        score.parts.insert (score.parts.begin() + to, std::move (p));
    }

    // ------------------------------------------------------------------------------------
    int eventIndexAt (const std::vector<Event>& voice, int tick) noexcept
    {
        int pos = 0;
        for (int i = 0; i < static_cast<int> (voice.size()); ++i)
        {
            const int end = pos + voice[static_cast<size_t> (i)].ticks();
            if (tick >= pos && tick < end)
                return i;
            pos = end;
        }
        return -1;
    }

    int eventStart (const std::vector<Event>& voice, int index) noexcept
    {
        int pos = 0;
        for (int i = 0; i < std::min<int> (index, static_cast<int> (voice.size())); ++i)
            pos += voice[static_cast<size_t> (i)].ticks();
        return pos;
    }

    std::optional<Position> write (Score& score, Position at, const Event& event)
    {
        if (! validPosition (score, at) || event.ticks() <= 0)
            return std::nullopt;
        Event model = event;
        if (model.rest)
            model.notes.clear();
        else if (model.notes.empty())
            return std::nullopt;
        else
            sortNotes (model);
        model.velocity = std::clamp (model.velocity, 1, 127);

        if (model.duration.isTuplet())
        {
            // Un grupo irregular no cruza la barra
            if (at.tick + model.ticks() > score.measureLength (at.measure))
                return std::nullopt;
        }
        return writeTicks (score, at, model.ticks(), model);
    }

    bool addToChord (Score& score, Position at, const Note& note)
    {
        auto* e = eventAt (score, at);
        if (e == nullptr)
            return false;
        if (e->rest)
        {
            e->rest = false;
            e->notes = { note };
            e->notes.front().tieToNext = false;
            return true;
        }
        for (const auto& n : e->notes)
            if (n.midi == note.midi)
                return false;
        e->notes.push_back (note);
        sortNotes (*e);
        return true;
    }

    bool erase (Score& score, Position at)
    {
        auto* e = eventAt (score, at);
        if (e == nullptr)
            return false;
        e->rest = true;
        e->notes.clear();
        normalizeMeasure (score, at.part, at.measure);
        return true;
    }

    bool transposeEvent (Score& score, Position at, int semitones)
    {
        auto* e = eventAt (score, at);
        if (e == nullptr || e->rest || semitones == 0)
            return false;
        const auto& part = score.parts[static_cast<size_t> (at.part)];
        if (part.kind == StaffKind::percussion)
        {
            // En percusión se pasa al instrumento siguiente o anterior de la lista
            const auto& map = drumMap();
            for (auto& n : e->notes)
            {
                int idx = 0;
                for (int i = 0; i < static_cast<int> (map.size()); ++i)
                    if (map[static_cast<size_t> (i)].midi == n.midi)
                        idx = i;
                idx = std::clamp (idx + (semitones > 0 ? 1 : -1), 0, static_cast<int> (map.size()) - 1);
                n.midi = map[static_cast<size_t> (idx)].midi;
            }
            sortNotes (*e);
            return true;
        }
        const int key = keyAt (score, at.measure);
        for (auto& n : e->notes)
        {
            const bool tie = n.tieToNext;
            int string = n.string;
            n = spell (n.midi + semitones, key);
            n.tieToNext = tie;
            if (part.kind == StaffKind::tablature && string >= 0)
            {
                const int fret = n.midi + part.transpose - part.tuning[static_cast<size_t> (std::min<int> (string, static_cast<int> (part.tuning.size()) - 1))];
                if (fret < 0 || fret > part.maxFret)
                    string = -1;
            }
            n.string = string;
        }
        sortNotes (*e);
        return true;
    }

    bool respell (Score& score, Position at)
    {
        auto* e = eventAt (score, at);
        if (e == nullptr || e->rest || e->notes.empty())
            return false;
        if (score.parts[static_cast<size_t> (at.part)].kind == StaffKind::percussion)
            return false;
        auto& n = e->notes.back();
        struct Option { int step, alter, octave; };
        std::vector<Option> options;
        for (int delta = -1; delta <= 1; ++delta)
        {
            int step = n.step + delta;
            int octave = n.octave;
            if (step < 0) { step += 7; --octave; }
            if (step > 6) { step -= 7; ++octave; }
            const int alter = n.midi - midiFromSpelling (step, 0, octave);
            if (alter >= -2 && alter <= 2)
                options.push_back ({ step, alter, octave });
        }
        if (options.size() < 2)
            return false;
        size_t current = 0;
        for (size_t i = 0; i < options.size(); ++i)
            if (options[i].step == n.step && options[i].octave == n.octave)
                current = i;
        const auto& next = options[(current + 1) % options.size()];
        n.step = next.step;
        n.alter = next.alter;
        n.octave = next.octave;
        return true;
    }

    bool toggleTie (Score& score, Position at)
    {
        auto* e = eventAt (score, at);
        if (e == nullptr || e->rest)
            return false;
        const bool tie = std::none_of (e->notes.begin(), e->notes.end(), [] (const Note& n) { return n.tieToNext; });
        for (auto& n : e->notes)
            n.tieToNext = tie;
        return true;
    }

    bool setVelocity (Score& score, Position at, int velocity)
    {
        auto* e = eventAt (score, at);
        if (e == nullptr || e->rest)
            return false;
        e->velocity = std::clamp (velocity, 1, 127);
        return true;
    }

    bool moveString (Score& score, Position at, int direction)
    {
        auto* e = eventAt (score, at);
        if (e == nullptr || e->rest)
            return false;
        const auto& part = score.parts[static_cast<size_t> (at.part)];
        if (part.kind != StaffKind::tablature || part.tuning.empty())
            return false;
        bool changed = false;
        const auto current = chordStrings (part, e->notes);
        for (size_t i = 0; i < e->notes.size(); ++i)
        {
            auto& n = e->notes[i];
            const int from = current[i].string >= 0 ? current[i].string : autoString (part, n.midi + part.transpose);
            if (from < 0)
                continue;
            for (int s = from + direction; s >= 0 && s < static_cast<int> (part.tuning.size()); s += direction)
            {
                const int fret = n.midi + part.transpose - part.tuning[static_cast<size_t> (s)];
                if (fret >= 0 && fret <= part.maxFret)
                {
                    n.string = s;
                    changed = true;
                    break;
                }
            }
        }
        return changed;
    }

    void setChordSymbol (Score& score, int part, int measure, int tick, const std::string& text)
    {
        if (part < 0 || part >= static_cast<int> (score.parts.size()) || measure < 0 || measure >= score.numMeasures())
            return;
        auto& pm = score.parts[static_cast<size_t> (part)].measures[static_cast<size_t> (measure)];
        pm.chords.erase (std::remove_if (pm.chords.begin(), pm.chords.end(),
                                         [tick] (const ChordSymbol& c) { return c.tick == tick; }),
                         pm.chords.end());
        if (! text.empty() && tick >= 0 && tick < score.measureLength (measure))
            pm.chords.push_back ({ tick, text.substr (0, 32) });
        normalizeMeasure (score, part, measure);
    }

    Position nextPosition (const Score& score, Position at)
    {
        if (! validPosition (score, at))
            return at;
        const auto& pm = score.parts[static_cast<size_t> (at.part)].measures[static_cast<size_t> (at.measure)];
        const auto& voice = pm.voices[static_cast<size_t> (at.voice)].empty() ? pm.voices[0] : pm.voices[static_cast<size_t> (at.voice)];
        const int idx = eventIndexAt (voice, at.tick);
        if (idx >= 0 && idx + 1 < static_cast<int> (voice.size()))
        {
            at.tick = eventStart (voice, idx + 1);
            return at;
        }
        if (at.measure + 1 < score.numMeasures())
        {
            at.measure += 1;
            at.tick = 0;
        }
        return at;
    }

    Position previousPosition (const Score& score, Position at)
    {
        if (! validPosition (score, at))
            return at;
        const auto& pm = score.parts[static_cast<size_t> (at.part)].measures[static_cast<size_t> (at.measure)];
        const auto& voice = pm.voices[static_cast<size_t> (at.voice)].empty() ? pm.voices[0] : pm.voices[static_cast<size_t> (at.voice)];
        const int idx = eventIndexAt (voice, at.tick);
        if (idx > 0)
        {
            at.tick = eventStart (voice, idx - 1);
            return at;
        }
        if (at.measure > 0)
        {
            at.measure -= 1;
            const auto& prev = score.parts[static_cast<size_t> (at.part)].measures[static_cast<size_t> (at.measure)];
            const auto& pv = prev.voices[static_cast<size_t> (at.voice)].empty() ? prev.voices[0] : prev.voices[static_cast<size_t> (at.voice)];
            at.tick = pv.empty() ? 0 : eventStart (pv, static_cast<int> (pv.size()) - 1);
        }
        return at;
    }

    // ------------------------------------------------------------------------------------
    int autoString (const Part& part, int soundingMidi) noexcept
    {
        int best = -1, bestFret = 1000;
        for (int s = 0; s < static_cast<int> (part.tuning.size()); ++s)
        {
            const int fret = soundingMidi - part.tuning[static_cast<size_t> (s)];
            if (fret >= 0 && fret <= part.maxFret && fret < bestFret)
            {
                best = s;
                bestFret = fret;
            }
        }
        return best;
    }

    StringFret stringFret (const Part& part, const Note& note) noexcept
    {
        const int sounding = note.midi + part.transpose;
        int s = note.string;
        if (s < 0 || s >= static_cast<int> (part.tuning.size())
            || sounding - part.tuning[static_cast<size_t> (s)] < 0
            || sounding - part.tuning[static_cast<size_t> (s)] > part.maxFret)
            s = autoString (part, sounding);
        if (s < 0)
            return {};
        return { s, sounding - part.tuning[static_cast<size_t> (s)] };
    }

    std::vector<StringFret> chordStrings (const Part& part, const std::vector<Note>& notes)
    {
        std::vector<StringFret> out (notes.size());
        std::vector<bool> used (part.tuning.size(), false);
        const int nStrings = static_cast<int> (part.tuning.size());

        // Primero las notas con cuerda elegida; después las automáticas, de aguda a grave
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            if (n.string >= 0 && n.string < nStrings && ! used[static_cast<size_t> (n.string)])
            {
                const int fret = n.midi + part.transpose - part.tuning[static_cast<size_t> (n.string)];
                if (fret >= 0 && fret <= part.maxFret)
                {
                    out[i] = { n.string, fret };
                    used[static_cast<size_t> (n.string)] = true;
                }
            }
        }
        for (int i = static_cast<int> (notes.size()) - 1; i >= 0; --i)
        {
            if (out[static_cast<size_t> (i)].string >= 0)
                continue;
            const int sounding = notes[static_cast<size_t> (i)].midi + part.transpose;
            int best = -1, bestFret = 1000;
            for (int s = 0; s < nStrings; ++s)
            {
                if (used[static_cast<size_t> (s)])
                    continue;
                const int fret = sounding - part.tuning[static_cast<size_t> (s)];
                if (fret >= 0 && fret <= part.maxFret && fret < bestFret)
                {
                    best = s;
                    bestFret = fret;
                }
            }
            if (best >= 0)
            {
                out[static_cast<size_t> (i)] = { best, bestFret };
                used[static_cast<size_t> (best)] = true;
            }
        }
        return out;
    }

    const std::vector<DrumInfo>& drumMap()
    {
        // Posiciones según la notación de batería más habitual (Weinberg / PAS)
        static const std::vector<DrumInfo> map = {
            { 36, "Bombo",               1, false, 'b' },
            { 35, "Bombo 2",             0, false, 0 },
            { 38, "Caja",                5, false, 's' },
            { 37, "Golpe de aro",        5, true,  'a' },
            { 40, "Caja eléctrica",      5, false, 0 },
            { 39, "Palmada",             5, true,  0 },
            { 41, "Timbal base grave",   2, false, 0 },
            { 43, "Timbal base",         3, false, 'f' },
            { 45, "Tom grave",           4, false, 'l' },
            { 47, "Tom medio grave",     6, false, 0 },
            { 48, "Tom medio",           6, false, 'm' },
            { 50, "Tom agudo",           7, false, 't' },
            { 42, "Charles cerrado",     9, true,  'h' },
            { 46, "Charles abierto",     9, true,  'o' },
            { 44, "Charles con pie",    -1, true,  'p' },
            { 51, "Ride",                8, true,  'r' },
            { 53, "Campana del ride",    8, true,  'g' },
            { 49, "Crash",              10, true,  'c' },
            { 57, "Crash 2",            11, true,  0 },
            { 55, "Splash",             11, true,  'x' },
            { 52, "China",              11, true,  0 },
            { 56, "Cencerro",            7, true,  'w' },
            { 54, "Pandereta",           6, true,  0 },
        };
        return map;
    }

    const DrumInfo* drumInfo (int midi) noexcept
    {
        for (const auto& d : drumMap())
            if (d.midi == midi)
                return &d;
        return nullptr;
    }

    const DrumInfo* drumForStaffStep (int staffStepValue) noexcept
    {
        const DrumInfo* cross = nullptr;
        for (const auto& d : drumMap())
        {
            if (d.staffStep != staffStepValue)
                continue;
            if (! d.cross)
                return &d;
            if (cross == nullptr)
                cross = &d;
        }
        return cross;
    }

    // ------------------------------------------------------------------------------------
    std::vector<PlayNote> playNotes (const Score& score)
    {
        std::vector<PlayNote> out;
        for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
        {
            const auto& part = score.parts[static_cast<size_t> (p)];
            const int shift = part.kind == StaffKind::percussion ? 0 : part.transpose;
            for (int v = 0; v < 2; ++v)
            {
                std::map<int, size_t> open;     // altura escrita -> nota ligada pendiente
                int measureStart = 0;
                for (int m = 0; m < score.numMeasures() && m < static_cast<int> (part.measures.size()); ++m)
                {
                    int pos = measureStart;
                    for (const auto& e : part.measures[static_cast<size_t> (m)].voices[static_cast<size_t> (v)])
                    {
                        const int t = e.ticks();
                        std::map<int, size_t> nextOpen;
                        if (! e.rest)
                        {
                            for (const auto& n : e.notes)
                            {
                                size_t index = 0;
                                auto it = open.find (n.midi);
                                if (it != open.end())
                                {
                                    index = it->second;
                                    out[index].length = pos + t - out[index].start;
                                }
                                else
                                {
                                    index = out.size();
                                    out.push_back ({ p, pos, t, clampMidi (n.midi + shift), e.velocity });
                                }
                                if (n.tieToNext)
                                    nextOpen[n.midi] = index;
                            }
                        }
                        open = std::move (nextOpen);
                        pos += t;
                    }
                    if (part.measures[static_cast<size_t> (m)].voices[static_cast<size_t> (v)].empty())
                        open.clear();
                    measureStart += score.measureLength (m);
                }
            }
        }
        std::stable_sort (out.begin(), out.end(), [] (const PlayNote& a, const PlayNote& b) { return a.start < b.start; });
        return out;
    }

    TempoMap tempoMap (const Score& score)
    {
        TempoMap map;
        double bpm = std::clamp (score.tempo, 20.0, 400.0);
        double seconds = 0.0;
        int tick = 0;
        map.points.push_back ({ 0, 0.0, bpm });
        for (int m = 0; m < score.numMeasures(); ++m)
        {
            const double t = score.measures[static_cast<size_t> (m)].tempo;
            if (m > 0 && t > 0.0 && std::abs (t - bpm) > 1e-9)
            {
                map.points.push_back ({ tick, seconds, t });
                bpm = t;
            }
            const int len = score.measureLength (m);
            seconds += static_cast<double> (len) / ticksPerQuarter * 60.0 / bpm;
            tick += len;
        }
        return map;
    }

    double TempoMap::secondsAt (int tick) const noexcept
    {
        if (points.empty())
            return 0.0;
        const Point* p = &points.front();
        for (const auto& q : points)
            if (q.tick <= tick)
                p = &q;
        return p->seconds + static_cast<double> (tick - p->tick) / ticksPerQuarter * 60.0 / p->bpm;
    }

    int TempoMap::tickAt (double seconds) const noexcept
    {
        if (points.empty())
            return 0;
        const Point* p = &points.front();
        for (const auto& q : points)
            if (q.seconds <= seconds)
                p = &q;
        return p->tick + static_cast<int> (std::floor ((seconds - p->seconds) * p->bpm / 60.0 * ticksPerQuarter + 1e-6));
    }

    // ------------------------------------------------------------------------------------
    void placeNotes (Score& score, int part, std::vector<RawNote> notes, int offset, bool allowTriplets)
    {
        if (part < 0 || part >= static_cast<int> (score.parts.size()) || notes.empty())
            return;
        offset = std::max (0, offset);
        const bool percussion = score.parts[static_cast<size_t> (part)].kind == StaffKind::percussion;

        // Rejilla por pulso: semicorcheas o tresillos de corchea, la que menos mueva las notas
        std::map<int, int> gridForBeat;
        {
            std::map<int, std::pair<long, long>> error;   // pulso -> (error semicorcheas, error tresillos)
            for (const auto& n : notes)
            {
                const int s = std::max (0, n.start);
                const int beat = s / ticksPerQuarter;
                auto distance = [s] (int grid) { const int r = s % grid; return static_cast<long> (std::min (r, grid - r)); };
                auto& e = error[beat];
                e.first += distance (120);
                e.second += distance (160);
            }
            for (const auto& [beat, e] : error)
                gridForBeat[beat] = (allowTriplets && e.second < e.first) ? 160 : 120;
        }
        auto quantise = [&gridForBeat] (int t)
        {
            t = std::max (0, t);
            const int beat = t / ticksPerQuarter;
            const auto it = gridForBeat.find (beat);
            const int grid = it != gridForBeat.end() ? it->second : 120;
            const int base = beat * ticksPerQuarter;
            const int q = static_cast<int> (std::lround (static_cast<double> (t - base) / grid)) * grid;
            return base + q;
        };

        struct Group { int start; int end; std::vector<RawNote> notes; };
        std::vector<Group> groups;
        std::sort (notes.begin(), notes.end(), [] (const RawNote& a, const RawNote& b) { return a.start < b.start; });
        for (const auto& n : notes)
        {
            if (n.midi < 0 || n.midi > 127)
                continue;
            const int s = quantise (n.start);
            int e = quantise (n.start + std::max (1, n.length));
            if (e <= s)
                e = s + (s % 160 == 0 && s % 120 != 0 ? 160 : 120);
            if (! groups.empty() && groups.back().start == s)
            {
                groups.back().end = std::max (groups.back().end, e);
                groups.back().notes.push_back (n);
            }
            else
            {
                groups.push_back ({ s, e, { n } });
            }
        }
        if (groups.empty())
            return;
        for (size_t i = 0; i + 1 < groups.size(); ++i)
            groups[i].end = std::min (groups[i].end, groups[i + 1].start);

        const int lastEnd = offset + groups.back().end;
        while (score.totalTicks() < lastEnd && score.numMeasures() < maxMeasures)
            ensureMeasures (score, score.numMeasures() + 1);

        auto positionFor = [&score, part] (int absolute)
        {
            const int m = score.measureAt (absolute);
            return Position { part, m, 0, absolute - score.measureStart (m) };
        };

        int cursor = groups.front().start;
        for (const auto& g : groups)
        {
            if (g.start > cursor)
            {
                Event rest;
                rest.duration = durationsForTicks (g.start - cursor).empty() ? Duration {} : durationsForTicks (g.start - cursor).front();
                const auto pos = positionFor (offset + cursor);
                writeTicks (score, pos, g.start - cursor, rest);
            }
            Event e;
            e.rest = false;
            int velocity = 0;
            for (const auto& n : g.notes)
            {
                const int key = score.measures[static_cast<size_t> (score.measureAt (offset + g.start))].keyFifths;
                Note note = percussion ? Note { n.midi, 0, 0, 4, false, -1 } : spell (n.midi, key);
                e.notes.push_back (note);
                velocity = std::max (velocity, n.velocity);
            }
            sortNotes (e);
            e.velocity = std::clamp (velocity, 1, 127);
            const int len = g.end - g.start;
            const auto ds = durationsForTicks (len);
            if (ds.empty())
                continue;
            e.duration = ds.front();
            writeTicks (score, positionFor (offset + g.start), len, e);
            cursor = g.end;
        }
    }
}
