#include "TestFramework.h"

#include "dsp/SpectralEdit.h"

#include <algorithm>
#include <cmath>
#include <random>

using namespace amt::dsp;
using spectral::Operation;
using spectral::Shape;

namespace
{
    bool near (double a, double b, double t) { return std::abs (a - b) <= t; }
    constexpr double rate = 44100.0;

    edit::Channels tones (double seconds, std::vector<double> hz)
    {
        edit::Channels a (2, std::vector<float> (static_cast<std::size_t> (seconds * rate), 0.0f));
        for (std::size_t i = 0; i < a[0].size(); ++i)
            for (const double f : hz)
                a[0][i] += static_cast<float> (0.2 * std::sin (2.0 * 3.14159265358979 * f * static_cast<double> (i) / rate));
        a[1] = a[0];
        return a;
    }

    /** Nivel (dB) de una frecuencia entre dos instantes. */
    double level (const std::vector<float>& x, double hz, double from, double to)
    {
        double re = 0.0, im = 0.0;
        const auto a = static_cast<std::size_t> (from * rate), b = static_cast<std::size_t> (to * rate);
        for (auto i = a; i < b; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979 * static_cast<double> (i - a) / static_cast<double> (b - a));
            re += w * x[i] * std::cos (2.0 * 3.14159265358979 * hz * static_cast<double> (i) / rate);
            im += w * x[i] * std::sin (2.0 * 3.14159265358979 * hz * static_cast<double> (i) / rate);
        }
        return 20.0 * std::log10 (4.0 * std::hypot (re, im) / static_cast<double> (b - a) + 1.0e-9);
    }
    Shape box (double t0, double t1, double f0, double f1) { return { Shape::Kind::rectangle, { { t0, f0 }, { t1, f1 } } }; }
}

TEST_CASE ("Editor espectral: borrar unas frecuencias un rato no toca las demás ni lo de fuera")
{
    const auto original = tones (3.0, { 440.0, 3000.0 });
    auto a = original;
    CHECK (spectral::apply (a, rate, { box (1.0, 2.0, 2500.0, 3500.0) }, { Operation::gain, -100.0 }));
    CHECK (near (level (original[0], 3000.0, 1.2, 1.8), -14.0, 0.2));
    CHECK (level (a[0], 3000.0, 1.2, 1.8) < -90.0);
    CHECK (near (level (a[0], 440.0, 1.2, 1.8), level (original[0], 440.0, 1.2, 1.8), 0.01));
    bool same = true;
    for (std::size_t i = 0; i < static_cast<std::size_t> (0.9 * rate); ++i)
        same = same && std::abs (a[0][i] - original[0][i]) < 1.0e-9f && a[1][i] == a[0][i];
    for (auto i = static_cast<std::size_t> (2.1 * rate); i < a[0].size(); ++i)
        same = same && std::abs (a[0][i] - original[0][i]) < 1.0e-9f;
    CHECK (same);

    auto quieter = original;
    CHECK (spectral::apply (quieter, rate, { box (0.0, 3.0, 2500.0, 3500.0) }, { Operation::gain, -12.0 }));
    CHECK (near (level (quieter[0], 3000.0, 1.0, 2.0), level (original[0], 3000.0, 1.0, 2.0) - 12.0, 0.1));
    auto alone = original;
    CHECK (spectral::apply (alone, rate, { box (1.0, 2.0, 2500.0, 3500.0) }, { Operation::isolate }));
    CHECK (level (alone[0], 440.0, 1.2, 1.8) < -80.0 && near (level (alone[0], 3000.0, 1.2, 1.8), -14.0, 0.2) && near (level (alone[0], 440.0, 0.2, 0.8), -14.0, 0.2));
}

TEST_CASE ("Editor espectral: armónicos, selección larga por tandas y cancelar")
{
    const auto original = tones (40.0, { 500.0, 1000.0, 1500.0, 1250.0 });
    auto a = original;
    spectral::Settings s { Operation::gain, -100.0, true, 4096 };
    CHECK (spectral::apply (a, rate, { box (0.0, 40.0, 480.0, 520.0) }, s));
    for (const double hz : { 500.0, 1000.0, 1500.0 })
        for (const double t : { 1.0, 11.0, 23.6, 35.0 })
            CHECK (level (a[0], hz, t, t + 1.0) < -80.0);
    CHECK (near (level (a[0], 1250.0, 20.0, 21.0), -14.0, 0.2));
    auto b = original;
    CHECK (! spectral::apply (b, rate, { box (0.0, 40.0, 480.0, 520.0) }, s, [] (double p) { return p < 0.5; }));
    CHECK (b == original);
    CHECK (! spectral::apply (b, rate, {}, s) && ! spectral::apply (b, rate, { box (50.0, 60.0, 100.0, 200.0) }, s));
    s.operation = Operation::heal;
    CHECK (! spectral::apply (b, rate, { box (0.0, 40.0, 480.0, 520.0) }, s));
}

TEST_CASE ("Editor espectral: rehacer quita un golpe sobre un ruido y deja el nivel de los lados")
{
    std::mt19937 random (3);
    std::normal_distribution<float> noise (0.0f, 0.02f);
    edit::Channels a (1, std::vector<float> (static_cast<std::size_t> (3.0 * rate)));
    for (auto& v : a[0])
        v = noise (random);
    const auto clean = a;
    for (std::size_t i = 0; i < 4000; ++i)
        a[0][static_cast<std::size_t> (1.5 * rate) + i] += static_cast<float> (0.5 * std::sin (0.2 * static_cast<double> (i)) * std::exp (-static_cast<double> (i) / 900.0));
    const auto rms = [] (const std::vector<float>& x, double from, double to)
    {
        double sum = 0.0;
        for (auto i = static_cast<std::size_t> (from * rate); i < static_cast<std::size_t> (to * rate); ++i)
            sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return 10.0 * std::log10 (sum / ((to - from) * rate));
    };
    CHECK (rms (a[0], 1.5, 1.55) > rms (clean[0], 1.5, 1.55) + 12.0);
    CHECK (spectral::apply (a, rate, { box (1.47, 1.62, 0.0, rate / 2.0) }, { Operation::heal, 0.0, false, 2048 }));
    CHECK (std::abs (rms (a[0], 1.5, 1.55) - rms (clean[0], 1.0, 1.4)) < 2.5);
}

TEST_CASE ("Editor espectral: lazo, pincel y el dibujo")
{
    const Shape lasso { Shape::Kind::lasso, { { 0.0, 100.0 }, { 1.0, 100.0 }, { 0.5, 1100.0 } } };
    CHECK (lasso.contains (0.5, 500.0) && ! lasso.contains (0.05, 900.0) && Shape().isEmpty());
    const Shape brush { Shape::Kind::brush, { { 1.0, 1000.0 }, { 2.0, 1000.0 } }, 0.1, 0.0, 0.5 };
    CHECK (brush.contains (1.5, 1300.0) && ! brush.contains (1.5, 1500.0) && brush.contains (0.95, 1000.0) && ! brush.contains (0.85, 1000.0));
    const auto a = tones (1.0, { 1000.0 });
    const auto image = spectral::levels ({ a[0].data(), a[1].data() }, a[0].size(), { 5000.0, 20000.0, -90000.0 }, 2048);
    CHECK (image.size() == 3 && image[0].size() == 1025);
    const auto top = std::max_element (image[1].begin(), image[1].end());
    CHECK (std::abs (static_cast<double> (top - image[1].begin()) * rate / 2048.0 - 1000.0) < 25.0 && near (*top, -14.0, 1.6) && image[2][100] < -150.0f);
}
