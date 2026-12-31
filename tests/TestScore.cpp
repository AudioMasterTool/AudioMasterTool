#include "TestFramework.h"
#include "score/MidiFile.h"
#include "score/Score.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

using namespace amt::score;

namespace
{
    int voiceTicks (const std::vector<Event>& v)
    {
        int t = 0;
        for (const auto& e : v) t += e.ticks();
        return t;
    }

    bool measuresFull (const Score& s)
    {
        for (const auto& p : s.parts)
        {
            if (static_cast<int> (p.measures.size()) != s.numMeasures())
                return false;
            for (int m = 0; m < s.numMeasures(); ++m)
            {
                const auto& pm = p.measures[static_cast<size_t> (m)];
                if (voiceTicks (pm.voices[0]) != s.measureLength (m))
                    return false;
                if (! pm.voices[1].empty() && voiceTicks (pm.voices[1]) != s.measureLength (m))
                    return false;
            }
        }
        return true;
    }

    Event noteEvent (NoteValue v, int midi, int dots = 0)
    {
        Event e;
        e.rest = false;
        e.duration = { v, dots, 1, 1 };
        e.notes = { spell (midi, 0) };
        return e;
    }
}

TEST_CASE ("Partitura: duraciones")
{
    CHECK (Duration { NoteValue::quarter }.ticks() == 480);
    CHECK ((Duration { NoteValue::quarter, 1 }.ticks()) == 720);
    CHECK ((Duration { NoteValue::half, 2 }.ticks()) == 1680);
    CHECK ((Duration { NoteValue::eighth, 0, 3, 2 }.ticks()) == 160);
    CHECK ((Duration { NoteValue::sixtyFourth }.ticks()) == 30);

    auto d = durationsForTicks (720);
    CHECK (d.size() == 1 && d[0].value == NoteValue::quarter && d[0].dots == 1);
    d = durationsForTicks (160);
    CHECK (d.size() == 1 && d[0].isTuplet());
    d = durationsForTicks (1200);   // blanca + corchea
    int sum = 0; for (auto& x : d) sum += x.ticks();
    CHECK (sum == 1200);
    CHECK (durationsForTicks (0).empty());
    CHECK (durationsForTicks (7).empty());
}

TEST_CASE ("Partitura: nombres de notas y claves")
{
    auto n = spell (61, 2);
    CHECK (n.step == 0 && n.alter == 1 && n.octave == 4);
    n = spell (61, -3);
    CHECK (n.step == 1 && n.alter == -1 && n.octave == 4);
    CHECK (midiFromSpelling (6, 0, 3) == 59);
    CHECK (midiFromSpelling (0, -1, 5) == 71);    // Dob5 = Si4
    CHECK (keyAlter (2, 3) == 1 && keyAlter (2, 0) == 1 && keyAlter (2, 4) == 0);
    CHECK (keyAlter (-1, 6) == -1 && keyAlter (-1, 2) == 0);
    CHECK (staffStep (Clef::treble, 2, 4) == 0);   // Mi4 en la 1.ª línea
    CHECK (staffStep (Clef::bass, 4, 2) == 0);     // Sol2
    CHECK (staffStep (Clef::treble8vb, 2, 3) == 0);
    int step = 0, octave = 0;
    stepAtStaffPosition (Clef::treble, 4, step, octave);
    CHECK (step == 6 && octave == 4);              // Si4 en la 3.ª línea
    stepAtStaffPosition (Clef::bass, -2, step, octave);
    CHECK (step == 2 && octave == 2);              // Mi2
}

TEST_CASE ("Partitura: escribir notas, ligaduras y compases")
{
    auto s = makeScore ({ makePart (PartPreset::piano) }, 2, 4, 4, 0, 90.0);
    CHECK (measuresFull (s));
    CHECK (s.parts[0].measures[0].voices[0].size() == 1);   // un silencio de redonda

    auto next = write (s, { 0, 0, 0, 0 }, noteEvent (NoteValue::quarter, 60));
    CHECK (next.has_value() && next->tick == 480 && next->measure == 0);
    next = write (s, *next, noteEvent (NoteValue::eighth, 62));
    CHECK (next.has_value() && next->tick == 720);
    CHECK (measuresFull (s));

    // Blanca con puntillo desde el tick 1440: cruza la barra con ligadura
    next = write (s, { 0, 0, 0, 1440 }, noteEvent (NoteValue::half, 64, 1));
    CHECK (next.has_value() && next->measure == 1 && next->tick == 960);
    CHECK (measuresFull (s));
    const auto& m0 = s.parts[0].measures[0].voices[0];
    CHECK (! m0.back().rest && m0.back().notes[0].tieToNext);
    const auto& m1 = s.parts[0].measures[1].voices[0];
    CHECK (! m1.front().rest && m1.front().notes[0].midi == 64 && ! m1.front().notes[0].tieToNext);

    // Al final se añaden compases
    next = write (s, { 0, 1, 0, 960 }, noteEvent (NoteValue::whole, 67));
    CHECK (next.has_value() && s.numMeasures() >= 3);
    CHECK (measuresFull (s));

    // Lo que suena: la ligadura une las dos notas
    const auto notes = playNotes (s);
    bool tied = false;
    for (const auto& n : notes)
        if (n.midi == 64 && n.start == 1440 && n.length == 1440)
            tied = true;
    CHECK (tied);

    // Sobrescribir parte de una nota larga deja la cabeza y el resto en silencio
    write (s, { 0, 2, 0, 0 }, noteEvent (NoteValue::whole, 72));
    write (s, { 0, 2, 0, 960 }, noteEvent (NoteValue::quarter, 74));
    const auto& m2 = s.parts[0].measures[2].voices[0];
    CHECK (voiceTicks (m2) == 1920);
    CHECK (! m2[0].rest && m2[0].ticks() == 960);
    CHECK (! m2[1].rest && m2[1].notes[0].midi == 74);
    CHECK (m2[2].rest);

    // Tresillo: no cruza la barra
    Event triplet = noteEvent (NoteValue::eighth, 60);
    triplet.duration.tupletActual = 3; triplet.duration.tupletNormal = 2;
    CHECK (! write (s, { 0, 0, 0, 1900 - 20 }, triplet).has_value());
    auto t = write (s, { 0, 0, 0, 0 }, triplet);
    t = write (s, *t, triplet);
    t = write (s, *t, triplet);
    CHECK (t.has_value() && t->tick == 480);
    CHECK (measuresFull (s));

    // Acordes, borrar, transportar
    CHECK (addToChord (s, { 0, 0, 0, 480 }, spell (67, 0)));
    CHECK (! addToChord (s, { 0, 0, 0, 480 }, spell (67, 0)));
    CHECK (transposeEvent (s, { 0, 0, 0, 480 }, 1));
    const auto& e = s.parts[0].measures[0].voices[0][static_cast<size_t> (eventIndexAt (s.parts[0].measures[0].voices[0], 480))];
    CHECK (e.notes.size() == 2 && e.notes[0].midi == 63);
    CHECK (respell (s, { 0, 0, 0, 480 }));
    CHECK (erase (s, { 0, 0, 0, 480 }));
    CHECK (measuresFull (s));
}

TEST_CASE ("Partitura: voz 2, compás y armadura")
{
    auto s = makeScore ({ makePart (PartPreset::drums) }, 2, 4, 4, 0, 100.0);
    CHECK (s.parts[0].measures[0].voices[1].empty());
    Event kick;
    kick.rest = false;
    kick.duration = { NoteValue::quarter };
    kick.notes = { Note { 36, 0, 0, 4, false, -1 } };
    CHECK (write (s, { 0, 0, 1, 0 }, kick).has_value());
    CHECK (voiceTicks (s.parts[0].measures[0].voices[1]) == 1920);
    CHECK (erase (s, { 0, 0, 1, 0 }));
    CHECK (s.parts[0].measures[0].voices[1].empty());

    // Percusión: transportar cambia de instrumento
    write (s, { 0, 0, 0, 0 }, kick);
    CHECK (transposeEvent (s, { 0, 0, 0, 0 }, 1));
    CHECK (s.parts[0].measures[0].voices[0][0].notes[0].midi != 36);
    CHECK (drumInfo (38) != nullptr && drumInfo (38)->staffStep == 5);
    CHECK (drumForStaffStep (1) != nullptr && drumForStaffStep (1)->midi == 36);

    setTimeSignature (s, 0, 3, 4);
    CHECK (s.measures[1].beats == 3 && s.measureLength (0) == 1440);
    CHECK (measuresFull (s));
    setTimeSignature (s, 1, 7, 8);
    CHECK (s.measureLength (1) == 1680);
    CHECK (measuresFull (s));
    setKeySignature (s, 0, -3);
    CHECK (s.measures[1].keyFifths == -3);

    insertMeasures (s, 1, 2);
    CHECK (s.numMeasures() == 4 && measuresFull (s));
    deleteMeasures (s, 0, 10);
    CHECK (s.numMeasures() == 1 && measuresFull (s));
}

TEST_CASE ("Partitura: tablatura")
{
    const auto p = makePart (PartPreset::guitarTab);
    CHECK (p.tuning.size() == 6);
    CHECK (autoString (p, 40) == 5);          // Mi grave al aire
    auto sf = stringFret (p, Note { 45, 5, 0, 2, false, -1 });
    CHECK (sf.string == 4 && sf.fret == 0);   // La al aire
    sf = stringFret (p, Note { 45, 5, 0, 2, false, 5 });
    CHECK (sf.string == 5 && sf.fret == 5);   // en la 6.ª cuerda, traste 5
    CHECK (autoString (p, 20) == -1);

    // Acorde de Mi mayor: cada nota en su cuerda
    std::vector<Note> chord;
    for (int m : { 40, 47, 52, 56, 59, 64 })
        chord.push_back (spell (m, 0));
    const auto strings = chordStrings (p, chord);
    std::vector<bool> used (6, false);
    for (const auto& x : strings)
    {
        CHECK (x.string >= 0 && ! used[static_cast<size_t> (x.string)]);
        if (x.string >= 0) used[static_cast<size_t> (x.string)] = true;
    }

    auto s = makeScore ({ p }, 1, 4, 4, 0, 100);
    Event e;
    e.rest = false;
    e.notes = { spell (45, 0) };
    write (s, { 0, 0, 0, 0 }, e);
    CHECK (moveString (s, { 0, 0, 0, 0 }, 1));
    CHECK (s.parts[0].measures[0].voices[0][0].notes[0].string == 5);
}

TEST_CASE ("Partitura: tempo, colocar notas y MIDI")
{
    auto s = makeScore ({ makePart (PartPreset::piano), makePart (PartPreset::drums) }, 2, 4, 4, 0, 120.0);
    setTempo (s, 1, 60.0);
    const auto map = tempoMap (s);
    CHECK_NEAR (map.secondsAt (1920), 2.0, 1e-9);
    CHECK_NEAR (map.secondsAt (1920 + 480), 3.0, 1e-9);
    CHECK (map.tickAt (3.0) == 2400);

    // Notas algo desplazadas: se cuantizan; las que empiezan juntas forman acorde
    placeNotes (s, 0, { { 5, 470, 60, 100 }, { 0, 480, 64, 90 }, { 478, 240, 62, 80 }, { 725, 230, 65, 80 } }, 0, true);
    const auto& v = s.parts[0].measures[0].voices[0];
    CHECK (! v[0].rest && v[0].notes.size() == 2 && v[0].ticks() == 480);
    CHECK (! v[1].rest && v[1].notes[0].midi == 62 && v[1].ticks() == 240);
    CHECK (measuresFull (s));

    // Tresillos
    placeNotes (s, 1, { { 0, 150, 36, 100 }, { 160, 150, 38, 100 }, { 320, 150, 42, 100 } }, 1920, true);
    const auto& d = s.parts[1].measures[1].voices[0];
    CHECK (d.size() >= 3 && d[0].duration.isTuplet() && d[0].ticks() == 160);
    CHECK (measuresFull (s));

    // Ida y vuelta por MIDI
    const auto bytes = writeMidiFile (s);
    MidiImport in;
    std::string error;
    CHECK (readMidiFile (bytes.data(), bytes.size(), in, error));
    CHECK (in.tracks.size() == 2);
    CHECK (in.tempos.size() == 2 && std::abs (in.tempos[1].bpm - 60.0) < 0.01);
    CHECK (in.tracks[1].channel == 9);
    const auto back = scoreFromMidi (in);
    CHECK (back.parts.size() == 2 && back.parts[1].kind == StaffKind::percussion);
    CHECK (measuresFull (back));
    const auto a = playNotes (s);
    const auto b = playNotes (back);
    CHECK (a.size() == b.size());
    bool same = a.size() == b.size();
    for (size_t i = 0; same && i < a.size(); ++i)
        same = a[i].start == b[i].start && a[i].midi == b[i].midi && a[i].length == b[i].length;
    CHECK (same);
    CHECK (back.measures[1].tempo == 60.0);

    // Archivos no válidos
    const std::uint8_t junk[] = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 2, 0, 1, 0, 96 };
    CHECK (! readMidiFile (junk, sizeof (junk), in, error));
    CHECK (! readMidiFile (bytes.data(), 10, in, error));
}

namespace
{
    struct Fidelity { double onsets = 0.0, sounding = 0.0; int upper = 0, lower = 0; bool full = false; };

    /** Cuánto queda de unas notas al pasarlas a la partitura y volverlas a tocar. */
    Fidelity roundTrip (const std::vector<RawNote>& notes, const PlaceOptions& options, int beats = 4, int beatType = 4)
    {
        auto s = makeScore ({ makePart (PartPreset::piano) }, 1, beats, beatType, 0, 120.0);
        placeNotes (s, 0, notes, 0, options);
        auto played = playNotes (s);
        Fidelity f;
        double wanted = 0.0, kept = 0.0;
        int found = 0;
        for (const auto& n : notes)
        {
            wanted += n.length;
            for (auto& p : played)
                if (p.midi == n.midi && std::abs (p.start - n.start) <= 60)
                {
                    ++found;
                    kept += std::min (p.length, n.length);
                    p.midi = -1;                 // cada nota tocada vale una vez
                    break;
                }
        }
        f.onsets = found / static_cast<double> (notes.size());
        f.sounding = kept / wanted;
        for (const auto& m : s.parts[0].measures)
            for (int v = 0; v < 2; ++v)
                for (const auto& e : m.voices[static_cast<size_t> (v)])
                    (v == 0 ? f.upper : f.lower) += e.rest ? 0 : 1;
        f.full = measuresFull (s);
        return f;
    }
}

TEST_CASE ("Partitura: lo que suena a la vez se reparte en dos voces sin recortarlo")
{
    // Melodía en corcheas sobre un acorde que dura todo el compás
    std::vector<RawNote> notes;
    const int melody[] { 72, 74, 76, 77, 79, 77, 76, 74 };
    for (int bar = 0; bar < 4; ++bar)
    {
        for (int i = 0; i < 8; ++i)
            notes.push_back ({ bar * 1920 + i * 240, 240, melody[i], 90 });
        for (int midi : { 48, 55 })
            notes.push_back ({ bar * 1920, 1920, midi, 80 });
    }
    for (const bool tidy : { false, true })
    {
        const auto f = roundTrip (notes, { true, tidy });
        CHECK (f.full);
        CHECK_NEAR (f.onsets, 1.0, 1e-9);
        CHECK_NEAR (f.sounding, 1.0, 1e-9);
        CHECK (f.upper == 32 && f.lower == 4);
    }

    // Al revés: nota larga arriba y bajo que se mueve
    std::vector<RawNote> held { { 0, 1920, 76, 90 } };
    for (int i = 0; i < 4; ++i)
        held.push_back ({ i * 480, 480, 48 + 2 * i, 80 });
    const auto h = roundTrip (held, { true, false });
    CHECK (h.full && h.lower == 4 && h.upper == 1);
    CHECK_NEAR (h.sounding, 1.0, 1e-9);

    // Una melodía ligada (cada nota pisa un poco la siguiente) sigue en una voz
    std::vector<RawNote> legato;
    for (int i = 0; i < 16; ++i)
        legato.push_back ({ i * 240, i < 15 ? 300 : 240, melody[i % 8], 90 });
    const auto l = roundTrip (legato, { true, true });
    CHECK (l.lower == 0 && l.upper == 16);

    // Percusión y tablatura: una sola voz
    for (auto preset : { PartPreset::drums, PartPreset::guitarTab })
    {
        auto s = makeScore ({ makePart (preset) }, 1, 4, 4, 0, 120.0);
        placeNotes (s, 0, { { 0, 1920, 45, 90 }, { 480, 480, 50, 90 } }, 0, true);
        CHECK (s.parts[0].measures[0].voices[1].empty());
        CHECK (measuresFull (s));
    }
}

TEST_CASE ("Partitura: las figuras respetan los pulsos y ninguna nota se pierde")
{
    // Semicorchea a contratiempo que dura una blanca: se parte en los pulsos, con ligaduras
    auto s = makeScore ({ makePart (PartPreset::piano) }, 1, 4, 4, 0, 120.0);
    placeNotes (s, 0, { { 120, 960, 60, 90 } }, 0, false);
    const auto& v = s.parts[0].measures[0].voices[0];
    CHECK (v.size() >= 4 && v[0].rest && v[0].ticks() == 120 && v[1].ticks() == 360 && v[1].notes[0].tieToNext);
    auto played = playNotes (s);
    CHECK (played.size() == 1 && played[0].start == 120 && played[0].length == 960);

    // Negra con puntillo en el pulso y síncopa de negra: una sola figura
    s = makeScore ({ makePart (PartPreset::piano) }, 1, 4, 4, 0, 120.0);
    placeNotes (s, 0, { { 0, 720, 60, 90 }, { 720, 480, 62, 90 } }, 0, false);
    CHECK (s.parts[0].measures[0].voices[0][0].ticks() == 720);
    CHECK (s.parts[0].measures[0].voices[0][1].ticks() == 480);

    // De un pulso de semicorcheas a uno de tresillos (antes, la nota larga desaparecía)
    s = makeScore ({ makePart (PartPreset::piano) }, 1, 4, 4, 0, 120.0);
    placeNotes (s, 0, { { 0, 120, 60, 90 }, { 120, 520, 62, 90 }, { 640, 160, 64, 90 }, { 800, 160, 65, 90 } }, 0, true);
    played = playNotes (s);
    CHECK (played.size() == 4);
    CHECK (played[1].midi == 62 && played[1].start == 120 && played[1].length == 520);
    CHECK (measuresFull (s));

    // 6/8 (sin tresillos falsos) y 7/8 (los pulsos se cuentan desde cada barra)
    for (const auto& [beats, type] : { std::pair { 6, 8 }, std::pair { 7, 8 }, std::pair { 5, 4 }, std::pair { 9, 8 } })
    {
        std::vector<RawNote> notes;
        const int length = 1920 * beats / type;
        for (int bar = 0; bar < 5; ++bar)
        {
            for (int t = 0; t < length; t += 240)
                notes.push_back ({ bar * length + t, 240, 70 + t / 240, 90 });
            notes.push_back ({ bar * length, length, 48, 90 });
        }
        const auto f = roundTrip (notes, { true, false }, beats, type);
        CHECK (f.full);
        CHECK_NEAR (f.sounding, 1.0, 1e-9);
    }
}

TEST_CASE ("Partitura: notas al azar, los compases siempre cuadran")
{
    std::uint32_t seed = 7;
    auto random = [&seed] (int limit) { seed = seed * 1664525u + 1013904223u; return static_cast<int> ((seed >> 8) % static_cast<std::uint32_t> (limit)); };
    for (int round = 0; round < 400; ++round)
    {
        const int beatTypes[] { 4, 4, 8, 2 };
        auto s = makeScore ({ makePart (PartPreset::piano) }, 1 + random (3), 2 + random (8), beatTypes[random (4)], 0, 120.0);
        std::vector<RawNote> notes;
        for (int i = 0; i < 80; ++i)
            notes.push_back ({ random (9000), 1 + random (3000), 36 + random (50), 1 + random (127) });
        placeNotes (s, 0, notes, random (2) * s.measureLength (0), { random (2) == 0, random (2) == 0 });
        CHECK (measuresFull (s));
        CHECK (! playNotes (s).empty());
    }
    // Sin notas, o solo con notas imposibles, no cambia nada
    auto s = makeScore ({ makePart (PartPreset::piano) }, 1, 4, 4, 0, 120.0);
    const auto before = s;
    placeNotes (s, 0, {}, 0, true);
    placeNotes (s, 0, { { 0, 480, 200, 90 } }, 0, true);
    CHECK (s == before);
}
