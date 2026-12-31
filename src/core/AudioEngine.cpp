#include "core/AudioEngine.h"
#include "plugins/RemotePlugin.h"
#include "support/AppLog.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace amt
{
    namespace
    {
        constexpr int scratchSize = 8192;
        constexpr std::size_t maxBlockMidi = 4096;      // mensajes de los teclados en un bloque
    }

    AudioEngine::AudioEngine()
        : monoScratch (static_cast<size_t> (scratchSize), 0.0f)
    {
        midiBlock.ensureSize (maxBlockMidi * 16);
        midiChunk.ensureSize (maxBlockMidi * 16);
        midiSources.reserve (maxBlockMidi);
        studio.setMidiSink (&midiOutputs);
        chunkSources.reserve (maxBlockMidi);
        for (auto& p : channelPeaks)
            p.store (0.0f);
    }

    float AudioEngine::consumeChannelPeak (int index) noexcept
    {
        if (index < 0 || index >= maxMeteredInputs)
            return 0.0f;
        return channelPeaks[static_cast<size_t> (index)].exchange (0.0f);
    }

    AudioEngine::~AudioEngine()
    {
        deviceManager.removeAudioCallback (this);
        deviceManager.closeAudioDevice();
    }

    juce::String AudioEngine::initialise (const juce::XmlElement* savedState)
    {
        // Hasta 2 entradas (afinador / grabación) y 2 salidas estéreo.
        auto error = deviceManager.initialise (2, 2, savedState, true);

        // Si el estado guardado ya no es válido (dispositivo desconectado),
        // se vuelve a intentar con el dispositivo por defecto.
        if (error.isNotEmpty() && savedState != nullptr)
            error = deviceManager.initialise (2, 2, nullptr, true);

        deviceManager.addAudioCallback (this);
        return error;
    }

    void AudioEngine::updateSystemAudio()
    {
        if (studio.wantsSystemAudio() && SystemAudio::isSupported() && deviceSampleRate.load() > 0.0)
            systemAudio.start (deviceSampleRate.load(), deviceBlockSize.load());
        else
            systemAudio.stop();
    }

    std::unique_ptr<juce::XmlElement> AudioEngine::createStateXml() const
    {
        return deviceManager.createStateXml();
    }

    void AudioEngine::audioDeviceAboutToStart (juce::AudioIODevice* device)
    {
        const double sampleRate = device != nullptr ? device->getCurrentSampleRate() : 44100.0;
        const int blockSize = device != nullptr ? device->getCurrentBufferSizeSamples() : 512;
        metronome.prepare (sampleRate);
        inputTap.setSampleRate (sampleRate);
        inputPeak.store (0.0f);
        activeInputs.store (device != nullptr ? device->getActiveInputChannels().countNumberOfSetBits() : 0);
        instrumentLayers.prepare (sampleRate, blockSize);
        studio.prepare (sampleRate, blockSize,
                        device != nullptr ? device->getInputLatencyInSamples() : 0,
                        device != nullptr ? device->getOutputLatencyInSamples() : 0);
        drumMachine.prepare (sampleRate, blockSize);
        scorePlayer.prepare (sampleRate, blockSize);
        practicePlayer.prepare (sampleRate, blockSize);
        analysisPlayer.prepare (sampleRate, blockSize);
        previewPlayer.prepare (sampleRate, blockSize);
        masteringPlayer.prepare (sampleRate, blockSize);
        studioMasteringPlayer.prepare (sampleRate, blockSize);
        editorPlayer.prepare (sampleRate, blockSize);
        editorPlayer.setDirectWhenNeutral (true);
        {
            const juce::ScopedLock sl (editorChainLock);
            editorChain.prepare (sampleRate, std::min (blockSize, studio::StudioEngine::maxChunk));
        }
        deviceSampleRate.store (sampleRate);
        deviceBlockSize.store (blockSize);
        sequencePlayer.prepare (sampleRate, blockSize);
        djEngine.prepare (sampleRate, blockSize);
        midiQueue.clear();
        blockClock.reset();
        outputDelay.store (device != nullptr ? device->getOutputLatencyInSamples() : 0);
        if (device != nullptr)
            support::AppLog::write ("Audio: " + device->getTypeName() + juce::String::fromUTF8 (" · ") + device->getName() + ", "
                                    + juce::String (sampleRate, 0) + " Hz, " + juce::String (blockSize) + " muestras, "
                                    + juce::String (activeInputs.load()) + " entradas, latencia "
                                    + juce::String (device->getInputLatencyInSamples()) + "/" + juce::String (device->getOutputLatencyInSamples()));
    }

    void AudioEngine::audioDeviceStopped()
    {
        latencyProbe.cancel();
        inputTap.setSampleRate (0.0);
        activeInputs.store (0);
        studio.deviceStopped();
        drumMachine.deviceStopped();
        scorePlayer.deviceStopped();
        practicePlayer.deviceStopped();
        analysisPlayer.deviceStopped();
        previewPlayer.deviceStopped();
        masteringPlayer.deviceStopped();
        studioMasteringPlayer.deviceStopped();
        editorPlayer.deviceStopped();
        sequencePlayer.deviceStopped();
        djEngine.deviceStopped();
        deviceSampleRate.store (0.0);
    }

    AudioEngine::EditorChainLease::EditorChainLease (AudioEngine& e)
        : engine (e), lock (e.editorChainLock)
    {
        // El hilo de audio deja de usar la cadena (y se espera a que termine el bloque en curso)
        engine.editorChainOffline.store (true, std::memory_order_seq_cst);
        while (engine.editorChainBusy.load (std::memory_order_seq_cst))
            juce::Thread::yield();
    }

    AudioEngine::EditorChainLease::~EditorChainLease()
    {
        const double sr = engine.deviceSampleRate.load();
        if (sr > 0.0)
            engine.editorChain.prepare (sr, std::min (std::max (32, engine.deviceBlockSize.load()), studio::StudioEngine::maxChunk));
        engine.editorChain.reset();
        engine.editorChainOffline.store (false, std::memory_order_seq_cst);
    }

    void AudioEngine::audioDeviceError (const juce::String& errorMessage)
    {
        support::AppLog::write ("Error del dispositivo de audio: " + errorMessage);
    }

    void AudioEngine::audioDeviceIOCallbackWithContext (const float* const* inputs,
                                                       int numInputs,
                                                       float* const* outputs,
                                                       int numOutputs,
                                                       int numSamples,
                                                       const juce::AudioIODeviceCallbackContext&)
    {
        const juce::ScopedNoDenormals noDenormals;
        plugins::RemotePlugin::markAudioThread();       // a un plugin lento, aquí no se le espera

        for (int ch = 0; ch < numOutputs; ++ch)
            if (outputs[ch] != nullptr)
                juce::FloatVectorOperations::clear (outputs[ch], numSamples);

        if (numInputs > 0 && inputs != nullptr)
            processInput (inputs, numInputs, numSamples);

        // A qué hora le tocaba empezar a este bloque, y a cuál se oirá
        const double sampleRate = deviceSampleRate.load(), now = juce::Time::getMillisecondCounterHiRes();
        const double blockTime = blockClock.next (now, numSamples, sampleRate);
        const double msPerSample = sampleRate > 0.0 ? 1000.0 / sampleRate : 0.0;
        const double heardAt = blockTime + outputDelay.load() * msPerSample;
        midiOutputs.beginBlock (heardAt, sampleRate);

        // MIDI pendiente (dispositivos y teclado en pantalla), cada mensaje en su muestra
        midiBlock.clear();
        midiSources.clear();
        midiQueue.popBlock (blockTime, numSamples, sampleRate, [this] (const midi::MidiEvent& e, int sample)
        {
            if (midiSources.size() < maxBlockMidi)
            {
                midiBlock.addEvent (e.data, e.size, sample);
                midiSources.push_back (e.source);
            }
        });

        // Por trozos: el instrumento y la caja de ritmos se renderizan aparte para que el estudio
        // pueda pasarlos por una pista (efectos y grabación); si ninguna los usa, suenan directos.
        static_assert (studio::StudioEngine::maxChunk <= drums::DrumEngine::maxChunk);
        static_assert (studio::StudioEngine::maxChunk <= score::ScorePlayer::maxChunk);
        static_assert (studio::StudioEngine::maxChunk <= practice::PracticePlayer::maxChunk);
        constexpr int maxChannels = 64;
        float* outputChunk[maxChannels] {};
        const float* inputChunk[maxChannels] {};
        const int usableOutputs = std::min (numOutputs, maxChannels);
        const int usableInputs = inputs != nullptr ? std::min (numInputs, maxChannels) : 0;

        auto addDirect = [&] (const float* left, const float* right, int n)
        {
            if (usableOutputs == 1 && outputChunk[0] != nullptr)
            {
                juce::FloatVectorOperations::addWithMultiply (outputChunk[0], left, 0.5f, n);
                juce::FloatVectorOperations::addWithMultiply (outputChunk[0], right, 0.5f, n);
                return;
            }
            if (usableOutputs > 0 && outputChunk[0] != nullptr) juce::FloatVectorOperations::add (outputChunk[0], left, n);
            if (usableOutputs > 1 && outputChunk[1] != nullptr) juce::FloatVectorOperations::add (outputChunk[1], right, n);
        };

        const bool linked = link.isEnabled();
        for (int offset = 0, n = 0; offset < numSamples; offset += n)
        {
            n = std::min (studio::StudioEngine::maxChunk, numSamples - offset);

            // Con Link, la canción arranca en el mismo tiempo del compás que los demás
            const double chunkHeardAt = heardAt + offset * msPerSample;
            int wait = 0;
            if (const auto start = linked ? studio.pendingPlay() : std::nullopt)
                wait = link.samplesToStart (start->beat, start->bpm, start->beatsPerBar, chunkHeardAt, now, sampleRate);
            studio.holdPlay (wait > 0);
            if (wait > 0)
                n = std::min (n, wait);

            const juce::MidiBuffer* midi = &midiBlock;
            const auto* sources = &midiSources;
            if (offset > 0 || n < numSamples)
            {
                midiChunk.clear();
                chunkSources.clear();
                std::size_t number = 0;
                for (const auto m : midiBlock)
                {
                    if (m.samplePosition >= offset && m.samplePosition < offset + n)
                    {
                        midiChunk.addEvent (m.data, m.numBytes, m.samplePosition - offset);
                        chunkSources.push_back (midiSources[number]);
                    }
                    ++number;
                }
                midi = &midiChunk;
                sources = &chunkSources;
            }

            for (int ch = 0; ch < usableOutputs; ++ch)
                outputChunk[ch] = outputs[ch] != nullptr ? outputs[ch] + offset : nullptr;
            for (int ch = 0; ch < usableInputs; ++ch)
                inputChunk[ch] = inputs[ch] != nullptr ? inputs[ch] + offset : nullptr;

            // Transporte del estudio para este trozo (la caja de ritmos solo lo sigue si se está grabando en una pista)
            const auto transport = studio.beginBlock (n);
            if (linked && transport.playing && transport.beats.samplesPerBeat > 0.0)
                link.follow (transport.beats.beat, 60.0 * sampleRate / transport.beats.samplesPerBeat, transport.beatsPerBar,
                             chunkHeardAt, now, n / sampleRate);
            else if (linked)
                link.idle();

            instrumentScratch.clear (0, n);
            float* instrumentChannels[2] = { instrumentScratch.getWritePointer (0), instrumentScratch.getWritePointer (1) };
            instrumentLayers.process (instrumentChannels, 2, n, *midi);

            float* drumChannels[2] = { drumScratch.getWritePointer (0), drumScratch.getWritePointer (1) };
            drumMachine.process (drumChannels[0], drumChannels[1], n,
                                 { transport.recordsDrums, transport.beats.beat, transport.beatEnd, transport.beats.samplesPerBeat,
                                   transport.beats.changeOffset, transport.beats.changeBeat, transport.beats.samplesPerBeatAfter });

            float* systemChannels[2] = { systemScratch.getWritePointer (0), systemScratch.getWritePointer (1) };
            systemAudio.read (systemChannels[0], systemChannels[1], n);

            const studio::StudioEngine::LiveSources live { instrumentChannels[0], instrumentChannels[1],
                                                          drumChannels[0], drumChannels[1],
                                                          systemChannels[0], systemChannels[1], systemAudio.getLatency(),
                                                          midi, 0, std::numeric_limits<int>::max(), sources->data(), numSamples, offset };
            const int used = studio.process (inputChunk, usableInputs, live, outputChunk, usableOutputs, n);

            if ((used & studio::StudioEngine::usedInstrument) == 0)
                addDirect (instrumentChannels[0], instrumentChannels[1], n);
            if ((used & studio::StudioEngine::usedDrums) == 0)
                addDirect (drumChannels[0], drumChannels[1], n);

            // Partituras: suenan directas (para grabarlas en el estudio se usa "Al estudio")
            float* scoreChannels[2] = { scoreScratch.getWritePointer (0), scoreScratch.getWritePointer (1) };
            scorePlayer.process (scoreChannels[0], scoreChannels[1], n, *midi);
            addDirect (scoreChannels[0], scoreChannels[1], n);

            // Reproductor de práctica (se reutiliza el búfer de la partitura)
            practicePlayer.process (scoreChannels[0], scoreChannels[1], n);
            addDirect (scoreChannels[0], scoreChannels[1], n);
            analysisPlayer.process (scoreChannels[0], scoreChannels[1], n);
            addDirect (scoreChannels[0], scoreChannels[1], n);
            previewPlayer.process (scoreChannels[0], scoreChannels[1], n);
            addDirect (scoreChannels[0], scoreChannels[1], n);
            masteringPlayer.process (scoreChannels[0], scoreChannels[1], n);
            addDirect (scoreChannels[0], scoreChannels[1], n);
            studioMasteringPlayer.process (scoreChannels[0], scoreChannels[1], n);
            addDirect (scoreChannels[0], scoreChannels[1], n);
            editorPlayer.process (scoreChannels[0], scoreChannels[1], n);
            if (editorPreview.load())
            {
                editorChainBusy.store (true, std::memory_order_seq_cst);
                if (! editorChainOffline.load (std::memory_order_seq_cst))
                    editorChain.process (scoreChannels[0], scoreChannels[1], n);
                editorChainBusy.store (false, std::memory_order_seq_cst);
                const float gain = editorPreviewGain.load(), pan = editorPreviewPan.load();
                juce::FloatVectorOperations::multiply (scoreChannels[0], gain * (pan > 0.0f ? 1.0f - pan : 1.0f), n);
                juce::FloatVectorOperations::multiply (scoreChannels[1], gain * (pan < 0.0f ? 1.0f + pan : 1.0f), n);
            }
            addDirect (scoreChannels[0], scoreChannels[1], n);
            sequencePlayer.process (scoreChannels[0], scoreChannels[1], n);
            addDirect (scoreChannels[0], scoreChannels[1], n);
            // Mesa de DJ: máster a 1-2 y auriculares a 3-4 (o dividido)
            djEngine.process (outputChunk, usableOutputs, n, inputChunk, usableInputs);
        }

        metronome.process (outputs, numOutputs, numSamples);

        // Medida de latencia: señal de prueba por las salidas y lo que vuelve por las entradas (sin tocar)
        latencyProbe.process (inputs, numInputs, outputs, numOutputs, numSamples);

        // Protección de altavoces y oídos: un NaN o un infinito (un plugin roto, por ejemplo)
        // sale como silencio, y nada pasa de 0 dBFS (los conversores recortarían igual, pero
        // algunos controladores ASIO dan la vuelta al valor y suena un estallido).
        bool clipped = false;
        for (int ch = 0; ch < numOutputs; ++ch)
        {
            float* o = outputs[ch];
            if (o == nullptr)
                continue;
            for (int i = 0; i < numSamples; ++i)
            {
                const float v = o[i];
                if (! std::isfinite (v) || std::abs (v) > 1.0e6f)
                    o[i] = 0.0f;
                else if (v > 1.0f)  { o[i] = 1.0f;  clipped = true; }
                else if (v < -1.0f) { o[i] = -1.0f; clipped = true; }
            }
        }
        if (clipped)
            outputClips.fetch_add (1, std::memory_order_relaxed);
    }

    void AudioEngine::processInput (const float* const* inputs, int numInputs, int numSamples) noexcept
    {
        // Picos por canal (para la página de dispositivos)
        for (int ch = 0; ch < numInputs && ch < maxMeteredInputs; ++ch)
        {
            if (inputs[ch] == nullptr)
                continue;

            const auto range = juce::FloatVectorOperations::findMinAndMax (inputs[ch], numSamples);
            const float channelPeak = std::max (std::abs (range.getStart()), std::abs (range.getEnd()));

            auto& slot = channelPeaks[static_cast<size_t> (ch)];
            float previousPeak = slot.load();
            while (channelPeak > previousPeak && ! slot.compare_exchange_weak (previousPeak, channelPeak))
            {
            }
        }

        const int selected = analysisInput.load();
        float peak = 0.0f;
        int offset = 0;

        // Se procesa por trozos por si el dispositivo entrega bloques mayores
        // que el búfer reservado (no se reserva memoria en el hilo de audio).
        while (offset < numSamples)
        {
            const int chunk = std::min (scratchSize, numSamples - offset);
            float* mono = monoScratch.data();
            juce::FloatVectorOperations::clear (mono, chunk);

            int used = 0;
            for (int ch = 0; ch < numInputs; ++ch)
            {
                if (inputs[ch] == nullptr || (selected >= 0 && selected < numInputs && ch != selected))
                    continue;
                juce::FloatVectorOperations::add (mono, inputs[ch] + offset, chunk);
                ++used;
            }

            if (used > 1)
                juce::FloatVectorOperations::multiply (mono, 1.0f / static_cast<float> (used), chunk);

            const auto range = juce::FloatVectorOperations::findMinAndMax (mono, chunk);
            peak = std::max ({ peak, std::abs (range.getStart()), std::abs (range.getEnd()) });

            inputTap.write (mono, chunk);
            offset += chunk;
        }

        // Máximo atómico: la interfaz lo lee y lo reinicia con consumeInputPeak().
        float previous = inputPeak.load();
        while (peak > previous && ! inputPeak.compare_exchange_weak (previous, peak))
        {
        }
    }
}
