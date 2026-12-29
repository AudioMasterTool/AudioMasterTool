#include "TestFramework.h"

#include "dsp/Dereverb.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <random>

using namespace amt::dsp;

namespace
{
    constexpr double rate = 24000.0;

    /** Sílabas: armónicos con vibrato y huecos entre ellas. */
    std::vector<float> syllables (double seconds)
    {
        std::vector<float> x (static_cast<std::size_t> (seconds * rate), 0.0f);
        std::mt19937 random (7);
        std::uniform_real_distribution<double> pick (0.0, 1.0);
        for (double t = 0.1; t < seconds - 0.4; t += 0.5 + 0.1 * pick (random))
        {
            const double f = 110.0 * std::pow (2.0, pick (random)), length = 0.2;
            double phase = 0.0;
            for (int i = 0; i < static_cast<int> (length * rate); ++i)
            {
                const double s = i / rate, env = std::min (1.0, s / 0.01) * std::min (1.0, (length - s) / 0.02);
                phase += 2.0 * 3.14159265 * f * (1.0 + 0.01 * std::sin (30.0 * s)) / rate;
                double v = 0.0;
                for (int h = 1; h < 20; ++h)
                    v += std::sin (h * phase) / h;
                x[static_cast<std::size_t> (t * rate) + static_cast<std::size_t> (i)] += static_cast<float> (0.2 * env * v);
            }
        }
        return x;
    }

    std::vector<float> inRoom (const std::vector<float>& dry, double decay, unsigned seed)
    {
        std::mt19937 random (seed);
        std::normal_distribution<double> noise (0.0, 1.0);
        std::vector<double> room (static_cast<std::size_t> (decay * rate));
        for (std::size_t i = 0; i < room.size(); ++i)
            room[i] = i < 200 ? 0.0 : 0.035 * noise (random) * std::pow (10.0, -3.0 * static_cast<double> (i) / (decay * rate));
        room[0] = 1.0;
        std::vector<float> out (dry.size(), 0.0f);
        for (std::size_t i = 0; i < dry.size(); ++i)
            if (std::abs (dry[i]) > 0.0f)
                for (std::size_t k = 0; k < room.size() && i + k < out.size(); ++k)
                    out[i + k] += static_cast<float> (dry[i] * room[k]);
        return out;
    }

    double energy (const std::vector<float>& x, const std::vector<float>& mask, bool sounding)
    {
        double sum = 0.0;
        for (std::size_t i = 0; i < x.size(); ++i)
            if ((std::abs (mask[i]) > 0.0f) == sounding)
                sum += static_cast<double> (x[i]) * static_cast<double> (x[i]);
        return sum;
    }
}

TEST_CASE ("Quitar reverb: la cola baja mucho y la voz se queda")
{
    const auto dry = syllables (8.0);
    const edit::Channels wet { inRoom (dry, 0.7, 1), inRoom (dry, 0.7, 2) };
    const double measured = estimateReverbTime (wet, 0, wet[0].size(), rate);
    CHECK (measured > 0.45 && measured < 1.0);
    auto clean = wet;
    const auto begin = std::chrono::steady_clock::now();
    CHECK (removeReverb (clean, 0, clean[0].size(), rate, { 0.8, measured }));
    const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - begin).count();
    const double tail = 10.0 * std::log10 (energy (clean[0], dry, false) / energy (wet[0], dry, false));
    double xy = 0.0, xx = 0.0, yy = 0.0, before = 0.0, ww = 0.0;
    for (std::size_t i = 0; i < dry.size(); ++i)
        if (std::abs (dry[i]) > 0.0f)
        {
            const double x = dry[i], y = clean[0][i], w = wet[0][i];
            xy += x * y; xx += x * x; yy += y * y; before += x * w; ww += w * w;
        }
    std::cout << "    reverb medida " << measured << " s; cola " << tail << " dB; parecido con la seca " << before / std::sqrt (xx * ww) << " -> " << xy / std::sqrt (xx * yy)
              << "; " << took << " s para 8 s\n";
    CHECK (tail < -9.0);
    CHECK (xy / std::sqrt (xx * yy) > before / std::sqrt (xx * ww));
    CHECK (std::abs (10.0 * std::log10 (yy / xx)) < 1.5);
}

TEST_CASE ("Quitar reverb: solo toca el trozo, se puede cancelar y no estropea lo que no tiene sala")
{
    const auto dry = syllables (30.0);
    edit::Channels one { dry };
    CHECK (removeReverb (one, 24000, 48000 * 6, rate, { 0.6, 0.4 }));
    bool same = true;
    for (std::size_t i = 0; i < 24000; ++i)
        same = same && std::abs (one[0][i] - dry[i]) < 1.0e-9f;
    for (std::size_t i = 48000 * 6; i < dry.size(); ++i)
        same = same && std::abs (one[0][i] - dry[i]) < 1.0e-9f;
    CHECK (same);
    double error = 0.0, all = 0.0;
    for (std::size_t i = 0; i < dry.size(); ++i)
    {
        error += std::pow (one[0][i] - dry[i], 2.0);
        all += static_cast<double> (dry[i]) * dry[i];
    }
    CHECK (error < 0.12 * all);
    edit::Channels two { dry };
    CHECK (! removeReverb (two, 0, dry.size(), rate, {}, [] (double p) { return p < 0.3; }));
    CHECK (two[0] == dry);
    CHECK (! removeReverb (two, 0, 100, rate, {}));
}
