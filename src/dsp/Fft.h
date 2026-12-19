#pragma once

#include <complex>
#include <vector>

namespace amt::dsp
{
    /**
        FFT compleja radix-2 (iterativa, en el sitio). C++ puro.
        El tamaño tiene que ser potencia de dos; las tablas se calculan una vez por tamaño.
    */
    class Fft
    {
    public:
        explicit Fft (int size);

        int getSize() const noexcept { return size; }
        /** Transformada directa (sin normalizar). data.size() == getSize(). */
        void forward (std::vector<std::complex<double>>& data) const;
        /** Módulo de los bins 0..size/2 de una señal real (input.size() == getSize()). */
        void magnitudes (const std::vector<double>& input, std::vector<double>& out) const;

        static bool isPowerOfTwo (int n) noexcept { return n > 0 && (n & (n - 1)) == 0; }
        static int nextPowerOfTwo (int n) noexcept;

    private:
        int size;
        std::vector<int> bitReverse;
        std::vector<std::complex<double>> twiddles;
        mutable std::vector<std::complex<double>> scratch;
    };
}
