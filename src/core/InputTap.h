#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <vector>

namespace amt
{
    /**
        Cola sin bloqueos (un productor, un consumidor) que lleva la señal de
        entrada mono desde el hilo de audio hasta un hilo de análisis.
        Si el consumidor no lee, las muestras nuevas se descartan.
    */
    class InputTap
    {
    public:
        explicit InputTap (int capacity = 1 << 16);

        /** Hilo de audio. */
        void write (const float* samples, int numSamples) noexcept;

        /** Hilo de análisis. Devuelve el número de muestras leídas. */
        int read (float* destination, int maxSamples) noexcept;

        /** Descarta lo pendiente (hilo de análisis). */
        void clear() noexcept;

        void   setSampleRate (double sr) noexcept { sampleRate.store (sr); }
        double getSampleRate() const noexcept     { return sampleRate.load(); }

    private:
        juce::AbstractFifo fifo;
        std::vector<float> buffer;
        std::atomic<double> sampleRate { 0.0 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InputTap)
    };
}
