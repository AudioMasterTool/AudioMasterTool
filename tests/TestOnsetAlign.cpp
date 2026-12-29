// Desfase entre una música y otra versión suya, por sus ataques.
#include "TestFramework.h"
#include "dsp/OnsetAlign.h"

#include <cmath>
#include <cstddef>
#include <random>

using namespace amt::dsp;

namespace
{
    constexpr double rate = 48000.0;

    /** Golpes con caída a intervalos irregulares; 'noise' cambia el timbre (tono o ruido), 'stretch' los va retrasando. */
    std::vector<float> hits (double seconds, double delay, bool noise, double stretch = 1.0)
    {
        std::vector<float> x (static_cast<std::size_t> (seconds * rate), 0.0f);
        std::mt19937 places (3), random (noise ? 5u : 9u);
        std::uniform_real_distribution<double> gap (0.18, 0.55);
        std::normal_distribution<float> white (0.0f, 0.25f);
        for (double t = 0.5; t < seconds - 0.5; t += gap (places))
        {
            const auto start = static_cast<std::size_t> ((t * stretch + delay) * rate);
            for (std::size_t i = 0; i < 9600 && start + i < x.size(); ++i)
            {
                const float decay = std::exp (-static_cast<float> (i) / 1500.0f);
                x[start + i] += decay * (noise ? white (random) : 0.5f * std::sin (0.05f * static_cast<float> (i)));
            }
        }
        return x;
    }
}

TEST_CASE ("Desfase: encuentra el retraso o el adelanto aunque cambie el timbre")
{
    const auto original = hits (30.0, 0.0, false);
    for (const double delay : { 0.0, 0.04, -0.06, 0.2 })
    {
        const auto o = measureOnsetOffset (original, hits (30.0, delay, true), rate);
        CHECK (std::abs (o.seconds - delay) < 0.004);
        CHECK (o.confidence > 0.4);
        CHECK (std::abs (o.driftSeconds) < 0.004);
    }
}

TEST_CASE ("Desfase: nota si la versión se va moviendo, y no se fía de músicas distintas ni de silencios")
{
    const auto original = hits (30.0, 0.0, false);
    CHECK (measureOnsetOffset (original, hits (30.0, 0.0, true, 1.003), rate).driftSeconds > 0.03);

    std::vector<float> other (original.size(), 0.0f);
    std::mt19937 random (77);
    std::normal_distribution<float> white (0.0f, 0.2f);
    for (auto& v : other)
        v = white (random);
    CHECK (measureOnsetOffset (original, other, rate).confidence < 0.25);
    const std::vector<float> silence (original.size(), 0.0f);
    CHECK (measureOnsetOffset (original, silence, rate).confidence < 0.01);
    CHECK (measureOnsetOffset (silence, silence, rate).seconds == 0.0 || measureOnsetOffset (silence, silence, rate).confidence < 0.01);
    CHECK (measureOnsetOffset ({}, {}, rate).confidence == 0.0);
}
