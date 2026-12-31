#include "TestFramework.h"

#include "dsp/ClockBridge.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace amt;

namespace
{
    constexpr double rate = 48000.0;

    float sine (std::int64_t i) { return 0.5f * static_cast<float> (std::sin (2.0 * 3.14159265358979 * 440.0 * static_cast<double> (i) / rate)); }

    /** Captura en paquetes de 480 y lectura en bloques; 'drift': cuánto más deprisa va quien captura. */
    std::vector<float> run (dsp::ClockBridge& bridge, double seconds, int block, double drift)
    {
        std::vector<float> out, l (static_cast<size_t> (block)), r (static_cast<size_t> (block)), pl (480), pr (480);
        std::int64_t pushed = 0;
        const auto total = static_cast<std::int64_t> (seconds * rate);
        for (std::int64_t t = 0; t < total; t += block)
        {
            while (static_cast<double> (pushed + 480) <= static_cast<double> (t) * (1.0 + drift))
            {
                for (int i = 0; i < 480; ++i)
                {
                    pl[static_cast<size_t> (i)] = sine (pushed + i);
                    pr[static_cast<size_t> (i)] = -pl[static_cast<size_t> (i)];
                }
                bridge.push (pl.data(), pr.data(), 480);
                pushed += 480;
            }
            bridge.pull (l.data(), r.data(), block);
            out.insert (out.end(), l.begin(), l.end());
        }
        return out;
    }

    float worstStep (const std::vector<float>& x, size_t from)
    {
        float m = 0.0f;
        for (size_t i = std::max<size_t> (1, from); i < x.size(); ++i)
            m = std::max (m, std::abs (x[i] - x[i - 1]));
        return m;
    }
}

TEST_CASE ("Paso entre relojes: a la par, sale lo mismo que entra")
{
    for (const int block : { 64, 256, 1024, 2048 })
    {
        dsp::ClockBridge bridge;
        bridge.setTarget (960 + block);
        const auto out = run (bridge, 20.0, block, 0.0);
        const auto first = static_cast<size_t> (std::find_if (out.begin(), out.end(), [] (float v) { return std::abs (v) > 1.0e-6f; }) - out.begin());
        REQUIRE (first < out.size() / 4);
        // Se busca en qué muestra de la onda empezó, y desde ahí tiene que ser idéntica
        int shift = -1;
        for (int s = 0; s < 1200 && shift < 0; ++s)
            if (std::abs (sine (s) - out[first]) < 1.0e-7f && std::abs (sine (s + 1) - out[first + 1]) < 1.0e-7f)
                shift = s;
        REQUIRE (shift >= 0);
        float worst = 0.0f;
        for (size_t i = first; i < out.size(); ++i)
            worst = std::max (worst, std::abs (out[i] - sine (static_cast<std::int64_t> (i - first) % 1200 + shift)));
        CHECK (worst < 2.0e-5f);
    }
}

TEST_CASE ("Paso entre relojes: con los relojes a distinta velocidad no hay cortes ni saltos")
{
    const auto natural = static_cast<float> (2.0 * 3.14159265358979 * 440.0 / rate * 0.5) * 1.1f;
    for (const double drift : { 0.0005, -0.0005 })
    {
        dsp::ClockBridge bridge;
        bridge.setTarget (960 + 512);
        const auto out = run (bridge, 180.0, 512, drift);
        CHECK (worstStep (out, 24000) < natural);
        int silent = 0, longest = 0;
        for (size_t i = 24000; i < out.size(); ++i)
        {
            silent = std::abs (out[i]) < 1.0e-6f ? silent + 1 : 0;
            longest = std::max (longest, silent);
        }
        CHECK (longest < 4);
    }
}

TEST_CASE ("Paso entre relojes: sin nada que suene da silencio y vuelve solo")
{
    dsp::ClockBridge bridge;
    bridge.setTarget (1000);
    std::vector<float> l (512, 1.0f), r (512, 1.0f), in (4000, 0.25f);
    bridge.pull (l.data(), r.data(), 512);
    CHECK (std::all_of (l.begin(), l.end(), [] (float v) { return v == 0.0f; }));
    bridge.push (in.data(), in.data(), 4000);
    bridge.pull (l.data(), r.data(), 512);
    CHECK (l[100] == 0.25f && r[511] == 0.25f);
    for (int i = 0; i < 10; ++i)
        bridge.pull (l.data(), r.data(), 512);
    CHECK (l[0] == 0.0f);
    // Nadie lee durante mucho rato: ni se sale de la memoria ni se queda atascado
    for (int i = 0; i < 100; ++i)
        bridge.push (in.data(), in.data(), 4000);
    bridge.reset();
    bridge.pull (l.data(), r.data(), 512);
    CHECK (l[0] == 0.0f);
    bridge.push (in.data(), in.data(), 4000);
    bridge.pull (l.data(), r.data(), 512);
    CHECK (l[511] == 0.25f);
}
