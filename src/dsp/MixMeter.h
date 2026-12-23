#pragma once

#include "dsp/Fft.h"
#include "dsp/Loudness.h"

#include <array>
#include <complex>
#include <memory>
#include <vector>

namespace amt::dsp
{
    /**
        Mide una señal estéreo entera (C++ puro, con tests): sonoridad, pico, cresta, energía por octava y anchura.
        Para comparar pistas de una mezcla o una canción con otra. No es para el hilo de audio.
    */
    class MixMeter
    {
    public:
        static constexpr int octaves = 10;
        /** 31,5 Hz, 63, 125 ... 16 000. */
        static double octaveCentre (int band) noexcept;
        static constexpr double silence = -100.0;

        struct Result
        {
            double lufs = silence;                  // integrada (EBU R128)
            double peakDb = silence;                // pico de muestra (dBFS)
            double crestDb = 0.0;                   // pico menos RMS
            double width = 0.0;                     // parte de la energía que va en los lados: 0 mono, 0,5 dos canales sin relación
            std::array<double, octaves> octaveDb {};   // energía de cada octava (dBFS)
            std::array<double, octaves> octaveWidth {};
            bool silent() const noexcept { return lufs <= -70.0; }
        };

        /** 'fft' se puede compartir entre medidores (tamaño fftSize). */
        MixMeter (double sampleRate, std::shared_ptr<const Fft> fft);
        static constexpr int fftSize = 8192;

        void process (const float* left, const float* right, int numSamples);
        Result finish();

    private:
        void transform();

        double rate;
        std::shared_ptr<const Fft> fft;
        LoudnessMeter loudness;
        std::vector<double> window;
        std::vector<std::complex<double>> block;    // izquierda en la parte real, derecha en la imaginaria
        std::vector<std::complex<double>> tail;
        int filled = 0;
        double frames = 0.0;
        double power = 0.0, samples = 0.0, peak = 0.0, sidePower = 0.0, midPower = 0.0;
        std::array<double, octaves> mid {}, side {};
    };
}
