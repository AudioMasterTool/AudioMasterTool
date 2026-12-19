#include "dsp/DrumSynth.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace amt::dsp
{
    namespace
    {
        constexpr double twoPi = 2.0 * std::numbers::pi;

        /** Ruido blanco determinista (xorshift32). */
        struct Noise
        {
            std::uint32_t state;
            explicit Noise (std::uint32_t seed) : state (seed != 0 ? seed : 0x9e3779b9u) {}
            double next() noexcept
            {
                state ^= state << 13;
                state ^= state >> 17;
                state ^= state << 5;
                return static_cast<double> (state) / 2147483648.0 - 1.0;
            }
        };

        /** Filtro de estado variable de 2 polos (Chamberlin), para el ruido y los metales. */
        struct Svf
        {
            double low = 0.0, band = 0.0, f = 0.1, q = 1.0;
            void set (double sampleRate, double freq, double damping)
            {
                f = std::min (1.4, 2.0 * std::sin (std::numbers::pi * std::min (freq, sampleRate * 0.24) / sampleRate));
                q = damping;
            }
            double highPass (double x) { const double h = x - low - q * band; band += f * h; low += f * band; return h; }
            double bandPass (double x) { const double h = x - low - q * band; band += f * h; low += f * band; return band; }
            double lowPass  (double x) { const double h = x - low - q * band; band += f * h; low += f * band; return low; }
        };

        double envelope (double t, double decay) { return std::exp (-t / decay); }

        /** Bombo o tom: seno con barrido de tono, más un golpe de ruido. */
        void pitchedDrum (std::vector<float>& out, double sr, double startHz, double endHz, double sweep,
                          double decay, double clickLevel, double noiseLevel, std::uint32_t seed)
        {
            Noise noise (seed);
            Svf click;
            click.set (sr, 3500.0, 0.8);
            double phase = 0.0;
            for (size_t i = 0; i < out.size(); ++i)
            {
                const double t = static_cast<double> (i) / sr;
                const double freq = endHz + (startHz - endHz) * std::exp (-t / sweep);
                phase += twoPi * freq / sr;
                double v = std::sin (phase) * envelope (t, decay);
                v += clickLevel * click.bandPass (noise.next()) * envelope (t, 0.004);
                v += noiseLevel * noise.next() * envelope (t, decay * 0.25);
                out[i] = static_cast<float> (v);
            }
        }

        /** Suma de osciladores cuadrados de frecuencias inarmónicas (charles y platos tipo 808). */
        double metal (std::array<double, 6>& phases, const std::array<double, 6>& freqs, double sr)
        {
            double sum = 0.0;
            for (size_t k = 0; k < phases.size(); ++k)
            {
                phases[k] += freqs[k] / sr;
                phases[k] -= std::floor (phases[k]);
                sum += phases[k] < 0.5 ? 1.0 : -1.0;
            }
            return sum / 6.0;
        }

        void normalise (std::vector<float>& v, float peak)
        {
            float m = 0.0f;
            for (float x : v)
                m = std::max (m, std::abs (x));
            if (m > 1.0e-9f)
                for (auto& x : v)
                    x *= peak / m;

            // Fundido final de 5 ms para que no haya chasquido al terminar.
            const size_t fade = std::min<size_t> (v.size(), 240);
            for (size_t i = 0; i < fade; ++i)
                v[v.size() - 1 - i] *= static_cast<float> (i) / static_cast<float> (fade);
        }
    }

    const char* drumSoundName (DrumSound s) noexcept
    {
        switch (s)
        {
            case DrumSound::kick:       return "Bombo";
            case DrumSound::snare:      return "Caja";
            case DrumSound::rim:        return "Aro";
            case DrumSound::clap:       return "Palmas";
            case DrumSound::hatClosed:  return "Charles cerrado";
            case DrumSound::hatPedal:   return "Charles pedal";
            case DrumSound::hatOpen:    return "Charles abierto";
            case DrumSound::tomLow:     return "Tom base";
            case DrumSound::tomMid:     return "Tom medio";
            case DrumSound::tomHigh:    return "Tom alto";
            case DrumSound::crash:      return "Crash";
            case DrumSound::ride:       return "Ride";
            case DrumSound::rideBell:   return "Campana ride";
            case DrumSound::cowbell:    return "Cencerro";
            case DrumSound::tambourine: return "Pandereta";
            case DrumSound::shaker:     return "Shaker";
            case DrumSound::count:      break;
        }
        return "";
    }

    const char* kitStyleName (KitStyle s) noexcept
    {
        switch (s)
        {
            case KitStyle::acoustic: return "Kit acústico (sintetizado)";
            case KitStyle::tr808:    return "Kit analógico 808";
            case KitStyle::tr909:    return "Kit analógico 909";
            case KitStyle::count:    break;
        }
        return "";
    }

    int generalMidiNote (DrumSound s) noexcept
    {
        switch (s)
        {
            case DrumSound::kick:       return 36;
            case DrumSound::snare:      return 38;
            case DrumSound::rim:        return 37;
            case DrumSound::clap:       return 39;
            case DrumSound::hatClosed:  return 42;
            case DrumSound::hatPedal:   return 44;
            case DrumSound::hatOpen:    return 46;
            case DrumSound::tomLow:     return 43;
            case DrumSound::tomMid:     return 47;
            case DrumSound::tomHigh:    return 50;
            case DrumSound::crash:      return 49;
            case DrumSound::ride:       return 51;
            case DrumSound::rideBell:   return 53;
            case DrumSound::cowbell:    return 56;
            case DrumSound::tambourine: return 54;
            case DrumSound::shaker:     return 70;   // maracas en GM
            case DrumSound::count:      break;
        }
        return 36;
    }

    std::optional<DrumSound> soundForGeneralMidiNote (int note) noexcept
    {
        for (int s = 0; s < static_cast<int> (DrumSound::count); ++s)
            if (generalMidiNote (static_cast<DrumSound> (s)) == note)
                return static_cast<DrumSound> (s);
        return std::nullopt;
    }

    int chokeGroup (DrumSound s) noexcept
    {
        return (s == DrumSound::hatClosed || s == DrumSound::hatPedal || s == DrumSound::hatOpen) ? 1 : 0;
    }

    std::vector<float> synthesiseDrum (DrumSound sound, KitStyle style, double sr)
    {
        if (sr <= 0.0)
            return {};

        const bool k808 = style == KitStyle::tr808;
        const bool k909 = style == KitStyle::tr909;
        const auto seed = static_cast<std::uint32_t> (0x1234567u + static_cast<unsigned> (sound) * 7919u + static_cast<unsigned> (style) * 104729u);
        auto length = [sr] (double seconds) { return std::vector<float> (static_cast<size_t> (seconds * sr), 0.0f); };

        // Frecuencias inarmónicas de los metales (relaciones del 808)
        const std::array<double, 6> hatFreqs { 205.3, 304.4, 369.6, 522.7, 540.0, 800.0 };

        std::vector<float> out;
        switch (sound)
        {
            case DrumSound::kick:
                if (k808)      { out = length (1.2); pitchedDrum (out, sr, 110.0, 48.0, 0.03, 0.45, 0.2, 0.0, seed); }
                else if (k909) { out = length (0.6); pitchedDrum (out, sr, 230.0, 52.0, 0.018, 0.18, 0.9, 0.02, seed); }
                else           { out = length (0.6); pitchedDrum (out, sr, 140.0, 55.0, 0.025, 0.16, 0.6, 0.05, seed); }
                for (auto& x : out)
                    x = static_cast<float> (std::tanh (1.6 * x));   // algo de saturación: más pegada
                break;

            case DrumSound::tomLow:
            case DrumSound::tomMid:
            case DrumSound::tomHigh:
            {
                const double base = sound == DrumSound::tomLow ? 90.0 : (sound == DrumSound::tomMid ? 130.0 : 180.0);
                out = length (0.8);
                pitchedDrum (out, sr, base * (k808 ? 1.3 : 1.6), base, k808 ? 0.08 : 0.04, k808 ? 0.3 : 0.22,
                             0.3, k808 ? 0.0 : 0.08, seed);
                break;
            }

            case DrumSound::snare:
            {
                out = length (0.45);
                Noise noise (seed);
                Svf hp, bp;
                hp.set (sr, k909 ? 1800.0 : 1200.0, 0.9);
                bp.set (sr, 5000.0, 1.2);
                const double tone1 = k808 ? 238.0 : 185.0, tone2 = k808 ? 476.0 : 330.0;
                const double noiseDecay = k808 ? 0.11 : (k909 ? 0.16 : 0.14);
                const double toneDecay = k808 ? 0.09 : 0.06;
                for (size_t i = 0; i < out.size(); ++i)
                {
                    const double t = static_cast<double> (i) / sr;
                    const double tone = (std::sin (twoPi * tone1 * t) + 0.6 * std::sin (twoPi * tone2 * t)) * envelope (t, toneDecay);
                    const double n = noise.next();
                    const double rattle = 0.7 * hp.highPass (n) + 0.3 * bp.bandPass (n);
                    out[i] = static_cast<float> (0.55 * tone + (k808 ? 0.6 : 0.9) * rattle * envelope (t, noiseDecay));
                }
                break;
            }

            case DrumSound::rim:
            {
                out = length (0.08);
                for (size_t i = 0; i < out.size(); ++i)
                {
                    const double t = static_cast<double> (i) / sr;
                    out[i] = static_cast<float> ((std::sin (twoPi * 1700.0 * t) + 0.7 * std::sin (twoPi * 470.0 * t)) * envelope (t, 0.012));
                }
                break;
            }

            case DrumSound::clap:
            {
                out = length (0.5);
                Noise noise (seed);
                Svf bp;
                bp.set (sr, 1200.0, 0.6);
                for (size_t i = 0; i < out.size(); ++i)
                {
                    const double t = static_cast<double> (i) / sr;
                    // Tres palmadas casi simultáneas y una cola
                    double env = 0.0;
                    for (double start : { 0.0, 0.011, 0.023 })
                        if (t >= start)
                            env = std::max (env, envelope (t - start, 0.006));
                    if (t >= 0.031)
                        env = std::max (env, 0.8 * envelope (t - 0.031, k909 ? 0.11 : 0.08));
                    out[i] = static_cast<float> (bp.bandPass (noise.next()) * env);
                }
                break;
            }

            case DrumSound::hatClosed:
            case DrumSound::hatPedal:
            case DrumSound::hatOpen:
            case DrumSound::crash:
            case DrumSound::ride:
            {
                const double decay = sound == DrumSound::hatClosed ? 0.045
                                   : sound == DrumSound::hatPedal  ? 0.03
                                   : sound == DrumSound::hatOpen   ? 0.32
                                   : sound == DrumSound::crash     ? 1.1
                                                                   : 0.9;
                out = length (std::min (3.0, decay * 6.0 + 0.05));
                Noise noise (seed);
                Svf hp, hp2;
                const double cut = sound == DrumSound::ride ? 3000.0 : (sound == DrumSound::crash ? 4000.0 : 7000.0);
                hp.set (sr, cut, 0.7);
                hp2.set (sr, cut, 0.7);
                std::array<double, 6> phases {};
                std::array<double, 6> freqs = hatFreqs;
                const double scale = sound == DrumSound::ride ? 1.2 : (sound == DrumSound::crash ? 1.9 : 1.7);
                for (auto& f : freqs)
                    f *= scale;

                // El kit acústico usa más ruido; los analógicos, más metal.
                const double metalMix = k808 ? 0.85 : (k909 ? 0.6 : 0.35);
                for (size_t i = 0; i < out.size(); ++i)
                {
                    const double t = static_cast<double> (i) / sr;
                    const double src = metalMix * metal (phases, freqs, sr) + (1.0 - metalMix) * noise.next();
                    const double attack = sound == DrumSound::hatPedal ? std::min (1.0, t / 0.004) : 1.0;
                    out[i] = static_cast<float> (hp2.highPass (hp.highPass (src)) * envelope (t, decay) * attack);
                }
                break;
            }

            case DrumSound::rideBell:
            {
                out = length (1.6);
                for (size_t i = 0; i < out.size(); ++i)
                {
                    const double t = static_cast<double> (i) / sr;
                    out[i] = static_cast<float> ((std::sin (twoPi * 720.0 * t) + 0.7 * std::sin (twoPi * 1083.0 * t)
                                                  + 0.4 * std::sin (twoPi * 1594.0 * t)) * envelope (t, 0.35));
                }
                break;
            }

            case DrumSound::cowbell:
            {
                out = length (0.6);
                Svf bp;
                bp.set (sr, 2600.0, 0.7);
                std::array<double, 2> ph {};
                for (size_t i = 0; i < out.size(); ++i)
                {
                    const double t = static_cast<double> (i) / sr;
                    ph[0] += 540.0 / sr; ph[0] -= std::floor (ph[0]);
                    ph[1] += 800.0 / sr; ph[1] -= std::floor (ph[1]);
                    const double sq = (ph[0] < 0.5 ? 1.0 : -1.0) + (ph[1] < 0.5 ? 1.0 : -1.0);
                    const double env = t < 0.02 ? envelope (t, 0.01) * 0.6 + 0.4 : 0.4 * envelope (t - 0.02, 0.12) + 0.6 * envelope (t, 0.01);
                    out[i] = static_cast<float> ((0.6 * sq + bp.bandPass (sq)) * env);
                }
                break;
            }

            case DrumSound::tambourine:
            case DrumSound::shaker:
            {
                const bool tamb = sound == DrumSound::tambourine;
                out = length (tamb ? 0.4 : 0.18);
                Noise noise (seed);
                Svf hp;
                hp.set (sr, tamb ? 8000.0 : 6000.0, 0.8);
                for (size_t i = 0; i < out.size(); ++i)
                {
                    const double t = static_cast<double> (i) / sr;
                    double env = tamb ? envelope (t, 0.09) : std::min (1.0, t / 0.02) * envelope (t, 0.05);
                    if (tamb)
                        env *= 0.7 + 0.3 * std::abs (std::sin (twoPi * 28.0 * t));   // sonajas
                    out[i] = static_cast<float> (hp.highPass (noise.next()) * env);
                }
                break;
            }

            case DrumSound::count:
                break;
        }

        normalise (out, 0.9f);
        return out;
    }
}
