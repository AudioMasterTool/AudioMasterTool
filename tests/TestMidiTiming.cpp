// El momento de cada mensaje MIDI: lo que llega de los teclados, la hora de los bloques y el reloj que se manda fuera.
#include "TestFramework.h"
#include "midi/BlockClock.h"
#include "midi/ClockOut.h"
#include "midi/MidiEventQueue.h"

#include <cmath>
#include <vector>

using namespace amt;

namespace
{
    constexpr double sr = 48000.0;

    midi::MidiEvent note (int pitch, double time)
    {
        midi::MidiEvent e;
        e.size = 3;
        e.data[0] = 0x90;
        e.data[1] = static_cast<std::uint8_t> (pitch);
        e.data[2] = 100;
        e.time = time;
        return e;
    }

    struct Sent { std::int64_t at; int status; int place; };

    /** Lo que manda el reloj de una canción que suena entre dos posiciones, en bloques. */
    struct Clock
    {
        midi::ClockOut out;
        std::vector<Sent> sent;
        std::int64_t time = 0;
        void run (const studio::TempoMap& map, bool playing, std::int64_t from, int total, bool wholeLoop = false, int block = 256)
        {
            for (int done = 0; done < total; done += block)
            {
                const int n = std::min (block, total - done);
                out.process (map, playing, playing ? from + done : from, n, sr, wholeLoop, [&] (int at, const std::uint8_t* d, int size)
                { sent.push_back ({ time + at, d[0], size > 2 ? d[1] | d[2] << 7 : -1 }); });
                time += n;
            }
        }
        int count (int status) const
        {
            int n = 0;
            for (const auto& s : sent)
                n += s.status == status ? 1 : 0;
            return n;
        }
        std::int64_t first (int status) const
        {
            for (const auto& s : sent)
                if (s.status == status)
                    return s.at;
            return -1;
        }
    };
}

TEST_CASE ("MIDI: cada nota cae en su muestra, un bloque después de tocarla")
{
    midi::MidiEventQueue q;
    constexpr int n = 480;              // 10 ms
    q.push (note (60, 1000.0));
    q.push (note (62, 1002.5));
    q.push (note (64, 1009.0));
    q.push (note (65, 1012.0));         // llega mientras se calcula: es del bloque siguiente
    std::vector<std::pair<int, int>> got;
    const auto take = [&] (const midi::MidiEvent& e, int sample) { got.push_back ({ e.data[1], sample }); };
    CHECK (q.popBlock (1010.0, n, sr, take) == 3);
    CHECK ((got == std::vector<std::pair<int, int>> { { 60, 0 }, { 62, 120 }, { 64, 432 } }));
    got.clear();
    CHECK (q.popBlock (1020.0, n, sr, take) == 1);
    CHECK ((got == std::vector<std::pair<int, int>> { { 65, 96 } }));
}

TEST_CASE ("MIDI: sin hora, atrasada o imposible, la nota no se pierde ni descoloca a las demás")
{
    midi::MidiEventQueue q;
    q.push (note (60, 0.0));            // teclado en pantalla
    q.push (note (61, 500.0));          // de hace medio segundo (el audio estaba parado)
    q.push (note (62, 1005.0));
    q.push (note (63, 0.0));
    q.push (note (64, 99999.0));
    std::vector<int> samples;
    CHECK (q.popBlock (1010.0, 480, sr, [&] (const midi::MidiEvent&, int s) { samples.push_back (s); }) == 5);
    CHECK ((samples == std::vector<int> { 0, 0, 240, 240, 479 }));
}

TEST_CASE ("MIDI: los bloques que llegan a tirones se colocan a su ritmo")
{
    midi::BlockClock clock;
    const int late[] { 0, 3, 1, 6, 0, 2, 5, 1 };        // ms de retraso
    double previous = 0.0, worst = 0.0;
    for (int i = 0; i < 400; ++i)
    {
        const double t = clock.next (1000.0 + i * 10.0 + late[i % 8], 480, sr);
        if (i > 200)
            worst = std::max (worst, std::abs (t - previous - 10.0));
        previous = t;
    }
    CHECK (worst < 0.25);
    CHECK_NEAR (clock.next (9000.0, 480, sr), 9000.0, 1.0e-9);        // un parón: vuelve a empezar
}

TEST_CASE ("Reloj MIDI: arranca con la canción y cuenta 24 por negra")
{
    const studio::TempoMap map (120.0, 4);
    Clock c;
    c.run (map, true, 0, 96000);                        // 2 s = 4 negras
    CHECK (c.count (midi::ClockOut::start) == 1 && c.count (midi::ClockOut::resume) == 0 && c.count (midi::ClockOut::pointer) == 0);
    CHECK (c.count (midi::ClockOut::tick) == 96);
    CHECK (c.sent[0].status == midi::ClockOut::start && c.sent[1].status == midi::ClockOut::tick && c.sent[1].at == 0);
    bool even = true;
    for (std::size_t i = 1; i < c.sent.size(); ++i)
        even = even && c.sent[i].at == static_cast<std::int64_t> (i - 1) * 1000;
    CHECK (even);
    c.run (map, false, 96000, 48000);
    CHECK (c.count (midi::ClockOut::stop) == 1 && c.first (midi::ClockOut::stop) == 96000);
    CHECK (std::abs (c.count (midi::ClockOut::tick) - 144) <= 1);        // parada, sigue marcando el tempo
}

TEST_CASE ("Reloj MIDI: desde en medio dice dónde está y espera a la semicorchea")
{
    const studio::TempoMap map (120.0, 4);
    Clock c;
    c.run (map, true, 49000, 48000);                    // la semicorchea 9 empieza en la muestra 54000
    CHECK (c.sent[0].status == midi::ClockOut::pointer && c.sent[0].place == 9 && c.sent[0].at == 0);
    CHECK (c.sent[1].status == midi::ClockOut::resume && c.sent[1].at == 5000);
    CHECK (c.sent[2].status == midi::ClockOut::tick && c.sent[2].at == 5000);
}

TEST_CASE ("Reloj MIDI: un bucle de compases enteros no para los equipos; un salto, sí")
{
    const studio::TempoMap map (120.0, 4);
    Clock c;
    c.run (map, true, 0, 96000);
    c.run (map, true, 0, 96000, true);
    CHECK (c.count (midi::ClockOut::stop) == 0 && c.count (midi::ClockOut::start) == 1);
    CHECK (c.count (midi::ClockOut::tick) == 192);
    c.run (map, true, 24000 * 8, 1000);
    CHECK (c.count (midi::ClockOut::stop) == 1 && c.count (midi::ClockOut::resume) == 1);
    CHECK (c.sent[c.sent.size() - 3].place == 32);
}

TEST_CASE ("Reloj MIDI: sigue los cambios de tempo y marca la cuenta previa")
{
    const studio::TempoMap map (120.0, 4, { { 2, 60.0, 4 } });
    Clock c;
    c.run (map, true, 0, 96000 + 192000);
    CHECK (c.count (midi::ClockOut::tick) == 192);
    CHECK (c.sent.back().at - c.sent[c.sent.size() - 2].at == 2000);

    Clock count;
    count.run (map, true, -96000, 97000);
    CHECK (count.first (midi::ClockOut::tick) == 0);
    CHECK (count.first (midi::ClockOut::start) == 96000);
}
