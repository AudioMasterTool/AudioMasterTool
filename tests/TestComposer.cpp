#include "TestFramework.h"
#include "compose/Composer.h"

#include <algorithm>
#include <cmath>
#include <set>

using namespace amt;
using namespace amt::compose;

namespace
{
    std::string chordText (const theory::Chord& c) { return theory::chordName (c, dsp::NoteNaming::English, false); }

    std::vector<Note> at (const std::vector<Note>& notes, double t)
    {
        std::vector<Note> out;
        for (const auto& n : notes)
            if (std::abs (n.start - t) < 1.0e-6)
                out.push_back (n);
        return out;
    }

    std::set<int> pitchClasses (const std::vector<Note>& notes)
    {
        std::set<int> pcs;
        for (const auto& n : notes)
            pcs.insert (theory::wrap12 (n.pitch));
        return pcs;
    }
}

TEST_CASE ("Composición: notas escritas")
{
    CHECK (parsePitch ("C4") == 60);
    CHECK (parsePitch ("c4") == 60);
    CHECK (parsePitch ("A4") == 69);
    CHECK (parsePitch ("F#3") == 54);
    CHECK (parsePitch ("Bb2") == 46);
    CHECK (parsePitch ("Do4") == 60);
    CHECK (parsePitch ("Sol#2") == 44);
    CHECK (parsePitch ("Sib3") == 58);
    CHECK (parsePitch ("Cb4") == 59);       // Dob4 = Si3
    CHECK (parsePitch ("B#3") == 60);
    CHECK (parsePitch ("C-1") == 0);
    CHECK (parsePitch ("G9") == 127);
    CHECK (parsePitch ("60") == 60);
    CHECK (parsePitch (" E2 ") == 40);
    CHECK (! parsePitch ("H4"));
    CHECK (! parsePitch ("C"));             // sin octava
    CHECK (! parsePitch ("G#9"));           // 128
    CHECK (! parsePitch ("200"));
    CHECK (! parsePitch (""));
    CHECK (pitchName (60) == "C4");
    CHECK (pitchName (61) == "C#4");
    CHECK (pitchName (40) == "E2");
}

TEST_CASE ("Composición: cifrados en inglés y en español")
{
    CHECK (chordText (*parseChord ("Am7")) == "Am7");
    CHECK (chordText (*parseChord ("F#m7b5")) == "F#m7b5");
    CHECK (chordText (*parseChord ("Cmaj7")) == "Cmaj7");
    CHECK (chordText (*parseChord ("CM7")) == "Cmaj7");
    CHECK (chordText (*parseChord ("Dsus")) == "Dsus4");
    CHECK (chordText (*parseChord ("E5")) == "E5");
    CHECK (chordText (*parseChord ("Gadd9")) == "Gadd9");
    CHECK (chordText (*parseChord ("Bdim7")) == "Bdim7");
    CHECK (chordText (*parseChord ("C+")) == "Caug");
    CHECK (chordText (*parseChord ("A-7")) == "Am7");

    const auto slash = parseChord ("Bb/D");
    REQUIRE (slash.has_value());
    CHECK (slash->root == 10);
    CHECK (slash->bass == 2);
    CHECK (parseChord ("C/C")->bass == -1);   // el bajo es la fundamental: no es acorde con barra

    // Español
    CHECK (chordText (*parseChord ("Lam")) == "Am");
    CHECK (chordText (*parseChord ("Sol7")) == "G7");
    CHECK (chordText (*parseChord ("Fa#m")) == "F#m");
    CHECK (chordText (*parseChord ("Mib")) == "D#");     // Mi bemol (el nombre sale con sostenidos)
    CHECK (chordText (*parseChord ("Sim7")) == "Bm7");
    CHECK (parseChord ("Do/Mi")->bass == 4);
    // "Fadd9" empieza como "Fa" pero solo tiene sentido en inglés
    CHECK (chordText (*parseChord ("Fadd9")) == "Fadd9");
    CHECK (chordText (*parseChord ("Fa")) == "F");

    CHECK (! parseChord ("Hm"));
    CHECK (! parseChord ("Cxyz"));
    CHECK (! parseChord ("C/Q"));
    CHECK (! parseChord (""));
}

TEST_CASE ("Composición: progresiones escritas")
{
    const auto simple = parseProgression ("Am F C G", 4);
    REQUIRE (simple.error.empty());
    REQUIRE (simple.spans.size() == 4u);
    CHECK (simple.lengthBeats() == 16.0);
    CHECK (chordText (simple.spans[1].chord) == "F");

    // Con barras: los acordes de un compás se reparten los pulsos
    const auto bars = parseProgression ("| Am | F G | C |", 4);
    REQUIRE (bars.error.empty());
    REQUIRE (bars.spans.size() == 4u);
    CHECK (bars.spans[0].beats == 4.0);
    CHECK (bars.spans[1].beats == 2.0);
    CHECK (bars.spans[2].beats == 2.0);
    CHECK (bars.lengthBeats() == 12.0);

    // Pulsos explícitos, repetición y silencio
    const auto explicitBeats = parseProgression ("Am:3 % :1 N.C.:2 Dm7:2", 4);
    CHECK (! explicitBeats.error.empty());   // ":1" sin acorde no se entiende
    const auto ok = parseProgression ("Am:3 %:1 N.C.:2 Dm7:2", 4);
    REQUIRE (ok.error.empty());
    REQUIRE (ok.spans.size() == 4u);
    CHECK (ok.spans[1].chord == ok.spans[0].chord);
    CHECK (ok.spans[2].rest);
    CHECK (ok.lengthBeats() == 8.0);

    // En 3/4 cada acorde dura 3 pulsos
    CHECK (parseProgression ("C G", 3).lengthBeats() == 6.0);
    // Un compás con demasiados pulsos explícitos
    CHECK (! parseProgression ("| C:3 G:3 |", 4).error.empty());
    CHECK (! parseProgression ("% C", 4).error.empty());
    CHECK (! parseProgression ("C Xyz", 4).error.empty());
    CHECK (! parseProgression ("   ", 4).error.empty());
}

TEST_CASE ("Composición: acordes con enlace de voces")
{
    const auto prog = parseProgression ("C Am F G", 4);
    ChordOptions o;
    o.style = ChordStyle::block;
    const auto notes = chordNotes (prog.spans, o);
    // Cada acorde con sus notas y nada más, cerca del centro
    const double starts[] = { 0.0, 4.0, 8.0, 12.0 };
    const std::set<int> expected[] = { { 0, 4, 7 }, { 9, 0, 4 }, { 5, 9, 0 }, { 7, 11, 2 } };
    std::vector<int> previous;
    for (int i = 0; i < 4; ++i)
    {
        const auto chord = at (notes, starts[i]);
        REQUIRE (chord.size() == 3u);
        CHECK (pitchClasses (chord) == expected[i]);
        for (const auto& n : chord)
        {
            CHECK (n.pitch >= 60 - 14);
            CHECK (n.pitch <= 60 + 14);
            CHECK (n.length > 3.5);
            CHECK (n.length <= 4.0);
        }
        // Enlace: ninguna voz salta más de una quinta
        std::vector<int> current;
        for (const auto& n : chord)
            current.push_back (n.pitch);
        std::sort (current.begin(), current.end());
        if (! previous.empty())
            for (size_t k = 0; k < 3; ++k)
                CHECK (std::abs (current[k] - previous[k]) <= 7);
        previous = current;
    }

    // Con bajo: una nota más grave que el acorde, la fundamental (o el bajo de la barra)
    o.withBass = true;
    const auto withBass = chordNotes (parseProgression ("C/E", 4).spans, o);
    REQUIRE (withBass.size() == 4u);
    CHECK (theory::wrap12 (withBass.front().pitch) == 4);
    CHECK (withBass.front().pitch < withBass[1].pitch);
}

TEST_CASE ("Composición: estilos de acompañamiento")
{
    const auto prog = parseProgression ("Am F", 4);
    ChordOptions o;

    o.style = ChordStyle::pulse;
    auto notes = chordNotes (prog.spans, o);
    CHECK (notes.size() == 3u * 16u);            // 8 corcheas por compás, 2 compases
    CHECK (at (notes, 0.0).front().velocity > at (notes, 0.5).front().velocity);

    o.style = ChordStyle::offbeat;
    notes = chordNotes (prog.spans, o);
    CHECK (notes.size() == 3u * 8u);
    for (const auto& n : notes)
        CHECK (std::abs (n.start - std::floor (n.start) - 0.5) < 1.0e-6);

    o.style = ChordStyle::arpeggio;
    notes = chordNotes (prog.spans, o);
    CHECK (notes.size() == 16u);                 // una nota por corchea
    CHECK (notes[1].pitch > notes[0].pitch);
    CHECK (notes[3].pitch == notes[0].pitch + 12);

    o.style = ChordStyle::arpeggioUpDown;
    notes = chordNotes (prog.spans, o);
    CHECK (notes.size() == 16u);
    CHECK (notes[4].pitch < notes[3].pitch);     // baja después de llegar arriba

    o.style = ChordStyle::strum;
    o.bpm = 100.0;
    notes = chordNotes (prog.spans, o);
    // Abajo: las notas entran de grave a agudo, separadas unos milisegundos
    std::vector<Note> firstStroke;
    for (const auto& n : notes)
        if (n.start < 0.1)
            firstStroke.push_back (n);
    REQUIRE (firstStroke.size() == 3u);
    CHECK (firstStroke[0].start == 0.0);
    CHECK (firstStroke[1].start > 0.0);
    // Al cambiar de acorde en mitad del compás se golpea en ese momento
    const auto halves = chordNotes (parseProgression ("| Am F |", 4).spans, o);
    std::vector<Note> secondStroke;
    for (const auto& n : halves)
        if (n.start >= 2.0 && n.start < 2.1)
            secondStroke.push_back (n);
    CHECK (secondStroke.size() == 3u);
    CHECK (pitchClasses (secondStroke) == std::set<int> ({ 5, 9, 0 }));

    o.style = ChordStyle::ballad;
    notes = chordNotes (parseProgression ("C", 4).spans, o);
    // Izquierda: Do grave en 1 y Sol en 3; derecha: acorde en 1 y en 3
    const auto first = at (notes, 0.0);
    REQUIRE (first.size() == 4u);
    CHECK (theory::wrap12 (first.front().pitch) == 0);
    const auto third = at (notes, 2.0);
    REQUIRE (third.size() == 4u);
    CHECK (theory::wrap12 (third.front().pitch) == 7);

    o.style = ChordStyle::pad;
    notes = chordNotes (prog.spans, o);
    CHECK (notes.size() == 6u);
    CHECK (notes.front().length == 4.0);
    CHECK (notes.front().velocity < 90);

    CHECK (chordStyleFromId ("strum") == ChordStyle::strum);
    CHECK (! chordStyleFromId ("nada"));
    CHECK (chordStyles().size() == 8u);
}

TEST_CASE ("Composición: líneas de bajo")
{
    const auto prog = parseProgression ("C G/B Am F", 4);
    BassOptions o;
    o.style = BassStyle::root;
    auto notes = bassNotes (prog.spans, o);
    CHECK (notes.size() == 16u);
    for (const auto& n : notes)
    {
        CHECK (n.pitch >= 28);
        CHECK (n.pitch <= 39);
    }
    CHECK (theory::wrap12 (at (notes, 4.0).front().pitch) == 11);   // G/B: el bajo es Si

    o.style = BassStyle::eighths;
    CHECK (bassNotes (prog.spans, o).size() == 32u);

    o.style = BassStyle::rootFifth;
    notes = bassNotes (parseProgression ("C", 4).spans, o);
    REQUIRE (notes.size() == 2u);
    CHECK (notes[1].pitch - notes[0].pitch == 7);

    o.style = BassStyle::octaves;
    notes = bassNotes (parseProgression ("C", 4).spans, o);
    REQUIRE (notes.size() == 8u);
    CHECK (notes[1].pitch == notes[0].pitch + 12);

    o.style = BassStyle::walking;
    notes = bassNotes (parseProgression ("C F", 4).spans, o);
    REQUIRE (notes.size() == 8u);
    // Último pulso de Do: nota de paso a un semitono de Fa
    CHECK (std::abs (notes[3].pitch - notes[4].pitch) == 1);

    o.style = BassStyle::syncopated;
    notes = bassNotes (parseProgression ("C", 4).spans, o);
    REQUIRE (notes.size() == 3u);
    CHECK (notes[1].start == 1.5);
    CHECK (notes[2].start == 3.0);

    o.style = BassStyle::whole;
    notes = bassNotes (parseProgression ("C N.C. F", 4).spans, o);
    CHECK (notes.size() == 2u);                  // el silencio no suena
    CHECK (bassStyleFromId ("walking") == BassStyle::walking);
}

TEST_CASE ("Composición: batería")
{
    CHECK (drumNoteFromName ("kick") == 36);
    CHECK (drumNoteFromName ("Bombo") == 36);
    CHECK (drumNoteFromName ("charles") == 42);
    CHECK (drumNoteFromName ("open_hat") == 46);
    CHECK (drumNoteFromName ("38") == 38);
    CHECK (! drumNoteFromName ("trombon"));

    DrumPattern p;
    p.lines = { { 36, "x...x...x...x..." }, { 38, "....X.......X..." }, { 42, "x.x.x.x.x.x.x.x." } };
    DrumOptions o;
    o.bars = 2;
    auto r = drumNotes (p, o);
    REQUIRE (r.error.empty());
    CHECK (r.patternBars == 1);
    CHECK (r.notes.size() == 2u * (4u + 2u + 8u));
    const auto beatTwo = at (r.notes, 1.0);      // bombo, caja (acentuada) y charles en el 2
    REQUIRE (beatTwo.size() == 3u);
    CHECK (std::any_of (beatTwo.begin(), beatTwo.end(), [] (const Note& n) { return n.pitch == 38 && n.velocity == 127; }));

    // Redoble: los dos últimos pulsos son caja y toms en semicorcheas, sin charles
    o.fill = true;
    o.crashFirst = true;
    r = drumNotes (p, o);
    REQUIRE (r.error.empty());
    int fillHits = 0;
    for (const auto& n : r.notes)
    {
        if (n.start >= 6.0)
        {
            CHECK (n.pitch != 42);
            if (n.pitch != 36)
                ++fillHits;
        }
    }
    CHECK (fillHits == 8);
    CHECK (at (r.notes, 0.0).size() == 2u);      // bombo y crash (el charles se quita)

    // Swing en corcheas: los pasos impares se retrasan
    DrumPattern swung;
    swung.stepsPerBeat = 2;
    swung.swing = 66;
    swung.lines = { { 42, "xxxxxxxx" } };
    r = drumNotes (swung, DrumOptions {});
    REQUIRE (r.notes.size() == 8u);
    CHECK (r.notes[1].start > 0.5);

    // Errores
    DrumPattern bad;
    bad.lines = { { 36, "x..." } };
    CHECK (! drumNotes (bad, DrumOptions {}).error.empty());
    bad.lines = { { 36, "x...x...x...x..." }, { 38, "x...x...x...x...x...x...x...x..." } };
    CHECK (! drumNotes (bad, DrumOptions {}).error.empty());
    bad.lines = { { 36, "x...y...x...x..." } };
    CHECK (! drumNotes (bad, DrumOptions {}).error.empty());

    // Ritmos de fábrica
    int bpb = 0;
    std::string name;
    const auto rock = drumPatternFromPreset ("rock basico", &bpb, &name);
    REQUIRE (rock.has_value());
    CHECK (bpb == 4);
    CHECK (name == "Rock básico");
    CHECK (drumPatternFromPreset ("Bossa nova").has_value());
    CHECK (! drumPatternFromPreset ("rock").has_value());   // ambiguo: hay varios
    CHECK (! drumPatternFromPreset ("polca polaca").has_value());
}

TEST_CASE ("Composición: humanizar y ordenar")
{
    std::vector<Note> notes;
    for (int i = 0; i < 32; ++i)
        notes.push_back ({ i * 0.5, 0.4, 60, 100 });
    auto a = notes, b = notes;
    humanize (a, 0.5, 7, true);
    humanize (b, 0.5, 7, true);
    CHECK (a == b);                              // misma semilla, mismo resultado
    bool changed = false;
    for (size_t i = 0; i < a.size(); ++i)
    {
        CHECK (std::abs (a[i].velocity - 100) <= 6);
        CHECK (std::abs (a[i].start - i * 0.5) <= 0.0101);
        changed = changed || a[i].velocity != 100;
    }
    CHECK (changed);
    auto c = notes;
    humanize (c, 0.0, 7, true);
    CHECK (c == notes);

    std::vector<Note> messy { { 1.0, 0.5, 64, 80 }, { 0.0, 0.0, 200, 300 }, { 1.0, 0.5, 64, 90 } };
    normalise (messy);
    REQUIRE (messy.size() == 2u);
    CHECK (messy[0].pitch == 127);
    CHECK (messy[0].velocity == 127);
    CHECK (messy[0].length > 0.0);
    CHECK (messy[1].velocity == 90);             // de dos iguales se queda la más fuerte
    CHECK (endOfNotes (messy) == 1.5);
}

namespace
{
    const BarGrid fourFour = [] (double beat) { const double bar = std::floor (beat / 4.0 + 1.0e-9) * 4.0; return std::pair (bar, bar + 4.0); };
    double at120 (double) { return 0.002; }        // 120 BPM: 1 ms = 0,002 pulsos

    std::vector<Note> sixteenths (int bars)
    {
        std::vector<Note> notes;
        for (int i = 0; i < bars * 16; ++i)
        {
            notes.push_back ({ i * 0.25, 0.2, 42, 80 });
            if (i % 4 == 0)
                notes.push_back ({ i * 0.25, 0.2, 36, 110 });
        }
        return notes;
    }

    int notesInBar (const std::vector<Note>& notes, int bar)
    {
        return static_cast<int> (std::count_if (notes.begin(), notes.end(), [bar] (const Note& n) { return n.start >= bar * 4.0 && n.start < (bar + 1) * 4.0; }));
    }
}

TEST_CASE ("Humanizar: tiempo en ms, fuerza y casillas, repetible y sin sacar ninguna nota de su compas")
{
    FeelOptions o;
    o.timingMs = 15.0;
    o.velocity = 12;
    o.slotOffsetsMs = { { 6, -12.0 }, { 10, -12.0 }, { 14, -12.0 }, { 1, -20.0 } };
    for (const std::uint32_t seed : { 1u, 2u, 77u })
    {
        o.seed = seed;
        auto a = sixteenths (8), b = a;
        const auto original = a;
        applyFeel (a, o, fourFour, at120);
        applyFeel (b, o, fourFour, at120);
        CHECK (a == b);
        CHECK (a.size() == original.size());
        for (int bar = 0; bar < 8; ++bar)
            CHECK (notesInBar (a, bar) == 20);
    }
    // Solo las casillas: lo demás no se mueve
    o.timingMs = 0.0;
    o.velocity = 0;
    o.slotOffsetsMs = { { 6, -12.0 } };
    auto fixed = sixteenths (1);
    applyFeel (fixed, o, fourFour, at120);
    for (const auto& n : fixed)
        CHECK_NEAR (std::remainder (n.start, 0.25), std::abs (n.start - 1.25) < 0.1 ? -0.024 : 0.0, 1.0e-9);
}

TEST_CASE ("Humanizar: excluir un instrumento no lo toca ni cambia a los demas, y las notas adelantadas vuelven a su compas")
{
    FeelOptions o;
    o.timingMs = 10.0;
    o.velocity = 10;
    auto all = sixteenths (4), some = all;
    applyFeel (all, o, fourFour, at120);
    applyFeel (some, o, fourFour, at120, [] (const Note& n) { return n.pitch != 36; });
    const auto only = [] (const std::vector<Note>& notes, int pitch)
    {
        std::vector<Note> out;
        std::copy_if (notes.begin(), notes.end(), std::back_inserter (out), [pitch] (const Note& n) { return n.pitch == pitch; });
        return out;
    };
    CHECK (only (some, 42) == only (all, 42));
    CHECK (only (some, 36) == only (sixteenths (4), 36));

    FeelOptions rescue;
    rescue.earlyMs = 25.0;
    std::vector<Note> early { { 3.99, 1.0, 36, 100 }, { 3.5, 0.25, 42, 80 } };
    CHECK (applyFeel (early, rescue, fourFour, at120) == 1);
    CHECK_NEAR (early[0].start, 3.5, 1.0e-9);
    CHECK_NEAR (early[1].start, 4.0, 1.0e-9);
    CHECK_NEAR (early[1].length, 0.99, 1.0e-9);
}

TEST_CASE ("Humanizar como siempre: igual que antes, salvo la nota que se salia de su compas")
{
    const auto original = sixteenths (8);
    for (const std::uint32_t seed : { 1u, 5u, 9u })
    {
        auto before = original, now = original;
        humanize (before, 1.0, seed, true);
        humanize (now, 1.0, seed, true, fourFour);
        CHECK (now.size() == original.size());
        for (int bar = 0; bar < 8; ++bar)
            CHECK (notesInBar (now, bar) == 20);
        size_t same = 0;
        for (const auto& n : now)
            same += static_cast<size_t> (std::count (before.begin(), before.end(), n) > 0);
        CHECK (same >= now.size() - 16);            // como mucho, las dos de cada barra
    }
}
