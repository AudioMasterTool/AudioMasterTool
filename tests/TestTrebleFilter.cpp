#include "TestFramework.h"
#include "dsp/fx/TrebleFilter.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using namespace amt::dsp::fx;

namespace
{
    using Values = TrebleFilter::Values;

    Values values (float slope, float freq, float peak = 0.0f, float shelfHz = 8000.0f, float shelfDb = 0.0f)
    {
        return { slope, freq, peak, shelfHz, shelfDb, 0.0f };
    }

    void setAll (Effect& fx, const Values& v)
    {
        for (int i = 0; i < TrebleFilter::numParameters; ++i)
            fx.setParam (i, v[static_cast<size_t> (i)]);
    }

    std::vector<float> sine (double sr, double hz, double seconds, float amplitude)
    {
        std::vector<float> s (static_cast<size_t> (seconds * sr));
        for (size_t i = 0; i < s.size(); ++i)
            s[i] = amplitude * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / sr));
        return s;
    }

    void run (Effect& fx, std::vector<float>& s, size_t from, size_t to)
    {
        for (size_t i = from; i < to; i += 256)
            fx.process (s.data() + i, s.data() + i, static_cast<int> (std::min<size_t> (256, to - i)));
    }
}

TEST_CASE ("Filtro de agudos: el orden de los mandos coincide con el catálogo")
{
    TrebleFilter fx;
    CHECK (fx.numParams() == TrebleFilter::numParameters);
    CHECK (fx.paramIndex ("cutSlope") == TrebleFilter::cutSlope);
    CHECK (fx.paramIndex ("cutFreq") == TrebleFilter::cutFreq);
    CHECK (fx.paramIndex ("cutPeak") == TrebleFilter::cutPeak);
    CHECK (fx.paramIndex ("shelfFreq") == TrebleFilter::shelfFreq);
    CHECK (fx.paramIndex ("shelfGain") == TrebleFilter::shelfGain);
    CHECK (fx.paramIndex ("listen") == TrebleFilter::listen);
}

TEST_CASE ("Filtro de agudos: cada pendiente es la de su Butterworth")
{
    const std::pair<float, int> orders[] = { { 1.0f, 1 }, { 2.0f, 2 }, { 3.0f, 3 }, { 4.0f, 4 }, { 5.0f, 6 }, { 6.0f, 8 } };
    for (const double sr : { 44100.0, 48000.0, 96000.0 })
        for (const auto& [choice, order] : orders)
        {
            const auto v = values (choice, 4000.0f);
            CHECK_NEAR (TrebleFilter::responseDb (v, sr, 4000.0), -3.01, 0.1);
            CHECK_NEAR (TrebleFilter::responseDb (v, sr, 20.0), 0.0, 0.01);
            for (const double hz : { 1000.0, 2000.0, 6000.0, 8000.0 })
            {
                const double analog = -10.0 * std::log10 (1.0 + std::pow (hz / 4000.0, 2.0 * order));
                CHECK_NEAR (TrebleFilter::responseDb (v, sr, hz), analog, 0.6);
            }
        }
}

TEST_CASE ("Filtro de agudos: realce, brillo y apagado")
{
    CHECK_NEAR (TrebleFilter::responseDb (values (4.0f, 5000.0f, 6.0f), 48000.0, 5000.0), 2.99, 0.1);
    CHECK_NEAR (TrebleFilter::responseDb (values (0.0f, 5000.0f), 48000.0, 15000.0), 0.0, 1e-9);
    const auto bright = values (0.0f, 16000.0f, 0.0f, 6000.0f, 0.5f);         // medio dB
    CHECK_NEAR (TrebleFilter::responseDb (bright, 48000.0, 20000.0), 0.5, 0.05);
    CHECK_NEAR (TrebleFilter::responseDb (bright, 48000.0, 6000.0), 0.25, 0.02);
    CHECK_NEAR (TrebleFilter::responseDb (bright, 48000.0, 200.0), 0.0, 0.01);
}

TEST_CASE ("Filtro de agudos: lo que suena coincide con la curva")
{
    const double sr = 44100.0;
    const auto v = values (3.0f, 9000.0f, 2.0f, 5000.0f, -4.0f);
    for (const double hz : { 500.0, 5000.0, 9000.0, 14000.0 })
    {
        TrebleFilter fx;
        setAll (fx, v);
        fx.prepare (sr, 256);
        auto s = sine (sr, hz, 0.5, 0.25f);
        run (fx, s, 0, s.size());
        double power = 0.0;
        for (size_t i = s.size() / 2; i < s.size(); ++i)
            power += static_cast<double> (s[i]) * s[i];
        const double level = 10.0 * std::log10 (power / static_cast<double> (s.size() - s.size() / 2) / (0.25 * 0.25 / 2.0));
        CHECK_NEAR (level, TrebleFilter::responseDb (v, sr, hz), 0.05);
    }
}

TEST_CASE ("Filtro de agudos: oír lo quitado más lo filtrado da el original")
{
    const double sr = 48000.0;
    const auto v = values (4.0f, 3000.0f, 0.0f, 6000.0f, -3.0f);
    const auto original = sine (sr, 3500.0, 0.3, 0.5f);
    TrebleFilter filtered, removed;
    setAll (filtered, v);
    setAll (removed, v);
    removed.setParam (TrebleFilter::listen, 1.0f);
    filtered.prepare (sr, 256);
    removed.prepare (sr, 256);
    auto a = original, b = original;
    run (filtered, a, 0, a.size());
    run (removed, b, 0, b.size());
    float worst = 0.0f;
    for (size_t i = 0; i < a.size(); ++i)
        worst = std::max (worst, std::abs (a[i] + b[i] - original[i]));
    CHECK (worst < 1.0e-6f);
}

TEST_CASE ("Filtro de agudos: mover los mandos sonando no chasquea")
{
    const double sr = 48000.0;
    // Un tono grave no debería notar nada: cualquier salto se ve en la diferencia entre muestras
    auto s = sine (sr, 100.0, 1.2, 0.5f);
    TrebleFilter fx;
    setAll (fx, values (2.0f, 12000.0f));
    fx.prepare (sr, 256);
    const size_t step = s.size() / 6;
    const Values changes[] = { values (2.0f, 12000.0f), values (6.0f, 12000.0f), values (6.0f, 1500.0f), values (1.0f, 1500.0f),
                               values (0.0f, 1500.0f), values (4.0f, 20000.0f, 6.0f, 2000.0f, 6.0f) };
    for (size_t k = 0; k < 6; ++k)
    {
        setAll (fx, changes[k]);
        run (fx, s, k * step, (k + 1) * step);
    }
    const float natural = static_cast<float> (2.0 * std::numbers::pi * 100.0 / sr * 0.5);
    float worst = 0.0f;
    for (size_t i = 1; i < 6 * step; ++i)
        worst = std::max (worst, std::abs (s[i] - s[i - 1]));
    CHECK (worst < natural * 1.3f);
}
