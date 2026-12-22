#include "TestFramework.h"
#include "dsp/fx/Utility.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using namespace amt::dsp::fx;

namespace
{
    constexpr double sr = 48000.0;

    std::vector<float> sine (double hz, float amplitude, int n = 24000)
    {
        std::vector<float> s (static_cast<size_t> (n));
        for (size_t i = 0; i < s.size(); ++i)
            s[i] = amplitude * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / sr));
        return s;
    }

    float peak (const std::vector<float>& s, size_t from = 12000)
    {
        float m = 0.0f;
        for (size_t i = from; i < s.size(); ++i)
            m = std::max (m, std::abs (s[i]));
        return m;
    }
}

TEST_CASE ("Utilidad: tal como viene no cambia ni una muestra")
{
    Utility fx;
    fx.prepare (sr, 512);
    auto l = sine (440.0, 0.7f), r = sine (1000.0, 0.3f);
    const auto l0 = l, r0 = r;
    fx.process (l.data(), r.data(), static_cast<int> (l.size()));
    CHECK (l == l0);
    CHECK (r == r0);
}

TEST_CASE ("Utilidad: ganancia, polaridad y lados")
{
    Utility fx;
    fx.setParam (Utility::gain, -6.0206f);
    fx.setParam (Utility::invertLeft, 1.0f);
    fx.setParam (Utility::swapSides, 1.0f);
    fx.prepare (sr, 512);
    auto l = sine (440.0, 0.8f), r = sine (1000.0, 0.4f);
    const auto l0 = l, r0 = r;
    fx.process (l.data(), r.data(), static_cast<int> (l.size()));
    float worst = 0.0f;
    for (size_t i = 0; i < l.size(); ++i)
        worst = std::max ({ worst, std::abs (l[i] - 0.5f * r0[i]), std::abs (r[i] + 0.5f * l0[i]) });
    CHECK (worst < 1.0e-4f);
}

TEST_CASE ("Utilidad: anchura y graves en mono")
{
    {
        Utility fx;
        fx.setParam (Utility::width, 0.0f);
        fx.prepare (sr, 512);
        auto l = sine (440.0, 0.8f);
        std::vector<float> r (l.size(), 0.0f);
        fx.process (l.data(), r.data(), static_cast<int> (l.size()));
        CHECK (std::abs (peak (l) - 0.4f) < 0.001f);
        CHECK (std::abs (peak (r) - 0.4f) < 0.001f);
    }
    for (const double hz : { 40.0, 2000.0 })
    {
        // Señal solo lateral: por debajo del corte desaparece, por encima se queda
        Utility fx;
        fx.setParam (Utility::monoBelow, 200.0f);
        fx.prepare (sr, 512);
        auto l = sine (hz, 0.5f), r = sine (hz, -0.5f);
        fx.process (l.data(), r.data(), static_cast<int> (l.size()));
        CHECK (hz < 200.0 ? peak (l) < 0.03f : std::abs (peak (l) - 0.5f) < 0.01f);
    }
}

TEST_CASE ("Utilidad: el retardo es exacto y moverlo sonando no chasquea")
{
    Utility fx;
    fx.setParam (Utility::delay, 10.0f);
    fx.prepare (sr, 512);
    std::vector<float> l (4800, 0.0f);
    l[100] = 1.0f;
    auto r = l;
    fx.process (l.data(), r.data(), static_cast<int> (l.size()));
    CHECK (l[580] == 1.0f && r[580] == 1.0f && l[100] == 0.0f);

    Utility moving;
    moving.prepare (sr, 512);
    auto s = sine (100.0, 0.5f);
    auto t = s;
    for (int k = 0; k < 10; ++k)
    {
        moving.setParam (Utility::delay, static_cast<float> (k * 7 % 30));
        moving.setParam (Utility::invertLeft, static_cast<float> (k / 5));
        moving.setParam (Utility::width, k < 7 ? 1.0f : 0.3f);
        moving.process (s.data() + k * 2400, t.data() + k * 2400, 2400);
    }
    float worst = 0.0f;
    for (size_t i = 1; i < s.size(); ++i)
        worst = std::max (worst, std::abs (s[i] - s[i - 1]));
    CHECK (worst < 0.02f);          // el seno, por sí solo, da pasos de 0,0065
}
