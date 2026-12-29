// Convolución por trozos: igual que la directa, con cualquier longitud y tamaño de bloque.
#include "TestFramework.h"
#include "dsp/Convolver.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <random>

using namespace amt::dsp;

namespace
{
    std::vector<float> noise (size_t n, unsigned seed)
    {
        std::mt19937 rng (seed);
        std::normal_distribution<float> d (0.0f, 1.0f);
        std::vector<float> x (n);
        for (auto& v : x)
            v = d (rng);
        return x;
    }
}

TEST_CASE ("Convolución: la FFT real va y vuelve, y coincide con la definición")
{
    for (const int n : { 8, 64, 256, 4096 })
    {
        const RealFft fft (n);
        const auto x = noise (static_cast<size_t> (n), 3);
        std::vector<float> re (static_cast<size_t> (fft.numBins())), im (re), out (x.size()), work (x.size());
        fft.forward (x.data(), re.data(), im.data(), work.data());
        fft.inverse (re.data(), im.data(), out.data(), work.data());
        double worst = 0.0;
        for (size_t i = 0; i < x.size(); ++i)
            worst = std::max (worst, static_cast<double> (std::abs (x[i] - out[i])));
        CHECK (worst < 1.0e-5);
        for (const int k : { 0, 1, n / 4, n / 2 })
        {
            double a = 0.0, b = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double w = 2.0 * 3.14159265358979323846 * static_cast<double> ((static_cast<long long> (k) * i) % n) / n;
                a += static_cast<double> (x[static_cast<size_t> (i)]) * std::cos (w);
                b -= static_cast<double> (x[static_cast<size_t> (i)]) * std::sin (w);
            }
            CHECK (std::abs (a - static_cast<double> (re[static_cast<size_t> (k)])) < 1.0e-3 * std::sqrt (n));
            CHECK (std::abs (b - static_cast<double> (im[static_cast<size_t> (k)])) < 1.0e-3 * std::sqrt (n));
        }
    }
}

TEST_CASE ("Convolución: igual que la directa y sin retardo")
{
    const auto x = noise (14000, 1);
    for (const size_t length : { size_t (1), size_t (100), size_t (128), size_t (129), size_t (1000), size_t (4096), size_t (4097), size_t (9001) })
    {
        const auto h = noise (length, 2);
        std::vector<double> expected (x.size(), 0.0);
        for (size_t i = 0; i < x.size(); ++i)
            for (size_t k = 0; k <= std::min (i, length - 1); ++k)
                expected[i] += static_cast<double> (h[k]) * static_cast<double> (x[i - k]);
        Convolver conv (std::make_shared<ConvolutionKernel> (h));
        for (const int block : { 1, 37, 128, 480, 4096 })
        {
            conv.reset();
            auto y = x;
            for (size_t pos = 0; pos < y.size(); pos += static_cast<size_t> (block))
                conv.process (y.data() + pos, y.data() + pos, static_cast<int> (std::min (static_cast<size_t> (block), y.size() - pos)));
            double worst = 0.0;
            for (size_t i = 0; i < y.size(); ++i)
                worst = std::max (worst, std::abs (static_cast<double> (y[i]) - expected[i]));
            CHECK (worst < 1.0e-4 * std::sqrt (static_cast<double> (length)) + 1.0e-5);
        }
    }
}

TEST_CASE ("Convolución: una sala de 10 s no cuesta casi nada y reparte el gasto")
{
    Convolver conv (std::make_shared<ConvolutionKernel> (noise (480000, 4)));
    auto x = noise (480000, 5);
    double worst = 0.0;
    const auto start = std::chrono::steady_clock::now();
    for (size_t pos = 0; pos + 64 <= x.size(); pos += 64)
    {
        const auto a = std::chrono::steady_clock::now();
        conv.process (x.data() + pos, x.data() + pos, 64);
        worst = std::max (worst, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - a).count());
    }
    const double total = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    std::cout << "    10 s de audio en " << total << " s; peor bloque de 64: " << worst << " ms (dura 1,33)\n";
    CHECK (total < 5.0);
}
