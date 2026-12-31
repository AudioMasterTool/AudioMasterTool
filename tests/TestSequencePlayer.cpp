#include "TestFramework.h"
#include "core/SequencePlayer.h"

#include <cmath>
#include <vector>

using namespace amt;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 512;

    /** Un acorde por compás de un segundo: el primero y el segundo comparten el Do. */
    studio::MidiSequence twoChords()
    {
        studio::MidiSequence s;
        s.notes = { { 0.0, 1.0, 60, 100 }, { 0.0, 1.0, 64, 100 }, { 1.0, 1.0, 60, 100 }, { 1.0, 1.0, 65, 100 } };
        s.length = 2.0;
        return s;
    }

    /** El pico de lo que suena durante ese tiempo. */
    float run (SequencePlayer& p, double seconds)
    {
        std::vector<float> l (block), r (block);
        float peak = 0.0f;
        for (int done = 0; done < static_cast<int> (seconds * rate); done += block)
        {
            p.process (l.data(), r.data(), block);
            for (const float v : l)
                peak = std::max (peak, std::abs (v));
        }
        return peak;
    }
}

TEST_CASE ("Reproductor de notas: empezar a la mitad suena enseguida y sigue el bucle")
{
    SequencePlayer p;
    p.prepare (rate, block);
    p.play (twoChords(), true, 0, 0.5);
    CHECK (std::abs (p.getPosition() - 0.5) < 1.0e-9);
    CHECK (run (p, 0.2) > 0.01f);                       // las notas que ya habían empezado
    CHECK (std::abs (p.getPosition() - 0.7) < 0.03);
    run (p, 1.5);
    CHECK (p.isPlaying());
    CHECK (std::abs (p.getPosition() - 0.2) < 0.03);    // ha dado la vuelta
}

TEST_CASE ("Reproductor de notas: cambiar lo que suena sobre la marcha no lo corta ni lo deja colgado")
{
    SequencePlayer p;
    p.prepare (rate, block);
    p.play (twoChords(), true);
    CHECK (run (p, 0.4) > 0.01f);
    p.play (twoChords(), true, 0, p.getPosition());
    CHECK (run (p, 0.05) > 0.01f);
    // Fuera de lo que dura: desde el principio
    p.play (twoChords(), false, 0, 9.0);
    CHECK (std::abs (p.getPosition()) < 1.0e-9);
    run (p, 2.5);
    CHECK (! p.isPlaying());
    run (p, 6.0);
    CHECK (run (p, 0.5) < 0.001f);                      // todas las notas se han soltado
}
