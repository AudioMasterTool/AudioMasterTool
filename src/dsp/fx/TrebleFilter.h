#pragma once

#include "dsp/fx/Effect.h"
#include "dsp/fx/MatchedFilters.h"

#include <array>

namespace amt::dsp::fx
{
    /**
        Filtro de agudos de precisión: corte de 6 a 48 dB por octava (Butterworth) con realce
        opcional en el punto de corte, y un estante de brillo de ±12 dB. La respuesta sigue a la
        analógica hasta arriba (filtros ajustados) y los mandos se mueven sin ruido; al cambiar la
        pendiente se funde del filtro anterior al nuevo.

        «Oír lo quitado» deja solo la diferencia entre la entrada y la salida: sirve para comprobar
        que se quita siseo y no música.
    */
    class TrebleFilter final : public Effect
    {
    public:
        // Índices de los parámetros (el orden del catálogo)
        enum Param { cutSlope, cutFreq, cutPeak, shelfFreq, shelfGain, listen, numParameters };
        using Values = std::array<float, numParameters>;

        static constexpr int maxSections = 5;       // estante + 48 dB/octava (4 biquads)

        TrebleFilter();

        void prepare (double sampleRate, int maxBlockSize) override;
        void reset() noexcept override;
        void process (float* left, float* right, int numSamples) noexcept override;

        /** Respuesta (dB) a la frecuencia 'hz' con esos valores. */
        static double responseDb (const Values& values, double sampleRate, double hz) noexcept;

    private:
        /**
            Biquad en forma directa I (doble precisión): guarda la señal y no productos con los
            coeficientes, así que cambiar la frecuencia sobre la marcha no da saltos (la forma
            transpuesta de BiquadState sí los da al barrer deprisa un corte de mucha pendiente).
        */
        struct Section
        {
            double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
            double process (const BiquadCoeffs& c, double x) noexcept
            {
                const double y = c.b0 * x + c.b1 * x1 + c.b2 * x2 - c.a1 * y1 - c.a2 * y2;
                x2 = x1; x1 = x;
                y2 = y1; y1 = y;
                return y;
            }
            void reset() noexcept { x1 = x2 = y1 = y2 = 0.0; }
        };

        struct Bank
        {
            std::array<BiquadCoeffs, maxSections> coeffs {};
            std::array<std::array<Section, maxSections>, 2> state {};
            int sections = 0;
            float process (int channel, float x) noexcept;
        };

        static void design (Bank& bank, const Values& v, double sampleRate) noexcept;
        void updateFilters() noexcept;

        double sampleRate = 48000.0;
        Values smoothed {}, designed {};
        bool first = true;
        float smoothing = 0.1f, listenCoeff = 0.99f, listenNow = 0.0f;
        Bank current, previous;                     // previous: solo mientras dura el fundido
        int fadeLeft = 0, fadeLength = 1;
    };
}
