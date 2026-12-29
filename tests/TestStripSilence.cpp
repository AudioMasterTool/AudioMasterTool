// Quitar silencios de una toma: qué se considera sonido y cómo queda la pista.
#include "TestFramework.h"
#include "studio/StripSilence.h"

#include <cmath>
#include <numbers>

using namespace amt::studio;

namespace
{
    constexpr double sr = 48000.0;

    /** Silencio con un tono de 100 Hz en cada tramo (en segundos). */
    std::vector<float> tones (double seconds, std::vector<std::pair<double, double>> where, float amplitude = 0.5f)
    {
        std::vector<float> x (static_cast<size_t> (seconds * sr), 0.0001f);     // un poco de ruido de fondo (-80 dB)
        for (const auto& [from, to] : where)
            for (auto i = static_cast<size_t> (from * sr); i < static_cast<size_t> (to * sr); ++i)
                x[i] = amplitude * static_cast<float> (std::cos (2.0 * std::numbers::pi * 100.0 * static_cast<double> (i) / sr));
        return x;
    }

    std::vector<SampleRange> find (const std::vector<float>& x, const StripSettings& s, float gain = 0.0f)
    {
        const float* channels[] { x.data() };
        return soundRanges (channels, 1, static_cast<std::int64_t> (x.size()), sr, s, gain);
    }

    bool near (std::int64_t samples, double seconds) { return std::abs (static_cast<double> (samples) / sr - seconds) < 0.006; }
}

TEST_CASE ("Quitar silencios: encuentra lo que suena, con su margen")
{
    const auto x = tones (5.0, { { 1.0, 2.0 }, { 3.0, 4.0 } });
    StripSettings s;
    s.before = 0.02;
    s.after = 0.1;
    const auto r = find (x, s);
    REQUIRE (r.size() == 2);
    CHECK (near (r[0].first, 0.98) && near (r[0].second, 2.1));
    CHECK (near (r[1].first, 2.98) && near (r[1].second, 4.1));

    const auto gaps = gapsBetween (r, static_cast<std::int64_t> (x.size()));
    REQUIRE (gaps.size() == 3);
    CHECK (gaps[0].first == 0 && gaps[0].second == r[0].first);
    CHECK (gaps[2].second == static_cast<std::int64_t> (x.size()));
}

TEST_CASE ("Quitar silencios: respeta pausas cortas, descarta ruidos sueltos y cuenta el volumen de la toma")
{
    // Pausa de 0,15 s (menos que la mínima) y un chasquido de 5 ms
    const auto x = tones (4.0, { { 0.5, 1.0 }, { 1.15, 1.6 }, { 3.0, 3.005 } });
    StripSettings s;
    CHECK (find (x, s).size() == 1);
    s.minSilence = 0.1;
    s.before = s.after = 0.0;
    CHECK (find (x, s).size() == 2);
    s.minSound = 0.001;
    CHECK (find (x, s).size() == 3);
    s.minSilence = 0.0;                             // un grave no se trocea en cada paso por cero
    CHECK (find (x, s).size() == 3);

    const auto quiet = tones (2.0, { { 0.5, 1.0 } }, 0.004f);      // -48 dB
    StripSettings d;
    CHECK (find (quiet, d).empty());
    CHECK (find (quiet, d, 6.0f).size() == 1);     // con la toma subida 6 dB, sí se oye

    const auto silence = tones (1.0, {});
    CHECK (find (silence, d).empty());
    CHECK (gapsBetween ({}, 100).size() == 1);
    const auto full = tones (1.0, { { 0.0, 1.0 } });
    CHECK (gapsBetween (find (full, d), 48000).empty());
}

TEST_CASE ("Quitar silencios: los trozos siguen en su sitio y no asoma lo de debajo")
{
    const PlacedClip under { 1, 0, 0, 100000 };
    PlacedClip take { 2, 10000, 500, 50000 };
    take.fadeIn = 300;
    const PlacedClip over { 3, 20000, 0, 5000 };
    std::vector<PlacedClip> clips { under, take, over };
    cutGaps (clips, 1, { { 10000, 30000 } }, 96);

    int takes = 0;
    for (const auto& c : clips)
        if (c.clipId == 2)
        {
            ++takes;
            CHECK (c.start - c.offset == 10000 - 500);      // el audio no se ha movido
        }
    CHECK (takes == 2);
    CHECK (clips.back() == over);                            // la de encima, intacta

    // En el hueco solo suena la de encima
    for (const auto& s : resolveOverlaps (placementsOf (clips)))
        CHECK (s.clipId == 3 || s.start + s.length <= 20000 || s.start >= 40000);
    // El fundido que tenía se conserva y los cortes llevan el suyo
    for (const auto& c : clips)
        if (c.clipId == 2)
            CHECK (c.start == 10000 ? (c.fadeIn == 300 && c.fadeOut == 96) : c.fadeIn == 96);
}
