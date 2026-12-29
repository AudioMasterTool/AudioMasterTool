#include "studio/AudioWarp.h"

#include "practice/PracticePlayer.h"

#include <algorithm>
#include <cmath>

namespace amt::studio
{
    namespace
    {
        constexpr std::int64_t closest = 64;        // muestras entre dos marcas

        /** Entre qué valores puede moverse una marca entre sus vecinas. */
        std::pair<std::int64_t, std::int64_t> room (const WarpMarker& before, std::int64_t source, const WarpMarker& after)
        {
            const auto left = static_cast<double> (source - before.source), right = static_cast<double> (after.source - source);
            const auto low = std::max (before.target + static_cast<std::int64_t> (std::ceil (left / maxWarp)), after.target - static_cast<std::int64_t> (std::floor (right * maxWarp)));
            const auto high = std::min (before.target + static_cast<std::int64_t> (std::floor (left * maxWarp)), after.target - static_cast<std::int64_t> (std::ceil (right / maxWarp)));
            return { low, std::max (low, high) };
        }
    }

    std::vector<WarpMarker> tidyMarkers (std::vector<WarpMarker> markers, std::int64_t length)
    {
        std::sort (markers.begin(), markers.end(), [] (const WarpMarker& a, const WarpMarker& b) { return a.source < b.source; });
        std::vector<WarpMarker> out;
        const WarpMarker end { length, length };
        for (const auto& m : markers)
        {
            const auto before = out.empty() ? WarpMarker { 0, 0 } : out.back();
            if (m.source - before.source < closest || length - m.source < closest)
                continue;
            const auto [low, high] = room (before, m.source, end);
            if (high > before.target)
                out.push_back ({ m.source, std::clamp (m.target, low, high) });
        }
        return out;
    }

    void moveMarker (std::vector<WarpMarker>& markers, std::size_t index, std::int64_t target, std::int64_t length)
    {
        if (index >= markers.size())
            return;
        const auto before = index > 0 ? markers[index - 1] : WarpMarker { 0, 0 };
        const auto after = index + 1 < markers.size() ? markers[index + 1] : WarpMarker { length, length };
        const auto [low, high] = room (before, markers[index].source, after);
        markers[index].target = std::clamp (target, low, high);
    }

    std::vector<WarpMarker> quantizeTransients (const std::vector<dsp::Transient>& hits, const TempoMap& map, double sampleRate, std::int64_t start,
                                                std::int64_t length, const QuantizeGrid& grid)
    {
        struct Placed { WarpMarker marker; double strength; double line; };
        std::vector<Placed> placed;
        if (sampleRate <= 0.0 || grid.beats <= 0.0)
            return {};
        for (const auto& hit : hits)
        {
            const double beat = map.beatAtSeconds (static_cast<double> (start + hit.sample) / sampleRate);
            // La línea más cercana, contando el retraso de las pares
            double line = 0.0, best = 1.0e12;
            const double around = std::floor (beat / grid.beats);
            for (double n = around - 1.0; n <= around + 2.0; n += 1.0)
            {
                const bool offbeat = std::fmod (std::abs (n), 2.0) > 0.5;
                const double at = (n + (offbeat ? grid.swing / 3.0 : 0.0)) * grid.beats;
                if (std::abs (at - beat) < best)
                {
                    best = std::abs (at - beat);
                    line = at;
                }
            }
            if (line < 0.0)
                continue;
            const double wanted = best <= grid.keepWithin ? beat : beat + std::clamp (grid.strength, 0.0, 1.0) * (line - beat);
            const auto target = static_cast<std::int64_t> (std::llround (map.secondsAtBeat (wanted) * sampleRate)) - start;
            const Placed p { { hit.sample, target }, hit.strength, line };
            if (! placed.empty() && std::abs (placed.back().line - line) < 1.0e-6)
            {
                if (p.strength > placed.back().strength)
                    placed.back() = p;
                continue;
            }
            placed.push_back (p);
        }
        std::vector<WarpMarker> markers;
        for (const auto& p : placed)
            markers.push_back (p.marker);
        return tidyMarkers (std::move (markers), length);
    }

    double warpedSource (const std::vector<WarpMarker>& markers, std::int64_t length, double target) noexcept
    {
        const auto next = std::upper_bound (markers.begin(), markers.end(), target, [] (double t, const WarpMarker& m) { return t < static_cast<double> (m.target); });
        const auto after = next != markers.end() ? *next : WarpMarker { length, length };
        const auto before = next != markers.begin() ? *std::prev (next) : WarpMarker { 0, 0 };
        const auto span = static_cast<double> (after.target - before.target);
        const double part = span > 0.0 ? (target - static_cast<double> (before.target)) / span : 0.0;
        return static_cast<double> (before.source) + part * static_cast<double> (after.source - before.source);
    }

    juce::AudioBuffer<float> renderWarp (const juce::AudioBuffer<float>& audio, double sampleRate, const std::vector<WarpMarker>& given, bool keepAttacks)
    {
        const auto length = static_cast<std::int64_t> (audio.getNumSamples());
        const auto markers = tidyMarkers (given, length);
        if (std::none_of (markers.begin(), markers.end(), [] (const WarpMarker& m) { return m.moved(); }))
            return audio;
        auto out = practice::warpAudio (audio, sampleRate, length, [&] (std::int64_t n) { return warpedSource (markers, length, static_cast<double> (n)); }, 0.0);

        const auto copyOriginal = [&] (std::int64_t from, std::int64_t to, std::int64_t shift, std::int64_t fadeIn, std::int64_t fadeOut)
        {
            // shift: lo que suena en 'n' es lo grabado en n - shift
            from = std::max<std::int64_t> ({ 0, from, shift });
            to = std::min ({ length, to, length + shift });
            for (int c = 0; c < audio.getNumChannels(); ++c)
            {
                auto* d = out.getWritePointer (c);
                const auto* s = audio.getReadPointer (c);
                for (auto n = from; n < to; ++n)
                {
                    float g = 1.0f;
                    if (n - from < fadeIn)
                        g = static_cast<float> (n - from) / static_cast<float> (fadeIn);
                    if (to - n < fadeOut)
                        g = std::min (g, static_cast<float> (to - n) / static_cast<float> (fadeOut));
                    d[n] += g * (s[n - shift] - d[n]);
                }
            }
        };
        const auto ms = [sampleRate] (double v) { return static_cast<std::int64_t> (v * 0.001 * sampleRate); };
        // Un trozo que no cambia de velocidad es una copia: ni un cambio de más
        for (std::size_t i = 0; i <= markers.size(); ++i)
        {
            const auto a = i > 0 ? markers[i - 1] : WarpMarker { 0, 0 };
            const auto b = i < markers.size() ? markers[i] : WarpMarker { length, length };
            const auto recorded = b.source - a.source, wanted = b.target - a.target;
            if (std::abs (recorded - wanted) <= 1)
                copyOriginal (a.target - (i > 0 ? ms (2.0) : 0), b.target, a.target - a.source, i > 0 ? ms (2.0) : 0, i < markers.size() ? ms (2.0) : 0);
            else if (keepAttacks && i > 0)
            {
                // Desde un poco antes del ataque (el estirado lo adelanta en forma de eco) hasta que el cuerpo del golpe ya se
                // puede estirar
                const auto previous = i > 1 ? markers[i - 2] : WarpMarker { 0, 0 };
                const auto lead = std::max (ms (2.0), std::min ({ ms (40.0), (a.target - previous.target) / 3, (a.source - previous.source) / 3 }));
                const auto body = std::min ({ ms (45.0), wanted / 2, recorded / 2 });
                copyOriginal (a.target - lead, a.target + body, a.target - a.source, lead / 2, std::max<std::int64_t> (1, body * 2 / 3));
            }
        }
        return out;
    }
}
