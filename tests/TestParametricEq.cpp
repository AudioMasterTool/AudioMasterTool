#include "TestFramework.h"
#include "dsp/fx/MatchedFilters.h"
#include "dsp/fx/ParametricEq.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using namespace amt::dsp::fx;

namespace
{
    /** Mayor diferencia (dB) entre el filtro digital y el analógico de 20 Hz al 90 % de la mitad de la frecuencia de muestreo. */
    double worstError (const BiquadCoeffs& c, EqShape shape, double sr, double f0, double q, double g)
    {
        double worst = 0.0;
        for (double f = 20.0; f < 0.9 * sr / 2.0; f *= 1.02)
            worst = std::max (worst, std::abs (magnitudeDb (c, sr, f) - analogMagnitudeDb (shape, f, f0, q, g)));
        return worst;
    }

    /** Ganancia medida (dB) de un seno de 'hz' que pasa por el efecto. */
    double measuredGainDb (Effect& eq, double sr, double hz)
    {
        const int n = static_cast<int> (sr);
        std::vector<float> l (static_cast<size_t> (n)), r (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i)
            l[static_cast<size_t> (i)] = r[static_cast<size_t> (i)] = 0.1f * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * i / sr));
        eq.reset();
        for (int i = 0; i < n; i += 256)
            eq.process (l.data() + i, r.data() + i, std::min (256, n - i));
        double peak = 0.0;
        for (int i = n / 2; i < n; ++i)
            peak = std::max (peak, static_cast<double> (std::abs (l[static_cast<size_t> (i)])));
        return 20.0 * std::log10 (peak / 0.1);
    }
}

TEST_CASE ("EQ: filtros ajustados al analógico, también cerca de la mitad de la frecuencia de muestreo")
{
    for (const double sr : { 44100.0, 48000.0 })
    {
        CHECK (worstError (designMatched (EqShape::bell, sr, 1000.0, 1.0, 6.0), EqShape::bell, sr, 1000.0, 1.0, 6.0) < 0.05);
        // Una campana a 12 kHz: el bilineal se estrecha (más de 2 dB de error), el ajustado no
        const auto matched12k = worstError (designMatched (EqShape::bell, sr, 12000.0, 1.0, 6.0), EqShape::bell, sr, 12000.0, 1.0, 6.0);
        const auto bilinear12k = worstError (designBilinear (EqShape::bell, sr, 12000.0, 1.0, 6.0), EqShape::bell, sr, 12000.0, 1.0, 6.0);
        CHECK (matched12k < 0.6);
        CHECK (bilinear12k > 2.0);
        CHECK (worstError (designMatched (EqShape::highShelf, sr, 8000.0, 0.7071, 6.0), EqShape::highShelf, sr, 8000.0, 0.7071, 6.0) < 0.1);
        CHECK (worstError (designMatched (EqShape::lowShelf, sr, 100.0, 0.7071, -6.0), EqShape::lowShelf, sr, 100.0, 0.7071, -6.0) < 0.05);
        CHECK (worstError (designMatched (EqShape::lowPass, sr, 15000.0, 0.7071, 0.0), EqShape::lowPass, sr, 15000.0, 0.7071, 0.0) < 1.0);
        CHECK (worstError (designMatched (EqShape::highPass, sr, 80.0, 0.7071, 0.0), EqShape::highPass, sr, 80.0, 0.7071, 0.0) < 0.05);
    }
}

TEST_CASE ("EQ paramétrico: lo que suena coincide con la curva que se dibuja")
{
    const double sr = 48000.0;
    auto effect = createEffect ("peq");
    REQUIRE (effect != nullptr);
    auto* eq = dynamic_cast<ParametricEq*> (effect.get());
    REQUIRE (eq != nullptr);
    eq->prepare (sr, 512);
    eq->setParam (ParametricEq::hpSlope, 2.0f);        // 24 dB/oct a 100 Hz
    eq->setParam (ParametricEq::hpFreq, 100.0f);
    eq->setParam (ParametricEq::b2Freq, 2000.0f);
    eq->setParam (ParametricEq::b2Gain, 9.0f);
    eq->setParam (ParametricEq::b2Q, 2.0f);
    eq->setParam (ParametricEq::highGain, -4.0f);
    eq->setParam (ParametricEq::output, -2.0f);
    const auto values = eq->currentValues();
    for (const double hz : { 60.0, 200.0, 1000.0, 2000.0, 5000.0, 15000.0 })
    {
        const double expected = ParametricEq::responseDb (values, sr, hz);
        CHECK (std::abs (measuredGainDb (*eq, sr, hz) - expected) < 0.15);
    }
    // Paso altos de 24 dB/oct (Butterworth): -3 dB en el corte y -24 dB una octava por debajo
    auto onlyHighPass = values;
    onlyHighPass[ParametricEq::b2Gain] = onlyHighPass[ParametricEq::highGain] = onlyHighPass[ParametricEq::output] = 0.0f;
    CHECK (std::abs (ParametricEq::responseDb (onlyHighPass, sr, 1000.0)) < 0.05);
    CHECK (std::abs (ParametricEq::responseDb (onlyHighPass, sr, 100.0) + 3.0) < 0.3);
    CHECK (std::abs (ParametricEq::responseDb (onlyHighPass, sr, 50.0) + 24.1) < 0.5);
}

TEST_CASE ("EQ paramétrico: mover un mando sonando no salta (sin cremallera)")
{
    const double sr = 48000.0;
    auto effect = createEffect ("peq");
    auto* eq = dynamic_cast<ParametricEq*> (effect.get());
    REQUIRE (eq != nullptr);
    eq->prepare (sr, 512);
    const int n = 48000;
    std::vector<float> l (static_cast<size_t> (n));
    for (int i = 0; i < n; ++i)
        l[static_cast<size_t> (i)] = 0.2f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 1000.0 * i / sr));
    float maxStep = 0.0f, last = 0.0f;
    for (int i = 0; i < n; i += 256)
    {
        if (i == 12800) { eq->setParam (ParametricEq::b2Gain, 18.0f); eq->setParam (ParametricEq::output, 12.0f); }
        if (i == 25600) eq->setParam (ParametricEq::b2Freq, 4000.0f);
        eq->process (l.data() + i, l.data() + i, std::min (256, n - i));
        for (int k = i; k < std::min (n, i + 256); ++k)
        {
            if (k > 0)
                maxStep = std::max (maxStep, std::abs (l[static_cast<size_t> (k)] - last));
            last = l[static_cast<size_t> (k)];
        }
    }
    // Al final la onda puede llegar a 0,2 · 10^(30/20) ≈ 6,3: su paso natural es 2π·1000/48000·6,3 ≈ 0,83
    CHECK (maxStep < 0.9f);
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
        CHECK (std::isfinite (l[static_cast<size_t> (i)]));
    for (int i = 20000; i < 25600; ++i)
        peak = std::max (peak, std::abs (l[static_cast<size_t> (i)]));
    CHECK (peak > 5.5f);    // la subida (+30 dB a 1 kHz) se aplicó
}

TEST_CASE ("EQ paramétrico: el analizador guarda lo último que sale")
{
    auto effect = createEffect ("peq");
    auto* eq = dynamic_cast<ParametricEq*> (effect.get());
    REQUIRE (eq != nullptr);
    eq->prepare (48000.0, 512);
    std::vector<float> l (1000, 0.25f), r (1000, 0.25f);
    eq->process (l.data(), r.data(), 1000);
    std::vector<float> got (100);
    CHECK (eq->readAnalyser (got.data(), 100) == 100);
    CHECK (std::abs (got.back() - l.back()) < 1.0e-6f);
}

TEST_CASE ("EQ paramétrico: barrer cortes y cambiar pendientes sonando no chasquea")
{
    using Eq = amt::dsp::fx::ParametricEq;
    constexpr double sr = 48000.0;
    constexpr int step = 9600;
    const std::pair<int, float> changes[] = { { Eq::lpSlope, 3.0f }, { Eq::lpFreq, 1500.0f }, { Eq::lpFreq, 12000.0f }, { Eq::lpSlope, 0.0f },
                                              { Eq::lowGain, 12.0f }, { Eq::lowGain, 0.0f }, { Eq::hpSlope, 1.0f }, { Eq::hpSlope, 0.0f } };
    std::vector<float> s (static_cast<size_t> (step) * (std::size (changes) + 1));
    for (size_t i = 0; i < s.size(); ++i)
        s[i] = 0.5f * static_cast<float> (std::sin (2.0 * 3.14159265358979 * 200.0 * static_cast<double> (i) / sr));
    Eq eq;
    eq.setParam (Eq::hpFreq, 20.0f);
    eq.prepare (sr, 256);
    for (size_t k = 0; k <= std::size (changes); ++k)
    {
        if (k > 0)
            eq.setParam (changes[k - 1].first, changes[k - 1].second);
        for (int i = 0; i < step; i += 240)
            eq.process (s.data() + k * step + i, s.data() + k * step + i, 240);
    }
    float worst = 0.0f;
    for (size_t i = 1; i < s.size(); ++i)
        worst = std::max (worst, std::abs (s[i] - s[i - 1]));
    const auto natural = static_cast<float> (2.0 * 3.14159265358979 * 200.0 / sr * 0.5);
    CHECK (worst < natural * 1.6f);
}
