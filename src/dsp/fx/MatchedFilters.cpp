#include "dsp/fx/MatchedFilters.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace amt::dsp::fx
{
    namespace
    {
        constexpr double pi = std::numbers::pi;

        /** Prototipo analógico normalizado (frecuencia del filtro = 1): n2 s² + n1 s + n0 / d2 s² + d1 s + d0. */
        struct Analog { double n2, n1, n0, d2, d1, d0; };

        Analog prototype (EqShape shape, double q, double gainDb) noexcept
        {
            const double A = std::pow (10.0, gainDb / 40.0);
            const double sa = std::sqrt (A);
            switch (shape)
            {
                case EqShape::bell:      return { 1.0, A / q, 1.0, 1.0, 1.0 / (A * q), 1.0 };
                case EqShape::lowShelf:  return { A, A * sa / q, A * A, A, sa / q, 1.0 };
                case EqShape::highShelf: return { A * A, A * sa / q, A, 1.0, sa / q, A };
                case EqShape::lowPass:   return { 0.0, 0.0, 1.0, 1.0, 1.0 / q, 1.0 };
                case EqShape::highPass:  return { 1.0, 0.0, 0.0, 1.0, 1.0 / q, 1.0 };
            }
            return { 0.0, 0.0, 1.0, 0.0, 0.0, 1.0 };
        }

        /** |H(jΩ)|² del prototipo (Ω en unidades de la frecuencia del filtro). */
        double analogPower (const Analog& a, double omega) noexcept
        {
            const std::complex<double> s (0.0, omega);
            const auto num = a.n2 * s * s + a.n1 * s + a.n0;
            const auto den = a.d2 * s * s + a.d1 * s + a.d0;
            return std::norm (num) / std::max (std::norm (den), 1.0e-300);
        }
    }

    double analogMagnitudeDb (EqShape shape, double hz, double freq, double q, double gainDb) noexcept
    {
        const auto a = prototype (shape, std::max (q, 0.01), gainDb);
        return 10.0 * std::log10 (std::max (analogPower (a, hz / std::max (freq, 1.0e-6)), 1.0e-30));
    }

    double magnitudeDb (const BiquadCoeffs& c, double sampleRate, double hz) noexcept
    {
        const double w = 2.0 * pi * hz / sampleRate;
        const std::complex<double> z1 = std::polar (1.0, -w);
        const auto z2 = z1 * z1;
        const auto num = c.b0 + c.b1 * z1 + c.b2 * z2;
        const auto den = 1.0 + c.a1 * z1 + c.a2 * z2;
        return 20.0 * std::log10 (std::max (std::abs (num) / std::max (std::abs (den), 1.0e-300), 1.0e-15));
    }

    BiquadCoeffs designBilinear (EqShape shape, double sampleRate, double freq, double q, double gainDb) noexcept
    {
        freq = std::clamp (freq, 1.0, sampleRate * 0.49);
        q = std::max (q, 0.01);
        const double w = 2.0 * pi * freq / sampleRate;
        const double cw = std::cos (w), sw = std::sin (w);
        const double alpha = sw / (2.0 * q);
        const double A = std::pow (10.0, gainDb / 40.0);
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
        switch (shape)
        {
            case EqShape::lowPass:  b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case EqShape::highPass: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;
            case EqShape::bell:     b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;
            case EqShape::lowShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s);
                a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s;
                break;
            }
            case EqShape::highShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s);
                a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s;
                break;
            }
        }
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    BiquadCoeffs designFirstOrderLowPass (double sampleRate, double freq) noexcept
    {
        freq = std::clamp (freq, 1.0, sampleRate * 0.49);
        const double pole = std::exp (-2.0 * pi * freq / sampleRate);
        const double nyquistRatio = 0.5 * sampleRate / freq;
        const double nyquistGain = 1.0 / std::sqrt (1.0 + nyquistRatio * nyquistRatio);
        // H(z) = (b0 + b1 z⁻¹) / (1 - pole z⁻¹), con H = 1 en 0 Hz y nyquistGain arriba
        const double sum = 1.0 - pole, difference = nyquistGain * (1.0 + pole);
        return { 0.5 * (sum + difference), 0.5 * (sum - difference), 0.0, -pole, 0.0 };
    }

    BiquadCoeffs designMatched (EqShape shape, double sampleRate, double freq, double q, double gainDb) noexcept
    {
        q = std::max (q, 0.025);
        freq = std::clamp (freq, 1.0, sampleRate * 0.49);
        const double w0 = 2.0 * pi * freq / sampleRate;
        const auto a = prototype (shape, q, gainDb);

        // Polos: los del prototipo, por invarianza al impulso
        const double poleOmega = std::sqrt (a.d0 / a.d2);                     // en unidades de la frecuencia del filtro
        const double zeta = (a.d1 / a.d2) / (2.0 * poleOmega);
        const double wp = std::min (poleOmega * w0, 0.98 * pi);
        double a1 = 0.0;
        if (zeta <= 1.0)
            a1 = -2.0 * std::exp (-zeta * wp) * std::cos (std::sqrt (1.0 - zeta * zeta) * wp);
        else
            a1 = -2.0 * std::exp (-zeta * wp) * std::cosh (std::sqrt (zeta * zeta - 1.0) * wp);
        const double a2 = std::exp (-2.0 * zeta * wp);

        // Ceros: |H|² = Σ Bi φi / Σ Ai φi, con φ0 = cos²(w/2), φ1 = sin²(w/2), φ2 = 4 φ0 φ1
        const double A0 = (1.0 + a1 + a2) * (1.0 + a1 + a2);
        const double A1 = (1.0 - a1 + a2) * (1.0 - a1 + a2);
        const double A2 = -4.0 * a2;
        const double s = std::sin (w0 / 2.0);
        const double phi1 = s * s, phi0 = 1.0 - phi1, phi2 = 4.0 * phi0 * phi1;
        const double den0 = A0 * phi0 + A1 * phi1 + A2 * phi2;

        const double nyquistOmega = pi / w0;                                   // la mitad de la frecuencia de muestreo
        const double B0 = A0 * analogPower (a, 0.0);
        const double B1 = A1 * analogPower (a, nyquistOmega);
        if (phi2 < 1.0e-9)
            return designBilinear (shape, sampleRate, freq, q, gainDb);
        const double B2 = (analogPower (a, 1.0) * den0 - B0 * phi0 - B1 * phi1) / phi2;

        const double sB0 = std::sqrt (std::max (B0, 0.0)), sB1 = std::sqrt (std::max (B1, 0.0));
        const double W = 0.5 * (sB0 + sB1);
        const double disc = W * W + B2;
        if (disc < 0.0 || ! std::isfinite (disc))
            return designBilinear (shape, sampleRate, freq, q, gainDb);
        const double b0 = 0.5 * (W + std::sqrt (disc));
        const double b2 = W - b0;
        const double b1 = 0.5 * (sB0 - sB1);
        BiquadCoeffs c { b0, b1, b2, a1, a2 };
        if (! std::isfinite (b0) || ! std::isfinite (b1) || ! std::isfinite (b2))
            return designBilinear (shape, sampleRate, freq, q, gainDb);
        return c;
    }
}
