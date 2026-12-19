#include "dsp/Fft.h"

#include <cmath>
#include <stdexcept>

namespace amt::dsp
{
    int Fft::nextPowerOfTwo (int n) noexcept
    {
        int p = 1;
        while (p < n && p < (1 << 30))
            p <<= 1;
        return p;
    }

    Fft::Fft (int n) : size (n)
    {
        if (! isPowerOfTwo (n))
            throw std::invalid_argument ("El tamaño de la FFT tiene que ser potencia de dos");
        int bits = 0;
        while ((1 << bits) < n)
            ++bits;
        bitReverse.resize (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if ((i >> b) & 1)
                    r |= 1 << (bits - 1 - b);
            bitReverse[static_cast<size_t> (i)] = r;
        }
        const double pi = std::acos (-1.0);
        twiddles.resize (static_cast<size_t> (n / 2));
        for (int k = 0; k < n / 2; ++k)
            twiddles[static_cast<size_t> (k)] = std::polar (1.0, -2.0 * pi * k / n);
    }

    void Fft::forward (std::vector<std::complex<double>>& data) const
    {
        if (static_cast<int> (data.size()) != size)
            throw std::invalid_argument ("Tamaño de datos distinto al de la FFT");
        for (int i = 0; i < size; ++i)
        {
            const int r = bitReverse[static_cast<size_t> (i)];
            if (r > i)
                std::swap (data[static_cast<size_t> (i)], data[static_cast<size_t> (r)]);
        }
        for (int len = 2; len <= size; len <<= 1)
        {
            const int half = len / 2;
            const int step = size / len;
            for (int start = 0; start < size; start += len)
                for (int k = 0; k < half; ++k)
                {
                    const auto w = twiddles[static_cast<size_t> (k * step)];
                    auto& a = data[static_cast<size_t> (start + k)];
                    auto& b = data[static_cast<size_t> (start + k + half)];
                    const auto t = w * b;
                    b = a - t;
                    a += t;
                }
        }
    }

    void Fft::magnitudes (const std::vector<double>& input, std::vector<double>& out) const
    {
        if (static_cast<int> (input.size()) != size)
            throw std::invalid_argument ("Tamaño de datos distinto al de la FFT");
        scratch.resize (static_cast<size_t> (size));
        for (int i = 0; i < size; ++i)
            scratch[static_cast<size_t> (i)] = { input[static_cast<size_t> (i)], 0.0 };
        forward (scratch);
        out.resize (static_cast<size_t> (size / 2 + 1));
        for (int k = 0; k <= size / 2; ++k)
            out[static_cast<size_t> (k)] = std::abs (scratch[static_cast<size_t> (k)]);
    }
}
