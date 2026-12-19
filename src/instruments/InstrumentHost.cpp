#include "instruments/InstrumentHost.h"

#include <thread>

namespace amt::instruments
{
    InstrumentHost::InstrumentHost()
    {
        scratch.setSize (2, 512);
    }

    InstrumentHost::~InstrumentHost()
    {
        active.store (nullptr);
        while (audioBusy.load())
            std::this_thread::yield();
    }

    void InstrumentHost::prepare (double newSampleRate, int maxBlockSize)
    {
        const juce::ScopedLock sl (prepareLock);

        maxBlockSize = juce::jmax (16, maxBlockSize);
        sampleRate.store (newSampleRate > 0.0 ? newSampleRate : 44100.0);
        blockSize.store (maxBlockSize);
        scratch.setSize (2, maxBlockSize, false, true, false);
        prepared = true;

        if (owned != nullptr)
            owned->prepare (sampleRate.load(), maxBlockSize);
    }

    std::unique_ptr<Instrument> InstrumentHost::setInstrument (std::unique_ptr<Instrument> instrument)
    {
        const juce::ScopedLock sl (prepareLock);

        if (instrument != nullptr)
            instrument->prepare (sampleRate.load(), blockSize.load());

        // Publicar el nuevo y esperar a que el hilo de audio suelte el anterior.
        active.store (instrument.get(), std::memory_order_seq_cst);
        while (audioBusy.load (std::memory_order_seq_cst))
            std::this_thread::yield();

        auto previous = std::move (owned);
        owned = std::move (instrument);
        return previous;
    }

    void InstrumentHost::process (float* const* outputs, int numOutputs, int numSamples, const juce::MidiBuffer& midi) noexcept
    {
        audioBusy.store (true, std::memory_order_seq_cst);
        auto* instrument = active.load (std::memory_order_seq_cst);

        if (instrument != nullptr && numOutputs > 0)
        {
            if (panicRequested.exchange (false))
                instrument->allSoundOff();

            const float targetGain = gain.load();
            const int capacity = scratch.getNumSamples();
            float peak = 0.0f;
            int offset = 0;

            while (offset < numSamples)
            {
                const int chunk = juce::jmin (capacity, numSamples - offset);
                juce::AudioBuffer<float> block (scratch.getArrayOfWritePointers(), 2, chunk);

                // Todo el MIDI del bloque llega al primer trozo (los eventos vienen con posición 0).
                instrument->process (block, offset == 0 ? midi : emptyMidi);

                // Rampa de volumen para evitar chasquidos al mover el control.
                block.applyGainRamp (0, chunk, smoothedGain, targetGain);
                smoothedGain = targetGain;

                for (int ch = 0; ch < numOutputs; ++ch)
                    if (outputs[ch] != nullptr)
                        juce::FloatVectorOperations::add (outputs[ch] + offset, block.getReadPointer (ch % 2), chunk);

                peak = juce::jmax (peak, block.getMagnitude (0, chunk));
                offset += chunk;
            }

            float previous = outputPeak.load();
            while (peak > previous && ! outputPeak.compare_exchange_weak (previous, peak))
            {
            }
        }
        else
        {
            panicRequested.store (false);
        }

        audioBusy.store (false, std::memory_order_release);
    }
}
