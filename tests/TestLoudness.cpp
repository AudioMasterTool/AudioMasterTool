#include "TestFramework.h"
#include "dsp/Loudness.h"

#include <cmath>
#include <numbers>
#include <vector>

using namespace amt::dsp;

namespace
{
    /** Seno de 1 kHz con la amplitud de pico en dBFS, en los dos canales (como las pruebas EBU Tech 3341). */
    void feedSine (LoudnessMeter& m, double sr, double frequency, double peakDb, double seconds)
    {
        const double a = std::pow (10.0, peakDb / 20.0);
        std::vector<float> x (static_cast<size_t> (sr * seconds));
        static double phase = 0.0;
        for (auto& v : x)
        {
            v = static_cast<float> (a * std::sin (phase));
            phase += 2.0 * std::numbers::pi * frequency / sr;
        }
        for (size_t i = 0; i < x.size(); i += 777)
        {
            const int n = static_cast<int> (std::min<size_t> (777, x.size() - i));
            m.process (x.data() + i, x.data() + i, n);
        }
    }
}

TEST_CASE ("Sonoridad: seno de 1 kHz a -23 dBFS = -23 LUFS (EBU Tech 3341) a 44,1 y 48 kHz")
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        LoudnessMeter m;
        m.prepare (sr);
        feedSine (m, sr, 1000.0, -23.0, 20.0);
        std::cout << "    " << sr << " Hz: integrada " << m.integratedLufs() << ", momentánea " << m.momentaryLufs()
                  << ", corto plazo " << m.shortTermLufs() << " LUFS\n";
        CHECK_NEAR (m.integratedLufs(), -23.0, 0.1);
        CHECK_NEAR (m.momentaryLufs(), -23.0, 0.1);
        CHECK_NEAR (m.shortTermLufs(), -23.0, 0.1);
    }
    LoudnessMeter m;
    m.prepare (48000.0);
    feedSine (m, 48000.0, 1000.0, -33.0, 20.0);
    CHECK_NEAR (m.integratedLufs(), -33.0, 0.1);
}

TEST_CASE ("Sonoridad: puertas absoluta y relativa")
{
    // Silencio y -80 dBFS no cuentan (puerta absoluta de -70 LUFS)
    LoudnessMeter a;
    a.prepare (48000.0);
    feedSine (a, 48000.0, 1000.0, -23.0, 10.0);
    feedSine (a, 48000.0, 1000.0, -80.0, 10.0);
    CHECK_NEAR (a.integratedLufs(), -23.0, 0.15);

    // EBU Tech 3341, caso 3: -36, -23 y -36 dBFS (10, 60 y 10 s) = -23 LUFS
    LoudnessMeter b;
    b.prepare (48000.0);
    feedSine (b, 48000.0, 1000.0, -36.0, 10.0);
    feedSine (b, 48000.0, 1000.0, -23.0, 60.0);
    feedSine (b, 48000.0, 1000.0, -36.0, 10.0);
    CHECK_NEAR (b.integratedLufs(), -23.0, 0.1);

    // Dentro de 10 LU, todo cuenta: mitad a -23 y mitad a -26 = media de potencia (-24,25)
    LoudnessMeter c;
    c.prepare (48000.0);
    feedSine (c, 48000.0, 1000.0, -23.0, 20.0);
    feedSine (c, 48000.0, 1000.0, -26.0, 20.0);
    std::cout << "    -23 y -26 dBFS: " << c.integratedLufs() << " LUFS\n";
    CHECK_NEAR (c.integratedLufs(), -24.25, 0.15);

    // Sin nada: silencio
    LoudnessMeter d;
    d.prepare (48000.0);
    CHECK (d.integratedLufs() == LoudnessMeter::silence);
}

TEST_CASE ("Sonoridad: pico real por encima del pico de las muestras")
{
    // fs/4 con fase de 45°: las muestras valen ±0,707 pero la onda llega a 1 (0 dBTP)
    LoudnessMeter m;
    m.prepare (48000.0);
    std::vector<float> x (48000);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = static_cast<float> (std::sin (std::numbers::pi / 2.0 * static_cast<double> (i) + std::numbers::pi / 4.0));
    m.process (x.data(), x.data(), static_cast<int> (x.size()));
    std::cout << "    pico de muestras " << m.samplePeakDb() << " dBFS, pico real " << m.truePeakDb() << " dBTP\n";
    CHECK_NEAR (m.samplePeakDb(), -3.01, 0.05);
    CHECK_NEAR (m.truePeakDb(), 0.0, 0.3);
}

TEST_CASE ("Sonoridad: medir un audio completo (estéreo, mono y cancelar)")
{
    const double sr = 48000.0;
    std::vector<float> x (static_cast<size_t> (sr * 12.0));
    const double a = std::pow (10.0, -23.0 / 20.0);
    for (size_t i = 0; i < x.size(); ++i)
        x[i] = static_cast<float> (a * std::sin (2.0 * std::numbers::pi * 1000.0 * static_cast<double> (i) / sr));
    const float* stereo[2] { x.data(), x.data() };
    const auto s = measureLoudness (stereo, 2, x.size(), sr);
    CHECK (s.has_value());
    CHECK_NEAR (s->integratedLufs, -23.0, 0.1);
    CHECK_NEAR (s->maxShortTermLufs, -23.0, 0.1);
    CHECK_NEAR (s->samplePeakDb, -23.0, 0.05);
    CHECK (s->rangeLu < 0.5);
    // Mono: un solo canal (3 dB menos que el mismo audio en los dos canales)
    const float* mono[1] { x.data() };
    const auto m = measureLoudness (mono, 1, x.size(), sr);
    CHECK (m.has_value());
    CHECK_NEAR (m->integratedLufs, -26.01, 0.1);
    // Cancelar
    CHECK (! measureLoudness (stereo, 2, x.size(), sr, [] (double) { return false; }).has_value());
}
