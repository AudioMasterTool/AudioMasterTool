// Reparar audio: clics, huecos y zumbido de red.
#include "TestFramework.h"
#include "dsp/Repair.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>

using namespace amt::dsp;
using edit::Channels;

namespace
{
    constexpr double sr = 48000.0;

    /** Algo parecido a música: notas con armónicos que cambian cada medio segundo, y un poco de ruido. */
    std::vector<float> music (double seconds, unsigned seed = 1)
    {
        std::mt19937 rng (seed);
        std::normal_distribution<double> noise (0.0, 0.0008);
        std::vector<float> x (static_cast<size_t> (seconds * sr));
        const double notes[] { 220.0, 261.63, 329.63, 196.0, 293.66 };
        double phase = 0.0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = static_cast<double> (i) / sr, local = std::fmod (t, 0.5);
            phase += 2.0 * std::numbers::pi * notes[static_cast<size_t> (t * 2.0) % 5] / sr;
            double v = 0.0;
            for (int h = 1; h <= 8; ++h)
                v += std::sin (phase * h) / (h * h);
            // Entra y sale sin salto: un escalón entre notas sí sería un clic
            const double gate = std::clamp (std::min (local * 200.0, (0.5 - local) * 200.0), 0.0, 1.0);
            x[i] = static_cast<float> (0.25 * v * gate * std::exp (-3.0 * local) + noise (rng));
        }
        return x;
    }

    double errorDb (const std::vector<float>& a, const std::vector<float>& reference, size_t from, size_t to)
    {
        double e = 0.0, s = 0.0;
        for (size_t i = from; i < to; ++i)
        {
            e += std::pow (static_cast<double> (a[i] - reference[i]), 2.0);
            s += std::pow (static_cast<double> (reference[i]), 2.0);
        }
        return 10.0 * std::log10 (std::max (e, 1.0e-20) / std::max (s, 1.0e-20));
    }

    double level (const std::vector<float>& x, double f, size_t from, size_t to)
    {
        double re = 0.0, im = 0.0, w = 0.0;
        for (size_t i = from; i < to; ++i)
        {
            const double h = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * static_cast<double> (i - from) / static_cast<double> (to - from));
            re += h * static_cast<double> (x[i]) * std::cos (2.0 * std::numbers::pi * f * static_cast<double> (i) / sr);
            im += h * static_cast<double> (x[i]) * std::sin (2.0 * std::numbers::pi * f * static_cast<double> (i) / sr);
            w += h;
        }
        return 20.0 * std::log10 (std::max (1.0e-9, 2.0 * std::hypot (re, im) / w));
    }
}

TEST_CASE ("Reparar: quita los clics, los deja casi como el original y no toca lo demás")
{
    const auto clean = music (4.0);
    auto dirty = clean;
    std::mt19937 rng (7);
    std::vector<size_t> where;
    for (int k = 0; k < 40; ++k)
    {
        const auto at = static_cast<size_t> (3000 + k * 4600 + static_cast<int> (rng() % 1500));
        const auto width = 1 + rng() % 20;
        const float sign = (rng() & 1u) != 0 ? 1.0f : -1.0f;
        for (size_t i = 0; i < width; ++i)
            dirty[at + i] += sign * (0.35f + 0.3f * static_cast<float> (rng() % 100) / 100.0f) * (i % 2 == 0 ? 1.0f : -0.6f);
        where.push_back (at);
    }
    Channels a { dirty };
    repair::ClickReport report;
    REQUIRE (repair::removeClicks (a, 0, dirty.size(), sr, {}, &report));
    const double before = errorDb (dirty, clean, 0, clean.size()), after = errorDb (a[0], clean, 0, clean.size());
    std::cout << "    " << report.clicks << " reparaciones, " << report.samples << " muestras; error " << before << " -> " << after << " dB\n";
    CHECK (report.clicks >= 38 && report.clicks <= 50);
    CHECK (after < before - 20.0);
    size_t touched = 0;
    for (size_t i = 0; i < dirty.size(); ++i)
        touched += a[0][i] != dirty[i] ? 1u : 0u;
    CHECK (touched <= report.samples);
    CHECK (touched < 1600);
}

TEST_CASE ("Reparar: en música limpia no inventa clics, ni con golpes de batería")
{
    auto x = music (4.0, 3);
    std::mt19937 rng (5);
    std::normal_distribution<float> noise (0.0f, 1.0f);
    for (size_t hit = 12000; hit + 9600 < x.size(); hit += 24000)       // cajas: ruido con ataque inmediato
        for (size_t i = 0; i < 9600; ++i)
            x[hit + i] += 0.4f * noise (rng) * std::exp (-static_cast<float> (i) / 2000.0f);
    Channels a { x, x };
    repair::ClickReport report;
    REQUIRE (repair::removeClicks (a, 0, x.size(), sr, {}, &report));
    std::cout << "    falsos: " << report.clicks << "\n";
    CHECK (report.clicks <= 2);

    // Solo la selección, y cancelar deja todo igual
    Channels b { x };
    CHECK (! repair::removeClicks (b, 0, x.size(), sr, {}, nullptr, [] (double) { return false; }));
    CHECK (b[0] == x);
    Channels silence { std::vector<float> (48000, 0.0f) };
    CHECK (repair::removeClicks (silence, 0, 48000, sr, {}, &report) && report.clicks == 0);
    Channels tiny { std::vector<float> (10, 0.1f) };
    CHECK (repair::removeClicks (tiny, 0, 10, sr, {}, &report) && report.clicks == 0);
}

TEST_CASE ("Reparar: rehace un hueco corto a partir de los lados")
{
    const auto clean = music (2.0);
    const size_t at = 30000, n = 240;       // 5 ms
    auto x = clean;
    std::fill (x.begin() + at, x.begin() + at + n, 0.0f);
    Channels a { x };
    REQUIRE (repair::rebuild (a, at, at + n, sr));
    const double e = errorDb (a[0], clean, at, at + n);
    std::cout << "    error en el hueco: " << e << " dB\n";
    CHECK (e < -20.0);
    CHECK (std::equal (x.begin(), x.begin() + at, a[0].begin()));
    CHECK (std::equal (x.begin() + at + n, x.end(), a[0].begin() + at + n));
    CHECK (! repair::rebuild (a, 1000, 10000, sr));         // demasiado largo
    CHECK (! repair::rebuild (a, 0, 100, sr));              // sin nada antes
    Channels quiet { std::vector<float> (48000, 0.0f) };
    CHECK (repair::rebuild (quiet, 1000, 1100, sr));
}

TEST_CASE ("Reparar: encuentra la frecuencia del zumbido y lo quita sin tocar la música")
{
    const auto clean = music (12.0);
    for (const double f : { 49.93, 60.04 })
    {
        auto x = clean;
        for (size_t i = 0; i < x.size(); ++i)
            for (const auto& [h, amp] : { std::pair { 1, 0.03 }, { 2, 0.012 }, { 3, 0.02 }, { 5, 0.008 }, { 7, 0.004 } })
                x[i] += static_cast<float> (amp * std::sin (2.0 * std::numbers::pi * f * h * static_cast<double> (i) / sr + h));
        Channels a { x };
        repair::HumSettings s;
        s.hum = repair::findHum (a, 0, x.size(), sr);
        REQUIRE (s.hum.found());
        std::cout << "    " << s.hum.frequency << " Hz, " << s.hum.harmonics.size() << " armonicos (";
        for (const int h : s.hum.harmonics)
            std::cout << h << " ";
        std::cout << ")";
        CHECK (std::abs (s.hum.frequency - f) < 0.03);
        for (const int h : { 1, 2, 3, 7 })
            CHECK (std::find (s.hum.harmonics.begin(), s.hum.harmonics.end(), h) != s.hum.harmonics.end());
        s.hum = repair::Hum::upTo (s.hum.frequency, s.hum.harmonics.back());       // el quinto lo tapa una nota
        REQUIRE (repair::removeHum (a, 0, x.size(), sr, s));
        std::cout << "; error " << errorDb (x, clean, 0, x.size()) << " -> " << errorDb (a[0], clean, 0, x.size()) << " dB\n";
        for (const int h : { 1, 2, 3 })
            CHECK (level (a[0], f * h, 96000, 480000) < level (x, f * h, 96000, 480000) - 25.0);
        CHECK (errorDb (a[0], clean, 0, x.size()) < -20.0);
    }
}

TEST_CASE ("Reparar: una línea de bajo no es un zumbido")
{
    // Sol1 (49 Hz) y La#1 (58,3 Hz) alternando con otras notas
    std::vector<float> x (static_cast<size_t> (12.0 * sr));
    const double notes[] { 49.0, 65.4, 58.27, 73.4, 49.0, 43.65 };
    double phase = 0.0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        phase += 2.0 * std::numbers::pi * notes[(i / 24000) % 6] / sr;
        x[i] = static_cast<float> (0.3 * (std::sin (phase) + 0.4 * std::sin (2.0 * phase)));
    }
    CHECK (! repair::findHum ({ x }, 0, x.size(), sr).found());
    CHECK (! repair::findHum ({ music (6.0) }, 0, 288000, sr).found());
    CHECK (! repair::findHum ({ std::vector<float> (288000, 0.0f) }, 0, 288000, sr).found());
    CHECK (! repair::findHum ({ music (1.0) }, 0, 48000, sr).found());       // muy corto para saberlo
}
