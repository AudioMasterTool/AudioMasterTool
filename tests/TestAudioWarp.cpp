#include "TestFramework.h"

#include "studio/AudioWarp.h"

#include <algorithm>
#include <cmath>
#include <iostream>

using namespace amt;
using namespace amt::studio;

namespace
{
    bool near (double a, double b, double t) { return std::abs (a - b) <= t; }
    constexpr double rate = 48000.0;

    /** Golpes de ruido en esos sitios (muestras). */
    juce::AudioBuffer<float> hits (std::int64_t length, const std::vector<std::int64_t>& at)
    {
        juce::AudioBuffer<float> b (2, static_cast<int> (length));
        b.clear();
        juce::Random random (2);
        for (const auto s : at)
            for (int i = 0; i < 4800 && s + i < length; ++i)
                for (int c = 0; c < 2; ++c)
                    b.addSample (c, static_cast<int> (s) + i, 0.5f * std::exp (-static_cast<float> (i) / 900.0f) * (random.nextFloat() * 2.0f - 1.0f));
        return b;
    }
    std::vector<dsp::Transient> find (const juce::AudioBuffer<float>& b) { return dsp::findTransients (b.getReadPointer (0), static_cast<std::size_t> (b.getNumSamples()), rate, 0.5); }
}

TEST_CASE ("Audio elástico: cuantizar lleva los golpes a la rejilla y conserva la pegada")
{
    // Corcheas a 120 (12000 muestras) tocadas con hasta 40 ms de error; la toma empieza en el compás 2
    const std::int64_t length = 48000 * 8;
    std::vector<std::int64_t> played;
    juce::Random random (7);
    for (std::int64_t s = 12000; s < length - 12000; s += 12000)
        played.push_back (s + random.nextInt (3800) - 1900);
    const auto audio = hits (length, played);
    const TempoMap map (120.0, 4);
    const auto found = find (audio);
    CHECK (found.size() == played.size());
    const auto markers = quantizeTransients (found, map, rate, 96000, length, { 0.5, 1.0, 0.0, 0.0 });
    REQUIRE (markers.size() == played.size());
    const auto out = renderWarp (audio, rate, markers, true);
    CHECK (out.getNumSamples() == audio.getNumSamples());
    const auto after = find (out);
    double worst = 0.0;
    for (const auto& h : after)
        worst = std::max (worst, std::abs (static_cast<double> (h.sample) / 12000.0 - std::round (static_cast<double> (h.sample) / 12000.0)) * 12000.0 / rate);
    // La pegada: el pico de cada golpe, como el que se tocó
    double lost = 0.0;
    for (const auto& m : markers)
        lost = std::max (lost, std::abs (20.0 * std::log10 (static_cast<double> (out.getMagnitude (0, static_cast<int> (m.target), 200) / audio.getMagnitude (0, static_cast<int> (m.source), 200)))));
    std::cout << "    " << after.size() << " golpes; el peor, a " << worst * 1000.0 << " ms de la rejilla; pico distinto en " << lost << " dB\n";
    CHECK (after.size() == played.size());
    CHECK (worst < 0.004);
    CHECK (lost < 0.5);

    // A medias, con margen y con swing
    const auto half = quantizeTransients (found, map, rate, 96000, length, { 0.5, 0.5, 0.0, 0.0 });
    for (std::size_t i = 0; i < half.size(); ++i)
        CHECK (std::abs ((half[i].target - half[i].source) * 2 - (markers[i].target - markers[i].source)) <= 2);
    const auto loose = quantizeTransients (found, map, rate, 96000, length, { 0.5, 1.0, 0.0, 10.0 });
    CHECK (std::none_of (loose.begin(), loose.end(), [] (const WarpMarker& m) { return std::abs (m.source - m.target) > 1; }));
    const auto swung = quantizeTransients (found, map, rate, 96000, length, { 0.5, 1.0, 1.0, 0.0 });
    CHECK (std::abs (swung.front().target - 16000) <= 1 && std::abs (swung[1].target - 24000) <= 1);
}

TEST_CASE ("Audio elástico: las marcas no se cruzan, y sin moverlas el audio es idéntico")
{
    const auto audio = hits (96000, { 20000, 50000 });
    CHECK (renderWarp (audio, rate, { { 20000, 20000 }, { 50000, 50000 } }, true).getSample (0, 20100) == audio.getSample (0, 20100));
    std::vector<WarpMarker> m { { 50000, 90000 }, { 20000, 92000 }, { 10, 10 }, { 95990, 95990 } };
    m = tidyMarkers (m, 96000);
    REQUIRE (m.size() == 2);
    CHECK (m[0].source == 20000 && m[1].source == 50000 && m[0].target < m[1].target && m[1].target < 96000);
    CHECK (static_cast<double> (m[0].target) <= 20000 * maxWarp + 1);
    moveMarker (m, 0, -500, 96000);
    CHECK (m[0].target >= 20000 / 4);
    moveMarker (m, 0, 20000, 96000);
    moveMarker (m, 1, 60000, 96000);
    CHECK (near (warpedSource (m, 96000, 60000.0), 50000.0, 0.5) && near (warpedSource (m, 96000, 40000.0), 35000.0, 0.5) && near (warpedSource (m, 96000, 0.0), 0.0, 1.0e-6));
    // Lo de antes de la primera marca no cambia de velocidad: es una copia exacta
    const auto out = renderWarp (audio, rate, m, false);
    bool same = true;
    for (int i = 0; i < 19000; ++i)
        same = same && out.getSample (0, i) == audio.getSample (0, i);
    CHECK (same);
}
