#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace amt::dsp::fx
{
    /** Biquad (RBJ cookbook), forma directa transpuesta II. */
    struct Biquad
    {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
        float z1 = 0.0f, z2 = 0.0f;

        float process (float x) noexcept
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }

        void reset() noexcept { z1 = z2 = 0.0f; }

        enum class Kind { lowPass, highPass, bandPass, peak, lowShelf, highShelf };

        void set (Kind kind, double sampleRate, double freq, double q, double gainDb = 0.0) noexcept
        {
            freq = std::clamp (freq, 10.0, sampleRate * 0.45);
            const double w = 2.0 * std::numbers::pi * freq / sampleRate;
            const double cw = std::cos (w), sw = std::sin (w);
            const double alpha = sw / (2.0 * q);
            const double A = std::pow (10.0, gainDb / 40.0);
            double nb0 = 1, nb1 = 0, nb2 = 0, na0 = 1, na1 = 0, na2 = 0;

            switch (kind)
            {
                case Kind::lowPass:  nb0 = (1 - cw) / 2; nb1 = 1 - cw; nb2 = (1 - cw) / 2; na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha; break;
                case Kind::highPass: nb0 = (1 + cw) / 2; nb1 = -(1 + cw); nb2 = (1 + cw) / 2; na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha; break;
                case Kind::bandPass: nb0 = alpha; nb1 = 0; nb2 = -alpha; na0 = 1 + alpha; na1 = -2 * cw; na2 = 1 - alpha; break;
                case Kind::peak:     nb0 = 1 + alpha * A; nb1 = -2 * cw; nb2 = 1 - alpha * A; na0 = 1 + alpha / A; na1 = -2 * cw; na2 = 1 - alpha / A; break;
                case Kind::lowShelf:
                {
                    const double s = 2 * std::sqrt (A) * alpha;
                    nb0 = A * ((A + 1) - (A - 1) * cw + s); nb1 = 2 * A * ((A - 1) - (A + 1) * cw); nb2 = A * ((A + 1) - (A - 1) * cw - s);
                    na0 = (A + 1) + (A - 1) * cw + s; na1 = -2 * ((A - 1) + (A + 1) * cw); na2 = (A + 1) + (A - 1) * cw - s;
                    break;
                }
                case Kind::highShelf:
                {
                    const double s = 2 * std::sqrt (A) * alpha;
                    nb0 = A * ((A + 1) + (A - 1) * cw + s); nb1 = -2 * A * ((A - 1) + (A + 1) * cw); nb2 = A * ((A + 1) + (A - 1) * cw - s);
                    na0 = (A + 1) - (A - 1) * cw + s; na1 = 2 * ((A - 1) - (A + 1) * cw); na2 = (A + 1) - (A - 1) * cw - s;
                    break;
                }
            }

            b0 = static_cast<float> (nb0 / na0); b1 = static_cast<float> (nb1 / na0); b2 = static_cast<float> (nb2 / na0);
            a1 = static_cast<float> (na1 / na0); a2 = static_cast<float> (na2 / na0);
        }
    };

    /** Filtro de un polo (suavizado de parámetros, tonos simples). */
    struct OnePole
    {
        float a = 0.0f, y = 0.0f;
        void setCutoff (double sampleRate, double freq) noexcept
        {
            a = static_cast<float> (std::exp (-2.0 * std::numbers::pi * std::clamp (freq, 1.0, sampleRate * 0.45) / sampleRate));
        }
        void setTime (double sampleRate, double seconds) noexcept
        {
            a = static_cast<float> (std::exp (-1.0 / (std::max (seconds, 1.0e-5) * sampleRate)));
        }
        float lowPass (float x) noexcept { y = x + a * (y - x); return y; }
        void reset (float v = 0.0f) noexcept { y = v; }
    };

    /**
        Sobremuestreo x2 con filtro de media banda FIR (fase lineal), para que
        las saturaciones no generen aliasing audible. Subir y bajar retrasa 'latency' muestras justas.
    */
    class Oversampler2x
    {
    public:
        static constexpr int latency = 15;

        Oversampler2x();

        /** Sube una muestra a dos (up[0], up[1]). */
        void up (float x, float* out2) noexcept;
        /** Baja dos muestras a una. */
        float down (const float* in2) noexcept;
        void reset() noexcept;

    private:
        static constexpr int taps = 2 * latency + 1;
        std::vector<float> coeffs;
        float upHistory[taps] {};
        float downHistory[taps] {};
        int upPos = 0, downPos = 0;
    };

    /** Línea de retardo circular con lectura fraccionaria (interpolación lineal). */
    class DelayLine
    {
    public:
        void setMaxDelay (int samples) { buffer.assign (static_cast<std::size_t> (std::max (4, samples + 2)), 0.0f); pos = 0; }
        void reset() noexcept { std::fill (buffer.begin(), buffer.end(), 0.0f); pos = 0; }
        void push (float x) noexcept { buffer[static_cast<std::size_t> (pos)] = x; pos = (pos + 1) % static_cast<int> (buffer.size()); }

        /** Lee 'delay' muestras atrás (delay >= 1). */
        float read (float delay) const noexcept
        {
            const int size = static_cast<int> (buffer.size());
            delay = std::clamp (delay, 1.0f, static_cast<float> (size - 2));
            const float readPos = static_cast<float> (pos) - delay + static_cast<float> (size);
            const int i0 = static_cast<int> (readPos);
            const float frac = readPos - static_cast<float> (i0);
            const float a = buffer[static_cast<std::size_t> (i0 % size)];
            const float b = buffer[static_cast<std::size_t> ((i0 + 1) % size)];
            return a + (b - a) * frac;
        }

    private:
        std::vector<float> buffer { 0.0f, 0.0f, 0.0f, 0.0f };
        int pos = 0;
    };

    inline float dbToGain (float db) noexcept { return std::pow (10.0f, db / 20.0f); }
    inline float gainToDb (float g) noexcept  { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }
}
