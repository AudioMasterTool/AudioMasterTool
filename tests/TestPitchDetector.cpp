#include "TestFramework.h"
#include "dsp/NoteUtils.h"
#include "dsp/PitchDetector.h"
#include "dsp/PitchSmoother.h"

#include <numbers>
#include <random>
#include <vector>

using namespace amt::dsp;

namespace
{
    std::vector<float> sine (double freq, double sr, int n, double amp = 0.5)
    {
        std::vector<float> v (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i)
            v[static_cast<size_t> (i)] = static_cast<float> (amp * std::sin (2.0 * std::numbers::pi * freq * i / sr));
        return v;
    }

    /** Señal tipo cuerda pulsada: fundamental + armónicos decrecientes + ruido. */
    std::vector<float> stringLike (double freq, double sr, int n)
    {
        std::minstd_rand rng (42);
        std::uniform_real_distribution<double> noise (-1.0, 1.0);
        std::vector<float> v (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i)
        {
            double s = 0.0;
            for (int h = 1; h <= 8; ++h)
                s += (1.0 / h) * std::sin (2.0 * std::numbers::pi * freq * h * i / sr + 0.3 * h);
            v[static_cast<size_t> (i)] = static_cast<float> (0.25 * s + 0.01 * noise (rng));
        }
        return v;
    }
}

TEST_CASE ("PitchDetector: senos en todo el rango (48 kHz)")
{
    PitchDetector detector;
    detector.prepare (48000.0, 27.0, 4200.0);

    for (double f : { 30.87, 41.20, 82.41, 110.0, 196.0, 329.63, 440.0, 1318.5, 3520.0 })
    {
        const auto signal = sine (f, 48000.0, detector.getWindowSize());
        const auto r = detector.process (signal.data());
        CHECK (r.valid);
        CHECK_NEAR (centsBetween (r.frequency, f), 0.0, 0.5);
    }
}

TEST_CASE ("PitchDetector: señal con armónicos (44.1 kHz) sin errores de octava")
{
    PitchDetector detector;
    detector.prepare (44100.0, 27.0, 4200.0);

    for (double f : { 41.20, 55.0, 82.41, 146.83, 246.94, 659.26 })
    {
        const auto signal = stringLike (f, 44100.0, detector.getWindowSize());
        const auto r = detector.process (signal.data());
        CHECK (r.valid);
        CHECK_NEAR (centsBetween (r.frequency, f), 0.0, 3.0);
    }
}

TEST_CASE ("PitchDetector: silencio y ruido no dan nota")
{
    PitchDetector detector;
    detector.prepare (48000.0, 27.0, 4200.0);

    std::vector<float> silence (static_cast<size_t> (detector.getWindowSize()), 0.0f);
    CHECK (! detector.process (silence.data()).valid);

    std::minstd_rand rng (7);
    std::uniform_real_distribution<float> noise (-0.5f, 0.5f);
    std::vector<float> white (static_cast<size_t> (detector.getWindowSize()));
    for (auto& s : white)
        s = noise (rng);
    CHECK (! detector.process (white.data()).valid);
}

TEST_CASE ("PitchDetector: parámetros inválidos lanzan excepción")
{
    PitchDetector detector;
    bool threw = false;
    try { detector.prepare (0.0, 27.0, 4200.0); }
    catch (const std::invalid_argument&) { threw = true; }
    CHECK (threw);
}

TEST_CASE ("PitchSmoother: mediana elimina saltos de octava aislados")
{
    PitchSmoother s;
    s.push (110.0);
    s.push (110.2);
    s.push (109.9);
    const double afterGlitch = s.push (220.0); // salto de octava → reinicio
    CHECK_NEAR (afterGlitch, 220.0, 1e-9);

    PitchSmoother m;
    m.push (110.0);
    m.push (110.4);
    m.push (110.2);
    const double v = m.push (111.5);           // valor atípico dentro de 3 semitonos
    CHECK (v < 110.5);

    for (int i = 0; i < 4; ++i)
        m.pushSilence();
    CHECK (! m.current().has_value());
}
