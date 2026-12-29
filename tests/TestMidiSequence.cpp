#include "TestFramework.h"
#include "studio/MidiSequence.h"

#include <cmath>

using namespace amt::studio;

TEST_CASE ("MIDI del estudio: notas a partir de lo grabado")
{
    std::vector<TimedMidiMessage> m {
        { 0.10, 0x90, 60, 100 }, { 0.50, 0x80, 60, 0 },
        { 0.60, 0x91, 64, 80 },  { 0.90, 0x91, 64, 0 },          // apagado con velocidad 0
        { 1.00, 0xb0, 64, 127 }, { 1.10, 0x90, 67, 90 }, { 1.20, 0x80, 67, 0 },   // con pedal
        { 1.50, 0xb0, 64, 0 },
        { 1.60, 0x90, 72, 70 },                                  // sigue pulsada al final
    };
    const auto s = sequenceFromMessages (m, 2.0);
    CHECK (s.notes.size() == 4);
    CHECK (s.notes[0].pitch == 60 && std::abs (s.notes[0].start - 0.1) < 1e-9 && std::abs (s.notes[0].length - 0.4) < 1e-9);
    CHECK (s.notes[1].pitch == 64 && s.notes[1].velocity == 80 && std::abs (s.notes[1].length - 0.3) < 1e-9);
    CHECK (s.notes[2].pitch == 67 && std::abs (s.notes[2].length - 0.4) < 1e-9);     // hasta soltar el pedal
    CHECK (s.notes[3].pitch == 72 && std::abs (s.notes[3].start + s.notes[3].length - 2.0) < 1e-9);
    CHECK (std::abs (s.length - 2.0) < 1e-9);
}

TEST_CASE ("MIDI del estudio: cuantizar, transponer y fuerza")
{
    MidiSequence s;
    s.notes = { { 0.02, 0.21, 60, 100 }, { 0.27, 0.1, 62, 50 }, { 0.49, 0.3, 64, 120 } };
    s.normalise();
    auto q = s;
    quantize (q, {}, 0.25, 0.0, 1.0, false);
    CHECK (std::abs (q.notes[0].start - 0.0) < 1e-9 && std::abs (q.notes[1].start - 0.25) < 1e-9 && std::abs (q.notes[2].start - 0.5) < 1e-9);
    CHECK (std::abs (q.notes[0].length - 0.23) < 1e-9);   // sin cuantizar finales, el final no se mueve
    auto h = s;
    quantize (h, { 0 }, 0.25, 0.0, 0.5, true);
    CHECK (std::abs (h.notes[0].start - 0.01) < 1e-9);      // solo la mitad del camino y solo la elegida
    CHECK (std::abs (h.notes[1].start - 0.27) < 1e-9);
    auto t = s;
    transpose (t, { 1, 2 }, 12);
    CHECK (t.notes[0].pitch == 60 && t.notes[1].pitch == 74 && t.notes[2].pitch == 76);
    transpose (t, {}, 100);
    CHECK (t.notes[2].pitch == 127);
    auto v = s;
    changeVelocity (v, {}, 1.5, 0);
    CHECK (v.notes[0].velocity == 127 && v.notes[1].velocity == 75);
    // Notas repetidas tras cuantizar se juntan
    MidiSequence d;
    d.notes = { { 0.01, 0.1, 60, 90 }, { 0.02, 0.2, 60, 100 } };
    quantize (d, {}, 0.25, 0.0, 1.0, false);
    CHECK (d.notes.size() == 1 && d.notes[0].velocity == 100);
}

TEST_CASE ("MIDI del estudio: eventos de un trozo")
{
    MidiSequence s;
    s.notes = { { 0.0, 0.5, 60, 100 }, { 0.5, 1.0, 62, 100 }, { 1.2, 0.2, 64, 100 } };
    s.normalise();
    std::vector<ScheduledMidi> ev;
    // Trozo que empieza en 1000 muestras, lee desde 0,25 s y dura 1 s (sr 1000)
    appendSegmentEvents (ev, s, 1000.0, 1000, 250, 1000, 2, 0.5f);
    sortScheduled (ev);
    CHECK (ev.size() == 4);       // la primera nota empieza antes del trozo: no suena
    CHECK (ev[0].position == 1250 && ev[0].status == 0x92 && ev[0].data1 == 62 && ev[0].data2 == 50);
    CHECK (ev[1].position == 1950 && ev[1].data1 == 64);
    CHECK (ev[2].position == 2000 && (ev[2].status & 0xf0) == 0x80);   // 62 cortada en el final del trozo
    CHECK (ev[3].position == 2000 && ev[3].data1 == 64);
}

TEST_CASE ("MIDI del estudio: archivo .mid de ida y vuelta")
{
    MidiSequence s;
    s.notes = { { 0.0, 0.5, 36, 100 }, { 0.75, 0.125, 38, 64 }, { 1.0, 1.5, 42, 1 } };
    s.length = 4.0;
    s.normalise();
    const auto bytes = writeSequenceMidi (s, 93.0, 3, 9);
    MidiSequence back;
    std::string error;
    bool drums = false;
    CHECK (readSequenceMidi (bytes.data(), bytes.size(), back, error, &drums));
    CHECK (drums);
    CHECK (back.notes.size() == 3);
    double maxErr = 0.0;
    for (size_t i = 0; i < back.notes.size() && i < 3; ++i)
    {
        maxErr = std::max ({ maxErr, std::abs (back.notes[i].start - s.notes[i].start), std::abs (back.notes[i].length - s.notes[i].length) });
        CHECK (back.notes[i].pitch == s.notes[i].pitch && back.notes[i].velocity == s.notes[i].velocity);
    }
    CHECK (maxErr < 0.001);
    CHECK (std::abs (back.length - 4.0) < 0.001);
    CHECK (! readSequenceMidi (bytes.data(), 10, back, error));
    std::vector<std::uint8_t> garbage (100, 0x42);
    CHECK (! readSequenceMidi (garbage.data(), garbage.size(), back, error));
}

TEST_CASE ("MIDI del estudio: inflexiones y controladores van y vuelven del .mid")
{
    MidiSequence s;
    MidiNote slide { 0.5, 1.0, 47, 100, { { 0.25, 0.0 }, { 0.75, -7.0 } } };
    s.notes = { slide, { 0.5, 1.0, 59, 90 } };           // a la vez otra que no se mueve
    s.controls = { { 0.0, 11, 40.0, true }, { 1.0, 11, 127.0, false }, { 0.2, 64, 127.0, false } };
    s.length = 2.0;
    s.normalise();
    CHECK_NEAR (bendAt (s.notes[0].bend, 0.5), -3.5, 1e-9);
    CHECK_NEAR (bendAt (s.notes[0].bend, 5.0), -7.0, 1e-9);

    const auto bytes = writeSequenceMidi (s, 100.0, 4, 0);
    MidiSequence back;
    std::string error;
    CHECK (readSequenceMidi (bytes.data(), bytes.size(), back, error));
    CHECK (back.notes.size() == 2);
    for (const auto& n : back.notes)
    {
        const bool moves = n.pitch == 47;
        for (const double at : { 0.1, 0.5, 0.9 })
            CHECK_NEAR (bendAt (n.bend, at), moves ? bendAt (slide.bend, at) : 0.0, 0.1);
    }
    double half = 0.0;
    bool pedal = false;
    for (const auto& c : back.controls)
    {
        if (c.number == 11 && c.seconds <= 0.5) half = c.value;
        pedal = pedal || (c.number == 64 && c.value > 126.0 && std::abs (c.seconds - 0.2) < 0.01);
    }
    CHECK (half > 30.0);
    CHECK (pedal);
}

TEST_CASE ("MIDI del estudio: un trozo que empieza a media nota lleva los controladores de su sitio")
{
    MidiSequence s;
    s.notes = { { 0.0, 1.0, 60, 100, { { 0.0, 0.0 }, { 1.0, 2.0 } } } };
    s.controls = { { 0.0, 11, 0.0, true }, { 1.0, 11, 100.0, false } };
    s.length = 1.0;
    s.normalise();
    std::vector<ScheduledMidi> events;
    appendSegmentEvents (events, s, 1000.0, 0, 0, 1000, 0);
    sortScheduled (events);
    int bends = 0, last = 0, controls = 0;
    std::int64_t previous = -1;
    for (const auto& e : events)
    {
        CHECK (e.position >= previous);
        previous = e.position;
        if (e.status == noteBendStatus) { ++bends; CHECK (e.cents >= last); last = e.cents; }
        if ((e.status & 0xf0) == 0xb0 && e.data1 == 11) ++controls;
    }
    CHECK (bends > 20);
    CHECK_NEAR (last, 200, 3);
    CHECK (controls > 20);
}

TEST_CASE ("MIDI: dibujar controladores e inflexiones a mano")
{
    std::vector<ControlPoint> c { { 0.0, 1, 10.0, false }, { 1.0, 11, 50.0, false }, { 2.0, 1, 30.0, true }, { 4.0, 1, 50.0, false } };
    CHECK_NEAR (controlAt (c, 1, 1.0), 10.0, 1e-9);
    CHECK_NEAR (controlAt (c, 1, 3.0), 40.0, 1e-9);
    CHECK_NEAR (controlAt (c, 1, 9.0), 50.0, 1e-9);
    CHECK_NEAR (controlAt (c, 11, 0.5), 127.0, 1e-9);       // antes de su primer punto, a tope
    auto curve = controlCurve (c, 1);
    REQUIRE (curve.size() == 3);
    // Un trazo de derecha a izquierda, en dos tramos: queda en recta y lo de después no cambia
    drawStroke (curve, { 3.0, 1, 100.0 }, { 2.5, 1, 80.0 });
    drawStroke (curve, { 2.5, 1, 80.0 }, { 1.0, 1, 20.0 });
    setControlCurve (c, 1, curve);
    CHECK (c.size() == 6);                                 // 0, 1 (el 11), 1, 2.5, 3 y 4
    CHECK_NEAR (controlAt (c, 1, 0.9), 10.0, 1e-9);
    CHECK_NEAR (controlAt (c, 1, 1.75), 50.0, 1e-9);
    CHECK_NEAR (controlAt (c, 1, 2.75), 90.0, 1e-9);
    CHECK_NEAR (controlAt (c, 1, 3.5), 100.0, 1e-9);
    CHECK_NEAR (controlAt (c, 1, 4.0), 50.0, 1e-9);
    CHECK_NEAR (controlAt (c, 11, 2.0), 50.0, 1e-9);

    std::vector<PitchPoint> bend;
    drawStroke (bend, { 0.2, 1.0 }, { 0.2, 1.0 });
    drawStroke (bend, { 0.2, 1.0 }, { 0.6, 2.0 });
    CHECK (bend.size() == 2);
    CHECK_NEAR (bendAt (bend, 0.4), 1.5, 1e-9);
    for (const auto shape : { BendShape::slideUp, BendShape::slideDown, BendShape::fall, BendShape::vibrato })
        for (const double length : { 0.02, 0.5, 3.0 })
        {
            MidiSequence seq;
            seq.notes = { { 0.0, length, 60, 100, bendShape (shape, length) } };
            const auto points = seq.notes[0].bend.size();
            seq.normalise();
            for (const auto& p : seq.notes[0].bend)
                CHECK (p.seconds <= length + 1e-9 && std::abs (p.semitones) <= 4.0);
            CHECK (seq.notes[0].bend.empty() || seq.notes[0].bend.size() == points);
        }
}

TEST_CASE ("MIDI: grabar guarda la rueda de tono en las notas y los controladores")
{
    const auto wheel = [] (double t, double semitones) -> TimedMidiMessage
    {
        const int v = std::min (16383, static_cast<int> (std::lround (8192.0 + semitones / 2.0 * 8192.0)));
        return { t, 0xe0, static_cast<std::uint8_t> (v & 0x7f), static_cast<std::uint8_t> (v >> 7) };
    };
    const auto s = sequenceFromMessages ({ { 0.0, 0x90, 60, 100 }, { 0.2, 0xb0, 1, 40 }, { 0.3, 0xb0, 1, 40 }, { 0.4, 0xb0, 1, 90 }, wheel (0.5, 1.0), wheel (0.51, 2.0), { 1.0, 0x80, 60, 0 },
                                           { 1.0, 0x90, 64, 100 }, { 1.2, 0xb0, 64, 127 }, { 1.2, 0xb0, 0, 3 }, wheel (1.5, 0.0), { 2.0, 0xb0, 64, 0 }, { 2.0, 0x80, 64, 0 }, { 2.5, 0x90, 67, 90 }, { 2.8, 0x80, 67, 0 } }, 3.0);
    REQUIRE (s.notes.size() == 3);
    CHECK_NEAR (bendAt (s.notes[0].bend, 0.4), 0.0, 0.01);          // quieta hasta que se mueve
    CHECK_NEAR (bendAt (s.notes[0].bend, 0.9), 2.0, 0.01);
    CHECK_NEAR (bendAt (s.notes[1].bend, 0.0), 2.0, 0.01);          // la siguiente nace con la rueda subida
    CHECK_NEAR (bendAt (s.notes[1].bend, 0.45), 2.0, 0.01);
    CHECK_NEAR (bendAt (s.notes[1].bend, 0.8), 0.0, 0.01);
    CHECK (s.notes[2].bend.empty());
    REQUIRE (s.controls.size() == 2);                              // sin repetidos, sin pedal ni banco
    CHECK (s.controls[0].number == 1 && s.controls[1].value > 89.0);
}
