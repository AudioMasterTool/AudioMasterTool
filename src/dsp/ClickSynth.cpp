#include "dsp/ClickSynth.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace amt::dsp
{
    namespace
    {
        constexpr double twoPi = 2.0 * std::numbers::pi;

        struct Params
        {
            double durationSeconds;
            double peak;
        };

        Params paramsFor (ClickType type)
        {
            switch (type)
            {
                case ClickType::Accent:      return { 0.060, 0.90 };
                case ClickType::Beat:        return { 0.050, 0.62 };
                case ClickType::Subdivision: return { 0.040, 0.38 };
                case ClickType::count:       break;
            }
            return { 0.05, 0.5 };
        }

        void normalise (std::vector<float>& wave, double peak)
        {
            float maxAbs = 0.0f;
            for (float s : wave)
                maxAbs = std::max (maxAbs, std::abs (s));

            if (maxAbs <= 0.0f)
                return;

            const float gain = static_cast<float> (peak) / maxAbs;
            for (float& s : wave)
                s *= gain;
        }

        /** Envolvente con ataque lineal corto y caída exponencial. */
        double envelope (double t, double attack, double decayTau)
        {
            const double a = t < attack ? t / attack : 1.0;
            return a * std::exp (-t / decayTau);
        }
    }

    std::vector<float> synthesiseClick (ClickSound sound, ClickType type, double sampleRate)
    {
        const auto params = paramsFor (type);
        const auto length = static_cast<size_t> (std::ceil (params.durationSeconds * sampleRate));
        std::vector<float> wave (length, 0.0f);

        const int typeIndex = static_cast<int> (type);

        switch (sound)
        {
            case ClickSound::Electronic:
            {
                static constexpr double freqs[] = { 1760.0, 1318.5, 987.8 };
                const double f = freqs[typeIndex];
                for (size_t i = 0; i < length; ++i)
                {
                    const double t = static_cast<double> (i + 1) / sampleRate; // +1: el clic empieza con señal en la primera muestra
                    wave[i] = static_cast<float> (std::sin (twoPi * f * t) * envelope (t, 0.001, 0.010));
                }
                break;
            }

            case ClickSound::Woodblock:
            {
                // Parciales inarmónicos típicos de una barra de madera percutida.
                static constexpr double freqs[] = { 1250.0, 980.0, 760.0 };
                static constexpr double ratios[]  = { 1.0, 2.76, 5.40 };
                static constexpr double weights[] = { 1.0, 0.45, 0.20 };
                const double f = freqs[typeIndex];

                std::minstd_rand rng (1234u + static_cast<unsigned> (typeIndex));
                std::uniform_real_distribution<double> noise (-1.0, 1.0);

                for (size_t i = 0; i < length; ++i)
                {
                    const double t = static_cast<double> (i + 1) / sampleRate; // +1: el clic empieza con señal en la primera muestra
                    double s = 0.0;
                    for (int p = 0; p < 3; ++p)
                        s += weights[p] * std::sin (twoPi * f * ratios[p] * t) * std::exp (-t / (0.012 / (1.0 + p)));

                    s += 0.35 * noise (rng) * std::exp (-t / 0.0015); // golpe inicial
                    wave[i] = static_cast<float> (s * (t < 0.0005 ? t / 0.0005 : 1.0));
                }
                break;
            }

            case ClickSound::HiHat:
            {
                std::minstd_rand rng (98765u + static_cast<unsigned> (typeIndex));
                std::uniform_real_distribution<double> noise (-1.0, 1.0);
                static constexpr double decays[] = { 0.022, 0.016, 0.010 };

                // Filtro paso alto de un polo (~6 kHz) sobre ruido blanco.
                const double rc = 1.0 / (twoPi * 6000.0);
                const double dt = 1.0 / sampleRate;
                const double alpha = rc / (rc + dt);
                double prevIn = 0.0, prevOut = 0.0;

                for (size_t i = 0; i < length; ++i)
                {
                    const double t = static_cast<double> (i + 1) / sampleRate; // +1: el clic empieza con señal en la primera muestra
                    const double in = noise (rng);
                    const double out = alpha * (prevOut + in - prevIn);
                    prevIn = in;
                    prevOut = out;
                    wave[i] = static_cast<float> (out * envelope (t, 0.0005, decays[typeIndex]));
                }
                break;
            }

            case ClickSound::count:
                break;
        }

        // Fundido final de 2 ms para evitar chasquidos al cortar la muestra.
        const auto fade = std::min (length, static_cast<size_t> (0.002 * sampleRate));
        for (size_t i = 0; i < fade; ++i)
            wave[length - 1 - i] *= static_cast<float> (i) / static_cast<float> (fade);

        normalise (wave, params.peak);
        return wave;
    }
}
