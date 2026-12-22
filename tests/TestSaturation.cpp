#include "TestFramework.h"
#include "dsp/fx/Clipper.h"
#include "dsp/fx/ParametricEq.h"
#include "dsp/fx/Saturation.h"
#include "dsp/fx/Utility.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <memory>
#include <random>
#include <tuple>
#include <vector>

using namespace amt::dsp::fx;

namespace
{
    constexpr double sr = 48000.0;
    using Signal = std::vector<float>;

    Signal sine (double hz, double amplitude, int n = 96000, double rate = sr)
    {
        Signal s (static_cast<size_t> (n));
        for (size_t i = 0; i < s.size(); ++i)
            s[i] = static_cast<float> (amplitude * std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (i) / rate));
        return s;
    }

    Signal noise (unsigned seed, float amplitude, int n = 48000)
    {
        std::mt19937 rng (seed);
        std::uniform_real_distribution<float> dist (-amplitude, amplitude);
        Signal s (static_cast<size_t> (n));
        for (auto& x : s)
            x = dist (rng);
        return s;
    }

    void run (Effect& fx, Signal& l, Signal& r, int block = 480)
    {
        for (int i = 0; i < static_cast<int> (l.size()); i += block)
            fx.process (l.data() + i, r.data() + i, std::min (block, static_cast<int> (l.size()) - i));
    }

    /** Nivel (dB) de una frecuencia en el último segundo de la señal (un número entero de ciclos). */
    double levelAt (const Signal& s, double hz, double rate = sr)
    {
        const auto n = static_cast<size_t> (rate);
        const size_t from = s.size() - n;
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < n; ++i)
        {
            const double a = 2.0 * std::numbers::pi * hz * static_cast<double> (i) / rate;
            const double w = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i) / static_cast<double> (n));
            re += s[from + i] * std::cos (a) * w;
            im += s[from + i] * std::sin (a) * w;
        }
        return 20.0 * std::log10 (std::max (1.0e-12, 4.0 * std::hypot (re, im) / static_cast<double> (n)));
    }
}

TEST_CASE ("EQ paramétrico: paso altos de 24 dB/oct en 100 Hz, medido con tonos")
{
    for (const auto& [hz, expected, tolerance] : { std::tuple { 50.0, -24.0, 0.5 }, std::tuple { 1000.0, 0.0, 0.2 } })
    {
        ParametricEq eq;
        eq.setParam (ParametricEq::hpSlope, 2.0f);
        eq.setParam (ParametricEq::hpFreq, 100.0f);
        eq.prepare (sr, 480);
        auto l = sine (hz, 0.5), r = l;
        const double before = levelAt (l, hz);
        run (eq, l, r);
        CHECK_NEAR (levelAt (l, hz) - before, expected, tolerance);
    }
}

TEST_CASE ("EQ paramétrico: con todo a cero sale lo que entra, y la cuarta campana actúa")
{
    ParametricEq flat;
    flat.prepare (sr, 480);
    auto l = noise (1, 0.8f), r = noise (2, 0.8f);
    const auto l0 = l, r0 = r;
    run (flat, l, r);
    CHECK (l == l0);
    CHECK (r == r0);

    ParametricEq eq;
    eq.setParam (ParametricEq::b4Freq, 6000.0f);
    eq.setParam (ParametricEq::b4Gain, -9.0f);
    eq.setParam (ParametricEq::b4Q, 2.0f);
    eq.prepare (sr, 480);
    auto s = sine (6000.0, 0.4), t = s;
    const double before = levelAt (s, 6000.0);
    run (eq, s, t);
    CHECK_NEAR (levelAt (s, 6000.0) - before, -9.0, 0.1);
}

TEST_CASE ("Saturación: con cantidad 0 sale exactamente lo que entra, retrasado su latencia")
{
    for (const float type : { 0.0f, 1.0f, 2.0f })
    {
        Saturation fx;
        fx.setParam (Saturation::amount, 0.0f);
        fx.setParam (Saturation::character, type);
        fx.setParam (Saturation::keepBelow, 120.0f);
        fx.prepare (sr, 480);
        auto l = noise (3, 0.9f), r = noise (4, 0.9f);
        const auto l0 = l, r0 = r;
        run (fx, l, r, 333);
        const auto d = static_cast<size_t> (fx.latencySamples());
        CHECK (d == 48);
        CHECK (std::equal (l.begin() + static_cast<std::ptrdiff_t> (d), l.end(), l0.begin()));
        CHECK (std::equal (r.begin() + static_cast<std::ptrdiff_t> (d), r.end(), r0.begin()));
    }
}

TEST_CASE ("Saturación: conserva los graves y añade armónicos")
{
    for (const float type : { 0.0f, 1.0f, 2.0f })
        for (const double amplitude : { 0.1, 0.25, 0.5, 0.9 })
        {
            Saturation fx;
            fx.setParam (Saturation::amount, 0.5f);
            fx.setParam (Saturation::character, type);
            fx.prepare (sr, 480);
            auto l = sine (63.0, amplitude), r = l;
            const double before = levelAt (l, 63.0);
            run (fx, l, r);
            CHECK (std::abs (levelAt (l, 63.0) - before) < 1.0);
            if (amplitude >= 0.25)
                CHECK (std::max (levelAt (l, 126.0), levelAt (l, 189.0)) - before > -45.0);
            CHECK (l == r);
        }
    // La válvula da armónicos pares; la cinta, no
    double second[2] {};
    for (const int type : { 0, 1 })
    {
        Saturation fx;
        fx.setParam (Saturation::amount, 0.5f);
        fx.setParam (Saturation::character, static_cast<float> (type));
        fx.prepare (sr, 480);
        auto l = sine (200.0, 0.5), r = l;
        run (fx, l, r);
        second[type] = levelAt (l, 400.0);
    }
    CHECK (second[0] < -90.0);
    CHECK (second[1] > -40.0);
}

TEST_CASE ("Saturación: lo que queda por debajo de «Respetar hasta» casi no se toca, y los agudos no se pierden")
{
    double harmonics[2] {};
    for (const int k : { 0, 1 })
    {
        Saturation fx;
        fx.setParam (Saturation::amount, 0.7f);
        fx.setParam (Saturation::keepBelow, k == 0 ? 20.0f : 250.0f);
        fx.prepare (sr, 480);
        auto l = sine (50.0, 0.5), r = l;
        run (fx, l, r);
        harmonics[k] = levelAt (l, 150.0);
    }
    CHECK (harmonics[1] < harmonics[0] - 30.0);

    Saturation fx;
    fx.setParam (Saturation::amount, 0.5f);
    fx.prepare (sr, 480);
    auto l = sine (16000.0, 0.25), r = l;
    const double before = levelAt (l, 16000.0);
    run (fx, l, r);
    CHECK (std::abs (levelAt (l, 16000.0) - before) < 0.5);
}

TEST_CASE ("Saturación y recortador: sin aliasing audible")
{
    // 9 kHz a fondo: el tercer armónico (27 kHz) se plegaría a 21 kHz y el quinto (45 kHz) a 3 kHz
    for (const bool clipper : { false, true })
    {
        std::unique_ptr<Effect> fx;
        if (clipper)
        {
            fx = std::make_unique<Clipper>();
            fx->setParam (Clipper::input, 6.0f);
            fx->setParam (Clipper::ceiling, -6.0f);
            fx->setParam (Clipper::hardness, 0.0f);
        }
        else
        {
            fx = std::make_unique<Saturation>();
            fx->setParam (Saturation::amount, 0.5f);
        }
        fx->prepare (sr, 480);
        auto l = sine (9000.0, 0.5), r = l;
        run (*fx, l, r);
        const double main = levelAt (l, 9000.0);
        CHECK (levelAt (l, 3000.0) - main < -80.0);
        CHECK (levelAt (l, 21000.0) - main < -80.0);
    }
}

TEST_CASE ("Recortador: ninguna muestra pasa del techo y mide lo que quita")
{
    for (const float hardness : { 0.0f, 0.5f, 1.0f })
        for (const float ceiling : { -12.0f, -3.0f, 0.0f })
        {
            Clipper fx;
            fx.setParam (Clipper::input, 18.0f);
            fx.setParam (Clipper::ceiling, ceiling);
            fx.setParam (Clipper::hardness, hardness);
            fx.prepare (sr, 480);
            auto l = noise (5, 1.0f), r = sine (997.0, 1.0, 48000);
            run (fx, l, r, 257);
            const float top = std::pow (10.0f, ceiling / 20.0f);
            float peak = 0.0f;
            for (size_t i = 0; i < l.size(); ++i)
                peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
            CHECK (peak <= top * 1.000001f);
            CHECK (peak > top * 0.9f);
            CHECK (fx.consumeReductionDb() > 12.0f);
            CHECK (fx.consumeReductionDb() == 0.0f);        // leerlo lo pone a cero
        }

    // 6 dB por encima del techo con corte seco: quita 6 dB. Y por debajo del codo no toca nada
    Clipper fx;
    fx.setParam (Clipper::input, 0.0f);
    fx.setParam (Clipper::ceiling, -12.0f);
    fx.setParam (Clipper::hardness, 1.0f);
    fx.prepare (sr, 480);
    auto l = sine (100.0, 0.50119, 48000), r = l;
    run (fx, l, r);
    CHECK_NEAR (fx.consumeReductionDb(), 6.0, 0.05);
    fx.reset();
    auto quiet = sine (440.0, 0.2, 48000), quietR = quiet;
    const auto original = quiet;
    run (fx, quiet, quietR);
    CHECK (std::equal (quiet.begin() + fx.latencySamples(), quiet.end(), original.begin()));
    CHECK (fx.consumeReductionDb() == 0.0f);
}

TEST_CASE ("Anchura: 0 da dos lados idénticos, la suma en mono no cambia y el medidor lo refleja")
{
    const auto l0 = noise (7, 0.5f), r0 = noise (8, 0.5f);
    for (const float width : { 0.0f, 0.3f, 1.0f, 1.6f, 2.0f })
        for (const float monoBelow : { 20.0f, 150.0f, 400.0f })
        {
            Utility fx;
            fx.setParam (Utility::width, width);
            fx.setParam (Utility::monoBelow, monoBelow);
            fx.prepare (sr, 480);
            auto l = l0, r = r0;
            run (fx, l, r);
            float sum = 0.0f, sides = 0.0f;
            for (size_t i = 0; i < l.size(); ++i)
            {
                sum = std::max (sum, std::abs ((l[i] + r[i]) - (l0[i] + r0[i])));
                sides = std::max (sides, std::abs (l[i] - r[i]));
            }
            CHECK (sum < 1.0e-6f);
            if (width <= 0.0f)
            {
                CHECK (sides < 1.0e-6f);
                CHECK_NEAR (fx.currentCorrelation(), 1.0, 1.0e-3);
            }
            if (width == 1.0f && monoBelow == 20.0f)
            {
                CHECK (l == l0 && r == r0);
                CHECK (std::abs (fx.currentCorrelation()) < 0.1f);
            }
        }
    Utility inverted;
    inverted.prepare (sr, 480);
    auto l = l0, r = l0;
    for (auto& x : r)
        x = -x;
    run (inverted, l, r);
    CHECK_NEAR (inverted.currentCorrelation(), -1.0, 1.0e-3);
    inverted.reset();
    CHECK (inverted.currentCorrelation() > 1.0f);           // silencio: nada que medir
}
