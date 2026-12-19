#include "TestFramework.h"
#include "dsp/MetronomeEngine.h"

#include <random>
#include <vector>

using namespace amt::dsp;

namespace
{
    struct Rendered
    {
        std::vector<float> left;
        std::vector<int>   onsets; // índice de muestra donde empieza cada clic
    };

    /** Renderiza 'total' muestras con bloques de tamaño variable. */
    Rendered render (MetronomeEngine& engine, int total, bool randomBlocks)
    {
        Rendered out;
        out.left.assign (static_cast<size_t> (total), 0.0f);
        std::vector<float> right (static_cast<size_t> (total), 0.0f);

        std::minstd_rand rng (3);
        std::uniform_int_distribution<int> blockDist (1, 1024);

        int pos = 0;
        while (pos < total)
        {
            const int block = std::min (total - pos, randomBlocks ? blockDist (rng) : 512);
            float* chans[2] = { out.left.data() + pos, right.data() + pos };
            engine.process (chans, 2, block);
            pos += block;
        }

        // Un clic empieza donde hay señal tras al menos 50 muestras de silencio.
        int silentRun = 1000;
        for (int i = 0; i < total; ++i)
        {
            const bool sound = std::abs (out.left[static_cast<size_t> (i)]) > 0.0f;
            if (sound && silentRun >= 50)
                out.onsets.push_back (i);
            silentRun = sound ? 0 : silentRun + 1;
        }
        return out;
    }
}

TEST_CASE ("Metronomo: 120 BPM a 48 kHz cae exactamente en cada tiempo")
{
    MetronomeEngine m;
    m.prepare (48000.0);
    m.setTempo (120.0);
    m.start();

    const auto r = render (m, 48000 * 4, false);
    CHECK (r.onsets.size() == 8);
    for (size_t i = 0; i < r.onsets.size(); ++i)
        CHECK (r.onsets[i] == static_cast<int> (i) * 24000);
}

TEST_CASE ("Metronomo: tempo no entero sin deriva y bloques irregulares")
{
    MetronomeEngine m;
    m.prepare (48000.0);
    m.setTempo (113.0);
    m.start();

    const double interval = 60.0 / 113.0 * 48000.0;
    const auto r = render (m, static_cast<int> (interval * 60.5), true);
    CHECK (r.onsets.size() == 61);
    for (size_t i = 0; i < r.onsets.size(); ++i)
        CHECK_NEAR (r.onsets[i], static_cast<double> (i) * interval, 1.0);
}

TEST_CASE ("Metronomo: acento más fuerte y tiempos silenciados")
{
    MetronomeEngine m;
    m.prepare (44100.0);
    m.setTempo (60.0);
    m.setBeatsPerBar (3);
    m.setAccent (0, BeatAccent::Accent);
    m.setAccent (1, BeatAccent::Normal);
    m.setAccent (2, BeatAccent::Mute);
    m.start();

    const auto r = render (m, 44100 * 3, false);
    CHECK (r.onsets.size() == 2); // el tercer tiempo está en silencio

    auto peakAround = [&] (int start)
    {
        float p = 0.0f;
        for (int i = start; i < start + 2000; ++i)
            p = std::max (p, std::abs (r.left[static_cast<size_t> (i)]));
        return p;
    };
    CHECK (peakAround (0) > peakAround (44100));
}

TEST_CASE ("Metronomo: tresillos a 100 BPM")
{
    MetronomeEngine m;
    m.prepare (44100.0);
    m.setTempo (100.0);
    m.setSubdivision (3);
    m.start();

    const auto r = render (m, 26460 * 2, false); // dos tiempos
    CHECK (r.onsets.size() == 6);
    for (size_t i = 0; i < r.onsets.size(); ++i)
        CHECK (r.onsets[i] == static_cast<int> (i) * 8820);
}

TEST_CASE ("Metronomo: contador de tiempos y parada")
{
    MetronomeEngine m;
    m.prepare (48000.0);
    m.setTempo (120.0);
    m.setBeatsPerBar (4);
    CHECK (m.getCurrentBeat() == -1);

    m.start();
    render (m, 24000 * 5 + 10, false);
    CHECK (m.getBeatCounter() == 6);
    CHECK (m.getCurrentBeat() == 1);  // tiempos 0,1,2,3,0,1

    m.stop();
    render (m, 512, false);
    CHECK (m.getCurrentBeat() == -1);
}

TEST_CASE ("Metronomo: limites de parametros")
{
    MetronomeEngine m;
    m.setTempo (1000.0);
    CHECK_NEAR (m.getTempo(), MetronomeEngine::maxBpm, 1e-9);
    m.setTempo (1.0);
    CHECK_NEAR (m.getTempo(), MetronomeEngine::minBpm, 1e-9);
    m.setBeatsPerBar (40);
    CHECK (m.getBeatsPerBar() == MetronomeEngine::maxBeatsPerBar);
    m.setSubdivision (0);
    CHECK (m.getSubdivision() == 1);
    m.setVolume (2.0f);
    CHECK_NEAR (m.getVolume(), 1.0, 1e-9);
}

TEST_CASE ("Metronomo: nunca satura la salida")
{
    MetronomeEngine m;
    m.prepare (48000.0);
    m.setTempo (300.0);
    m.setSubdivision (4);
    m.setVolume (1.0f);
    for (int s = 0; s < static_cast<int> (ClickSound::count); ++s)
    {
        m.setSound (static_cast<ClickSound> (s));
        m.stop();
        render (m, 64, false);
        m.start();
        const auto r = render (m, 48000, true);
        float peak = 0.0f;
        for (float v : r.left)
            peak = std::max (peak, std::abs (v));
        CHECK (peak <= 1.0f);
        CHECK (peak > 0.1f);
    }
}
