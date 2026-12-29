// Reverb de convolución y pantalla: las respuestas propias, la del usuario y los cambios sobre la marcha.
#include "TestFramework.h"
#include "dsp/fx/ImpulseEffect.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <thread>

using namespace amt::dsp;
using namespace amt::dsp::fx;

namespace
{
    double rmsOf (const std::vector<float>& x, size_t from, size_t to)
    {
        double s = 0.0;
        for (size_t i = from; i < to; ++i)
            s += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return std::sqrt (s / static_cast<double> (std::max<size_t> (1, to - from)));
    }

    double levelAt (const std::vector<float>& h, double hz, double sr)
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < h.size(); ++i)
        {
            const double w = 2.0 * std::numbers::pi * hz * static_cast<double> (i) / sr;
            re += static_cast<double> (h[i]) * std::cos (w);
            im += static_cast<double> (h[i]) * std::sin (w);
        }
        return 20.0 * std::log10 (std::max (1.0e-9, std::hypot (re, im)));
    }

    std::vector<float> noise (size_t n)
    {
        std::mt19937 rng (3);
        std::normal_distribution<float> d (0.0f, 0.1f);
        std::vector<float> x (n);
        for (auto& v : x)
            v = d (rng);
        return x;
    }

    /** Reparto parecido al de la música. */
    std::vector<float> pink (size_t n)
    {
        auto x = noise (n);
        float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
        for (auto& v : x)
        {
            b0 = 0.99765f * b0 + v * 0.0990460f;
            b1 = 0.96300f * b1 + v * 0.2965164f;
            b2 = 0.57000f * b2 + v * 1.0526913f;
            v = 0.3f * (b0 + b1 + b2 + v * 0.1848f);
        }
        return x;
    }

    void run (Effect& fx, std::vector<float>& l, std::vector<float>& r, int block = 128)
    {
        for (size_t pos = 0; pos < l.size(); pos += static_cast<size_t> (block))
            fx.process (l.data() + pos, r.data() + pos, static_cast<int> (std::min (static_cast<size_t> (block), l.size() - pos)));
    }
}

TEST_CASE ("Respuestas propias: duración parecida a la prevista, dos lados distintos y siempre iguales")
{
    const double wanted[] { 0.38, 0.80, 2.15, 5.6, 2.3 };
    const auto names = spaceNames();
    CHECK (names.size() == 6);
    for (int s = 0; s < static_cast<int> (names.size()); ++s)
    {
        const auto a = makeSpace (s, 48000.0), b = makeSpace (s, 48000.0);
        REQUIRE (a.channels.size() == 2);
        CHECK (a.channels == b.channels);
        CHECK (a.channels[0] != a.channels[1]);
        CHECK (std::all_of (a.channels[0].begin(), a.channels[0].end(), [] (float v) { return std::isfinite (v); }));
        if (s >= 5)
            continue;
        // Caída por integración de Schroeder: de -5 a -25 dB, por tres
        const auto& h = a.channels[0];
        std::vector<double> left (h.size() + 1, 0.0);
        for (size_t i = h.size(); i-- > 0;)
            left[i] = left[i + 1] + static_cast<double> (h[i]) * static_cast<double> (h[i]);
        const auto when = [&] (double db)
        {
            size_t i = 0;
            while (i < h.size() && 10.0 * std::log10 (left[i] / left[0]) > db)
                ++i;
            return static_cast<double> (i) / 48000.0;
        };
        const double rt = 3.0 * (when (-25.0) - when (-5.0));
        std::cout << "    " << names[static_cast<size_t> (s)] << ": " << rt << " s\n";
        CHECK (rt > wanted[s] * 0.6 && rt < wanted[s] * 1.5);
    }
    CHECK (! makeSpace (99, 48000.0).isValid());
    CHECK (! makeCabinet (-1, 48000.0).isValid());
}

TEST_CASE ("Pantallas propias: quitan el siseo y suenan igual a cualquier frecuencia de muestreo")
{
    const auto names = cabinetNames();
    for (int c = 0; c < static_cast<int> (names.size()); ++c)
    {
        const auto a = shapeImpulse (makeCabinet (c, 48000.0), 48000.0, {}), b = shapeImpulse (makeCabinet (c, 96000.0), 96000.0, {});
        REQUIRE (a.isValid() && b.isValid());
        const double mid = levelAt (a.channels[0], 1000.0, 48000.0);
        CHECK (levelAt (a.channels[0], 12000.0, 48000.0) < mid - 25.0);
        CHECK (levelAt (a.channels[0], 20.0, 48000.0) < mid - 10.0);
        for (const double hz : { 100.0, 400.0, 2500.0, 4000.0 })
        {
            const double relative = levelAt (a.channels[0], hz, 48000.0) - mid;
            const double other = levelAt (b.channels[0], hz, 96000.0) - levelAt (b.channels[0], 1000.0, 96000.0);
            CHECK (std::abs (relative - other) < 1.5);
        }
    }
}

TEST_CASE ("Respuestas: se quita el silencio inicial, se cambia de frecuencia y se nivela")
{
    Impulse source;
    source.sampleRate = 96000.0;
    source.channels.assign (1, std::vector<float> (9600, 0.0f));
    for (size_t i = 0; i < 2000; ++i)
        source.channels[0][4800 + i] = std::exp (-static_cast<float> (i) / 200.0f);
    const auto a = shapeImpulse (source, 48000.0, {});
    REQUIRE (a.isValid());
    CHECK (a.channels[0].size() == 2400);
    CHECK (std::abs (a.channels[0][0]) > 0.4f * *std::max_element (a.channels[0].begin(), a.channels[0].end()));
    // Una respuesta que no hace nada se queda como está
    Impulse nothing;
    nothing.channels = { std::vector<float> (64, 0.0f) };
    nothing.channels[0][0] = 0.02f;
    CHECK (std::abs (shapeImpulse (nothing, 48000.0, {}).channels[0][0] - 1.0f) < 1.0e-3f);
    ImpulseShape longer;
    longer.size = 2.0;
    CHECK (shapeImpulse (source, 48000.0, longer).channels[0].size() == 4800);
    source.channels[0].assign (100, 0.0f);
    CHECK (! shapeImpulse (source, 48000.0, {}).isValid());
    CHECK (! shapeImpulse ({}, 48000.0, {}).isValid());
}

TEST_CASE ("Reverb de convolución: sin retardo, nivel parecido y cola")
{
    ImpulseEffect fx (EffectType::convolution);
    fx.prepare (48000.0, 512);
    fx.setParam (fx.paramIndex ("mix"), 1.0f);
    CHECK (fx.latencySamples() == 0);
    auto l = pink (96000), r = l;
    const double before = rmsOf (l, 0, 96000);
    l.resize (192000, 0.0f);
    r.resize (192000, 0.0f);
    run (fx, l, r);
    const double during = rmsOf (l, 72000, 96000);
    CHECK (during > before * 0.4 && during < before * 2.5);
    CHECK (rmsOf (l, 100000, 110000) > before * 0.05);
    CHECK (rmsOf (l, 180000, 192000) < before * 0.05);

    fx.setParam (fx.paramIndex ("mix"), 0.0f);
    fx.reset();
    auto a = noise (4800), b = a;
    const auto original = a;
    run (fx, a, b);
    CHECK (std::equal (a.begin(), a.end(), original.begin(), [] (float x, float y) { return std::abs (x - y) < 1.0e-5f; }));
}

TEST_CASE ("Pantalla: la respuesta del usuario, y sin ella el sonido pasa")
{
    ImpulseEffect fx (EffectType::cabinet);
    fx.prepare (48000.0, 512);
    fx.setParam (ImpulseEffect::choiceParam, static_cast<float> (fx.userChoice()));
    fx.settle();
    fx.reset();
    CHECK (! fx.hasUserImpulse());
    auto l = noise (4800), r = l;
    const auto original = l;
    run (fx, l, r);
    CHECK (std::equal (l.begin(), l.end(), original.begin(), [] (float x, float y) { return std::abs (x - y) < 1.0e-6f; }));

    auto impulse = std::make_shared<Impulse>();
    impulse->sampleRate = 48000.0;
    impulse->channels = { { 0.0f, 0.0f, 0.6f, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } };
    fx.setUserImpulse (impulse);
    fx.settle();
    fx.reset();
    l = r = original;
    run (fx, l, r);
    double worst = 0.0;
    const double g = static_cast<double> (l[0]) / (0.6 * static_cast<double> (original[0]));       // el nivelado
    CHECK (g > 0.5 && g < 1.5);
    for (size_t i = 1; i < l.size(); ++i)
        worst = std::max (worst, std::abs (static_cast<double> (l[i]) - g * (0.6 * static_cast<double> (original[i]) + 0.8 * static_cast<double> (original[i - 1]))));
    CHECK (worst < 1.0e-4);

    std::vector<float> mono (original);
    fx.reset();
    fx.process (mono.data(), mono.data(), static_cast<int> (mono.size()));
    CHECK (std::abs (mono[100] - l[100]) < 1.0e-5f);
}

TEST_CASE ("Reverb de convolución: cambiar de sala mientras suena se calcula aparte y no chasquea")
{
    ImpulseEffect fx (EffectType::convolution);
    fx.prepare (48000.0, 512);
    fx.setParam (fx.paramIndex ("mix"), 1.0f);
    fx.setParam (fx.paramIndex ("lowCut"), 20.0f);
    std::vector<float> l (480), r (480), out;
    double phase = 0.0;
    const auto start = std::chrono::steady_clock::now();
    for (int k = 0; std::chrono::steady_clock::now() - start < std::chrono::milliseconds (1500); ++k)
    {
        if (k % 100 == 30)
        {
            fx.setParam (0, static_cast<float> ((k / 100) % 5));
            fx.setParam (1, 0.8f + 0.1f * static_cast<float> ((k / 100) % 4));
        }
        for (size_t i = 0; i < l.size(); ++i)
        {
            phase += 2.0 * std::numbers::pi * 200.0 / 48000.0;
            l[i] = r[i] = static_cast<float> (0.2 * std::sin (phase));
        }
        fx.process (l.data(), r.data(), 480);
        out.insert (out.end(), l.begin(), l.end());
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    }
    float jump = 0.0f;
    // Un tono de 200 Hz casi no se curva de una muestra a otra: lo que lo haga es un chasquido
    for (size_t i = 2 + 4800; i < out.size(); ++i)
        jump = std::max (jump, std::abs (out[i] - 2.0f * out[i - 1] + out[i - 2]));
    std::cout << "    mayor quiebro: " << jump << "\n";
    CHECK (jump < 0.004f);
    CHECK (rmsOf (out, out.size() / 2, out.size()) > 0.01);
}
