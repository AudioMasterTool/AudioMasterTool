#include "TestFramework.h"
#include "dsp/LatencyProbe.h"

#include <random>
#include <vector>

using amt::dsp::LatencyProbe;

namespace
{
    /** Simula el equipo: lo que sale vuelve por la entrada 'channel' 'delay' muestras después, más flojo y con ruido. */
    LatencyProbe::Result simulate (int delay, int channel, float gain, float noise, int block = 256)
    {
        LatencyProbe probe;
        probe.start (48000.0);
        std::vector<float> line (static_cast<size_t> (delay + block), 0.0f);    // retardo
        std::mt19937 rng (3);
        std::normal_distribution<float> n (0.0f, noise);
        std::int64_t t = 0;
        std::vector<float> outL (static_cast<size_t> (block)), outR (static_cast<size_t> (block));
        std::vector<std::vector<float>> in (3, std::vector<float> (static_cast<size_t> (block)));
        std::vector<float> history;
        for (int guard = 0; ! probe.isFinished() && guard < 2000; ++guard)
        {
            for (int i = 0; i < block; ++i)
            {
                const auto past = t + i - delay;
                const float back = past >= 0 && past < static_cast<std::int64_t> (history.size()) ? history[static_cast<size_t> (past)] : 0.0f;
                for (int c = 0; c < 3; ++c)
                    in[static_cast<size_t> (c)][static_cast<size_t> (i)] = (c == channel ? back * gain : 0.0f) + n (rng);
            }
            std::fill (outL.begin(), outL.end(), 0.0f);
            std::fill (outR.begin(), outR.end(), 0.0f);
            const float* inputs[3] = { in[0].data(), in[1].data(), in[2].data() };
            float* outputs[2] = { outL.data(), outR.data() };
            probe.process (inputs, 3, outputs, 2, block);
            history.insert (history.end(), outL.begin(), outL.end());
            t += block;
        }
        return probe.analyse();
    }
}

TEST_CASE ("Latencia: encuentra el retardo de ida y vuelta exacto y la entrada del cable")
{
    const auto r = simulate (1234, 1, 0.5f, 0.001f);
    CHECK (r.ok);
    CHECK (r.latencySamples == 1234);
    CHECK (r.channel == 1);
}

TEST_CASE ("Latencia: también con el micrófono delante del altavoz (flojo y con ruido)")
{
    const auto r = simulate (5000, 0, 0.02f, 0.01f);
    CHECK (r.ok);
    CHECK (r.latencySamples == 5000);
}

TEST_CASE ("Latencia: si no vuelve nada, lo dice en vez de inventarse un número")
{
    const auto r = simulate (800, 2, 0.0f, 0.0001f);
    CHECK (! r.ok);
    CHECK (std::string (r.problem).size() > 0);
}
