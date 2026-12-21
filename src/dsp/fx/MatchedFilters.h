#pragma once

namespace amt::dsp::fx
{
    /** Coeficientes de un biquad (a0 = 1). */
    struct BiquadCoeffs
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    };

    enum class EqShape { bell, lowShelf, highShelf, lowPass, highPass };

    /**
        Filtro de segundo orden que copia la respuesta del filtro analógico también cerca
        de la mitad de la frecuencia de muestreo (método de Vicanek, «Matched Second Order
        Digital Filters», 2016): polos por invarianza al impulso y ceros ajustados para que
        la ganancia coincida con la analógica en 0 Hz, en la frecuencia del filtro y en la
        mitad de la frecuencia de muestreo.

        A diferencia de los filtros del «cookbook» (transformación bilineal), una campana a
        12 kHz no se estrecha ni pierde ganancia a 44,1 kHz y un estante de agudos sube de
        verdad hasta arriba. Si el ajuste no tiene solución (casos extremos), se usa el
        filtro bilineal clásico.

        'q' es la Q de la campana o de los estantes (0,707 = suave) y de los pasos.
    */
    BiquadCoeffs designMatched (EqShape shape, double sampleRate, double freq, double q, double gainDb) noexcept;

    /**
        Paso bajos de primer orden (6 dB por octava) que copia al analógico: su ganancia coincide en
        0 Hz y en la mitad de la frecuencia de muestreo. Devuelve un biquad con b2 = a2 = 0.
    */
    BiquadCoeffs designFirstOrderLowPass (double sampleRate, double freq) noexcept;

    /** Lo mismo con la transformación bilineal (RBJ «Audio EQ Cookbook»). */
    BiquadCoeffs designBilinear (EqShape shape, double sampleRate, double freq, double q, double gainDb) noexcept;

    /** Ganancia (dB) de un biquad digital a la frecuencia 'hz'. */
    double magnitudeDb (const BiquadCoeffs& c, double sampleRate, double hz) noexcept;

    /** Ganancia (dB) del prototipo analógico a la frecuencia 'hz'. */
    double analogMagnitudeDb (EqShape shape, double hz, double freq, double q, double gainDb) noexcept;

    /** Biquad en doble precisión (forma directa transpuesta II). */
    struct BiquadState
    {
        double z1 = 0.0, z2 = 0.0;
        float process (const BiquadCoeffs& c, float in) noexcept
        {
            const double x = in;
            const double y = c.b0 * x + z1;
            z1 = c.b1 * x - c.a1 * y + z2;
            z2 = c.b2 * x - c.a2 * y;
            return static_cast<float> (y);
        }
        void reset() noexcept { z1 = z2 = 0.0; }
    };
}
