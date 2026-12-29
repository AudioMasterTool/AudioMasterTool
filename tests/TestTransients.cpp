#include "TestFramework.h"

#include "dsp/Transients.h"

#include <cmath>
#include <iostream>
#include <random>

using namespace amt::dsp;

TEST_CASE ("Golpes: los encuentra todos, en su sitio y sin inventar")
{
    for (const double rate : { 44100.0, 96000.0 })
    {
        std::mt19937 random (5);
        std::uniform_real_distribution<double> pick (0.0, 1.0);
        std::vector<float> x (static_cast<std::size_t> (20.0 * rate));
        for (std::size_t i = 0; i < x.size(); ++i)                       // un acorde de fondo y algo de ruido
            x[i] = static_cast<float> (0.03 * std::sin (0.03 * static_cast<double> (i) * 44100.0 / rate) + 0.02 * std::sin (0.0452 * static_cast<double> (i) * 44100.0 / rate) + 0.002 * (pick (random) - 0.5));
        std::vector<std::int64_t> truth;
        double t = 0.5;
        while (t < 19.5)
        {
            const auto at = static_cast<std::size_t> (t * rate);
            const double amplitude = 0.15 + 0.6 * pick (random), pitch = pick (random) < 0.5 ? 70.0 : 0.0;
            for (std::size_t i = 0; i < static_cast<std::size_t> (0.12 * rate) && at + i < x.size(); ++i)
            {
                const double s = static_cast<double> (i) / rate;
                x[at + i] += static_cast<float> (amplitude * std::exp (-s / 0.03) * (pitch > 0.0 ? std::sin (2.0 * 3.14159 * pitch * s + 1.0) : 2.0 * (pick (random) - 0.5)));
            }
            truth.push_back (static_cast<std::int64_t> (at));
            t += 0.12 + 0.3 * pick (random);
        }
        const auto found = findTransients (x.data(), x.size(), rate, 0.5);
        std::size_t hits = 0;
        double worst = 0.0;
        for (const auto at : truth)
            for (const auto& f : found)
                if (const double off = static_cast<double> (std::abs (f.sample - at)) / rate; off < 0.012)
                {
                    ++hits;
                    worst = std::max (worst, off);
                    break;
                }
        std::cout << "    " << truth.size() << " golpes, " << hits << " encontrados, " << found.size() - hits << " de más, " << worst * 1000.0 << " ms como mucho\n";
        CHECK (hits >= truth.size() * 95 / 100);
        CHECK (found.size() <= hits + truth.size() / 20);
        CHECK (worst < 0.006);
        CHECK (findTransients (x.data(), x.size(), rate, 1.0).size() >= found.size() && findTransients (x.data(), x.size(), rate, 0.0).size() <= found.size());
    }
    const std::vector<float> silence (48000, 0.0f);
    CHECK (findTransients (silence.data(), silence.size(), 48000.0).empty() && findTransients (nullptr, 0, 48000.0).empty());
}
