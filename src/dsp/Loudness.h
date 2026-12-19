#pragma once

#include <cstddef>
#include <functional>
#include <optional>

#include "dsp/fx/Filters.h"

#include <array>
#include <cstdint>
#include <vector>

namespace amt::dsp
{
    /**
        Sonoridad según ITU-R BS.1770-4 / EBU R128 (C++ puro, con tests):
        ponderación K, sonoridad momentánea (400 ms), a corto plazo (3 s), integrada (con las
        puertas absoluta de -70 LUFS y relativa de -10 LU) y pico real (sobremuestreo x4).

        No reserva memoria después de prepare(): sirve en el hilo de audio. La integrada se
        calcula con un histograma de bloques (0,1 LU), así que no guarda el audio.
    */
    class LoudnessMeter
    {
    public:
        void prepare (double sampleRate);
        void reset() noexcept;
        /** Sin pico real (el sobremuestreo es lo más caro): para mediciones repetidas fuera de tiempo real. */
        void setTruePeakEnabled (bool enabled) noexcept { measureTruePeak = enabled; }

        /** Estéreo (right puede ser igual a left para mono: cuenta como dos canales iguales). */
        void process (const float* left, const float* right, int numSamples) noexcept;

        static constexpr double silence = -100.0;
        double momentaryLufs() const noexcept;
        double shortTermLufs() const noexcept;
        double integratedLufs() const noexcept;
        double truePeakDb() const noexcept;
        double samplePeakDb() const noexcept;

    private:
        struct Channel
        {
            fx::Biquad shelf, highPass;
            std::array<float, 16> history {};   // para el pico real
            int historyPos = 0;
        };

        void finishSubBlock() noexcept;
        float truePeakOf (Channel& c, float x) noexcept;

        double sampleRate = 48000.0;
        std::array<Channel, 2> channels;
        int subBlockLength = 4800;              // 100 ms
        int subBlockFill = 0;
        double subBlockPower = 0.0;
        std::array<double, 30> subBlocks {};    // últimos 3 s en trozos de 100 ms
        int subBlockCount = 0, subBlockHead = 0;

        static constexpr int histogramBins = 1000;   // -70 ... +30 LUFS, 0,1 LU
        std::array<double, histogramBins> binPower {};
        std::array<std::uint32_t, histogramBins> binCount {};
        double peak = 0.0, truePeak = 0.0;
        bool measureTruePeak = true;
    };

    /**
        Rango de sonoridad (LRA, EBU Tech 3342) a partir de valores de sonoridad a corto plazo
        tomados al menos 10 veces por segundo: puerta absoluta de -70 LUFS, relativa de -20 LU
        bajo la media (en potencia) de lo que pasa la absoluta, y diferencia entre los
        percentiles 95 y 10 (con interpolación lineal). 0 si no hay valores suficientes.
    */
    double loudnessRange (std::vector<double> shortTermLufs);

    /** Resumen de la sonoridad de un audio completo (EBU R128). */
    struct LoudnessSummary
    {
        double integratedLufs = LoudnessMeter::silence;
        double rangeLu = 0.0;
        double maxShortTermLufs = LoudnessMeter::silence;
        double maxMomentaryLufs = LoudnessMeter::silence;
        double truePeakDb = LoudnessMeter::silence;
        double samplePeakDb = LoudnessMeter::silence;
    };

    /**
        Mide un audio completo. Un solo canal cuenta como mono (BS.1770: no se duplica); con dos
        o más se usan los dos primeros. 'progress' recibe 0..1 y devuelve false para cancelar
        (entonces devuelve std::nullopt).
    */
    std::optional<LoudnessSummary> measureLoudness (const float* const* channels, int numChannels, std::size_t length,
                                                    double sampleRate, const std::function<bool (double)>& progress = {});
}
