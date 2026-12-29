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

        Si las dos frecuencias son enteras y su relación cabe en pocas fases (44,1 ↔ 48 kHz son
        160), los coeficientes de cada fase se calculan una vez y la conversión es un producto
        escalar por muestra (varias veces más rápido); si no, se interpola en la tabla del núcleo.
    */
    class Resampler
    {
    public:
        Resampler (double fromRate, double toRate);

        /** Muestras de salida para 'inputLength' de entrada (redondeo al más cercano). */
        std::int64_t outputLength (std::int64_t inputLength) const noexcept;

        /** Convierte un canal. 'out' debe tener sitio para 'outLength' muestras. */
        void process (const float* in, std::int64_t inLength, float* out, std::int64_t outLength) const noexcept;

        /**
            Un trozo de la conversión, para señales que no caben en memoria: escribe las muestras de salida desde
            'outFirst'. 'in' son las muestras de entrada desde 'inFirst' ('inCount'); lo que quede fuera cuenta como
            silencio, así que deben estar todas las de inputFor(). El resultado es idéntico al de convertir la señal entera.
        */
        void processPart (const float* in, std::int64_t inFirst, std::int64_t inCount, std::int64_t outFirst, float* out, std::int64_t outCount) const noexcept;
        struct Range { std::int64_t first = 0, end = 0; };
        /** Entrada que hace falta para 'outCount' muestras de salida desde 'outFirst' (puede salirse de la señal). */
        Range inputFor (std::int64_t outFirst, std::int64_t outCount) const noexcept;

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

        // Polifase (relación racional): salida k = entrada desde (k·down)/up con la fase (k·down) % up
        static constexpr std::int64_t maxPhases = 4096;
        std::int64_t up = 0, down = 0;             // 0: sin polifase
        int taps = 0, firstTap = 0;                // coeficientes por fase y desplazamiento del primero
        std::vector<float> phases;                 // up × taps, ya multiplicados por 'scale'
        void processPolyphase (const float* in, std::int64_t inFirst, std::int64_t inCount, std::int64_t outFirst, float* out, std::int64_t outCount) const noexcept;
    };
}
