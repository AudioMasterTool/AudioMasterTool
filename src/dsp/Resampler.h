#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace amt::dsp
{
    /**
        Conversor de frecuencia de muestreo fuera de línea, de calidad de estudio.

        Sinc con ventana de Kaiser (β = 10, unos 100 dB de rechazo) y 32 pasos por lado a
        la frecuencia más baja. Al bajar la frecuencia el filtro se estrecha: lo que pasa
        de la nueva mitad de la frecuencia de muestreo se elimina en lugar de plegarse
        como un tono falso. Plano hasta el 90 % de esa mitad (19,8 kHz a 44,1 kHz).

        Fuera de la señal se cuenta silencio. No tiene retardo: la muestra k de la salida
        corresponde al instante k / toRate de la entrada.
    */
    class Resampler
    {
    public:
        Resampler (double fromRate, double toRate);

        /** Muestras de salida para 'inputLength' de entrada (redondeo al más cercano). */
        std::int64_t outputLength (std::int64_t inputLength) const noexcept;

        /** Convierte un canal. 'out' debe tener sitio para 'outLength' muestras. */
        void process (const float* in, std::int64_t inLength, float* out, std::int64_t outLength) const noexcept;

        /** Atajo: convierte un canal entero (longitud según outputLength). */
        std::vector<float> process (const float* in, std::int64_t inLength) const;

        bool isIdentity() const noexcept { return identity; }

        static constexpr int zeroCrossings = 32;   // pasos por lado a la frecuencia más baja

    private:
        double step = 1.0;                         // muestras de entrada por muestra de salida
        double scale = 1.0;                        // ancho relativo del filtro (1 al subir; < 1 al bajar)
        double halfWidth = zeroCrossings;          // en muestras de entrada
        bool identity = true;
        std::vector<float> table;                  // núcleo de 0 a zeroCrossings, 'resolution' puntos por paso

        static constexpr int resolution = 2048;
        float kernel (double x) const noexcept;    // x en pasos del filtro (ya escalado)
    };
}
