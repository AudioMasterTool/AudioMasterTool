#include "instruments/InstrumentHost.h"

#include <thread>

namespace amt::instruments
{
    namespace
    {
        // Sitio para el MIDI de un bloque más el pánico completo (16 canales x 128 notas apagadas).
        constexpr std::size_t filteredCapacity = 64 * 1024;

        constexpr std::uint8_t noteOffStatus = 0x80;
        constexpr std::uint8_t noteOnStatus  = 0x90;
        constexpr std::uint8_t controlStatus = 0xb0;
        constexpr std::uint8_t sustainPedal  = 64;
        constexpr std::uint8_t allSoundOff   = 120;
        constexpr std::uint8_t allNotesOff   = 123;
    }

    InstrumentHost::InstrumentHost()
    {
        scratch.setSize (2, 512);
        extraScratch.setSize (2, 512);
        filtered.ensureSize (filteredCapacity);
        chunkMidi.ensureSize (filteredCapacity);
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
        extraScratch.setSize (2, maxBlockSize, false, true, false);
        prepared = true;

        if (owned != nullptr)
            owned->prepare (sampleRate.load(), maxBlockSize);

        // Al reiniciar el dispositivo se descartan los mensajes pendientes (también los de
        // apagar): lo que sonara se corta para que no se quede colgado.
        panicRequested.store (true);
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

        // Las notas encendidas eran del anterior: el nuevo empieza sin ninguna.
        trackingResetRequested.store (true);

        auto previous = std::move (owned);
        owned = std::move (instrument);
        return previous;
    }

    int InstrumentHost::countHeldNotes() const noexcept
    {
        return heldCount;
    }

    void InstrumentHost::resetTracking() noexcept
    {
        for (auto& channel : held)
            channel.fill (false);
        sustain.fill (false);
        heldCount = 0;
    }

    void InstrumentHost::addMessage (std::uint8_t status, std::uint8_t data1, std::uint8_t data2, int sample) noexcept
    {
        const std::uint8_t bytes[3] = { status, data1, data2 };
        filtered.addEvent (bytes, 3, sample);
    }

    void InstrumentHost::filterMidi (const juce::MidiBuffer& midi, bool addPanic) noexcept
    {
        filtered.clear();

        if (addPanic)
        {
            // Primero se apaga una a una cada nota encendida y se suelta el pedal; después,
            // «todo apagado» en los 16 canales para lo que no se haya podido seguir.
            for (int ch = 0; ch < 16; ++ch)
            {
                const auto channel = static_cast<std::uint8_t> (ch);
                for (int note = 0; note < 128; ++note)
                    if (held[static_cast<size_t> (ch)][static_cast<size_t> (note)])
                        addMessage (static_cast<std::uint8_t> (noteOffStatus | channel), static_cast<std::uint8_t> (note), 0, 0);
                addMessage (static_cast<std::uint8_t> (controlStatus | channel), sustainPedal, 0, 0);
                addMessage (static_cast<std::uint8_t> (controlStatus | channel), allNotesOff, 0, 0);
            }
            resetTracking();
        }

        for (const auto metadata : midi)
        {
            const auto* data = metadata.data;
            const int size = metadata.numBytes;
            if (data == nullptr || size <= 0)
                continue;

            const std::uint8_t status = data[0];
            const std::uint8_t type = static_cast<std::uint8_t> (status & 0xf0);
            const auto ch = static_cast<size_t> (status & 0x0f);
            const int sample = metadata.samplePosition;

            if ((type == noteOnStatus || type == noteOffStatus) && size >= 3)
            {
                const auto note = static_cast<size_t> (data[1] & 0x7f);
                const bool on = type == noteOnStatus && data[2] > 0;
                auto& slot = held[ch][note];

                if (on)
                {
                    // Volver a pulsar una nota que no se había soltado: se apaga antes de
                    // encenderla otra vez (una sola voz por nota, como un piano).
                    if (slot)
                        addMessage (static_cast<std::uint8_t> (noteOffStatus | ch), static_cast<std::uint8_t> (note), 0, sample);
                    else
                        ++heldCount;
                    slot = true;
                }
                else if (slot)
                {
                    slot = false;
                    --heldCount;
                }
                // Los apagados se pasan siempre (aunque no conste la nota): nunca sobran.
            }
            else if (type == controlStatus && size >= 3)
            {
                if (data[1] == sustainPedal)
                {
                    sustain[ch] = data[2] >= 64;
                }
                else if (data[1] == allNotesOff || data[1] == allSoundOff)
                {
                    for (auto& n : held[ch])
                    {
                        if (n)
                            --heldCount;
                        n = false;
                    }
                }
            }

            filtered.addEvent (data, size, sample);
        }
    }

    void InstrumentHost::setParameter (int index, float value) noexcept
    {
        audioBusy.store (true, std::memory_order_seq_cst);
        if (auto* instrument = active.load (std::memory_order_seq_cst))
            instrument->setParameter (index, value);
        audioBusy.store (false, std::memory_order_release);
    }

    void InstrumentHost::process (float* const* outputs, int numOutputs, int numSamples, const juce::MidiBuffer& midi,
                                  const ExtraOutput* extra, int numExtra) noexcept
    {
        audioBusy.store (true, std::memory_order_seq_cst);
        auto* instrument = active.load (std::memory_order_seq_cst);

        if (trackingResetRequested.exchange (false) || instrument != lastInstrument)
        {
            resetTracking();
            lastInstrument = instrument;
        }

        if (instrument != nullptr && numOutputs > 0)
        {
            const bool panicNow = panicRequested.exchange (false);
            if (panicNow)
                instrument->allSoundOff();

            filterMidi (midi, panicNow);
            instrument->setTransport (song, songAhead);
            const float targetGain = gain.load();
            const int capacity = scratch.getNumSamples();
            float peak = 0.0f;
            int offset = 0;

            while (offset < numSamples)
            {
                const int chunk = juce::jmin (capacity, numSamples - offset);
                juce::AudioBuffer<float> block (scratch.getArrayOfWritePointers(), 2, chunk);

                if (chunk == numSamples)
                    instrument->process (block, filtered);
                else
                {
                    // Bloque partido: a cada trozo, los mensajes que caen en él
                    chunkMidi.clear();
                    for (const auto m : filtered)
                        if (m.samplePosition >= offset && (m.samplePosition < offset + chunk || offset + chunk >= numSamples))
                            chunkMidi.addEvent (m.data, m.numBytes, juce::jmin (m.samplePosition - offset, chunk - 1));
                    instrument->process (block, chunkMidi);
                }

                // Rampa de volumen para evitar chasquidos al mover el control.
                block.applyGainRamp (0, chunk, smoothedGain, targetGain);
                for (int x = 0; x < numExtra; ++x)
                {
                    juce::AudioBuffer<float> side (extraScratch.getArrayOfWritePointers(), 2, chunk);
                    side.clear();
                    instrument->addExtraOutput (extra[x].index, side);
                    side.applyGainRamp (0, chunk, smoothedGain, targetGain);
                    juce::FloatVectorOperations::add (extra[x].left + offset, side.getReadPointer (0), chunk);
                    juce::FloatVectorOperations::add (extra[x].right + offset, side.getReadPointer (1), chunk);
                }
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
            resetTracking();
        }
        song.finish();
        songAhead = 0;

        audioBusy.store (false, std::memory_order_release);
    }
}
