// Efectos MIDI: escala, acordes y arpegiador.
#include "TestFramework.h"
#include "studio/MidiEffects.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>

using namespace amt;
using namespace amt::studio;

namespace
{
    struct Bench final : MidiEffects::Output
    {
        MidiEffects fx;
        MidiEffectSettings s;
        std::vector<EffectMidi> out;
        std::map<int, int> on;              // notas encendidas ahora
        int origin = 0;
        bool playing = true, ordered = true, balanced = true;
        static constexpr int block = 100;
        static constexpr double rate = 1000.0;      // 1 muestra = 1 ms; a 120, un pulso son 500

        void add (const EffectMidi& e) noexcept override
        {
            auto copy = e;
            copy.sample += origin;
            ordered = ordered && (out.empty() || out.back().sample <= copy.sample) && e.sample >= 0 && e.sample < block;
            if ((e.status & 0xf0) == 0x90)
                balanced = balanced && ++on[e.data1] == 1;
            else if ((e.status & 0xf0) == 0x80)
                balanced = balanced && --on[e.data1] == 0;
            out.push_back (copy);
        }
        void run (std::vector<EffectMidi> in, int until)
        {
            size_t next = 0;
            for (; origin < until; origin += block)
            {
                std::vector<EffectMidi> now;
                for (; next < in.size() && in[next].sample < origin + block; ++next)
                {
                    now.push_back (in[next]);
                    now.back().sample -= origin;
                }
                fx.process (now.data(), static_cast<int> (now.size()), block, playing, origin / 500.0, 1.0 / 500.0, rate, s, *this);
            }
        }
        std::vector<std::pair<int, int>> starts() const
        {
            std::vector<std::pair<int, int>> list;
            for (const auto& e : out)
                if (e.status == 0x90)
                    list.push_back ({ e.sample, e.data1 });
            return list;
        }
        bool silent() const { return std::all_of (on.begin(), on.end(), [] (const auto& n) { return n.second == 0; }); }
    };
    EffectMidi on (int t, int p, int v = 100) { return { t, 0x90, static_cast<std::uint8_t> (p), static_cast<std::uint8_t> (v), 0 }; }
    EffectMidi off (int t, int p) { return { t, 0x80, static_cast<std::uint8_t> (p), 0, 0 }; }
    using Starts = std::vector<std::pair<int, int>>;
}

TEST_CASE ("Efectos MIDI: la escala lleva cada nota a la suya, y al soltar se apaga la que sonó")
{
    CHECK (nearestInScale (61, 0, 1) == 60);
    CHECK (nearestInScale (66, 0, 1) == 65);
    CHECK (nearestInScale (66, 7, 1) == 66);        // Sol mayor lleva Fa#
    Bench b;
    b.s.scaleOn = true;
    b.run ({ on (10, 61), on (20, 60) }, 100);      // las dos dan Do: suena otra vez, y no se corta al soltar una
    b.s.scaleOn = false;                            // cambiar el ajuste con la tecla puesta no la deja colgada
    b.run ({ off (110, 61) }, 200);
    CHECK (b.on[60] == 1);
    b.run ({ off (210, 60) }, 300);
    CHECK ((b.starts() == Starts { { 10, 60 }, { 20, 60 } }));
    CHECK (b.silent() && b.balanced && b.ordered && ! b.fx.busy());
}

TEST_CASE ("Efectos MIDI: acordes de la escala, inversiones, bajo y rasgueo")
{
    const auto chord = [] (MidiEffectSettings s, int pitch)
    {
        Bench b;
        b.s = s;
        b.s.chordOn = true;
        b.run ({ on (0, pitch), off (300, pitch) }, 500);
        CHECK (b.silent() && b.balanced && b.ordered);
        std::vector<int> notes;
        for (const auto& [t, p] : b.starts())
            notes.push_back (p);
        return notes;
    };
    MidiEffectSettings s;
    CHECK ((chord (s, 60) == std::vector<int> { 60, 64, 67 }));
    CHECK ((chord (s, 62) == std::vector<int> { 62, 65, 69 }));       // Re menor
    CHECK ((chord (s, 71) == std::vector<int> { 71, 74, 77 }));       // Si disminuido
    s.chord = ChordShape::scaleSeventh;
    CHECK ((chord (s, 67) == std::vector<int> { 67, 71, 74, 77 }));   // Sol 7
    s.chord = ChordShape::minor;
    s.inversion = 1;
    CHECK ((chord (s, 57) == std::vector<int> { 60, 64, 69 }));
    s.bass = true;
    CHECK ((chord (s, 57) == std::vector<int> { 45, 60, 64, 69 }));
    CHECK (chord (s, 126).size() == 1);                             // lo que se sale del teclado no suena
    s = {};
    s.strumMs = 30.0;
    s.chordOn = true;
    Bench b;
    b.s = s;
    b.run ({ on (50, 60), off (95, 60), on (120, 60), off (300, 60) }, 500);
    CHECK ((b.starts() == Starts { { 50, 60 }, { 80, 64 }, { 120, 60 }, { 150, 64 }, { 180, 67 } }));   // soltado antes de la tercera
    CHECK (b.silent() && b.balanced);
}

TEST_CASE ("Efectos MIDI: el arpegio va al paso de la canción, en todos sus dibujos")
{
    const auto play = [] (ArpPattern pattern, int octaves = 1)
    {
        Bench b;
        b.s.arpOn = true;
        b.s.pattern = pattern;
        b.s.octaves = octaves;
        b.s.rate = 3;       // 1/8 = 250
        b.run ({ on (0, 64), on (0, 60), on (0, 67), off (1600, 60), off (1600, 64), off (1600, 67) }, 2000);
        CHECK (b.silent() && b.balanced && b.ordered && ! b.fx.busy());
        return b.starts();
    };
    CHECK ((play (ArpPattern::up) == Starts { { 0, 60 }, { 250, 64 }, { 500, 67 }, { 750, 60 }, { 1000, 64 }, { 1250, 67 }, { 1500, 60 } }));
    CHECK ((play (ArpPattern::down) == Starts { { 0, 67 }, { 250, 64 }, { 500, 60 }, { 750, 67 }, { 1000, 64 }, { 1250, 60 }, { 1500, 67 } }));
    CHECK ((play (ArpPattern::upDown) == Starts { { 0, 60 }, { 250, 64 }, { 500, 67 }, { 750, 64 }, { 1000, 60 }, { 1250, 64 }, { 1500, 67 } }));
    CHECK ((play (ArpPattern::played) == Starts { { 0, 64 }, { 250, 60 }, { 500, 67 }, { 750, 64 }, { 1000, 60 }, { 1250, 67 }, { 1500, 64 } }));
    CHECK ((play (ArpPattern::up, 2) == Starts { { 0, 60 }, { 250, 64 }, { 500, 67 }, { 750, 72 }, { 1000, 76 }, { 1250, 79 }, { 1500, 60 } }));
    CHECK (play (ArpPattern::chord).size() == 21);
    CHECK (play (ArpPattern::random) == play (ArpPattern::random));
    CHECK (play (ArpPattern::random).size() == 7);
}

TEST_CASE ("Efectos MIDI: swing, entrar tarde, bucle, mantener y pedal")
{
    Bench b;
    b.s.arpOn = true;
    b.s.rate = 3;
    b.s.swing = 1.0;
    b.run ({ on (30, 60), off (900, 60) }, 1000);                    // 30 ms tarde: entra ya; los pares, retrasados
    CHECK ((b.starts() == Starts { { 30, 60 }, { 375, 60 }, { 500, 60 }, { 875, 60 } }));
    b.run ({}, 1200);
    CHECK (b.silent());

    Bench late;
    late.s.arpOn = true;
    late.s.rate = 3;
    late.run ({ on (130, 60), off (600, 60) }, 1000);                // demasiado tarde: al siguiente
    CHECK ((late.starts() == Starts { { 250, 60 }, { 500, 60 } }));

    Bench held;
    held.playing = false;                                           // parada: desde la primera tecla
    held.s.arpOn = held.s.latch = true;
    held.s.rate = 3;
    held.run ({ on (70, 60), off (100, 60) }, 700);
    CHECK ((held.starts() == Starts { { 70, 60 }, { 320, 60 }, { 570, 60 } }));
    held.run ({ on (710, 65), off (720, 65) }, 1000);                // otra tecla: empieza otro
    CHECK (held.starts().back() == (std::pair<int, int> { 960, 65 }));
    held.s.latch = false;
    held.run ({}, 1500);
    CHECK (held.silent() && ! held.fx.busy());

    Bench pedal;
    pedal.s.arpOn = true;
    pedal.s.rate = 3;
    pedal.run ({ on (0, 60), { 10, 0xb0, 64, 127, 0 }, off (20, 60), { 620, 0xb0, 64, 0, 0 } }, 1000);
    CHECK (pedal.starts().size() == 3 && pedal.silent());
    CHECK (std::none_of (pedal.out.begin(), pedal.out.end(), [] (const auto& e) { return e.status == 0xb0; }));

    // Vuelta atrás (bucle): sigue al paso
    Bench loop;
    loop.s.arpOn = true;
    loop.s.rate = 3;
    loop.run ({ on (0, 60) }, 600);
    loop.origin = 0;
    loop.out.clear();
    loop.run ({}, 600);
    CHECK ((loop.starts() == Starts { { 0, 60 }, { 250, 60 }, { 500, 60 } }));
}

TEST_CASE ("Efectos MIDI: al azar durante un rato no queda ninguna nota colgada")
{
    std::mt19937 rng (4);
    for (int round = 0; round < 40; ++round)
    {
        Bench b;
        std::map<int, bool> down;
        for (int k = 0; k < 60; ++k)
        {
            b.s.scaleOn = rng() % 2 != 0;
            b.s.chordOn = rng() % 2 != 0;
            b.s.arpOn = rng() % 3 != 0;
            b.s.latch = rng() % 4 == 0;
            b.s.scale = static_cast<int> (rng() % 7);
            b.s.key = static_cast<int> (rng() % 12);
            b.s.chord = static_cast<ChordShape> (rng() % numChordShapes);
            b.s.pattern = static_cast<ArpPattern> (rng() % numArpPatterns);
            b.s.rate = static_cast<int> (rng() % numArpRates);
            b.s.octaves = 1 + static_cast<int> (rng() % 4);
            b.s.gate = 0.05 + 0.95 * static_cast<double> (rng() % 100) / 99.0;
            b.s.strumMs = static_cast<double> (rng() % 120);
            b.s.bass = rng() % 2 != 0;
            b.playing = rng() % 4 != 0;
            std::vector<EffectMidi> in;
            for (int i = 0; i < static_cast<int> (rng() % 6); ++i)
            {
                const int p = 40 + static_cast<int> (rng() % 40);
                in.push_back (down[p] ? off (b.origin + 15 * i, p) : on (b.origin + 15 * i, p));
                down[p] = ! down[p];
            }
            b.run (in, b.origin + 300);
        }
        std::vector<EffectMidi> in;
        for (const auto& [p, d] : down)
            if (d)
                in.push_back (off (b.origin, p));
        b.s.latch = false;
        b.run (in, b.origin + 3000);
        CHECK (b.silent());
        CHECK (b.balanced);
        CHECK (b.ordered);
        CHECK (! b.fx.busy());
    }
}

TEST_CASE ("Efectos MIDI: escribir en la toma da las mismas notas que se oyen")
{
    MidiSequence seq;
    seq.notes = { { 0.0, 1.0, 60, 90 }, { 1.0, 1.0, 65, 70 } };
    seq.length = 2.0;
    MidiEffectSettings s;
    s.chordOn = s.arpOn = true;
    s.rate = 3;
    const TempoMap tempo (120.0, 4);
    const auto out = renderMidiEffects (seq, s, tempo, 4.0);
    REQUIRE (out.notes.size() == 8);
    const int pitches[] { 60, 64, 67, 60, 65, 69, 72, 65 };
    for (size_t i = 0; i < 8; ++i)
    {
        CHECK (out.notes[i].pitch == pitches[i]);
        CHECK (std::abs (out.notes[i].start - 0.25 * static_cast<double> (i)) < 0.001);
        CHECK (std::abs (out.notes[i].length - 0.2) < 0.001);
        CHECK (out.notes[i].velocity == (i < 4 ? 90 : 70));
    }
    CHECK (std::abs (out.length - 2.0) < 1.0e-9);

    seq.notes = { { 0.5, 1.0, 61, 90, { { 0.0, 0.0 }, { 0.5, 2.0 } } } };
    s = {};
    s.scaleOn = true;
    const auto bent = renderMidiEffects (seq, s, tempo, 0.0);
    REQUIRE (bent.notes.size() == 1);
    CHECK (bent.notes[0].pitch == 60 && bent.notes[0].bend.size() == 2);
}
