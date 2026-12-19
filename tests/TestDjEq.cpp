#include "TestFramework.h"
#include "dsp/DjEq.h"

#include <cmath>
#include <numbers>
#include <vector>

using amt::dsp::DjEq;

namespace
{
    /** Ganancia (dB) de un tono puro tras pasar por el ecualizador (mide la última mitad). */
    double toneGainDb (DjEq& eq, double freq, double sr = 48000.0)
    {
        eq.reset();
        const int n = static_cast<int> (sr * 0.6);
        std::vector<float> l (static_cast<size_t> (n)), r (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i)
            l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = static_cast<float> (0.5 * std::sin (2.0 * std::numbers::pi * freq * i / sr));
        eq.process (l.data(), r.data(), n);
        double in = 0.0, out = 0.0;
        for (int i = n / 2; i < n; ++i)
        {
            const double x = 0.5 * std::sin (2.0 * std::numbers::pi * freq * i / sr);
            in += x * x;
            out += static_cast<double> (l[static_cast<size_t> (i)]) * l[static_cast<size_t> (i)];
        }
        return 10.0 * std::log10 (out / in);
    }
}

TEST_CASE ("DjEq: en el centro es plano y cada banda se puede quitar")
{
    DjEq eq;
    eq.prepare (48000.0);
    eq.setGains (0.0, 0.0, 0.0);
    eq.setFilter (0.0);
    for (double f : { 40.0, 250.0, 1000.0, 2500.0, 8000.0, 16000.0 })
        CHECK_NEAR (toneGainDb (eq, f), 0.0, 0.05);

    eq.setGains (DjEq::killDb, 0.0, 0.0);              // sin graves
    CHECK (toneGainDb (eq, 50.0) < -40.0);
    CHECK_NEAR (toneGainDb (eq, 1000.0), 0.0, 1.0);
    CHECK_NEAR (toneGainDb (eq, 8000.0), 0.0, 0.5);

    eq.setGains (0.0, DjEq::killDb, 0.0);              // sin medios
    CHECK (toneGainDb (eq, 900.0) < -25.0);
    CHECK_NEAR (toneGainDb (eq, 40.0), 0.0, 0.5);

    eq.setGains (0.0, 0.0, DjEq::killDb);              // sin agudos
    CHECK (toneGainDb (eq, 12000.0) < -40.0);
    CHECK_NEAR (toneGainDb (eq, 100.0), 0.0, 0.5);

    eq.setGains (6.0, 0.0, 0.0);
    CHECK_NEAR (toneGainDb (eq, 40.0), 6.0, 0.3);
}

TEST_CASE ("DjEq: filtro de un mando")
{
    DjEq eq;
    eq.prepare (48000.0);
    CHECK_NEAR (DjEq::filterCutoff (0.0), 0.0, 1e-12);
    CHECK_NEAR (DjEq::filterCutoff (-1.0), 60.0, 0.01);
    CHECK_NEAR (DjEq::filterCutoff (1.0), 10000.0, 0.01);
    eq.setFilter (-1.0);
    CHECK (toneGainDb (eq, 2000.0) < -60.0);
    CHECK (toneGainDb (eq, 30.0) > -6.0);
    eq.setFilter (1.0);
    CHECK (toneGainDb (eq, 500.0) < -50.0);
    CHECK (toneGainDb (eq, 18000.0) > -6.0);
    eq.setFilter (0.0);
    CHECK_NEAR (toneGainDb (eq, 2000.0), 0.0, 0.05);
}

TEST_CASE ("DjEq: mono en el sitio y sin valores raros")
{
    DjEq eq;
    eq.prepare (44100.0);
    eq.setGains (-200.0, 100.0, std::nan (""));
    eq.setFilter (std::nan (""));
    std::vector<float> x (4096, 0.5f);
    eq.process (x.data(), x.data(), 4096);
    bool finite = true;
    for (float v : x)
        finite = finite && std::isfinite (v);
    CHECK (finite);
}
