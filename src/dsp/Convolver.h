#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <vector>

namespace amt::dsp
{
    /** FFT de señales reales en precisión simple, para tiempo real (sin memoria nueva al transformar). C++ puro. */
    class RealFft
    {
    public:
        explicit RealFft (int size);            // potencia de dos, 8 o más

        int getSize() const noexcept { return size; }
        int numBins() const noexcept { return size / 2 + 1; }
        /** in: size muestras; re/im: numBins(). 'work' necesita size muestras. */
        void forward (const float* in, float* re, float* im, float* work) const noexcept;
        /** Inversa ya normalizada. re/im se conservan. */
        void inverse (const float* re, const float* im, float* out, float* work) const noexcept;

    private:
        void transform (float* re, float* im) const noexcept;      // compleja de size/2, en el sitio

        int size, half;
        std::vector<int> bitReverse;
        std::vector<float> twiddleRe, twiddleIm;        // por etapas, seguidos
        std::vector<float> splitRe, splitIm;            // para separar la real de la compleja
    };

    /** Respuesta al impulso preparada (en el dominio de la frecuencia). Se comparte entre canales; no cambia. */
    class ConvolutionKernel
    {
    public:
        explicit ConvolutionKernel (const std::vector<float>& impulse);

        std::size_t length() const noexcept { return impulseLength; }

        static constexpr int block = 128;           // lo que se calcula muestra a muestra y tamaño de los trozos cortos
        static constexpr int ratio = 16;
        static constexpr int bigBlock = block * ratio;

    private:
        friend class Convolver;
        std::size_t impulseLength = 0;
        std::array<float, block> head {};           // del revés, para multiplicar seguido
        int smallParts = 0, bigParts = 0;
        std::vector<float> smallRe, smallIm, bigRe, bigIm;
    };

    /**
        Convolución de un canal con una respuesta de cualquier longitud, sin retardo y con el gasto repartido:

        - las primeras 128 muestras de la respuesta, directamente;
        - hasta 4096, en trozos de 128 con FFT;
        - el resto, en trozos de 2048 que se van calculando a lo largo de los 16 bloques siguientes, para que
          ningún bloque de audio pague de golpe una sala de varios segundos.

        process() no reserva memoria ni bloquea, y reset() no recorre toda la memoria.
    */
    class Convolver
    {
    public:
        explicit Convolver (std::shared_ptr<const ConvolutionKernel> kernel);

        void reset() noexcept;
        /** in y out pueden ser el mismo búfer. */
        void process (const float* in, float* out, int numSamples) noexcept;

    private:
        void finishBlock() noexcept;
        void bigStep (int step) noexcept;

        std::shared_ptr<const ConvolutionKernel> kernel;
        const RealFft& smallFft;
        const RealFft& bigFft;

        std::array<float, 2 * ConvolutionKernel::block> history {};
        std::array<float, ConvolutionKernel::block> ready {};       // lo ya calculado para el bloque en curso
        int pos = 0;

        std::vector<float> lineRe, lineIm;          // espectros de los últimos trozos cortos
        int lineAt = 0, lineFilled = 0;

        std::vector<float> bigHistory, bigLineRe, bigLineIm, bigNow, bigNext, sumRe, sumIm;
        int bigAt = 0, bigFilled = 0, sub = 0;
        bool bigPending = false;                    // hay un trozo largo a medio calcular

        std::vector<float> work, time, accRe, accIm;
    };
}
