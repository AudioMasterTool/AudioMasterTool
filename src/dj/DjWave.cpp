#include "dj/DjWave.h"

#include <algorithm>
#include <cmath>

namespace amt::dj
{
    std::array<std::uint8_t, 3> BandWave::between (double from, double to) const noexcept
    {
        std::array<std::uint8_t, 3> out { 0, 0, 0 };
        const auto n = static_cast<std::ptrdiff_t> (columns.size());
        auto a = static_cast<std::ptrdiff_t> (std::floor (from * columnsPerSecond));
        auto b = std::max (a + 1, static_cast<std::ptrdiff_t> (std::floor (to * columnsPerSecond)));
        a = std::max<std::ptrdiff_t> (0, a);
        b = std::min (b, n);
        for (auto i = a; i < b; ++i)
            for (size_t k = 0; k < 3; ++k)
                out[k] = std::max (out[k], columns[static_cast<size_t> (i)][k]);
        // Vista de lejos: con solo los máximos saldría todo lleno; se mezclan con la media
        if (b - a > 6)
            for (size_t k = 0; k < 3; ++k)
            {
                double sum = 0.0;
                for (auto i = a; i < b; ++i)
                    sum += columns[static_cast<size_t> (i)][k];
                out[k] = static_cast<std::uint8_t> (0.3 * out[k] + 0.7 * sum / static_cast<double> (b - a));
            }
        return out;
    }

    BandWave computeBandWave (const juce::AudioBuffer<float>& audio, double sampleRate)
    {
        BandWave w;
        const int n = audio.getNumSamples();
        if (n <= 0 || sampleRate <= 0.0 || audio.getNumChannels() <= 0)
            return w;
        w.seconds = n / sampleRate;
        const auto count = static_cast<size_t> (std::ceil (w.seconds * BandWave::columnsPerSecond));
        std::vector<std::array<float, 3>> peaks (count, { 0.0f, 0.0f, 0.0f });

        // Dos cortes de 2.º orden en serie (12 dB por octava): graves < 200 Hz < medios < 2,5 kHz < agudos
        auto filter = [sampleRate] (double hz)
        {
            const double k = std::tan (juce::MathConstants<double>::pi * std::min (hz, sampleRate * 0.45) / sampleRate);
            const double q = std::sqrt (2.0);
            const double norm = 1.0 / (1.0 + k * q + k * k);
            struct Coefficients { float lp, hp, a1, a2; };
            return Coefficients { static_cast<float> (k * k * norm), static_cast<float> (norm), static_cast<float> (2.0 * (k * k - 1.0) * norm), static_cast<float> ((1.0 - k * q + k * k) * norm) };
        };
        struct State { float x1 = 0, x2 = 0, y1 = 0, y2 = 0; };
        const auto low = filter (200.0), high = filter (2500.0);
        const auto run = [] (const auto& c, State& s, float x, bool highPass)
        {
            const float sign = highPass ? -2.0f : 2.0f;
            const float y = (highPass ? c.hp : c.lp) * (x + sign * s.x1 + s.x2) - c.a1 * s.y1 - c.a2 * s.y2;
            s.x2 = s.x1; s.x1 = x;
            s.y2 = s.y1; s.y1 = y;
            return y;
        };
        State bass, midLow, midHigh, treble;
        const float* l = audio.getReadPointer (0);
        const float* r = audio.getReadPointer (audio.getNumChannels() > 1 ? 1 : 0);
        const double step = BandWave::columnsPerSecond / sampleRate;
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.5f * (l[i] + r[i]) + 1.0e-20f;
            auto& p = peaks[std::min (count - 1, static_cast<size_t> (i * step))];
            p[0] = std::max (p[0], std::abs (run (low, bass, x, false)));
            p[1] = std::max (p[1], std::abs (run (high, midHigh, run (low, midLow, x, true), false)));
            p[2] = std::max (p[2], std::abs (run (high, treble, x, true)));
        }
        // Misma escala para todo: el 99,5 % de los golpes de graves o medios llega arriba
        std::vector<float> all;
        all.reserve (count);
        for (const auto& p : peaks)
            all.push_back (std::max ({ p[0], p[1], p[2] }));
        const auto at = all.begin() + static_cast<std::ptrdiff_t> (static_cast<double> (all.size() - 1) * 0.995);
        std::nth_element (all.begin(), at, all.end());
        const float top = std::max (*at, 1.0e-4f);
        w.columns.resize (count);
        for (size_t i = 0; i < count; ++i)
            for (size_t k = 0; k < 3; ++k)
                w.columns[i][k] = static_cast<std::uint8_t> (std::min (255.0f, 255.0f * std::pow (peaks[i][k] / top, 0.8f)));
        return w;
    }

    namespace
    {
        constexpr const char* digits = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz-_";
    }

    juce::String miniWave (const BandWave& wave, int size)
    {
        juce::String out;
        if (wave.columns.empty() || size <= 0)
            return out;
        for (int i = 0; i < size; ++i)
        {
            // Media de los picos (no el máximo): en una columna caben varios segundos y si no saldría todo lleno
            const auto a = wave.columns.size() * static_cast<size_t> (i) / static_cast<size_t> (size);
            const auto b = std::max (a + 1, wave.columns.size() * static_cast<size_t> (i + 1) / static_cast<size_t> (size));
            double sum[3] {};
            for (auto k = a; k < b && k < wave.columns.size(); ++k)
                for (size_t c = 0; c < 3; ++c)
                    sum[c] += wave.columns[k][c];
            const double n = 255.0 * static_cast<double> (b - a);
            const int band = sum[2] > sum[1] && sum[2] > sum[0] ? 2 : sum[1] > sum[0] ? 1 : 0;
            const int level = juce::jlimit (0, 20, juce::roundToInt (24.0 * std::max ({ sum[0], sum[1], sum[2] }) / n));
            out << juce::String::charToString (static_cast<juce::juce_wchar> (digits[level * 3 + band]));
        }
        return out;
    }

    std::pair<float, int> miniWaveColumn (const juce::String& mini, int column) noexcept
    {
        if (! juce::isPositiveAndBelow (column, mini.length()))
            return { 0.0f, 0 };
        const int v = juce::String (digits).indexOfChar (mini[column]);
        return v < 0 ? std::pair<float, int> { 0.0f, 0 } : std::pair<float, int> { static_cast<float> (v / 3) / 20.0f, v % 3 };
    }
}
