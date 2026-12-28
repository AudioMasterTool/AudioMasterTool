#include "TestFramework.h"
#include "midi/MidiCapture.h"

using namespace amt;
using Event = midi::MidiCapture::Event;

namespace
{
    Event on (std::int64_t time, int pitch, std::int64_t song = -1, int session = 0, int pass = 0)
    {
        return { time, song, static_cast<std::uint16_t> (session), static_cast<std::uint16_t> (pass), 0x90, static_cast<std::uint8_t> (pitch), 100 };
    }
    Event off (std::int64_t time, int pitch, std::int64_t song = -1, int session = 0, int pass = 0)
    {
        return { time, song, static_cast<std::uint16_t> (session), static_cast<std::uint16_t> (pass), 0x80, static_cast<std::uint8_t> (pitch), 0 };
    }
    constexpr std::int64_t gap = 1000;
}

TEST_CASE ("Captura MIDI: guarda notas y pedal, no el resto, y se olvida al capturar")
{
    midi::MidiCapture c;
    CHECK (! c.hasNotes());
    c.push (on (10, 60, 500, 3, 2));
    c.push ({ 11, -1, 0, 0, 0xe0, 1, 2 });          // rueda de tono
    c.push ({ 12, -1, 0, 0, 0xb0, 1, 90 });         // modulación
    c.push ({ 13, -1, 0, 0, 0xb0, 64, 127 });       // pedal
    c.push (off (20, 60));
    const auto events = c.pending();
    REQUIRE (events.size() == 3);
    CHECK (events[0].time == 10 && events[0].song == 500 && events[0].session == 3 && events[0].pass == 2 && events[0].data1 == 60 && events[0].data2 == 100);
    CHECK (events[1].data1 == 64);
    CHECK (events[2].song == -1);
    CHECK (c.hasNotes());
    c.discard();
    CHECK (! c.hasNotes());
    CHECK (c.pending().empty());
}

TEST_CASE ("Captura MIDI: al llenarse se queda con lo último")
{
    midi::MidiCapture c;
    const auto total = static_cast<std::int64_t> (midi::MidiCapture::capacity) + 100;
    for (std::int64_t i = 0; i < total; ++i)
        c.push (on (i, 60));
    const auto events = c.pending();
    REQUIRE (events.size() == midi::MidiCapture::capacity);
    CHECK (events.front().time == 100);
    CHECK (events.back().time == total - 1);
}

TEST_CASE ("Captura MIDI: parado, desde la última pausa larga")
{
    const auto phrases = midi::lastPerformance ({ on (0, 40), off (50, 40), on (5000, 60), off (5400, 60), on (5500, 62), off (7500, 62), on (7600, 64), off (7700, 64) }, gap, 0);
    REQUIRE (phrases.size() == 1);
    const auto& p = phrases[0];
    CHECK (! p.onSong);
    REQUIRE (p.messages.size() == 6);            // la nota de 2000 no corta la frase: había una tecla pisada
    CHECK (p.messages.front().position == 0);
    CHECK (p.end == 2700);
}

TEST_CASE ("Captura MIDI: con la canción sonando, en su sitio y una frase por vuelta del bucle")
{
    const auto phrases = midi::lastPerformance ({ on (0, 40, 100, 1), off (10, 40, 110, 1),           // otra reproducción
                                                  on (1000, 60, 2000, 2, 0), off (1100, 60, 2100, 2, 0), on (1400, 62, 2400, 2, 0),
                                                  off (1600, 62, 1100, 2, 1), on (1700, 64, 1200, 2, 1),
                                                  off (1900, 64, -1, 3) }, gap, 2500);
    REQUIRE (phrases.size() == 2);
    CHECK (phrases[0].onSong && phrases[1].onSong);
    CHECK (phrases[0].messages.front().position == 2000);
    CHECK (phrases[0].end == 2500);              // la nota pisada dura hasta la vuelta
    CHECK (phrases[1].messages.back().position == 1400);     // soltada después de parar: 200 muestras más tarde
    CHECK (phrases[1].end == 1400);
}

TEST_CASE ("Captura MIDI: soltar una tecla o el pedal no es tocar")
{
    CHECK (midi::lastPerformance ({}, gap, 0).empty());
    CHECK (midi::lastPerformance ({ off (0, 60), { 5, -1, 0, 0, 0xb0, 64, 0 } }, gap, 0).empty());
    // Se tocó sonando y se paró: cuenta lo que se tocó sonando
    const auto phrases = midi::lastPerformance ({ on (0, 60, 300, 1), off (50, 60, 350, 1), { 5000, -1, 2, 0, 0xb0, 64, 0 } }, gap, 0);
    REQUIRE (phrases.size() == 1);
    CHECK (phrases[0].onSong && phrases[0].messages.front().position == 300);
}
