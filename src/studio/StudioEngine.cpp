#include "studio/StudioEngine.h"
#include "i18n/I18n.h"

#include "dsp/ClickSynth.h"
#include "dsp/Mastering.h"
#include "dsp/fx/Effect.h"
#include "instruments/Instrument.h"
#include "media/WavRepair.h"
#include "dsp/Resampler.h"

#include <algorithm>
#include <cmath>
#include <new>
#include <tuple>

namespace amt::studio
{
    namespace
    {
        constexpr int projectVersion = 1;

        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        const char* sourceKey (TrackSource s) noexcept
        {
            switch (s)
            {
                case TrackSource::none:       return "none";
                case TrackSource::input:      return "input";
                case TrackSource::instrument: return "instrument";
                case TrackSource::drums:      return "drums";
                case TrackSource::midi:       return "midi";
            }
            return "none";
        }

        TrackSource sourceFromKey (const juce::String& key) noexcept
        {
            if (key == "input")      return TrackSource::input;
            if (key == "instrument") return TrackSource::instrument;
            if (key == "drums")      return TrackSource::drums;
            if (key == "midi")       return TrackSource::midi;
            return TrackSource::none;
        }

        void raisePeak (std::atomic<float>& slot, float value) noexcept
        {
            float previous = slot.load();
            while (value > previous && ! slot.compare_exchange_weak (previous, value))
            {
            }
        }

        float peakOf (const float* data, int n) noexcept
        {
            const auto range = juce::FloatVectorOperations::findMinAndMax (data, n);
            return std::max (std::abs (range.getStart()), std::abs (range.getEnd()));
        }

        /** Nombre de archivo seguro a partir del nombre de una pista. */
        juce::String safeFileName (const juce::String& name)
        {
            auto s = juce::File::createLegalFileName (name.trim()).replaceCharacter (' ', '-');
            return s.isEmpty() ? juce::String ("pista") : s.substring (0, 40);
        }
    }

    const char* sourceLabel (TrackSource source) noexcept
    {
        switch (source)
        {
            case TrackSource::none:       return "Solo reproducción";
            case TrackSource::input:      return "Entrada de audio";
            case TrackSource::instrument: return "Instrumento virtual";
            case TrackSource::drums:      return "Caja de ritmos";
            case TrackSource::midi:       return "MIDI (notas)";
        }
        return "";
    }

    MidiInstrument::MidiInstrument()
    {
        buffer.ensureSize (8192);
    }

    StudioEngine::StudioEngine()
    {
        formats.registerBasicFormats();
        writerThread.startThread (juce::Thread::Priority::high);
        trackBuffer.clear();
        mixBuffer.clear();
        for (auto& p : masterPeaks)
            p.store (0.0f);
    }

    StudioEngine::~StudioEngine()
    {
        *alive = false;
        recordSession.publish (nullptr);
        if (pendingTakes != nullptr && pendingTakes->worker.joinable())
            pendingTakes->worker.join();     // sus fichas .amttoma permiten recuperarlas al abrir el proyecto
        arrangement.publish (nullptr);
        writerThread.stopThread (4000);
    }

    juce::Colour StudioEngine::colourForIndex (int index)
    {
        static const juce::uint32 palette[] = { 0xffd08a2e, 0xff3f8f86, 0xffb04a3a, 0xff6d8a3a,
                                                0xff7a5aa0, 0xff3a6aa0, 0xffb8892a, 0xff8a4a6a };
        return juce::Colour (palette[static_cast<size_t> (index) % std::size (palette)]);
    }

    // =====================================================================================
    // Dispositivo
    // =====================================================================================
    void StudioEngine::prepare (double sr, int bs, int inLatency, int outLatency)
    {
        const juce::ScopedLock sl (prepareLock);

        sampleRate.store (sr);
        blockSize.store (bs);
        inputLatency.store (std::max (0, inLatency));
        outputLatency.store (std::max (0, outLatency));

        declickLength.store (std::max (1, static_cast<int> (std::lround (sr * declickSeconds))));
        clickAccent = dsp::synthesiseClick (dsp::ClickSound::Woodblock, dsp::ClickType::Accent, sr);
        clickBeat = dsp::synthesiseClick (dsp::ClickSound::Woodblock, dsp::ClickType::Beat, sr);
        clickVoice = nullptr;
        clickVoicePos = 0;

        for (auto& t : tracks)
        {
            t.chain->prepare (sr, std::min (bs > 0 ? bs : maxChunk, maxChunk));
            if (t.instrument != nullptr)
                t.instrument->host.prepare (sr, maxChunk);
        }
        masterChain->prepare (sr, std::min (bs > 0 ? bs : maxChunk, maxChunk));
        meter.prepare (sr);

        masterGain = masterVolume.load();
        running.store (true);
    }

    void StudioEngine::deviceStopped()
    {
        running.store (false);
        playing.store (false);
        deviceInterrupted.store (true);     // si se estaba grabando, la interfaz cierra las tomas (takeRecordingInterrupted)
    }

    bool StudioEngine::takeRecordingInterrupted() noexcept
    {
        return recordSession.get() != nullptr && deviceInterrupted.exchange (false);
    }

    float StudioEngine::consumeMasterPeak (int channel) noexcept
    {
        return juce::isPositiveAndBelow (channel, 2) ? masterPeaks[static_cast<size_t> (channel)].exchange (0.0f) : 0.0f;
    }

    // =====================================================================================
    // Hilo de audio
    // =====================================================================================
    StudioEngine::Transport StudioEngine::beginBlock() noexcept
    {
        switch (static_cast<Command> (command.exchange (static_cast<int> (Command::none))))
        {
            case Command::play:
                meterReset.store (true);
                position.store (commandPosition.load());
                recordingActive = commandRecord.load();
                recordingLoop = recordingActive && commandRecordLoop.load();
                countingIn = recordingActive && position.load() < recordStartPos.load();
                clickVoice = nullptr;
                playing.store (true);
                break;
            case Command::stop:
                playing.store (false);
                position.store (commandPosition.load());
                recordingActive = false;
                countingIn = false;
                clickVoice = nullptr;
                break;
            case Command::locate:
                position.store (commandPosition.load());
                countingIn = false;
                break;
            case Command::none:
                break;
        }
        return { playing.load() && ! suspended.load(), position.load(), tempo.load() };
    }

    int StudioEngine::process (const float* const* inputs, int numInputs, const LiveSources& live,
                               float* const* outputs, int numOutputs, int numSamples) noexcept
    {
        processing.store (true, std::memory_order_seq_cst);
        if (suspended.load (std::memory_order_seq_cst))
        {
            processing.store (false, std::memory_order_seq_cst);
            return 0;
        }

        const RtPublisher<Arrangement>::Reader arr (arrangement);
        const RtPublisher<RecordSession>::Reader session (recordSession);
        const bool isPlaying = playing.load();
        std::int64_t pos = position.load();
        int used = 0;

        // Bucle: al reproducir, si está activo; al grabar, solo si se graba por tomas
        const auto ls = loopStart.load(), le = loopEnd.load();
        const bool looping = isPlaying && loopsNow() && le - ls >= minClipLength;

        for (int offset = 0; offset < numSamples;)
        {
            int n = std::min (maxChunk, numSamples - offset);
            if (looping && pos < le && pos + n > le)
                n = static_cast<int> (le - pos);
            float* left = mixBuffer.getWritePointer (0);
            float* right = mixBuffer.getWritePointer (1);
            juce::FloatVectorOperations::clear (left, n);
            juce::FloatVectorOperations::clear (right, n);

            const LiveSources chunk {
                live.instrumentLeft != nullptr ? live.instrumentLeft + offset : nullptr,
                live.instrumentRight != nullptr ? live.instrumentRight + offset : nullptr,
                live.drumsLeft != nullptr ? live.drumsLeft + offset : nullptr,
                live.drumsRight != nullptr ? live.drumsRight + offset : nullptr,
                offset == 0 ? live.midi : nullptr      // el MIDI del bloque llega con posición 0
            };
            processChunk (arr.get(), session.get(), inputs, numInputs, offset, chunk,
                          left, right, n, pos, isPlaying, false, used);
            masterChain->process (left, right, n);

            const float target = masterVolume.load();
            mixBuffer.applyGainRamp (0, n, masterGain, target);
            masterGain = target;

            // Sonoridad de lo que sale (sin el metrónomo)
            if (meterReset.exchange (false))
                meter.reset();
            meter.process (left, right, n);

            raisePeak (masterPeaks[0], peakOf (left, n));
            raisePeak (masterPeaks[1], peakOf (right, n));
            processMonitor (left, right, n);

            if (numOutputs == 1 && outputs[0] != nullptr)
            {
                juce::FloatVectorOperations::addWithMultiply (outputs[0] + offset, left, 0.5f, n);
                juce::FloatVectorOperations::addWithMultiply (outputs[0] + offset, right, 0.5f, n);
            }
            else
            {
                if (numOutputs > 0 && outputs[0] != nullptr) juce::FloatVectorOperations::add (outputs[0] + offset, left, n);
                if (numOutputs > 1 && outputs[1] != nullptr) juce::FloatVectorOperations::add (outputs[1] + offset, right, n);
            }

            if (isPlaying)
            {
                renderClick (outputs, numOutputs, offset, n, pos);
                pos += n;
                if (recordingActive && session)
                    session->time += n;
                if (looping && pos == le)
                    pos = ls;
            }
            offset += n;
        }

        if (isPlaying)
            position.store (pos);

        loudMomentary.store (meter.momentaryLufs());
        loudShort.store (meter.shortTermLufs());
        loudIntegrated.store (meter.integratedLufs());
        loudPeak.store (meter.truePeakDb());

        processing.store (false, std::memory_order_seq_cst);
        return used;
    }

    void StudioEngine::TrackKeys::getKey (int trackId, int, const float*& left, const float*& right) const noexcept
    {
        for (size_t i = 0; i < arrangement.tracks.size(); ++i)
            if (arrangement.tracks[i].trackId == trackId && (ready & (1u << i)) != 0)
            {
                left = buffer.getReadPointer (static_cast<int> (2 * i));
                right = buffer.getReadPointer (static_cast<int> (2 * i + 1));
                return;
            }
        left = right = silence.data();
    }

    StudioEngine::ProcessOrder StudioEngine::processOrder (const Arrangement& arr, int onlyTrack) noexcept
    {
        ProcessOrder order;
        const auto count = std::min (arr.tracks.size(), static_cast<size_t> (maxTracks));
        std::array<std::uint32_t, maxTracks> needs {};
        for (size_t i = 0; i < count; ++i)
            arr.tracks[i].chain->visitKeyTracks ([&] (int id)
            {
                for (size_t k = 0; k < count; ++k)
                    if (k != i && arr.tracks[k].trackId == id)
                        needs[i] |= 1u << k;
            });

        // Qué hay que procesar: todas, o una sola y las que necesita (también las de las que necesita)
        std::uint32_t wanted = 0;
        if (onlyTrack < 0)
        {
            for (size_t i = 0; i < count; ++i)
                wanted |= 1u << i;
        }
        else if (static_cast<size_t> (onlyTrack) < count)
        {
            wanted = 1u << static_cast<unsigned> (onlyTrack);
            for (std::uint32_t before = 0; before != wanted;)
            {
                before = wanted;
                for (size_t i = 0; i < count; ++i)
                    if ((wanted & (1u << i)) != 0)
                        wanted |= needs[i];
            }
        }

        // En el orden de siempre, salvo las que esperan a otra. Si hay un círculo (solo en un proyecto
        // editado a mano), se rompe por la primera: su sidechain recibe silencio.
        std::uint32_t done = 0;
        while (done != wanted)
        {
            size_t next = count;
            for (int pass = 0; pass < 2 && next == count; ++pass)
                for (size_t i = 0; i < count && next == count; ++i)
                    if ((wanted & ~done & (1u << i)) != 0 && (pass == 1 || (needs[i] & ~done) == 0))
                        next = i;
            done |= 1u << next;
            order.keys |= needs[next];
            order.index[static_cast<size_t> (order.count++)] = static_cast<int> (next);
        }
        return order;
    }

    void StudioEngine::processChunk (const Arrangement* arr, RecordSession* session,
                                     const float* const* inputs, int numInputs, int inputOffset, const LiveSources& live,
                                     float* mixLeft, float* mixRight, int n, std::int64_t pos, bool isPlaying,
                                     bool forExport, int& used, int onlyTrack) noexcept
    {
        if (arr == nullptr)
            return;

        // Una sola pista (exportar pistas por separado): los solos no cuentan
        bool anySolo = false;
        if (onlyTrack < 0)
            for (const auto& t : arr->tracks)
                anySolo = anySolo || t.controls->solo.load();
        const auto law = static_cast<PanLaw> (panLaw.load());

        float* left = trackBuffer.getWritePointer (0);
        float* right = trackBuffer.getWritePointer (1);

        auto inputPointer = [&] (int channel) -> const float*
        {
            if (inputs == nullptr || ! juce::isPositiveAndBelow (channel, numInputs) || inputs[channel] == nullptr)
                return nullptr;
            return inputs[channel] + inputOffset;
        };

        const auto order = processOrder (*arr, onlyTrack);
        TrackKeys keys (*arr, keyBuffer, zeroBlock);

        for (int step = 0; step < order.count; ++step)
        {
            const auto i = static_cast<size_t> (order.index[static_cast<size_t> (step)]);
            const auto& t = arr->tracks[i];
            auto& c = *t.controls;
            juce::FloatVectorOperations::clear (left, n);
            juce::FloatVectorOperations::clear (right, n);

            Take* take = (! forExport && session != nullptr && i < session->takes.size()) ? session->takes[i].get() : nullptr;
            const bool recordingThis = take != nullptr && recordingActive && isPlaying;
            // Lo que ya había en la pista suena hasta donde se empieza a grabar (y después del tramo, si es solo un tramo)
            const bool replacing = recordingThis && session->capturing (n);

            if (t.midi != nullptr)
            {
                // Pista MIDI: sus notas y lo que se toca pasan por su propio instrumento
                processMidiTrack (t, recordingThis ? take : nullptr, live, left, right, n, pos,
                                  recordingThis ? session->time : pos, isPlaying && ! replacing, forExport);
                if (! forExport && c.armed.load())
                    used |= usedInstrument;     // el teclado suena por la pista, no directo
            }

            // Tomas grabadas (la pista que se está grabando no reproduce las suyas). Se leen
            // adelantadas lo que retrasan sus pedales (afinador, plugins...): así suenan en su sitio.
            // En directo, con fundidos cortos donde la lectura empieza, se para o salta.
            if (! forExport && t.midi == nullptr)
            {
                readTrackDeclicked (t, left, right, n, pos, isPlaying && ! replacing);
            }
            else if (isPlaying && t.midi == nullptr)
            {
                const auto readPos = pos + t.chain->latencySamples();
                // Con bucle, lo que se lee por delante del final del bucle es el principio del bucle
                const auto ls = loopStart.load(), le = loopEnd.load();
                const bool wrap = ! forExport && loopsNow() && le - ls >= minClipLength && pos < le && readPos + n > le;
                if (wrap && readPos < le)
                {
                    const auto first = static_cast<int> (le - readPos);
                    readSegments (t, left, right, 0, readPos, first);
                    readSegments (t, left, right, first, ls, n - first);
                }
                else if (wrap)
                {
                    readSegments (t, left, right, 0, ls + (readPos - le), n);
                }
                else
                {
                    readSegments (t, left, right, 0, readPos, n);
                }
            }

            // Entrada en directo
            const float* liveLeft = nullptr;
            const float* liveRight = nullptr;
            if (! forExport)
            {
                if (t.source == TrackSource::input)
                {
                    liveLeft = inputPointer (t.inputChannel);
                    liveRight = t.stereoInput ? inputPointer (t.inputChannel + 1) : liveLeft;
                    if (liveRight == nullptr)
                        liveRight = liveLeft;
                }
                else if (t.source == TrackSource::instrument && live.instrumentLeft != nullptr && c.armed.load())
                {
                    liveLeft = live.instrumentLeft;
                    liveRight = live.instrumentRight != nullptr ? live.instrumentRight : live.instrumentLeft;
                }
                else if (t.source == TrackSource::drums && live.drumsLeft != nullptr && c.armed.load())
                {
                    liveLeft = live.drumsLeft;
                    liveRight = live.drumsRight != nullptr ? live.drumsRight : live.drumsLeft;
                }
            }

            // Medidor de entrada: con la pista armada se ve lo que se va a grabar (antes de fader y efectos)
            if (liveLeft != nullptr && c.armed.load() && ! forExport)
                raisePeak (c.inputPeak, std::max (peakOf (liveLeft, n), peakOf (liveRight, n)));

            if (liveLeft != nullptr && c.armed.load() && c.monitor.load())
            {
                juce::FloatVectorOperations::add (left, liveLeft, n);
                juce::FloatVectorOperations::add (right, liveRight, n);
            }

            // Armada: el instrumento o la caja suenan solo a través de la pista
            if (t.source == TrackSource::instrument && liveLeft != nullptr)
                used |= usedInstrument;
            if (t.source == TrackSource::drums && liveLeft != nullptr)
                used |= usedDrums;

            // Grabación (en seco, antes de los efectos)
            if (recordingThis && session != nullptr && take->writer != nullptr && t.midi == nullptr)
            {
                auto startIndex = static_cast<int> (std::clamp<std::int64_t> (session->recordStart - session->time, 0, n));
                const auto endIndex = static_cast<int> (take->writeEnd >= session->time + n ? n : std::max<std::int64_t> (0, take->writeEnd - session->time));
                // La parte de la latencia que caería antes del principio del proyecto no se escribe:
                // así el archivo ya empieza donde empieza la toma y no hay que reescribirlo al parar.
                if (take->skipRemaining > 0 && startIndex < endIndex)
                {
                    const auto drop = static_cast<int> (std::min<std::int64_t> (take->skipRemaining, endIndex - startIndex));
                    take->skipRemaining -= drop;
                    startIndex += drop;
                }
                const int count = endIndex - startIndex;
                if (count > 0)
                {
                    const float* channelData[2] = {
                        liveLeft != nullptr ? liveLeft + startIndex : zeroBlock.data(),
                        liveRight != nullptr ? liveRight + startIndex : zeroBlock.data()
                    };   // sin señal (canal desaparecido): silencio, para no desalinear la toma

                    // Si el disco no dio abasto, lo perdido se rellena con silencio en cuanto hay sitio:
                    // la toma queda con un hueco pero en su sitio, sin adelantar todo lo que viene después.
                    while (take->pendingSilence > 0)
                    {
                        const auto gap = static_cast<int> (std::min<std::int64_t> (take->pendingSilence, maxChunk));
                        const float* silence[2] = { zeroBlock.data(), zeroBlock.data() };
                        if (! take->writer->write (silence, gap))
                            break;
                        take->pendingSilence -= gap;
                        take->written.fetch_add (gap);
                    }
                    if (take->pendingSilence == 0 && take->writer->write (channelData, count))
                    {
                        take->written.fetch_add (count);
                    }
                    else
                    {
                        take->pendingSilence += count;
                        take->overflow.store (true);
                    }
                }
            }

            t.chain->process (left, right, n, &keys);

            // La sigue algún sidechain: su señal, antes de volumen y silencio
            if ((order.keys & (1u << i)) != 0)
            {
                keyBuffer.copyFrom (static_cast<int> (2 * i), 0, left, n);
                keyBuffer.copyFrom (static_cast<int> (2 * i + 1), 0, right, n);
                keys.ready |= 1u << i;
            }
            if (onlyTrack >= 0 && static_cast<int> (i) != onlyTrack)
                continue;       // solo hacía falta para el sidechain

            // Volumen, panorama, silencio y solo
            float targetL = 0.0f, targetR = 0.0f;
            if (! c.mute.load() && (! anySolo || c.solo.load()))
            {
                const auto gains = panGains (law, c.volume.load(), c.pan.load());
                targetL = gains.first;
                targetR = gains.second;
            }
            if (c.gainLeft < 0.0f)          // primer trozo de una exportación: el volumen ya está en su sitio
            {
                c.gainLeft = targetL;
                c.gainRight = targetR;
            }
            trackBuffer.applyGainRamp (0, 0, n, c.gainLeft, targetL);
            trackBuffer.applyGainRamp (1, 0, n, c.gainRight, targetR);
            c.gainLeft = targetL;
            c.gainRight = targetR;

            if (! forExport)
            {
                raisePeak (c.peakLeft, peakOf (left, n));
                raisePeak (c.peakRight, peakOf (right, n));
            }

            juce::FloatVectorOperations::add (mixLeft, left, n);
            juce::FloatVectorOperations::add (mixRight, right, n);
        }
    }

    void StudioEngine::readTrackDeclicked (const RtTrack& t, float* left, float* right, int n,
                                           std::int64_t pos, bool reading) noexcept
    {
        auto& c = *t.controls;
        const int fade = std::max (1, declickLength.load());
        constexpr double halfPi = 1.57079632679489661923;
        float* newL = declickBuffer.getWritePointer (0);
        float* newR = declickBuffer.getWritePointer (1);
        float* tailL = declickBuffer.getWritePointer (2);
        float* tailR = declickBuffer.getWritePointer (3);

        int tailStart = 0;              // dónde empieza en este trozo una cola nueva (si la hay)
        bool newTail = false;
        std::int64_t newTailRead = 0;
        int fadeInAt = -1;              // dónde vuelve a empezar el fundido de entrada en este trozo

        if (reading)
        {
            const auto readPos = pos + t.chain->latencySamples();
            if (c.nextRead < 0)
            {
                fadeInAt = 0;                                   // arranca: entra con fundido
            }
            else if (readPos != c.nextRead)
            {
                newTail = true;                                 // salto: lo que sonaba se apaga
                newTailRead = c.nextRead;
                fadeInAt = 0;
            }

            juce::FloatVectorOperations::clear (newL, n);
            juce::FloatVectorOperations::clear (newR, n);
            // Con bucle, lo que se lee por delante del final del bucle es el principio del bucle
            const auto ls = loopStart.load(), le = loopEnd.load();
            const bool wrap = loopsNow() && le - ls >= minClipLength && pos < le && readPos + n > le;
            if (wrap && readPos < le)
            {
                const auto first = static_cast<int> (le - readPos);
                readSegments (t, newL, newR, 0, readPos, first);
                readSegments (t, newL, newR, first, ls, n - first);
                // La vuelta del bucle se cruza: lo que seguía tras el final se apaga y el principio entra
                if (! newTail)
                {
                    newTail = true;
                    tailStart = first;
                    newTailRead = le;
                    fadeInAt = first;
                }
                c.nextRead = ls + (n - first);
            }
            else if (wrap)
            {
                readSegments (t, newL, newR, 0, ls + (readPos - le), n);
                c.nextRead = ls + (readPos - le) + n;
            }
            else
            {
                readSegments (t, newL, newR, 0, readPos, n);
                c.nextRead = readPos + n;
            }

            // Fundido de entrada (seno), solo donde hace falta
            int done = c.fadeInDone;
            bool fading = false;
            for (int i = 0; i < n; ++i)
            {
                if (i == fadeInAt)
                    done = 0;
                if (done < fade)
                {
                    declickGain[static_cast<size_t> (i)] = static_cast<float> (std::sin (halfPi * (done + 0.5) / fade));
                    ++done;
                    fading = true;
                }
                else
                {
                    declickGain[static_cast<size_t> (i)] = 1.0f;
                }
            }
            c.fadeInDone = done;
            if (fading)
            {
                juce::FloatVectorOperations::multiply (newL, declickGain.data(), n);
                juce::FloatVectorOperations::multiply (newR, declickGain.data(), n);
            }
            juce::FloatVectorOperations::add (left, newL, n);
            juce::FloatVectorOperations::add (right, newR, n);
        }
        else if (c.nextRead >= 0)
        {
            newTail = true;                                     // se para: lo que sonaba se apaga
            newTailRead = c.nextRead;
            c.nextRead = -1;
        }

        // Cola que se apaga (coseno): la que venía de antes y, si empieza otra, desde su sitio
        auto renderTail = [&] (int from, int count)
        {
            if (count <= 0)
                return;
            juce::FloatVectorOperations::clear (tailL + from, count);
            juce::FloatVectorOperations::clear (tailR + from, count);
            readSegments (t, tailL, tailR, from, c.tailRead, count);
            for (int k = 0; k < count; ++k)
            {
                const int j = fade - c.tailLeft + k;            // muestras ya apagadas
                const auto g = static_cast<float> (std::cos (halfPi * (j + 0.5) / fade));
                left[from + k] += tailL[from + k] * g;
                right[from + k] += tailR[from + k] * g;
            }
            c.tailRead += count;
            c.tailLeft -= count;
        };

        const int oldUntil = newTail ? tailStart : n;
        if (c.tailLeft > 0)
            renderTail (0, std::min (c.tailLeft, oldUntil));
        if (newTail)
        {
            c.tailRead = newTailRead;
            c.tailLeft = fade;
            renderTail (tailStart, std::min (fade, n - tailStart));
        }
    }

    void StudioEngine::readSegments (const RtTrack& t, float* left, float* right, int destOffset,
                                     std::int64_t readPos, int n) noexcept
    {
        for (const auto& s : t.segments)
        {
            const auto from = std::max (readPos, s.start);
            const auto to = std::min (readPos + n, s.start + s.length);
            if (from >= to)
                continue;

            if (s.clip->isMidi())
                continue;
            const auto count = static_cast<int> (to - from);
            const auto dest = destOffset + static_cast<int> (from - readPos);
            const auto src = static_cast<int> (s.offset + (from - s.start));
            const auto& audio = s.clip->audio;
            const float* l = audio.getReadPointer (0, src);
            const float* r = audio.getReadPointer (audio.getNumChannels() > 1 ? 1 : 0, src);

            // Fundidos: solo se calculan muestra a muestra en sus zonas
            const auto inClip = from - s.placed.start;
            const auto inSegment = from - s.start;
            const bool inCrossfade = (s.xfadeIn > 0 && inSegment < s.xfadeIn)
                                  || (s.xfadeOut > 0 && inSegment + count > s.length - s.xfadeOut);
            const bool inFade = (s.placed.fadeIn > 0 && inClip < s.placed.fadeIn)
                             || (s.placed.fadeOut > 0 && inClip + count > s.placed.length - s.placed.fadeOut)
                             || inCrossfade;
            if (! inFade)
            {
                juce::FloatVectorOperations::addWithMultiply (left + dest, l, s.gain, count);
                juce::FloatVectorOperations::addWithMultiply (right + dest, r, s.gain, count);
                continue;
            }
            for (int i = 0; i < count; ++i)
            {
                float g = clipGainAt (s.placed, inClip + i);
                if (inCrossfade)
                    g *= crossfadeGain (s.length, s.xfadeIn, s.xfadeOut, inSegment + i);
                left[dest + i] += l[i] * g;
                right[dest + i] += r[i] * g;
            }
        }
    }

    void StudioEngine::addScheduledMidi (const RtTrack& t, juce::MidiBuffer& buffer, int destOffset, std::int64_t readPos, int n) noexcept
    {
        auto& mi = *t.midi;
        const int channel = mi.drumChannel.load() ? 9 : 0;
        const auto& ev = t.midiEvents;
        auto it = std::lower_bound (ev.begin(), ev.end(), readPos, [] (const ScheduledMidi& e, std::int64_t p) { return e.position < p; });
        for (; it != ev.end() && it->position < readPos + n; ++it)
        {
            const bool on = (it->status & 0xf0) == 0x90 && it->data2 > 0;
            const std::uint8_t bytes[3] = { static_cast<std::uint8_t> ((it->status & 0xf0) | channel), it->data1, it->data2 };
            buffer.addEvent (bytes, 3, destOffset + static_cast<int> (it->position - readPos));
            mi.sounding[it->data1 & 0x7f] = on;
        }
    }

    void StudioEngine::processMidiTrack (const RtTrack& t, Take* take, const LiveSources& live, float* left, float* right, int n,
                                         std::int64_t pos, std::int64_t recordTime, bool playClips, bool forExport) noexcept
    {
        auto& mi = *t.midi;
        auto& buffer = mi.buffer;
        buffer.clear();
        const int channel = mi.drumChannel.load() ? 9 : 0;
        auto addMessage = [&buffer, channel] (std::uint8_t status, std::uint8_t d1, std::uint8_t d2, int sample)
        {
            const auto type = static_cast<std::uint8_t> (status & 0xf0);
            if (type < 0x80 || type == 0xf0)
                return;                                   // solo mensajes de canal
            const std::uint8_t bytes[3] = { static_cast<std::uint8_t> (type | channel), d1, d2 };
            buffer.addEvent (bytes, (type == 0xc0 || type == 0xd0) ? 2 : 3, sample);
        };

        // Al parar o saltar, se apagan las notas de las tomas que seguían sonando
        if (! playClips || pos != mi.expectedPosition)
            for (int p = 0; p < 128; ++p)
                if (mi.sounding[static_cast<size_t> (p)])
                {
                    addMessage (0x80, static_cast<std::uint8_t> (p), 0, 0);
                    mi.sounding[static_cast<size_t> (p)] = false;
                }

        if (playClips)
        {
            // Adelantadas lo que retrasan los pedales, como el audio. Con bucle, no se lee más allá del final:
            // al volver al principio se apaga todo y se sigue desde allí.
            const auto readPos = pos + t.chain->latencySamples();
            int count = n;
            const auto ls = loopStart.load(), le = loopEnd.load();
            if (! forExport && loopsNow() && le - ls >= minClipLength && pos < le)
                count = static_cast<int> (std::clamp<std::int64_t> (le - readPos, 0, n));
            if (count > 0)
                addScheduledMidi (t, buffer, 0, readPos, count);
            mi.expectedPosition = pos + n;
        }
        else
        {
            mi.expectedPosition = -1;
        }

        if (! forExport)
        {
            // Teclados (armada): suena si se escucha la entrada y se graba si toca. Lo que ya
            // sonaba se puede soltar siempre: si la pista se desarma, deja de escuchar o termina
            // de grabar con una tecla o el pedal pisados, su apagado llega igual al instrumento.
            const bool armed = t.controls->armed.load();
            const bool audible = armed && (t.controls->monitor.load() || take != nullptr);
            if (live.midi != nullptr && (armed || mi.liveHeldCount > 0 || mi.liveSustain))
                for (const auto meta : *live.midi)
                {
                    const auto* d = meta.data;
                    if (meta.numBytes < 1)
                        continue;
                    const std::uint8_t d1 = meta.numBytes > 1 ? d[1] : 0, d2 = meta.numBytes > 2 ? d[2] : 0;
                    const auto type = static_cast<std::uint8_t> (d[0] & 0xf0);
                    const bool noteOn = type == 0x90 && d2 > 0;
                    const bool noteOff = type == 0x80 || (type == 0x90 && d2 == 0);
                    const bool pedal = type == 0xb0 && d1 == 64;
                    const bool everythingOff = type == 0xb0 && (d1 == 120 || d1 == 123);
                    auto& held = mi.liveHeld[static_cast<size_t> (d1 & 0x7f)];

                    bool pass = audible;
                    if (! pass)
                        pass = (noteOff && held) || (pedal && d2 < 64 && mi.liveSustain) || everythingOff;

                    if (pass)
                    {
                        addMessage (d[0], d1, d2, std::clamp (meta.samplePosition, 0, n - 1));
                        if (noteOn && ! held)
                        {
                            held = true;
                            ++mi.liveHeldCount;
                        }
                        else if (noteOff && held)
                        {
                            held = false;
                            --mi.liveHeldCount;
                        }
                        else if (pedal)
                        {
                            mi.liveSustain = d2 >= 64;
                        }
                        else if (everythingOff)
                        {
                            mi.liveHeld.fill (false);
                            mi.liveHeldCount = 0;
                        }
                    }
                    if (take != nullptr && armed)
                    {
                        const auto index = take->midiCount.load (std::memory_order_relaxed);
                        if (index < take->midiMessages.size())
                        {
                            take->midiMessages[index] = { recordTime + meta.samplePosition, d[0], d1, d2 };
                            take->midiCount.store (index + 1, std::memory_order_release);
                        }
                        else
                        {
                            take->overflow.store (true);
                        }
                    }
                }
            // Notas de la interfaz
            mi.notes.popAll ([&] (const midi::MidiEvent& e)
            {
                if (e.size >= 1)
                    addMessage (e.data[0], e.size > 1 ? e.data[1] : 0, e.size > 2 ? e.data[2] : 0, 0);
            });
        }
        if (take != nullptr)
            take->lastPosition.store (recordTime + n);

        float* channels[2] = { left, right };
        mi.host.process (channels, 2, n, buffer);
    }

    void StudioEngine::renderClick (float* const* outputs, int numOutputs, int offset, int n, std::int64_t pos) noexcept
    {
        const double sr = sampleRate.load();
        if (sr <= 0.0 || clickAccent.empty())
            return;

        // Con el metrónomo apagado solo suenan los compases de cuenta previa antes de grabar
        // (no al reproducir, ni al volver atrás o dar la vuelta a un bucle).
        const bool always = clickEnabled.load();
        const auto countInEnd = recordStartPos.load();
        const bool countIn = countingIn && recordingActive;
        if (countingIn && pos + n >= countInEnd)
            countingIn = false;

        if (! always && ! countIn && clickVoice == nullptr)
            return;

        std::array<std::pair<int, bool>, 16> hits {};
        int numHits = 0;
        forEachBeat (pos, n, sr, tempo.load(), beatsPerBar.load(), [&] (int beatOffset, bool barStart)
        {
            const bool inCountIn = countIn && pos + beatOffset < countInEnd;
            if ((always || inCountIn) && numHits < static_cast<int> (hits.size()))
                hits[static_cast<size_t> (numHits++)] = { beatOffset, barStart };
        });

        const float volume = clickVolume.load();
        // Salidas del metrónomo: las elegidas si existen; si no, la 1-2
        int firstOut = clickOutputPair.load() * 2;
        if (firstOut >= numOutputs || outputs[firstOut] == nullptr)
            firstOut = 0;
        const int lastOut = std::min (firstOut + 2, numOutputs);
        int hitIndex = 0;
        for (int i = 0; i < n; ++i)
        {
            if (hitIndex < numHits && hits[static_cast<size_t> (hitIndex)].first == i)
            {
                clickVoice = hits[static_cast<size_t> (hitIndex)].second ? &clickAccent : &clickBeat;
                clickVoicePos = 0;
                ++hitIndex;
            }

            if (clickVoice == nullptr)
            {
                if (hitIndex >= numHits)
                    break;
                continue;
            }

            const float v = (*clickVoice)[static_cast<size_t> (clickVoicePos)] * volume;
            for (int ch = firstOut; ch < lastOut; ++ch)
                if (outputs[ch] != nullptr)
                    outputs[ch][offset + i] += v;

            if (++clickVoicePos >= static_cast<int> (clickVoice->size()))
                clickVoice = nullptr;
        }
    }

    StudioEngine::LoudnessReading StudioEngine::getLoudness() const noexcept
    {
        return { loudMomentary.load(), loudShort.load(), loudIntegrated.load(), loudPeak.load() };
    }

    void StudioEngine::loadMasterPreset (const juce::XmlElement& chainXml)
    {
        if (exporting.load())
            return;
        masterChain->clear();
        auto pending = masterChain->restoreBuiltins (chainXml);
        if (! pending.empty())
            restorePlugins (masterId, std::move (pending));
        dirty = true;
        sendChangeMessage();
    }

    // =====================================================================================
    // Pistas
    // =====================================================================================
    void StudioEngine::rebuildArrangement()
    {
        auto a = std::make_unique<Arrangement>();
        a->tracks.reserve (tracks.size());

        for (const auto& t : tracks)
        {
            RtTrack rt { t.id, t.source, t.inputChannel, t.stereoInput, t.controls.get(), t.chain.get(), {}, nullptr, {} };
            const bool midiTrack = t.isMidi() && t.instrument != nullptr;
            if (midiTrack)
                rt.midi = t.instrument.get();

            // Solo las tomas cuyo audio está cargado y cuyo tramo cabe en él
            std::vector<PlacedClip> valid;
            for (const auto& tc : t.clips)
                if (auto it = clips.find (tc.clipId); it != clips.end() && tc.length > 0 && tc.offset >= 0
                                                       && tc.offset + tc.length <= it->second->length()
                                                       && it->second->isMidi() == midiTrack)
                    valid.push_back (tc);

            // Audio: donde una toma tapa a otra (grabar encima, comping) se cruzan con un fundido
            // corto en lugar de cambiar en seco. MIDI: las notas no se cruzan.
            const auto placements = placementsOf (valid);
            const double sr = sampleRate.load() > 0.0 ? sampleRate.load() : (clipsSampleRate > 0.0 ? clipsSampleRate : 48000.0);
            const auto xfade = midiTrack ? std::int64_t { 0 } : static_cast<std::int64_t> (std::llround (sr * overlapCrossfadeSeconds));
            for (const auto& seg : crossfadeOverlaps (resolveOverlaps (placements), placements, xfade))
            {
                const auto& clip = clips.at (seg.clipId);
                const auto& placed = valid[static_cast<size_t> (seg.placement)];
                rt.segments.push_back ({ seg.start, seg.length, seg.sourceOffset, clip.get(), placed,
                                         std::pow (10.0f, placed.gainDb / 20.0f), seg.fadeIn, seg.fadeOut });
                a->clips.push_back (clip);
                // Notas: la ganancia de la toma cambia la fuerza (±12 dB ≈ x4 / x0,25)
                if (midiTrack && clip->isMidi())
                    appendSegmentEvents (rt.midiEvents, *clip->midi, clip->sampleRate, seg.start, seg.sourceOffset, seg.length, 0,
                                         std::pow (10.0f, placed.gainDb / 20.0f));
            }
            sortScheduled (rt.midiEvents);
            if (midiTrack)
                a->instruments.push_back (t.instrument);

            a->controls.push_back (t.controls);
            a->chains.push_back (t.chain);
            a->tracks.push_back (std::move (rt));
        }

        arrangement.publish (std::move (a));
    }

    int StudioEngine::addTrack (const juce::String& name, TrackSource source, int inputChannel, bool stereo)
    {
        if (! hasProject() || structureLocked() || getNumTracks() >= maxTracks)
            return -1;

        pushUndo (u ("Añadir pista"));
        Track t;
        t.id = ++lastTrackId;
        t.name = name.isNotEmpty() ? name : u ("Pista ") + juce::String (t.id);
        t.colour = colourForIndex (getNumTracks());
        t.source = source;
        t.inputChannel = std::max (0, inputChannel);
        t.stereoInput = stereo;
        if (sampleRate.load() > 0.0)
            t.chain->prepare (sampleRate.load(), std::min (blockSize.load(), maxChunk));
        if (source == TrackSource::midi)
            t.instrument = createMidiInstrument();

        {
            const juce::ScopedLock sl (prepareLock);
            tracks.push_back (std::move (t));
        }
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return getNumTracks() - 1;
    }

    void StudioEngine::removeTrack (int index)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || structureLocked())
            return;

        pushUndo (u ("Quitar pista"));
        {
            const juce::ScopedLock sl (prepareLock);
            tracks.erase (tracks.begin() + index);
        }
        rebuildArrangement();       // tras esto el audio ya no usa la pista
        // El audio de sus tomas sigue en memoria y en la carpeta Audio: se puede deshacer.

        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::moveTrack (int from, int to)
    {
        if (! juce::isPositiveAndBelow (from, getNumTracks()) || structureLocked())
            return;
        to = juce::jlimit (0, getNumTracks() - 1, to);
        if (from == to)
            return;
        pushUndo (u ("Mover pista"));
        {
            const juce::ScopedLock sl (prepareLock);
            auto t = std::move (tracks[static_cast<size_t> (from)]);
            tracks.erase (tracks.begin() + from);
            tracks.insert (tracks.begin() + to, std::move (t));
        }
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::setTrackName (int index, const juce::String& name)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || name.trim().isEmpty())
            return;
        if (tracks[static_cast<size_t> (index)].name == name.trim().substring (0, 60))
            return;
        pushUndo (u ("Cambiar el nombre de la pista"));
        tracks[static_cast<size_t> (index)].name = name.trim().substring (0, 60);
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::setTrackColour (int index, juce::Colour colour)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()))
            return;
        tracks[static_cast<size_t> (index)].colour = colour;
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::setTrackSource (int index, TrackSource source, int inputChannel, bool stereo)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || structureLocked())
            return;
        auto& current = tracks[static_cast<size_t> (index)];
        // Una pista con tomas no cambia entre audio y MIDI (sus tomas dejarían de sonar)
        if ((source == TrackSource::midi) != current.isMidi() && ! current.clips.empty())
            return;
        pushUndo (u ("Cambiar la entrada de la pista"));
        auto& t = tracks[static_cast<size_t> (index)];
        if (source == TrackSource::midi && t.instrument == nullptr)
            t.instrument = createMidiInstrument();
        else if (source != TrackSource::midi)
            t.instrument.reset();
        t.source = source;
        t.inputChannel = std::max (0, inputChannel);
        t.stereoInput = stereo;
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
    }

    int StudioEngine::trackIndexForId (int trackId) const noexcept
    {
        for (int i = 0; i < getNumTracks(); ++i)
            if (tracks[static_cast<size_t> (i)].id == trackId)
                return i;
        return -1;
    }

    bool StudioEngine::sidechainWouldLoop (int trackIndex, int sourceTrackId) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return false;
        const int target = tracks[static_cast<size_t> (trackIndex)].id;
        std::vector<int> pending { sourceTrackId }, seen;
        while (! pending.empty())
        {
            const int id = pending.back();
            pending.pop_back();
            if (id == target)
                return true;
            if (std::find (seen.begin(), seen.end(), id) != seen.end())
                continue;
            seen.push_back (id);
            if (const int index = trackIndexForId (id); index >= 0)
                for (const int next : tracks[static_cast<size_t> (index)].chain->getKeyTracks())
                    pending.push_back (next);
        }
        return false;
    }

    void StudioEngine::loadChainPreset (int trackIndex, const juce::XmlElement& chainXml)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || exporting.load())
            return;
        auto& chain = *tracks[static_cast<size_t> (trackIndex)].chain;
        chain.clear();
        auto pending = chain.restoreBuiltins (chainXml);
        if (! pending.empty())
            restorePlugins (tracks[static_cast<size_t> (trackIndex)].id, std::move (pending));
        dirty = true;
        sendChangeMessage();
    }

    // =====================================================================================
    // Tomas
    // =====================================================================================
    std::shared_ptr<const ClipData> StudioEngine::getClip (int clipId) const
    {
        const auto it = clips.find (clipId);
        return it != clips.end() ? it->second : nullptr;
    }

    void StudioEngine::moveClip (int trackIndex, int clipIndex, std::int64_t newStart)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked())
            return;
        auto& t = tracks[static_cast<size_t> (trackIndex)];
        if (! juce::isPositiveAndBelow (clipIndex, static_cast<int> (t.clips.size())))
            return;

        // La toma movida pasa a ser la más reciente (queda por encima de las demás).
        pushUndo (u ("Mover toma"));
        auto clip = t.clips[static_cast<size_t> (clipIndex)];
        clip.start = std::max<std::int64_t> (0, newStart);
        t.clips.erase (t.clips.begin() + clipIndex);
        t.clips.push_back (clip);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::deleteClip (int trackIndex, int clipIndex)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked())
            return;
        auto& t = tracks[static_cast<size_t> (trackIndex)];
        if (! juce::isPositiveAndBelow (clipIndex, static_cast<int> (t.clips.size())))
            return;
        pushUndo (u ("Borrar toma"));
        t.clips.erase (t.clips.begin() + clipIndex);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
    }

    Track* StudioEngine::trackForEdit (int trackIndex, int clipIndex)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked())
            return nullptr;
        auto& t = tracks[static_cast<size_t> (trackIndex)];
        return juce::isPositiveAndBelow (clipIndex, static_cast<int> (t.clips.size())) ? &t : nullptr;
    }

    std::int64_t StudioEngine::getClipSourceLength (int clipId) const
    {
        const auto it = clips.find (clipId);
        return it != clips.end() ? it->second->length() : 0;
    }

    juce::String StudioEngine::replaceClipAudio (int trackIndex, int clipId, const juce::AudioBuffer<float>& audio,
                                                 const juce::String& nameSuffix, const juce::String& undoDescription,
                                                 int* newClipId, juce::File* newFile)
    {
        if (! hasProject() || ! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("No hay ninguna pista.");
        if (structureLocked())
            return u ("No se puede cambiar mientras se graba o se exporta.");
        const auto old = clips.find (clipId);
        if (old == clips.end())
            return u ("La toma ya no existe.");
        if (old->second->isMidi())
            return u ("Es una toma MIDI: sus notas se editan en el piano roll.");
        if (audio.getNumSamples() != old->second->audio.getNumSamples())
            return u ("El audio nuevo no tiene la misma duración que la toma.");

        const double sr = old->second->sampleRate > 0.0 ? old->second->sampleRate : clipsSampleRate;
        // Nombre: el de la toma sin su fecha (-AAAAMMDD-HHMMSS) ni el sufijo anterior, más el nuevo
        auto base = old->second->file.getFileNameWithoutExtension();
        if (base.length() > 16 && base[base.length() - 16] == '-' && base[base.length() - 7] == '-'
            && base.substring (base.length() - 15).removeCharacters ("-").containsOnly ("0123456789"))
            base = base.dropLastCharacters (16);
        if (nameSuffix.isNotEmpty() && base.endsWith (nameSuffix))
            base = base.dropLastCharacters (nameSuffix.length());
        const auto file = uniqueAudioFile (base + nameSuffix);
        if (auto error = writeWav (file, audio, sr, recordFloat.load()); error.isNotEmpty())
            return error;

        auto clip = std::make_shared<ClipData>();
        clip->id = nextClipId();
        clip->file = file;
        clip->sampleRate = sr;
        clip->audio = audio;
        computePeaks (*clip);
        clips[clip->id] = clip;

        pushUndo (undoDescription);
        for (auto& tc : tracks[static_cast<size_t> (trackIndex)].clips)
            if (tc.clipId == clipId)
                tc.clipId = clip->id;
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        if (newClipId != nullptr)
            *newClipId = clip->id;
        if (newFile != nullptr)
            *newFile = file;
        return saveProject();   // que el cambio no se pierda si se cierra el programa
    }

    std::shared_ptr<const ClipData> StudioEngine::loadProjectAudio (const juce::File& file, juce::String& error)
    {
        for (const auto& [id, clip] : clips)
            if (clip->file == file)
                return clip;
        if (! hasProject() || ! file.isAChildOf (projectFolder))
        {
            error = u ("El archivo no es de este proyecto: ") + file.getFullPathName();
            return nullptr;
        }
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : (sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0);
        return loadClip (formats, file, sr, 0, error);
    }

    bool StudioEngine::splitClip (int trackIndex, int clipIndex, std::int64_t at)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr)
            return false;
        PlacedClip left, right;
        if (! studio::splitClip (t->clips[static_cast<size_t> (clipIndex)], at, left, right))
            return false;
        pushUndo (u ("Dividir toma"));
        // Los dos trozos quedan en el mismo sitio de la pila (siguen tapando lo mismo)
        t->clips[static_cast<size_t> (clipIndex)] = left;
        t->clips.insert (t->clips.begin() + clipIndex + 1, right);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return true;
    }

    void StudioEngine::setClipEdit (int trackIndex, int clipIndex, const TrackClip& edited, const juce::String& description)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr)
            return;
        auto& current = t->clips[static_cast<size_t> (clipIndex)];
        const auto sourceLength = getClipSourceLength (current.clipId);
        TrackClip c = edited;
        c.clipId = current.clipId;     // la toma no cambia de audio
        c.start = std::max<std::int64_t> (0, c.start);
        c.offset = std::clamp<std::int64_t> (c.offset, 0, std::max<std::int64_t> (0, sourceLength - minClipLength));
        c.length = std::clamp<std::int64_t> (c.length, std::min (minClipLength, sourceLength - c.offset), sourceLength - c.offset);
        c = clampFades (c);
        if (c == current)
            return;
        pushUndo (description);
        current = c;
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
    }

    bool StudioEngine::useTakeForRange (int trackIndex, int clipIndex, std::int64_t from, std::int64_t to)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr)
            return false;
        auto edited = t->clips;
        if (! promoteRange (edited, clipIndex, from, to))
            return false;
        pushUndo (u ("Elegir toma"));
        t->clips = std::move (edited);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return true;
    }

    // ------------------------------------------------------------------------------------
    std::int64_t StudioEngine::edgeFadeSamples() const noexcept
    {
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : (sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0);
        return static_cast<std::int64_t> (std::lround (sr * 0.002));
    }

    StudioEngine::Clipboard StudioEngine::copyRange (int firstTrack, int lastTrack, std::int64_t from, std::int64_t to) const
    {
        Clipboard c;
        if (to <= from || getNumTracks() == 0)
            return c;
        firstTrack = juce::jlimit (0, getNumTracks() - 1, firstTrack);
        lastTrack = juce::jlimit (firstTrack, getNumTracks() - 1, lastTrack);
        c.length = to - from;
        for (int t = firstTrack; t <= lastTrack; ++t)
            c.tracks.push_back (extractRange (tracks[static_cast<size_t> (t)].clips, from, to, edgeFadeSamples()));
        return c;
    }

    StudioEngine::Clipboard StudioEngine::copyClip (int trackIndex, int clipIndex) const
    {
        Clipboard c;
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return c;
        const auto& t = tracks[static_cast<size_t> (trackIndex)];
        if (! juce::isPositiveAndBelow (clipIndex, static_cast<int> (t.clips.size())))
            return c;
        auto clip = t.clips[static_cast<size_t> (clipIndex)];
        clip.start = 0;
        c.length = clip.length;
        c.tracks.push_back ({ clip });
        return c;
    }

    bool StudioEngine::eraseRange (int firstTrack, int lastTrack, std::int64_t from, std::int64_t to, const juce::String& description)
    {
        if (to <= from || structureLocked() || getNumTracks() == 0)
            return false;
        firstTrack = juce::jlimit (0, getNumTracks() - 1, firstTrack);
        lastTrack = juce::jlimit (firstTrack, getNumTracks() - 1, lastTrack);
        pushUndo (description);
        for (int t = firstTrack; t <= lastTrack; ++t)
            studio::eraseRange (tracks[static_cast<size_t> (t)].clips, from, to, edgeFadeSamples());
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return true;
    }

    bool StudioEngine::paste (const Clipboard& c, int firstTrack, std::int64_t at, const juce::String& description)
    {
        if (c.isEmpty() || structureLocked() || ! hasProject())
            return false;
        for (const auto& pieces : c.tracks)
            for (const auto& p : pieces)
                if (clips.find (p.clipId) == clips.end())
                    return false;     // de otro proyecto
        firstTrack = std::max (0, firstTrack);
        pushUndo (description);
        auto isMidiPiece = [this] (const TrackClip& p) { return clips.at (p.clipId)->isMidi(); };
        // Pistas que falten (solo reproducen; MIDI si lo copiado es MIDI)
        while (getNumTracks() < firstTrack + static_cast<int> (c.tracks.size()) && getNumTracks() < maxTracks)
        {
            const auto& pieces = c.tracks[static_cast<size_t> (getNumTracks() - firstTrack)];
            const bool midiPieces = ! pieces.empty() && std::all_of (pieces.begin(), pieces.end(), isMidiPiece);
            Track t;
            t.id = ++lastTrackId;
            t.name = u ("Pista ") + juce::String (t.id);
            t.colour = colourForIndex (getNumTracks());
            t.source = midiPieces ? TrackSource::midi : TrackSource::none;
            if (sampleRate.load() > 0.0)
                t.chain->prepare (sampleRate.load(), std::min (blockSize.load(), maxChunk));
            if (midiPieces)
                t.instrument = createMidiInstrument();
            const juce::ScopedLock sl (prepareLock);
            tracks.push_back (std::move (t));
        }
        for (size_t k = 0; k < c.tracks.size(); ++k)
        {
            const int t = firstTrack + static_cast<int> (k);
            if (t >= getNumTracks())
                break;
            auto& target = tracks[static_cast<size_t> (t)];
            // Solo lo que encaja con la pista (audio en pistas de audio, MIDI en las MIDI)
            std::vector<TrackClip> pieces;
            for (const auto& p : c.tracks[k])
                if (isMidiPiece (p) == target.isMidi())
                    pieces.push_back (p);
            if (pieces.empty() && ! c.tracks[k].empty())
                continue;
            studio::pasteClips (target.clips, pieces, at, c.length, edgeFadeSamples());
        }
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return true;
    }

    bool StudioEngine::removeTime (std::int64_t from, std::int64_t to)
    {
        if (to <= from || structureLocked() || getNumTracks() == 0)
            return false;
        pushUndo (u ("Quitar tiempo"));
        for (auto& t : tracks)
            studio::removeTime (t.clips, from, to, edgeFadeSamples());
        std::erase_if (markers, [from, to] (const Marker& m) { return m.position >= from && m.position < to; });
        for (auto& m : markers)
            if (m.position >= to)
                m.position -= to - from;
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return true;
    }

    bool StudioEngine::insertTime (std::int64_t at, std::int64_t length)
    {
        if (length <= 0 || structureLocked() || getNumTracks() == 0)
            return false;
        pushUndo (u ("Insertar silencio"));
        for (auto& t : tracks)
            studio::insertTime (t.clips, std::max<std::int64_t> (0, at), length, edgeFadeSamples());
        for (auto& m : markers)
            if (m.position >= std::max<std::int64_t> (0, at))
                m.position += length;
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return true;
    }

    bool StudioEngine::moveClipToTrack (int trackIndex, int clipIndex, int newTrack, std::int64_t newStart)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr || ! juce::isPositiveAndBelow (newTrack, getNumTracks()))
            return false;
        if (newTrack == trackIndex)
        {
            moveClip (trackIndex, clipIndex, newStart);
            return true;
        }
        if (tracks[static_cast<size_t> (newTrack)].isMidi() != t->isMidi())
            return false;           // el MIDI solo va en pistas MIDI y el audio en las de audio
        pushUndo (u ("Mover toma a otra pista"));
        auto clip = t->clips[static_cast<size_t> (clipIndex)];
        t->clips.erase (t->clips.begin() + clipIndex);
        clip.start = std::max<std::int64_t> (0, newStart);
        tracks[static_cast<size_t> (newTrack)].clips.push_back (clip);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return true;
    }

    bool StudioEngine::normalizeClip (int trackIndex, int clipIndex, float targetDb)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr)
            return false;
        auto edited = t->clips[static_cast<size_t> (clipIndex)];
        const auto data = clips.find (edited.clipId);
        if (data == clips.end() || data->second->isMidi())
            return false;
        const auto& audio = data->second->audio;
        const int from = static_cast<int> (std::clamp<std::int64_t> (edited.offset, 0, audio.getNumSamples()));
        const int n = static_cast<int> (std::clamp<std::int64_t> (edited.length, 0, audio.getNumSamples() - from));
        float peak = 0.0f;
        for (int c = 0; c < audio.getNumChannels(); ++c)
            peak = std::max (peak, audio.getMagnitude (c, from, n));
        if (peak <= 1.0e-6f)
            return false;
        edited.gainDb = juce::jlimit (minClipGainDb, maxClipGainDb, targetDb - juce::Decibels::gainToDecibels (peak));
        setClipEdit (trackIndex, clipIndex, edited, u ("Normalizar toma"));
        return true;
    }

    juce::String StudioEngine::reverseClip (int trackIndex, int clipIndex)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr)
            return u ("No hay ninguna toma seleccionada.");
        const auto placed = t->clips[static_cast<size_t> (clipIndex)];
        const auto old = clips.find (placed.clipId);
        if (old == clips.end())
            return u ("La toma ya no existe.");
        if (old->second->isMidi())
            return u ("Es una toma MIDI: no se le puede dar la vuelta.");
        juce::AudioBuffer<float> reversed (old->second->audio);
        reversed.reverse (0, reversed.getNumSamples());
        const double sr = old->second->sampleRate > 0.0 ? old->second->sampleRate : clipsSampleRate;
        const auto file = uniqueAudioFile (old->second->file.getFileNameWithoutExtension() + u ("-al-reves"));
        if (auto error = writeWav (file, reversed, sr, recordFloat.load()); error.isNotEmpty())
            return error;
        auto clip = std::make_shared<ClipData>();
        clip->id = nextClipId();
        clip->file = file;
        clip->sampleRate = sr;
        clip->audio = std::move (reversed);
        computePeaks (*clip);
        const auto total = static_cast<std::int64_t> (clip->audio.getNumSamples());
        clips[clip->id] = clip;

        pushUndo (u ("Dar la vuelta a la toma"));
        auto& edited = t->clips[static_cast<size_t> (clipIndex)];
        edited.clipId = clip->id;
        edited.offset = total - placed.offset - placed.length;
        std::swap (edited.fadeIn, edited.fadeOut);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return saveProject();
    }

    void StudioEngine::pushUndo (const juce::String& description)
    {
        undoStack.push_back ({ description, tracks, markers });
        if (undoStack.size() > maxUndoSteps)
            undoStack.erase (undoStack.begin());
        redoStack.clear();
    }

    void StudioEngine::restoreSnapshot (std::vector<Track> snapshot)
    {
        // Las cadenas de pistas que vuelven (deshacer "quitar pista") se preparan antes de publicarlas
        const double sr = sampleRate.load();
        if (sr > 0.0)
            for (auto& t : snapshot)
            {
                const bool live = std::any_of (tracks.begin(), tracks.end(), [&t] (const Track& x) { return x.chain == t.chain; });
                if (! live)
                {
                    t.chain->prepare (sr, std::min (blockSize.load(), maxChunk));
                    if (t.instrument != nullptr)
                        t.instrument->host.prepare (sr, maxChunk);
                }
            }
        {
            const juce::ScopedLock sl (prepareLock);
            tracks = std::move (snapshot);
        }
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
    }

    bool StudioEngine::undo()
    {
        if (! canUndo())
            return false;
        auto step = std::move (undoStack.back());
        undoStack.pop_back();
        redoStack.push_back ({ step.description, tracks, markers });
        markers = std::move (step.markers);
        restoreSnapshot (std::move (step.tracks));
        return true;
    }

    bool StudioEngine::redo()
    {
        if (! canRedo())
            return false;
        auto step = std::move (redoStack.back());
        redoStack.pop_back();
        undoStack.push_back ({ step.description, tracks, markers });
        markers = std::move (step.markers);
        restoreSnapshot (std::move (step.tracks));
        return true;
    }

    // =====================================================================================
    // Marcadores y escucha
    // =====================================================================================
    void StudioEngine::sortMarkers()
    {
        std::stable_sort (markers.begin(), markers.end(), [] (const Marker& a, const Marker& b) { return a.position < b.position; });
    }

    void StudioEngine::addMarker (std::int64_t at, const juce::String& name)
    {
        if (! hasProject() || exporting.load())
            return;
        at = std::max<std::int64_t> (0, at);
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : 48000.0;
        const auto near = static_cast<std::int64_t> (sr * 0.010);
        const auto existing = std::find_if (markers.begin(), markers.end(), [at, near] (const Marker& m) { return std::abs (m.position - at) < near; });
        const auto label = name.trim().substring (0, 60);
        if (existing != markers.end())
        {
            if (label.isEmpty() || label == existing->name)
                return;
            if (! structureLocked())
                pushUndo (u ("Marcador"));
            existing->name = label;
        }
        else
        {
            if (static_cast<int> (markers.size()) >= maxMarkers)
                return;
            if (! structureLocked())
                pushUndo (u ("Marcador"));
            juce::String text = label;
            for (int number = 1; text.isEmpty(); ++number)
            {
                const auto candidate = juce::String (number);
                if (std::none_of (markers.begin(), markers.end(), [&candidate] (const Marker& m) { return m.name == candidate; }))
                    text = candidate;
            }
            markers.push_back ({ at, text });
            sortMarkers();
        }
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::renameMarker (int index, const juce::String& name)
    {
        const auto label = name.trim().substring (0, 60);
        if (! juce::isPositiveAndBelow (index, static_cast<int> (markers.size())) || label.isEmpty() || structureLocked())
            return;
        pushUndo (u ("Marcador"));
        markers[static_cast<size_t> (index)].name = label;
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::removeMarker (int index)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int> (markers.size())) || structureLocked())
            return;
        pushUndo (u ("Quitar marcador"));
        markers.erase (markers.begin() + index);
        dirty = true;
        sendChangeMessage();
    }

    std::int64_t StudioEngine::markerAfter (std::int64_t from) const noexcept
    {
        for (const auto& m : markers)
            if (m.position > from)
                return m.position;
        return -1;
    }

    std::int64_t StudioEngine::markerBefore (std::int64_t from) const noexcept
    {
        std::int64_t found = -1;
        for (const auto& m : markers)
            if (m.position < from)
                found = m.position;
        return found;
    }

    void StudioEngine::processMonitor (float* left, float* right, int n) noexcept
    {
        // Correlación con una media de unos 300 ms
        double ll = 0.0, rr = 0.0, lr = 0.0;
        for (int i = 0; i < n; ++i)
        {
            ll += static_cast<double> (left[i]) * left[i];
            rr += static_cast<double> (right[i]) * right[i];
            lr += static_cast<double> (left[i]) * right[i];
        }
        const double keep = std::exp (-n / (0.3 * std::max (1.0, sampleRate.load())));
        sumLL = keep * sumLL + ll;
        sumRR = keep * sumRR + rr;
        sumLR = keep * sumLR + lr;
        const double power = std::sqrt (sumLL * sumRR);
        if (std::isfinite (power) && std::isfinite (sumLR))
        {
            correlation.store (power > 1.0e-6 ? static_cast<float> (std::clamp (sumLR / power, -1.0, 1.0)) : 1.0f);
        }
        else
        {
            sumLL = sumRR = sumLR = 0.0;
        }

        // Mono y atenuación, con una rampa corta para que no chasqueen
        const float monoTarget = monitorMono.load() ? 1.0f : 0.0f, dimTarget = monitorDim.load() ? 0.1f : 1.0f;
        if (monoAmount <= 0.0f && monoTarget <= 0.0f && dimGain >= 1.0f && dimTarget >= 1.0f)
            return;
        const float step = 1.0f / static_cast<float> (std::max (1.0, 0.010 * sampleRate.load()));
        const auto towards = [step] (float now, float target) { return target > now ? std::min (target, now + step) : std::max (target, now - step); };
        for (int i = 0; i < n; ++i)
        {
            monoAmount = towards (monoAmount, monoTarget);
            dimGain = towards (dimGain, dimTarget);
            const float mid = 0.5f * (left[i] + right[i]);
            left[i] = (left[i] + (mid - left[i]) * monoAmount) * dimGain;
            right[i] = (right[i] + (mid - right[i]) * monoAmount) * dimGain;
        }
    }

    // =====================================================================================
    // Bucle
    // =====================================================================================
    void StudioEngine::setRecordMode (RecordMode mode) noexcept
    {
        if (recordMode == mode || recordSession.get() != nullptr)
            return;
        recordMode = mode;
        dirty = true;
    }

    void StudioEngine::setLoopRange (std::int64_t start, std::int64_t end)
    {
        if (recordSession.get() != nullptr)
            return;         // se está grabando sobre ese tramo
        start = std::max<std::int64_t> (0, start);
        end = std::max (end, start);
        loopStart.store (start);
        loopEnd.store (end);
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::setLoopEnabled (bool enabled)
    {
        loopEnabled.store (enabled);
        dirty = true;
        sendChangeMessage();
    }

    juce::String StudioEngine::addRenderedClip (const juce::String& trackName, const juce::AudioBuffer<float>& audio, std::int64_t pos)
    {
        if (! hasProject())
            return u ("Primero crea o abre un proyecto en el Estudio.");
        if (structureLocked())
            return u ("No se puede añadir mientras se graba o se exporta.");
        if (audio.getNumSamples() <= 0)
            return u ("No hay audio que añadir.");
        if (getNumTracks() >= maxTracks)
            return u ("El proyecto ya tiene el máximo de pistas.");

        const double sr = sampleRate.load() > 0.0 ? sampleRate.load() : clipsSampleRate;
        if (sr <= 0.0)
            return u ("No hay dispositivo de audio activo.");
        if (clipsSampleRate > 0.0 && ! clips.empty() && std::abs (clipsSampleRate - sr) > 0.5)
            return u ("El dispositivo ha cambiado de frecuencia: espera a que se recargue el proyecto.");

        const auto file = uniqueAudioFile (trackName);
        if (auto error = writeWav (file, audio, sr, recordFloat.load()); error.isNotEmpty())
            return error;

        auto clip = std::make_shared<ClipData>();
        clip->id = nextClipId();
        clip->file = file;
        clip->sampleRate = sr;
        clip->audio = audio;
        computePeaks (*clip);

        const int index = addTrack (trackName, TrackSource::none, 0, false);
        if (index < 0)
            return u ("No se pudo crear la pista.");
        if (clipsSampleRate <= 0.0)
            clipsSampleRate = sr;
        clips[clip->id] = clip;
        TrackClip placed;
        placed.clipId = clip->id;
        placed.start = std::max<std::int64_t> (0, pos);
        placed.length = clip->length();
        // Pista y toma son un solo paso de deshacer (el de "añadir pista" ya está guardado)
        tracks[static_cast<size_t> (index)].clips.push_back (placed);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return saveProject();
    }

    std::int64_t StudioEngine::getProjectLength() const
    {
        std::int64_t end = 0;
        for (const auto& t : tracks)
            for (const auto& tc : t.clips)
                if (clips.find (tc.clipId) != clips.end())
                    end = std::max (end, tc.end());
        return end;
    }

    juce::File StudioEngine::uniqueAudioFile (const juce::String& baseName) const
    {
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
        return audioFolder().getNonexistentChildFile (safeFileName (baseName) + "-" + stamp, ".wav", false);
    }

    juce::String StudioEngine::importAudio (int trackIndex, const juce::File& file, std::int64_t pos)
    {
        if (! hasProject())
            return u ("Primero crea o abre un proyecto.");
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("Elige una pista.");
        if (structureLocked())
            return u ("No se puede importar mientras se graba o se exporta.");
        if (file.hasFileExtension (".mid;.midi;.smf"))
            return importMidi (trackIndex, file, pos);
        if (tracks[static_cast<size_t> (trackIndex)].isMidi())
            return u ("Es una pista MIDI: importa un archivo .mid o pon el audio en una pista de audio.");

        const double sr = sampleRate.load() > 0.0 ? sampleRate.load() : (clipsSampleRate > 0.0 ? clipsSampleRate : 48000.0);

        juce::String error;
        auto clip = loadClip (formats, file, sr, 0, error);
        if (clip == nullptr)
            return error + u ("\nFormatos admitidos: WAV, AIFF, FLAC, OGG") +
                   u (" (para otros, conviértelo antes con el Conversor).");

        // Copia dentro del proyecto para que sea autónomo
        const auto dest = uniqueAudioFile (file.getFileNameWithoutExtension());
        error = writeWav (dest, clip->audio, sr, recordFloat.load());
        if (error.isNotEmpty())
            return error;

        clip->file = dest;
        clip->id = nextClipId();
        if (clipsSampleRate <= 0.0)
            clipsSampleRate = sr;
        clips[clip->id] = clip;
        pushUndo (u ("Importar audio"));
        TrackClip placed;
        placed.clipId = clip->id;
        placed.start = std::max<std::int64_t> (0, pos);
        placed.length = clip->length();
        tracks[static_cast<size_t> (trackIndex)].clips.push_back (placed);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return {};
    }

    // =====================================================================================
    // Transporte
    // =====================================================================================
    void StudioEngine::play()
    {
        if (playing.load() || ! hasProject() || exporting.load())
            return;
        const auto start = position.load();
        playStart.store (start);
        commandRecord.store (false);
        commandPosition.store (start);
        command.store (static_cast<int> (Command::play));
    }

    juce::String StudioEngine::record()
    {
        if (! hasProject())
            return u ("Primero crea o abre un proyecto.");
        if (! isDeviceRunning())
            return u ("No hay dispositivo de audio activo.");
        if (playing.load() || structureLocked())
            return u ("Detén la reproducción antes de grabar.");

        const double sr = sampleRate.load();
        if (clips.empty())
            clipsSampleRate = sr;
        if (clipsSampleRate > 0.0 && std::abs (clipsSampleRate - sr) > 0.5)
            return u ("El dispositivo ha cambiado de frecuencia: espera a que se recargue el proyecto.");

        rebuildArrangement();     // el orden de las tomas debe coincidir con el del audio

        auto session = std::make_unique<RecordSession>();
        auto start = position.load();
        session->mode = recordMode;
        session->recordStart = start;
        if (recordMode != RecordMode::normal)
        {
            session->from = loopStart.load();
            session->to = loopEnd.load();
            if (session->to - session->from < static_cast<std::int64_t> (sr * 0.1))
                return u ("Para grabar solo un tramo o en bucle, márcalo antes: arrastra sobre la regla de compases.");
            if (recordMode == RecordMode::loopTakes)
            {
                if (start < session->from || start >= session->to)
                    start = session->from;
                session->recordStart = start;
            }
            else
            {
                // Se oye desde el cursor (o un compás antes, si está detrás del tramo) y se graba solo dentro
                if (start >= session->to)
                    start = std::max<std::int64_t> (0, session->from - std::llround (samplesPerBeat (sr, tempo.load()) * beatsPerBar.load()));
                session->recordStart = std::max (start, session->from);
            }
        }

        const auto offset = static_cast<std::int64_t> (latencyOffsetMs.load() * 0.001 * sr);
        int armedCount = 0;

        for (const auto& t : tracks)
        {
            std::unique_ptr<Take> take;
            if (t.controls->armed.load() && t.source != TrackSource::none)
            {
                take = std::make_unique<Take>();
                take->trackId = t.id;
                take->source = t.source;
                if (t.isMidi())
                {
                    // MIDI: los mensajes se guardan en memoria (el audio no reserva) y se pasan a notas al parar.
                    // Quien toca reacciona a lo que oye: se resta la latencia de salida.
                    take->midiMessages.resize (1u << 17);
                    take->latency = outputLatency.load();
                    take->lastPosition.store (start);
                    ++armedCount;
                    session->takes.push_back (std::move (take));
                    continue;
                }
                take->channels = (t.source == TrackSource::input && ! t.stereoInput) ? 1 : 2;
                take->file = uniqueAudioFile (t.name);
                take->sidecar = take->file.getSiblingFile (take->file.getFileName() + ".amttoma");
                // Entrada: lo que se toca llega tarde (entrada + salida). Instrumento: quien toca
                // reacciona a lo que oye (salida). Caja de ritmos: va alineada con el estudio.
                take->latency = t.source == TrackSource::drums      ? 0
                              : t.source == TrackSource::instrument ? outputLatency.load()
                                                                    : inputLatency.load() + outputLatency.load() + offset;
                const auto placed = compensateLatency (session->recordStart, take->latency);
                // Lo que se toca al final del tramo llega tarde: se sigue escribiendo hasta que ha llegado todo
                if (session->mode == RecordMode::punch)
                    take->writeEnd = session->to + std::max<std::int64_t> (0, take->latency);
                take->placedStart = placed.start;
                take->skipRemaining = placed.skipSamples;

                auto writer = createWavWriter (take->file, sr, take->channels, recordFloat.load());
                if (writer == nullptr)
                {
                    for (auto& made : session->takes)
                        if (made != nullptr && made->writer != nullptr)
                        {
                            made->writer.reset();
                            made->file.deleteFile();
                            made->sidecar.deleteFile();
                        }
                    return u ("No se puede crear el archivo de la toma en ") + audioFolder().getFullPathName();
                }

                // Ficha de la toma: si el programa se cierra grabando, al abrir el proyecto se recupera en su sitio
                writeTakeSidecar (take->sidecar, t.id, t.name, take->placedStart, sr);

                // 20 s de margen por toma: aguanta pausas largas del disco (antivirus, otro programa...)
                take->writer = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (
                    writer.release(), writerThread, static_cast<int> (sr * 20.0));
                // Cabecera del WAV al día cada segundo: un cierre inesperado pierde como mucho ese segundo
                take->writer->setFlushInterval (std::max (1, static_cast<int> (sr)));
                ++armedCount;
            }
            session->takes.push_back (std::move (take));
        }

        if (armedCount == 0)
            return u ("Arma al menos una pista con entrada, instrumento o MIDI (botón de grabar de la pista).");

        if (clipsSampleRate <= 0.0)
            clipsSampleRate = sr;

        const auto countIn = static_cast<std::int64_t> (std::llround (samplesPerBeat (sr, tempo.load())
                                                                      * beatsPerBar.load() * countInBars.load()));
        session->time = start - countIn;
        recordStartPos.store (start);
        deviceInterrupted.store (false);
        commandRecordLoop.store (session->mode == RecordMode::loopTakes);
        recordSession.publish (std::move (session));

        playStart.store (start);
        commandRecord.store (true);
        commandPosition.store (start - countIn);
        command.store (static_cast<int> (Command::play));
        sendChangeMessage();
        return {};
    }

    void StudioEngine::stop()
    {
        const auto back = std::max<std::int64_t> (0, playStart.load());
        commandPosition.store (back);
        command.store (static_cast<int> (Command::stop));
        playing.store (false);          // la interfaz lo ve parado al instante
        arrangement.waitUntilIdle();    // el bloque que estuviera en curso ya ha terminado
        position.store (back);

        if (recordSession.get() != nullptr)
            finishRecording();

        sendChangeMessage();
    }

    void StudioEngine::locate (std::int64_t pos)
    {
        if (recordSession.get() != nullptr)
            return;         // saltar grabando descolocaría la toma
        pos = std::max<std::int64_t> (0, pos);
        commandPosition.store (pos);
        command.store (static_cast<int> (Command::locate));
        if (! playing.load())
            position.store (pos);
    }

    void StudioEngine::writeTakeSidecar (const juce::File& sidecar, int trackId, const juce::String& trackName,
                                         std::int64_t start, double sr)
    {
        juce::XmlElement xml ("AMTTAKE");
        xml.setAttribute ("track", trackId);
        xml.setAttribute ("name", trackName);
        xml.setAttribute ("start", juce::String (start));
        xml.setAttribute ("rate", sr);
        xml.writeTo (sidecar);
    }

    void StudioEngine::finishRecording()
    {
        auto session = recordSession.publish (nullptr);   // el audio ya no escribe
        if (session == nullptr)
            return;

        // Se cierran los archivos aquí (vacía lo pendiente); cargarlos, que es lo lento, va en otro hilo.
        for (auto& take : session->takes)
            if (take != nullptr)
                take->writer.reset();

        auto pending = std::make_unique<PendingTakes>();
        pending->sampleRate = sampleRate.load() > 0.0 ? sampleRate.load() : clipsSampleRate;
        pending->loaded.resize (session->takes.size());
        pending->errors.resize (session->takes.size());
        pending->session = std::move (session);

        auto* job = pending.get();
        pendingTakes = std::move (pending);
        job->worker = std::thread ([this, job]
        {
            for (size_t i = 0; i < job->session->takes.size(); ++i)
            {
                const auto& take = job->session->takes[i];
                if (take == nullptr || take->source == TrackSource::midi || take->written.load() <= 0)
                    continue;
                try
                {
                    juce::String error;
                    job->loaded[i] = loadClip (formats, take->file, job->sampleRate, 0, error);
                    job->errors[i] = error;
                }
                catch (const std::bad_alloc&)
                {
                    job->errors[i] = u ("No hay memoria suficiente para cargar la toma ") + take->file.getFileName()
                                   + u (". El archivo está guardado en la carpeta Audio del proyecto.");
                }
            }
            job->done.store (true);
        });
    }

    bool StudioEngine::completeRecording (bool wait)
    {
        if (pendingTakes == nullptr || (! wait && ! pendingTakes->done.load()))
            return false;
        if (pendingTakes->worker.joinable())
            pendingTakes->worker.join();
        auto pending = std::move (pendingTakes);     // isRecording() pasa a false al terminar
        integrateTakes (*pending);
        sendChangeMessage();
        return true;
    }

    std::vector<StudioEngine::RecordedPass> StudioEngine::recordedPasses (const RecordSession& session, std::int64_t endTime)
    {
        const auto begin = session.recordStart;
        if (endTime <= begin)
            return {};
        if (session.mode == RecordMode::normal)
            return { { begin, begin, endTime - begin } };
        const auto first = session.to - begin;
        std::vector<RecordedPass> passes { { begin, begin, std::min (first, endTime - begin) } };
        if (session.mode == RecordMode::punch)
            return passes;
        const auto length = session.to - session.from;
        for (auto time = begin + first; time < endTime; time += length)
            passes.push_back ({ time, session.from, std::min (length, endTime - time) });
        // La última vuelta, si se paró a medias, va debajo: suena la última entera
        if (passes.size() > 1 && passes.back().length < length)
            std::rotate (passes.begin(), passes.end() - 1, passes.end());
        return passes;
    }

    void StudioEngine::integrateTakes (PendingTakes& pending)
    {
        auto& session = *pending.session;
        const double sr = pending.sampleRate;
        bool added = false;
        auto before = tracks;   // para deshacer la grabación entera en un paso
        juce::Array<juce::File> placedSidecars;

        for (size_t i = 0; i < session.takes.size(); ++i)
        {
            auto& take = session.takes[i];
            if (take == nullptr)
                continue;

            const auto written = take->written.load();

            auto* track = [&]() -> Track*
            {
                for (auto& t : tracks)
                    if (t.id == take->trackId)
                        return &t;
                return nullptr;
            }();

            if (take->source == TrackSource::midi)
            {
                if (take->overflow.load())
                    warnings.add (u ("La toma MIDI tenía demasiados mensajes: se ha guardado hasta donde cabía."));
                if (track == nullptr || ! track->isMidi())
                    continue;
                const auto count = take->midiCount.load();
                for (const auto& pass : recordedPasses (session, take->lastPosition.load()))
                {
                    // Lo que se adelanta un poco al empezar entra; lo tocado antes (cuenta previa, compases de entrada), no
                    const double early = pass.time > session.recordStart ? 0.0 : session.mode == RecordMode::punch ? 0.06 : 0.25;
                    std::vector<TimedMidiMessage> messages;
                    messages.reserve (count);
                    for (std::size_t m = 0; m < count; ++m)
                    {
                        const auto& msg = take->midiMessages[m];
                        const auto time = msg.position - take->latency - pass.time;
                        const double seconds = static_cast<double> (time) / sr;
                        if (seconds < -early || time >= pass.length)
                            continue;
                        messages.push_back ({ std::max (0.0, seconds), msg.status, msg.data1, msg.data2 });
                    }
                    auto seq = sequenceFromMessages (messages, static_cast<double> (pass.length) / sr);
                    if (seq.notes.empty())
                        continue;
                    auto clip = makeMidiClip (std::move (seq), sr);
                    clip->id = nextClipId();
                    clip->file = uniqueMidiFile (track->name);
                    clips[clip->id] = clip;
                    pendingMidi.insert (clip->id);
                    TrackClip tc;
                    tc.clipId = clip->id;
                    tc.start = pass.start;
                    tc.length = clip->length();
                    track->clips.push_back (tc);
                    added = true;
                }
                continue;
            }

            if (take->overflow.load())
                warnings.add (u ("El disco no daba abasto y se perdió un trozo de una toma: ese trozo ha quedado en silencio y el resto sigue en su sitio. Cierra otros programas que usen el disco o graba en un disco más rápido."));

            if (written <= 0 || track == nullptr)
            {
                take->file.deleteFile();
                take->sidecar.deleteFile();
                continue;
            }

            auto clip = pending.loaded[i];
            if (clip == nullptr)
            {
                // El archivo y su ficha se quedan: al volver a abrir el proyecto se intenta recuperar
                warnings.add (pending.errors[i].isNotEmpty() ? pending.errors[i]
                                                             : u ("No se pudo cargar la toma ") + take->file.getFileName());
                continue;
            }

            clip->id = nextClipId();
            clips[clip->id] = clip;
            if (session.mode == RecordMode::normal)
            {
                TrackClip tc;
                tc.clipId = clip->id;
                tc.start = take->placedStart;
                tc.length = clip->length();
                track->clips.push_back (tc);
            }
            else
            {
                // Un solo archivo de corrido: cada vuelta (o el tramo) es un trozo suyo. Lo grabado de más
                // en los bordes sigue ahí, por si luego se quiere alargar.
                const auto fileStart = session.recordStart - take->placedStart;      // dónde cae recordStart en el archivo
                for (const auto& pass : recordedPasses (session, session.recordStart + clip->length() - fileStart))
                {
                    TrackClip tc;
                    tc.clipId = clip->id;
                    tc.start = pass.start;
                    tc.offset = fileStart + (pass.time - session.recordStart);
                    tc.length = pass.length;
                    if (tc.offset < 0)
                    {
                        tc.start -= tc.offset;
                        tc.length += tc.offset;
                        tc.offset = 0;
                    }
                    tc.length = std::min (tc.length, clip->length() - tc.offset);
                    if (tc.length >= minClipLength)
                        track->clips.push_back (tc);
                }
            }
            track->controls->armed.store (true);
            placedSidecars.add (take->sidecar);
            added = true;
        }

        rebuildArrangement();
        if (added)
        {
            undoStack.push_back ({ u ("Grabar"), std::move (before), markers });
            if (undoStack.size() > maxUndoSteps)
                undoStack.erase (undoStack.begin());
            redoStack.clear();
            dirty = true;
            const auto saveError = saveProject();   // que una toma nunca se pierda por un cierre inesperado
            if (saveError.isNotEmpty())
                warnings.add (saveError);
        }

        // Las tomas que ya están en el proyecto guardado no necesitan su ficha (si no se pudo guardar,
        // se quedan: al abrir el proyecto se recuperarían)
        if (! dirty)
            for (const auto& sidecar : placedSidecars)
                sidecar.deleteFile();
    }

    int StudioEngine::recoverInterruptedTakes()
    {
        if (! hasProject())
            return 0;

        std::set<juce::String> used;
        for (const auto& [id, clip] : clips)
            if (clip != nullptr && clip->file != juce::File())
                used.insert (clip->file.getFullPathName());

        int recovered = 0;
        juce::StringArray failed;
        for (const auto& entry : juce::RangedDirectoryIterator (audioFolder(), false, "*.amttoma", juce::File::findFiles))
        {
            const auto sidecar = entry.getFile();
            const auto wav = sidecar.getSiblingFile (sidecar.getFileNameWithoutExtension());
            if (! wav.existsAsFile() || used.count (wav.getFullPathName()) > 0)
            {
                sidecar.deleteFile();       // ya está en el proyecto (o no llegó a crearse)
                continue;
            }
            // Un archivo que ha cambiado hace poco puede ser una grabación en marcha (otra ventana del
            // programa): no se toca
            if (juce::Time::getCurrentTime() - wav.getLastModificationTime() < juce::RelativeTime::seconds (15.0))
                continue;

            const auto xml = juce::XmlDocument::parse (sidecar);
            if (xml == nullptr || ! xml->hasTagName ("AMTTAKE"))
            {
                failed.add (wav.getFileName());
                continue;
            }

           #if JUCE_WINDOWS
            const std::filesystem::path path (wav.getFullPathName().toWideCharPointer());
           #else
            const std::filesystem::path path (wav.getFullPathName().toStdString());
           #endif
            const auto repair = media::repairWavLength (path);
            if (repair == media::WavRepair::failed || repair == media::WavRepair::notWav)
            {
                failed.add (wav.getFileName());
                continue;
            }

            const double rate = clipsSampleRate > 0.0 ? clipsSampleRate : xml->getDoubleAttribute ("rate", sampleRate.load());
            juce::String error;
            std::shared_ptr<ClipData> clip;
            try
            {
                clip = loadClip (formats, wav, rate, 0, error);
            }
            catch (const std::bad_alloc&)
            {
                clip = nullptr;
            }
            if (clip == nullptr || clip->length() <= 0)
            {
                if (clip != nullptr)
                {
                    // Se cortó antes de grabar nada: no hay nada que recuperar
                    wav.deleteFile();
                    sidecar.deleteFile();
                }
                else
                {
                    failed.add (wav.getFileName());
                }
                continue;
            }

            if (clipsSampleRate <= 0.0)
                clipsSampleRate = rate;

            const int trackId = xml->getIntAttribute ("track", -1);
            int index = -1;
            for (size_t t = 0; t < tracks.size(); ++t)
                if (tracks[t].id == trackId && ! tracks[t].isMidi())
                    index = static_cast<int> (t);
            if (index < 0)
            {
                auto name = xml->getStringAttribute ("name").trim();
                index = addTrack ((name.isNotEmpty() ? name + " " : juce::String()) + u ("(recuperada)"), TrackSource::input, 0, clip->audio.getNumChannels() > 1);
                if (index < 0)
                {
                    failed.add (wav.getFileName());     // no caben más pistas
                    continue;
                }
            }

            clip->id = nextClipId();
            clips[clip->id] = clip;
            TrackClip tc;
            tc.clipId = clip->id;
            tc.start = std::max<std::int64_t> (0, xml->getStringAttribute ("start").getLargeIntValue());
            tc.length = clip->length();
            tracks[static_cast<size_t> (index)].clips.push_back (tc);
            sidecar.deleteFile();
            ++recovered;
        }

        if (recovered > 0)
        {
            // Sin paso de deshacer: es audio que ya era del proyecto
            undoStack.clear();
            redoStack.clear();
            rebuildArrangement();
            dirty = true;
            if (const auto error = saveProject(); error.isNotEmpty())
                warnings.add (error);
            warnings.add (recovered == 1
                              ? u ("Se ha recuperado una toma de una grabación que se cortó (el programa se cerró mientras grababa). Está en su pista, en su sitio.")
                              : u ("Se han recuperado ") + juce::String (recovered)
                                    + u (" tomas de una grabación que se cortó (el programa se cerró mientras grababa). Están en sus pistas, en su sitio."));
        }
        if (! failed.isEmpty())
            warnings.add (u ("No se pudieron recuperar estas tomas de una grabación que se cortó (siguen en la carpeta Audio del proyecto): ")
                          + failed.joinIntoString (", "));
        return recovered;
    }

    juce::StringArray StudioEngine::takeWarnings()
    {
        auto w = warnings;
        warnings.clear();
        return w;
    }

    // =====================================================================================
    // Tempo
    // =====================================================================================
    void StudioEngine::setTempo (double bpm)
    {
        tempo.store (juce::jlimit (30.0, 300.0, bpm));
        dirty = true;
    }

    void StudioEngine::setBeatsPerBar (int beats)
    {
        beatsPerBar.store (juce::jlimit (1, 12, beats));
        dirty = true;
    }

    // =====================================================================================
    // Proyecto
    // =====================================================================================
    juce::File StudioEngine::defaultProjectsFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("AudioMasterTool").getChildFile ("Proyectos");
    }

    void StudioEngine::closeProject()
    {
        jassert (! exporting.load());   // la interfaz no lo permite mientras se exporta
        if (recordSession.get() != nullptr)
            stop();
        completeRecording (true);        // las tomas que se estaban cerrando entran en el proyecto antes de cerrarlo
        command.store (static_cast<int> (Command::stop));
        playing.store (false);

        {
            const juce::ScopedLock sl (prepareLock);
            arrangement.publish (nullptr);
            tracks.clear();
        }
        masterChain->clear();
        clips.clear();
        pendingMidi.clear();
        clipboard = {};
        undoStack.clear();
        redoStack.clear();
        loopEnabled.store (false);
        loopStart.store (0);
        loopEnd.store (0);
        markers.clear();
        recordMode = RecordMode::normal;
        projectFolder = juce::File();
        dirty = false;
        lastTrackId = lastClipId = 0;
        clipsSampleRate = 0.0;
        position.store (0);
        playStart.store (0);
        sendChangeMessage();
    }

    juce::String StudioEngine::newProject (const juce::File& folder)
    {
        if (folder.exists() && ! folder.isDirectory())
            return u ("Ya existe un archivo con ese nombre.");
        if (folder.getChildFile ("project.xml").exists())
            return u ("Ya hay un proyecto en esa carpeta.");
        if (! folder.createDirectory() || ! folder.getChildFile ("Audio").createDirectory())
            return u ("No se puede crear la carpeta del proyecto: ") + folder.getFullPathName();

        closeProject();
        projectFolder = folder;
        clipsSampleRate = sampleRate.load();
        tempo.store (100.0);
        beatsPerBar.store (4);
        recordFloat.store (true);
        panLaw.store (static_cast<int> (PanLaw::constantPowerCentre));

        addTrack (u ("Guitarra"), TrackSource::input, 0, false);
        addTrack (u ("Voz"), TrackSource::input, 0, false);
        addTrack (u ("Teclado"), TrackSource::instrument, 0, false);
        undoStack.clear();   // un proyecto nuevo empieza sin nada que deshacer

        dirty = true;
        return saveProject();
    }

    std::unique_ptr<juce::XmlElement> StudioEngine::createXml() const
    {
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : 48000.0;
        auto xml = std::make_unique<juce::XmlElement> ("AMTPROJECT");
        xml->setAttribute ("version", projectVersion);
        xml->setAttribute ("tempo", tempo.load());
        xml->setAttribute ("beatsPerBar", beatsPerBar.load());
        xml->setAttribute ("click", clickEnabled.load());
        xml->setAttribute ("recordFloat", recordFloat.load());
        xml->setAttribute ("clickVolume", static_cast<double> (clickVolume.load()));
        xml->setAttribute ("countIn", countInBars.load());
        xml->setAttribute ("panLaw", panLaw.load());
        xml->setAttribute ("master", static_cast<double> (masterVolume.load()));
        xml->setAttribute ("cursor", static_cast<double> (position.load()) / sr);
        xml->setAttribute ("loop", loopEnabled.load());
        xml->setAttribute ("loopStart", static_cast<double> (loopStart.load()) / sr);
        xml->setAttribute ("loopEnd", static_cast<double> (loopEnd.load()) / sr);

        xml->setAttribute ("recordMode", static_cast<int> (recordMode));

        for (const auto& m : markers)
        {
            auto* mx = xml->createNewChildElement ("MARKER");
            mx->setAttribute ("time", static_cast<double> (m.position) / sr);
            mx->setAttribute ("name", m.name);
        }

        xml->createNewChildElement ("MASTER")->addChildElement (masterChain->saveState().release());

        for (const auto& t : tracks)
        {
            auto* tx = xml->createNewChildElement ("TRACK");
            tx->setAttribute ("id", t.id);
            tx->setAttribute ("name", t.name);
            tx->setAttribute ("colour", t.colour.toString());
            tx->setAttribute ("source", sourceKey (t.source));
            tx->setAttribute ("input", t.inputChannel);
            tx->setAttribute ("stereo", t.stereoInput);
            tx->setAttribute ("volume", static_cast<double> (t.controls->volume.load()));
            tx->setAttribute ("pan", static_cast<double> (t.controls->pan.load()));
            tx->setAttribute ("mute", t.controls->mute.load());
            tx->setAttribute ("solo", t.controls->solo.load());
            tx->setAttribute ("monitor", t.controls->monitor.load());
            tx->addChildElement (t.chain->saveState().release());
            if (t.instrument != nullptr)
            {
                auto* ix = tx->createNewChildElement ("INSTRUMENT");
                const auto& ref = t.instrument->ref;
                ix->setAttribute ("kind", ref.kind);
                ix->setAttribute ("location", ref.location);
                ix->setAttribute ("name", ref.name);
                ix->setAttribute ("program", ref.program);
                ix->setAttribute ("drums", t.instrument->drumChannel.load());
                if (auto* inst = t.instrument->host.getInstrument(); inst != nullptr && inst->kind() == instruments::Instrument::Kind::plugin)
                {
                    const auto state = inst->saveState();
                    if (state.getSize() > 0)
                        ix->setAttribute ("state", state.toBase64Encoding());
                }
                else if (t.instrument->pendingState.getSize() > 0)
                {
                    ix->setAttribute ("state", t.instrument->pendingState.toBase64Encoding());   // aún cargando: no se pierde
                }
            }

            for (const auto& tc : t.clips)
            {
                const auto it = clips.find (tc.clipId);
                if (it == clips.end())
                    continue;
                auto* cx = tx->createNewChildElement ("CLIP");
                cx->setAttribute ("file", it->second->file.getRelativePathFrom (projectFolder).replaceCharacter ('\\', '/'));
                cx->setAttribute ("start", static_cast<double> (tc.start) / sr);
                cx->setAttribute ("offset", static_cast<double> (tc.offset) / sr);
                cx->setAttribute ("length", static_cast<double> (tc.length) / sr);
                if (tc.fadeIn > 0)  cx->setAttribute ("fadeIn", static_cast<double> (tc.fadeIn) / sr);
                if (tc.fadeOut > 0) cx->setAttribute ("fadeOut", static_cast<double> (tc.fadeOut) / sr);
                if (std::abs (tc.gainDb) > 1.0e-4f) cx->setAttribute ("gain", static_cast<double> (tc.gainDb));
            }
            for (const auto& missing : t.missingClips)
                tx->addChildElement (new juce::XmlElement (*missing));
        }
        return xml;
    }

    juce::String StudioEngine::saveProject()
    {
        if (! hasProject())
            return u ("No hay ningún proyecto abierto.");

        if (auto error = writePendingMidi(); error.isNotEmpty())
            return error;
        const auto file = projectFolder.getChildFile ("project.xml");

        // Copia de seguridad del que había (si se escribió con este motor y no es igual): las 10 últimas
        if (file.existsAsFile())
        {
            const auto backups = projectFolder.getChildFile ("Copias de seguridad");
            if (backups.createDirectory())
            {
                const auto name = "project " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".xml";
                file.copyFileTo (backups.getChildFile (name).getNonexistentSibling());
                auto list = backups.findChildFiles (juce::File::findFiles, false, "project *.xml");
                std::sort (list.begin(), list.end(), [] (const juce::File& a, const juce::File& b)
                           { return a.getFileName() > b.getFileName(); });
                for (int i = maxProjectBackups; i < list.size(); ++i)
                    list.getReference (i).deleteFile();
            }
        }

        juce::TemporaryFile temp (file);
        if (! createXml()->writeTo (temp.getFile()) || ! temp.overwriteTargetFileWithTemporary())
            return u ("No se pudo guardar el proyecto en ") + file.getFullPathName();

        dirty = false;
        projectFolder.getChildFile ("project.autosave.xml").deleteFile();
        rememberProjectFile();
        sendChangeMessage();
        return {};
    }

    juce::String StudioEngine::autosave()
    {
        if (! hasProject() || ! dirty || structureLocked())
            return {};
        if (auto error = writePendingMidi(); error.isNotEmpty())
            return error;
        const auto file = projectFolder.getChildFile ("project.autosave.xml");
        juce::TemporaryFile temp (file);
        if (! createXml()->writeTo (temp.getFile()) || ! temp.overwriteTargetFileWithTemporary())
            return u ("No se pudo hacer el autoguardado en ") + file.getFullPathName();
        return {};
    }

    bool StudioEngine::hasAutosave() const
    {
        if (! hasProject())
            return false;
        const auto autosaved = projectFolder.getChildFile ("project.autosave.xml");
        const auto saved = projectFolder.getChildFile ("project.xml");
        return autosaved.existsAsFile() && (! saved.existsAsFile() || autosaved.getLastModificationTime() > saved.getLastModificationTime());
    }

    juce::String StudioEngine::restoreAutosave()
    {
        if (! hasProject())
            return u ("No hay ningún proyecto abierto.");
        const auto folder = projectFolder;
        const auto file = folder.getChildFile ("project.autosave.xml");
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("AMTPROJECT") || xml->getIntAttribute ("version", 0) > projectVersion)
            return u ("El autoguardado no se puede leer: ") + file.getFullPathName();
        file.copyFileTo (folder.getChildFile ("project.autosave-recuperado.xml"));    // por si acaso
        closeProject();
        projectFolder = folder;
        auto error = restoreFromXml (*xml);
        dirty = true;                       // lo recuperado aún no está en project.xml
        rememberProjectFile();
        sendChangeMessage();
        return error;
    }

    void StudioEngine::discardAutosave()
    {
        if (hasProject())
            projectFolder.getChildFile ("project.autosave.xml").deleteFile();
    }

    void StudioEngine::rememberProjectFile()
    {
        const auto file = projectFolder.getChildFile ("project.xml");
        projectFileTime = file.getLastModificationTime();
        projectFileSize = file.existsAsFile() ? file.getSize() : -1;
    }

    bool StudioEngine::projectChangedOnDisk() const
    {
        if (! hasProject())
            return false;
        const auto file = projectFolder.getChildFile ("project.xml");
        if (! file.existsAsFile())
            return false;      // borrado o moviéndose: no hay nada que cargar
        return file.getLastModificationTime() != projectFileTime || file.getSize() != projectFileSize;
    }

    juce::String StudioEngine::openProject (const juce::File& folder)
    {
        const auto file = folder.getChildFile ("project.xml");
        juce::XmlDocument document (file);
        auto xml = document.getDocumentElement();
        // XML cortado: JUCE a veces da lo que pudo leer sin quejarse, así que también se mira que el archivo termine
        // donde termina el elemento (como lo escribe createXml)
        const auto ending = file.loadFileAsString().trimEnd();
        const bool damaged = document.getLastParseError().isNotEmpty()
                          || ! (ending.endsWith ("</AMTPROJECT>") || ending.endsWith ("/>"));
        juce::String notice;
        if ((xml == nullptr || damaged || ! xml->hasTagName ("AMTPROJECT")) && file.existsAsFile())
        {
            // project.xml dañado (un corte de luz mientras se guardaba en otro programa, un disco con fallos):
            // se abre la copia de seguridad más reciente que se pueda leer
            auto list = folder.getChildFile ("Copias de seguridad").findChildFiles (juce::File::findFiles, false, "project *.xml");
            std::sort (list.begin(), list.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName() > b.getFileName(); });
            for (const auto& backup : list)
            {
                juce::XmlDocument backupDocument (backup);
                auto candidate = backupDocument.getDocumentElement();
                const auto backupEnding = backup.loadFileAsString().trimEnd();
                if (candidate != nullptr && backupDocument.getLastParseError().isEmpty() && candidate->hasTagName ("AMTPROJECT")
                    && (backupEnding.endsWith ("</AMTPROJECT>") || backupEnding.endsWith ("/>")))
                {
                    xml = std::move (candidate);
                    notice = u ("project.xml estaba dañado: se ha abierto la copia de seguridad ") + backup.getFileName()
                           + u (". Guarda el proyecto para arreglarlo.");
                    break;
                }
            }
        }
        if (xml == nullptr || ! xml->hasTagName ("AMTPROJECT") || (damaged && notice.isEmpty()))
            return u ("No es un proyecto de AudioMasterTool: ") + folder.getFullPathName();
        if (xml->getIntAttribute ("version", 0) > projectVersion)
            return u ("El proyecto se creó con una versión más nueva del programa.");

        closeProject();
        projectFolder = folder;
        auto error = restoreFromXml (*xml);
        if (notice.isNotEmpty())
        {
            error = error.isNotEmpty() ? notice + "\n" + error : notice;
            dirty = true;
            rememberProjectFile();
            sendChangeMessage();
            return error;
        }
        dirty = false;
        rememberProjectFile();
        sendChangeMessage();
        return error;
    }

    bool StudioEngine::needsSampleRateReload() const noexcept
    {
        const double sr = sampleRate.load();
        return hasProject() && ! clips.empty() && sr > 0.0 && clipsSampleRate > 0.0 && std::abs (sr - clipsSampleRate) > 0.5
               && ! structureLocked();
    }

    juce::String StudioEngine::reloadForSampleRate()
    {
        if (! hasProject() || structureLocked())
            return {};
        if (playing.load())
            stop();

        const bool wasDirty = dirty;
        if (auto error = writePendingMidi(); error.isNotEmpty())
            return error;
        auto xml = createXml();
        const auto folder = projectFolder;
        closeProject();
        projectFolder = folder;
        auto error = restoreFromXml (*xml);
        dirty = wasDirty;
        sendChangeMessage();
        return error;
    }

    juce::String StudioEngine::restoreFromXml (const juce::XmlElement& xml)
    {
        const double sr = sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0;
        clipsSampleRate = sr;
        juce::StringArray problems;

        tempo.store (juce::jlimit (30.0, 300.0, xml.getDoubleAttribute ("tempo", 100.0)));
        beatsPerBar.store (juce::jlimit (1, 12, xml.getIntAttribute ("beatsPerBar", 4)));
        clickEnabled.store (xml.getBoolAttribute ("click", true));
        recordFloat.store (xml.getBoolAttribute ("recordFloat", true));
        clickVolume.store (juce::jlimit (0.0f, 1.0f, static_cast<float> (xml.getDoubleAttribute ("clickVolume", 0.7))));
        countInBars.store (juce::jlimit (0, 4, xml.getIntAttribute ("countIn", 1)));
        // Proyectos anteriores: balance (como sonaban)
        panLaw.store (juce::jlimit (0, 2, xml.getIntAttribute ("panLaw", static_cast<int> (PanLaw::balance))));
        masterVolume.store (juce::jlimit (0.0f, 1.5f, static_cast<float> (xml.getDoubleAttribute ("master", 1.0))));

        std::vector<std::pair<int, std::vector<fx::EffectChain::PendingPlugin>>> pendingPlugins;
        std::vector<std::tuple<int, InstrumentRef, juce::MemoryBlock>> pendingInstruments;
        std::map<int, int> newTrackIds;      // identificador guardado -> el de ahora (sidechain)
        std::map<juce::String, std::shared_ptr<ClipData>> loadedFiles;   // un archivo dividido en trozos se carga una vez
        loopEnabled.store (xml.getBoolAttribute ("loop", false));
        loopStart.store (static_cast<std::int64_t> (std::llround (std::max (0.0, xml.getDoubleAttribute ("loopStart", 0.0)) * sr)));
        loopEnd.store (std::max (loopStart.load(), static_cast<std::int64_t> (std::llround (std::max (0.0, xml.getDoubleAttribute ("loopEnd", 0.0)) * sr))));

        recordMode = static_cast<RecordMode> (juce::jlimit (0, 2, xml.getIntAttribute ("recordMode", 0)));

        markers.clear();
        for (auto* mx : xml.getChildWithTagNameIterator ("MARKER"))
            if (static_cast<int> (markers.size()) < maxMarkers)
                markers.push_back ({ static_cast<std::int64_t> (std::llround (std::max (0.0, mx->getDoubleAttribute ("time", 0.0)) * sr)),
                                     mx->getStringAttribute ("name").substring (0, 60) });
        sortMarkers();

        for (auto* tx : xml.getChildWithTagNameIterator ("TRACK"))
        {
            if (getNumTracks() >= maxTracks)
                break;

            Track t;
            // El identificador se conserva: lo usan los sidechain y las fichas de las tomas a medio grabar
            const int savedId = tx->getIntAttribute ("id", 0);
            const bool usable = savedId > 0 && savedId < 1000000 && trackIndexForId (savedId) < 0;
            t.id = usable ? savedId : lastTrackId + 1;
            while (! usable && trackIndexForId (t.id) >= 0)
                ++t.id;
            lastTrackId = std::max (lastTrackId, t.id);
            if (savedId > 0)
                newTrackIds.emplace (savedId, t.id);
            t.name = tx->getStringAttribute ("name", u ("Pista ") + juce::String (t.id)).substring (0, 60);
            t.colour = juce::Colour::fromString (tx->getStringAttribute ("colour", colourForIndex (getNumTracks()).toString()));
            t.source = sourceFromKey (tx->getStringAttribute ("source"));
            t.inputChannel = juce::jlimit (0, 63, tx->getIntAttribute ("input", 0));
            t.stereoInput = tx->getBoolAttribute ("stereo", false);
            t.controls->volume.store (juce::jlimit (0.0f, 1.5f, static_cast<float> (tx->getDoubleAttribute ("volume", 0.8))));
            t.controls->pan.store (juce::jlimit (-1.0f, 1.0f, static_cast<float> (tx->getDoubleAttribute ("pan", 0.0))));
            t.controls->mute.store (tx->getBoolAttribute ("mute", false));
            t.controls->solo.store (tx->getBoolAttribute ("solo", false));
            t.controls->monitor.store (tx->getBoolAttribute ("monitor", true));

            if (sampleRate.load() > 0.0)
                t.chain->prepare (sampleRate.load(), std::min (blockSize.load(), maxChunk));
            if (auto* chainXml = tx->getChildByName ("CHAIN"))
            {
                auto pending = t.chain->restoreBuiltins (*chainXml);
                if (! pending.empty())
                    pendingPlugins.emplace_back (t.id, std::move (pending));
            }
            if (t.isMidi())
            {
                t.instrument = createMidiInstrument();
                if (auto* ix = tx->getChildByName ("INSTRUMENT"))
                {
                    InstrumentRef ref;
                    ref.kind = ix->getStringAttribute ("kind", "builtin");
                    ref.location = ix->getStringAttribute ("location");
                    ref.name = ix->getStringAttribute ("name");
                    ref.program = ix->getIntAttribute ("program", -1);
                    t.instrument->drumChannel.store (ix->getBoolAttribute ("drums", false));
                    juce::MemoryBlock state;
                    if (ix->hasAttribute ("state"))
                        state.fromBase64Encoding (ix->getStringAttribute ("state"));
                    if (ref.kind == "builtin-drums")
                    {
                        t.instrument->host.setInstrument (instruments::createBuiltinDrumKit()).reset();
                        t.instrument->ref = ref;
                    }
                    else if (ref.kind != "builtin" && ref.location.isNotEmpty())
                    {
                        pendingInstruments.emplace_back (t.id, ref, std::move (state));
                    }
                }
            }

            for (auto* cx : tx->getChildWithTagNameIterator ("CLIP"))
            {
                const auto relative = cx->getStringAttribute ("file");
                const auto file = projectFolder.getChildFile (relative);

                // Solo se aceptan archivos dentro de la carpeta del proyecto.
                if (relative.isEmpty() || ! file.isAChildOf (projectFolder))
                {
                    problems.add (u ("Ruta de toma no válida ignorada: ") + relative);
                    continue;
                }

                std::shared_ptr<ClipData> clip;
                const bool midiFile = file.hasFileExtension (".mid");
                if (midiFile != t.isMidi())
                {
                    problems.add (u ("Toma que no encaja con su pista ignorada: ") + relative);
                    continue;
                }
                if (auto cached = loadedFiles.find (file.getFullPathName()); cached != loadedFiles.end())
                {
                    clip = cached->second;
                }
                else
                {
                    juce::String error;
                    clip = midiFile ? loadMidiClip (file, sr, error) : loadClip (formats, file, sr, 0, error);
                    if (clip == nullptr)
                    {
                        // Archivo que falta (disco sin conectar, movido...): la toma sigue en el proyecto para cuando vuelva
                        problems.add (error);
                        t.missingClips.push_back (std::make_shared<const juce::XmlElement> (*cx));
                        continue;
                    }
                    clip->id = nextClipId();
                    clips[clip->id] = clip;
                    loadedFiles[file.getFullPathName()] = clip;
                }

                auto samples = [sr] (double seconds) { return static_cast<std::int64_t> (std::llround (std::max (0.0, seconds) * sr)); };
                TrackClip tc;
                tc.clipId = clip->id;
                tc.start = samples (cx->getDoubleAttribute ("start", 0.0));
                tc.offset = std::min (samples (cx->getDoubleAttribute ("offset", 0.0)), std::max<std::int64_t> (0, clip->length() - 1));
                const auto available = clip->length() - tc.offset;
                tc.length = cx->hasAttribute ("length") ? std::clamp (samples (cx->getDoubleAttribute ("length")), std::int64_t (1), available)
                                                        : available;
                tc.fadeIn = samples (cx->getDoubleAttribute ("fadeIn", 0.0));
                tc.fadeOut = samples (cx->getDoubleAttribute ("fadeOut", 0.0));
                tc.gainDb = static_cast<float> (cx->getDoubleAttribute ("gain", 0.0));
                t.clips.push_back (clampFades (tc));
            }

            {
                const juce::ScopedLock sl (prepareLock);
                tracks.push_back (std::move (t));
            }
        }

        for (auto& t : tracks)
            t.chain->remapKeyTracks ([&newTrackIds] (int oldId)
            {
                const auto it = newTrackIds.find (oldId);
                return it != newTrackIds.end() ? it->second : fx::ChainSlot::noKeyTrack;
            });
        rebuildArrangement();
        locate (static_cast<std::int64_t> (std::max (0.0, xml.getDoubleAttribute ("cursor", 0.0)) * sr));

        if (auto* master = xml.getChildByName ("MASTER"))
            if (auto* chainXml = master->getChildByName ("CHAIN"))
            {
                auto pending = masterChain->restoreBuiltins (*chainXml);
                if (! pending.empty())
                    pendingPlugins.emplace_back (masterId, std::move (pending));
            }

        for (auto& [trackId, pending] : pendingPlugins)
            restorePlugins (trackId, std::move (pending));
        for (auto& [trackId, ref, state] : pendingInstruments)
            loadTrackInstrument (trackId, ref, std::move (state));

        warnings.addArray (problems);
        return problems.joinIntoString ("\n");
    }

    void StudioEngine::restorePlugins (int trackId, std::vector<fx::EffectChain::PendingPlugin> pending)
    {
        if (! pluginLoader)
        {
            warnings.add (u ("No se pueden cargar plugins de efecto en este momento."));
            return;
        }

        std::weak_ptr<bool> weak = alive;
        const double sr = sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0;
        const int bs = std::min (blockSize.load(), maxChunk);

        for (size_t k = 0; k < pending.size(); ++k)
        {
            const int token = pending[k].token;
            const auto identifier = pending[k].identifier;
            const auto name = pending[k].state->getStringAttribute ("name", identifier);

            pluginLoader (identifier, sr, bs,
                [this, weak, trackId, token, identifier, name] (std::unique_ptr<juce::AudioPluginInstance> plugin, const juce::String& error)
                {
                    if (weak.lock() == nullptr)
                        return;

                    fx::EffectChain* target = trackId == masterId ? masterChain.get() : nullptr;
                    for (auto& t : tracks)
                        if (t.id == trackId)
                            target = t.chain.get();
                    if (target == nullptr)
                        return;
                    if (plugin == nullptr)
                    {
                        target->failPlugin (token, error.isNotEmpty() ? error : u ("no se pudo cargar"));
                        warnings.add (u ("No se pudo cargar el efecto \"") + name + "\": " + error
                                      + u (". Su sitio y sus ajustes se conservan en el proyecto."));
                    }
                    else
                    {
                        target->resolvePlugin (token, std::make_unique<fx::PluginSlot> (std::move (plugin), identifier));
                    }
                    sendChangeMessage();
                });
        }
    }

    // =====================================================================================
    // Exportación
    // =====================================================================================
    std::int64_t StudioEngine::longestTrackLatency (const Arrangement* arr) noexcept
    {
        int longest = 0;
        if (arr != nullptr)
            for (const auto& t : arr->tracks)
                longest = std::max (longest, t.chain->latencySamples());
        return longest;
    }

    juce::String StudioEngine::exportMix (const juce::File& wavFile, const std::function<bool (double)>& keepGoing,
                                          const ExportOptions& options, ExportReport* report)
    {
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : sampleRate.load();
        if (sr <= 0.0)
            return u ("No hay frecuencia de muestreo.");

        if (exporting.exchange (true))
            return u ("Ya hay una exportación en marcha.");

        // Pausar el estudio en el hilo de audio
        suspended.store (true, std::memory_order_seq_cst);
        while (processing.load (std::memory_order_seq_cst))
            juce::Thread::yield();

        auto resetChains = [this]
        {
            if (auto* a = arrangement.get())
                for (const auto& t : a->tracks)
                {
                    t.chain->reset();
                    t.controls->gainLeft = t.controls->gainRight = -1.0f;   // sin rampa al empezar
                    if (t.midi != nullptr)
                    {
                        // El audio está parado: se puede tocar el estado del hilo de audio
                        t.midi->host.panic();
                        t.midi->sounding.fill (false);
                        t.midi->resetLive();
                        t.midi->expectedPosition = -1;
                    }
                }
            masterChain->reset();
        };
        auto resume = [this, resetChains]
        {
            resetChains();
            suspended.store (false, std::memory_order_seq_cst);
            exporting.store (false);
        };

        const auto* arr = arrangement.get();
        std::int64_t end = 0;
        if (arr != nullptr)
            for (const auto& t : arr->tracks)
                for (const auto& seg : t.segments)
                    end = std::max (end, seg.start + seg.length);

        if (end <= 0)
        {
            resume();
            return u ("El proyecto no tiene ninguna toma que exportar.");
        }

        // Cola de reverb y delay: se sigue hasta que la mezcla queda en silencio (-90 dBFS durante
        // medio segundo), como mucho 20 s. Las dos pasadas dan exactamente lo mismo.
        // Los pedales con retardo se compensan: se empieza antes del 0 (para que sus pistas no pierdan
        // el principio) y se quita del archivo ese trozo y lo que retrasa la cadena del máster.
        const auto masterLatency = static_cast<std::int64_t> (masterChain->latencySamples());
        const auto preroll = longestTrackLatency (arr);
        const auto lead = preroll + masterLatency;
        const auto total = end + masterLatency + static_cast<std::int64_t> (sr * 20.0);
        const auto silenceNeeded = static_cast<std::int64_t> (sr * 0.5);
        constexpr float silenceLevel = 3.1623e-5f;     // -90 dBFS
        const float master = masterVolume.load();
        const LiveSources none {};
        const int passes = options.normalize ? 2 : 1;

        // Una pasada de mezcla: entrega cada trozo (con el máster y el volumen general) a 'sink'
        auto renderPass = [&] (int pass, const std::function<bool (float*, float*, int)>& sink) -> juce::String
        {
            resetChains();
            int unused = 0;
            std::int64_t silentRun = 0;
            std::int64_t skip = lead;
            for (std::int64_t pos = -preroll; pos < total; pos += maxChunk)
            {
                const int n = static_cast<int> (std::min<std::int64_t> (maxChunk, total - pos));
                float* left = mixBuffer.getWritePointer (0);
                float* right = mixBuffer.getWritePointer (1);
                juce::FloatVectorOperations::clear (left, n);
                juce::FloatVectorOperations::clear (right, n);

                processChunk (arr, nullptr, nullptr, 0, 0, none, left, right, n, pos, true, true, unused);
                masterChain->process (left, right, n);
                mixBuffer.applyGain (0, n, master);

                const int drop = static_cast<int> (std::min<std::int64_t> (skip, n));
                skip -= drop;
                if (drop < n && ! sink (left + drop, right + drop, n - drop))
                    return u ("Error al escribir el archivo exportado (¿disco lleno?).");

                if (pos + n > end + masterLatency)
                {
                    const float peak = std::max (juce::FloatVectorOperations::findMaximum (left, n), -juce::FloatVectorOperations::findMinimum (left, n));
                    const float peakR = std::max (juce::FloatVectorOperations::findMaximum (right, n), -juce::FloatVectorOperations::findMinimum (right, n));
                    silentRun = std::max (peak, peakR) < silenceLevel ? silentRun + n : 0;
                    if (silentRun >= silenceNeeded)
                        break;
                }

                const double done = (static_cast<double> (pass) + std::min (1.0, static_cast<double> (std::max<std::int64_t> (0, pos + n)) / static_cast<double> (end + silenceNeeded))) / passes;
                if (keepGoing && ! keepGoing (done))
                    return u ("Exportación cancelada.");
            }
            return {};
        };

        ExportReport info;
        juce::String error;
        std::unique_ptr<juce::AudioFormatWriter> writer;

        const double outRate = options.outputRate > 0.0 ? options.outputRate : sr;
        const bool convertRate = std::abs (outRate - sr) > 0.5;
        const int bits = options.bitDepth == 16 || options.bitDepth == 32 ? options.bitDepth : 24;

        // Escritor final: 16 bits (con tramado TPDF al redondear), 24 bits o 32 bits en coma flotante
        juce::Random ditherNoise (0x5eed);
        std::vector<float> ditherL (static_cast<size_t> (maxChunk)), ditherR (static_cast<size_t> (maxChunk));
        auto writeBlock = [&] (const float* l, const float* r, int n) -> bool
        {
            if (bits != 16)
            {
                const float* data[2] = { l, r };
                return writer->writeFromFloatArrays (data, 2, n);
            }
            // Tramado triangular de ±1 LSB: el redondeo a 16 bits deja ruido blanco en vez de distorsión
            constexpr float lsb = 1.0f / 32768.0f;
            for (int offset = 0; offset < n; offset += maxChunk)
            {
                const int m = std::min (maxChunk, n - offset);
                for (int i = 0; i < m; ++i)
                {
                    ditherL[static_cast<size_t> (i)] = l[offset + i] + (ditherNoise.nextFloat() - ditherNoise.nextFloat()) * lsb;
                    ditherR[static_cast<size_t> (i)] = r[offset + i] + (ditherNoise.nextFloat() - ditherNoise.nextFloat()) * lsb;
                }
                const float* data[2] = { ditherL.data(), ditherR.data() };
                if (! writer->writeFromFloatArrays (data, 2, m))
                    return false;
            }
            return true;
        };

        if (options.normalize || convertRate)
        {
            // Pasada 1: la mezcla tal cual, en memoria. Después, si hace falta, otra frecuencia de muestreo
            // (conversor sin aliasing) y el volumen con el limitador de pico real del masterizador
            // (anticipación, detección x4 entre muestras y varias vueltas hasta la sonoridad pedida).
            // Un limitador de muestras no basta: el pico real se le escapa.
            constexpr double maxNormalizeSeconds = 60.0 * 60.0;
            if (static_cast<double> (total) > sr * (maxNormalizeSeconds + 20.0))
                error = u ("Para ajustar el volumen o cambiar la frecuencia la canción no puede pasar de una hora: expórtala tal cual y conviértela aparte.");

            std::vector<float> mixL, mixR;
            if (error.isEmpty())
            {
                try
                {
                    mixL.reserve (static_cast<size_t> (end + silenceNeeded));
                    mixR.reserve (static_cast<size_t> (end + silenceNeeded));
                }
                catch (const std::bad_alloc&)
                {
                    error = u ("No hay memoria suficiente para ajustar el volumen: expórtala sin ajustar y masterízala aparte.");
                }
            }
            if (error.isEmpty())
            {
                try
                {
                    error = renderPass (0, [&mixL, &mixR] (float* l, float* r, int n)
                    {
                        mixL.insert (mixL.end(), l, l + n);
                        mixR.insert (mixR.end(), r, r + n);
                        return true;
                    });
                }
                catch (const std::bad_alloc&)
                {
                    error = u ("No hay memoria suficiente para ajustar el volumen: expórtala sin ajustar y masterízala aparte.");
                }
            }
            if (error.isEmpty() && mixL.empty())
                error = u ("La mezcla está vacía.");

            if (error.isEmpty() && convertRate)
            {
                try
                {
                    const dsp::Resampler resampler (sr, outRate);
                    auto newL = resampler.process (mixL.data(), static_cast<std::int64_t> (mixL.size()));
                    mixL = {};
                    auto newR = resampler.process (mixR.data(), static_cast<std::int64_t> (mixR.size()));
                    mixL = std::move (newL);
                    mixR = std::move (newR);
                }
                catch (const std::bad_alloc&)
                {
                    error = u ("No hay memoria suficiente para cambiar la frecuencia de muestreo: expórtala tal cual y conviértela aparte.");
                }
                if (error.isEmpty() && keepGoing && ! keepGoing (0.5))
                    error = u ("Exportación cancelada.");
            }

            std::vector<std::vector<float>> mastered;
            dsp::mastering::Report masterReport;
            if (error.isEmpty() && options.normalize)
            {
                dsp::mastering::Settings settings;     // solo volumen y limitador: la mezcla no cambia de sonido
                settings.highPassHz = 0.0;
                settings.normalize = true;
                settings.targetLufs = options.targetLufs;
                settings.ceilingDbTp = std::clamp (options.ceilingDb, -6.0, 0.0);
                const float* input[2] = { mixL.data(), mixR.data() };
                bool cancelled = false;
                const bool done = dsp::mastering::process (input, 2, mixL.size(), outRate, settings, nullptr, mastered, &masterReport,
                                                           [&keepGoing, &cancelled] (double x)
                                                           {
                                                               if (keepGoing && ! keepGoing (0.5 + 0.5 * x))
                                                                   cancelled = true;
                                                               return ! cancelled;
                                                           });
                if (! done)
                    error = cancelled ? u ("Exportación cancelada.") : u ("No se pudo ajustar el volumen de la mezcla.");
                else if (mastered.size() < 2 || mastered[0].size() != mixL.size())
                    error = u ("No se pudo ajustar el volumen de la mezcla.");
                if (error.isEmpty() && (masterReport.inLufs <= dsp::LoudnessMeter::silence || masterReport.inLufs < -70.0))
                    error = u ("La mezcla está en silencio: no se puede ajustar su volumen.");
                if (error.isEmpty())
                {
                    mixL = {};
                    mixR = {};
                    info.integratedBefore = masterReport.inLufs;
                    info.integrated = masterReport.outLufs;
                    info.truePeak = masterReport.outTruePeak;
                    info.appliedGainDb = masterReport.gainDb;
                    info.limiterMaxDb = masterReport.limiterMaxDb;
                    for (const auto& w : masterReport.warnings)
                        info.warnings.add (juce::String::fromUTF8 (w.c_str()));
                }
            }
            else if (error.isEmpty())
            {
                // Solo otra frecuencia: la sonoridad se mide en lo que se escribe
                dsp::LoudnessMeter meter2;
                meter2.prepare (outRate);
                meter2.process (mixL.data(), mixR.data(), static_cast<int> (mixL.size()));
                info.integrated = info.integratedBefore = meter2.integratedLufs();
                info.truePeak = meter2.truePeakDb();
                mastered.push_back (std::move (mixL));
                mastered.push_back (std::move (mixR));
            }

            if (error.isEmpty())
            {
                writer = createExportWavWriter (wavFile, outRate, 2, bits);
                if (writer == nullptr)
                    error = u ("No se puede crear el archivo: ") + wavFile.getFullPathName();
                else if (! writeBlock (mastered[0].data(), mastered[1].data(), static_cast<int> (mastered[0].size())))
                    error = u ("Error al escribir el archivo exportado (¿disco lleno?).");
            }
        }
        else
        {
            // Una pasada: la mezcla tal cual
            writer = createExportWavWriter (wavFile, sr, 2, bits);
            if (writer == nullptr)
                error = u ("No se puede crear el archivo: ") + wavFile.getFullPathName();
            else
            {
                dsp::LoudnessMeter finalMeter;
                finalMeter.prepare (sr);
                error = renderPass (0, [&] (float* l, float* r, int n)
                {
                    finalMeter.process (l, r, n);
                    return writeBlock (l, r, n);
                });
                info.integrated = info.integratedBefore = finalMeter.integratedLufs();
                info.truePeak = finalMeter.truePeakDb();
            }
        }

        writer.reset();
        resume();

        if (error.isNotEmpty())
            wavFile.deleteFile();
        else if (report != nullptr)
            *report = info;
        return error;
    }

    juce::String StudioEngine::exportStems (const juce::File& folder, const std::function<bool (double)>& keepGoing,
                                            bool throughMaster, juce::Array<juce::File>* files)
    {
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : sampleRate.load();
        if (sr <= 0.0)
            return u ("No hay frecuencia de muestreo.");
        if (! folder.isDirectory() && ! folder.createDirectory())
            return u ("No se puede crear la carpeta ") + folder.getFullPathName();
        if (exporting.exchange (true))
            return u ("Ya hay una exportación en marcha.");

        suspended.store (true, std::memory_order_seq_cst);
        while (processing.load (std::memory_order_seq_cst))
            juce::Thread::yield();

        const auto* arr = arrangement.get();
        auto resetChains = [this, arr]
        {
            if (arr != nullptr)
                for (const auto& t : arr->tracks)
                {
                    t.chain->reset();
                    t.controls->gainLeft = t.controls->gainRight = -1.0f;   // sin rampa al empezar
                    if (t.midi != nullptr)
                    {
                        t.midi->host.panic();
                        t.midi->sounding.fill (false);
                        t.midi->resetLive();
                        t.midi->expectedPosition = -1;
                    }
                }
            masterChain->reset();
        };

        // Pistas que suenan: no silenciadas y con algo que tocar
        std::int64_t end = 0;
        std::vector<int> stems;
        if (arr != nullptr)
            for (size_t i = 0; i < arr->tracks.size(); ++i)
            {
                const auto& t = arr->tracks[i];
                std::int64_t trackEnd = 0;
                for (const auto& seg : t.segments)
                    trackEnd = std::max (trackEnd, seg.start + seg.length);
                if (trackEnd <= 0 || t.controls->mute.load())
                    continue;
                stems.push_back (static_cast<int> (i));
                end = std::max (end, trackEnd);
            }

        juce::String error;
        if (stems.empty())
            error = u ("No hay ninguna pista con tomas que exportar (las silenciadas no se exportan).");

        // Un archivo por pista; se quedan abiertos para igualar al final la duración de todos
        struct Stem
        {
            juce::File file;
            std::unique_ptr<juce::AudioFormatWriter> writer;
            std::int64_t written = 0;
        };
        std::vector<Stem> outputs;
        if (error.isEmpty())
        {
            int number = 0;
            for (const int index : stems)
            {
                ++number;
                juce::String trackName;
                for (const auto& t : tracks)
                    if (t.id == arr->tracks[static_cast<size_t> (index)].trackId)
                        trackName = t.name;
                auto name = juce::File::createLegalFileName (trackName.trim());
                if (name.isEmpty())
                    name = u ("Pista");
                Stem stem;
                stem.file = folder.getChildFile (juce::String (number).paddedLeft ('0', 2) + " - " + name + ".wav").getNonexistentSibling (true);
                stem.writer = createWavWriter (stem.file, sr, 2, true);
                if (stem.writer == nullptr)
                {
                    error = u ("No se puede crear el archivo: ") + stem.file.getFullPathName();
                    break;
                }
                outputs.push_back (std::move (stem));
            }
        }

        // Cada pista en su pasada (así los pedales del máster, si se usan, no mezclan el estado de varias)
        const auto maxTail = static_cast<std::int64_t> (sr * 20.0);
        const auto silenceNeeded = static_cast<std::int64_t> (sr * 0.5);
        constexpr float silenceLevel = 3.1623e-5f;     // -90 dBFS
        const float master = masterVolume.load();
        const LiveSources none {};
        // Igual que en la mezcla: los retardos de los pedales no mueven nada ni se comen el principio
        const auto preroll = longestTrackLatency (arr);
        const auto masterLatency = throughMaster ? static_cast<std::int64_t> (masterChain->latencySamples()) : 0;
        const auto total = end + masterLatency + maxTail;
        for (size_t k = 0; k < outputs.size() && error.isEmpty(); ++k)
        {
            resetChains();
            auto& stem = outputs[k];
            int unused = 0;
            std::int64_t silentRun = 0;
            std::int64_t skip = preroll + masterLatency;
            for (std::int64_t pos = -preroll; pos < total; pos += maxChunk)
            {
                const int n = static_cast<int> (std::min<std::int64_t> (maxChunk, total - pos));
                float* left = mixBuffer.getWritePointer (0);
                float* right = mixBuffer.getWritePointer (1);
                juce::FloatVectorOperations::clear (left, n);
                juce::FloatVectorOperations::clear (right, n);
                processChunk (arr, nullptr, nullptr, 0, 0, none, left, right, n, pos, true, true, unused, stems[k]);
                if (throughMaster)
                {
                    masterChain->process (left, right, n);
                    mixBuffer.applyGain (0, n, master);
                }
                const int drop = static_cast<int> (std::min<std::int64_t> (skip, n));
                skip -= drop;
                const float* data[2] = { left + drop, right + drop };
                if (drop < n && ! stem.writer->writeFromFloatArrays (data, 2, n - drop))
                {
                    error = u ("Error al escribir el archivo exportado (¿disco lleno?).");
                    break;
                }
                stem.written += n - drop;

                // Tras la última toma, la cola (reverb, delay) hasta que se queda en silencio
                if (pos + n > end + masterLatency)
                {
                    const auto range = mixBuffer.findMinMax (0, 0, n), rangeR = mixBuffer.findMinMax (1, 0, n);
                    const float peak = std::max ({ std::abs (range.getStart()), std::abs (range.getEnd()),
                                                   std::abs (rangeR.getStart()), std::abs (rangeR.getEnd()) });
                    silentRun = peak < silenceLevel ? silentRun + n : 0;
                    if (silentRun >= silenceNeeded)
                        break;
                }

                const double done = (static_cast<double> (k) + std::min (1.0, static_cast<double> (std::max<std::int64_t> (0, pos + n)) / static_cast<double> (end + silenceNeeded)))
                                  / static_cast<double> (outputs.size());
                if (keepGoing && ! keepGoing (done))
                {
                    error = u ("Exportación cancelada.");
                    break;
                }
            }
        }

        // Todas duran lo mismo (se completan con silencio)
        if (error.isEmpty())
        {
            std::int64_t length = 0;
            for (const auto& stem : outputs)
                length = std::max (length, stem.written);
            juce::AudioBuffer<float> silence (2, maxChunk);
            silence.clear();
            for (auto& stem : outputs)
                while (stem.written < length && error.isEmpty())
                {
                    const auto n = static_cast<int> (std::min<std::int64_t> (maxChunk, length - stem.written));
                    if (! stem.writer->writeFromAudioSampleBuffer (silence, 0, n))
                        error = u ("Error al escribir el archivo exportado (¿disco lleno?).");
                    stem.written += n;
                }
        }

        for (auto& stem : outputs)
            stem.writer.reset();
        if (error.isNotEmpty())
        {
            for (const auto& stem : outputs)
                stem.file.deleteFile();
        }
        else if (files != nullptr)
        {
            for (const auto& stem : outputs)
                files->add (stem.file);
        }

        resetChains();
        suspended.store (false, std::memory_order_seq_cst);
        exporting.store (false);
        return error;
    }

    // =====================================================================================
    // Pistas MIDI
    // =====================================================================================
    std::shared_ptr<MidiInstrument> StudioEngine::createMidiInstrument() const
    {
        auto m = std::make_shared<MidiInstrument>();
        m->host.prepare (sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0, maxChunk);
        m->host.setInstrument (instruments::createBuiltinInstrument()).reset();
        m->ref = {};
        return m;
    }

    void StudioEngine::setInstrumentLoader (InstrumentLoader loader)
    {
        instrumentLoader = std::move (loader);
    }

    void StudioEngine::loadTrackInstrument (int trackId, const InstrumentRef& ref, juce::MemoryBlock state)
    {
        std::shared_ptr<MidiInstrument> target;
        for (const auto& t : tracks)
            if (t.id == trackId)
                target = t.instrument;
        if (target == nullptr)
            return;
        target->ref = ref;                 // se recuerda aunque aún no esté cargado (o falle)
        target->pendingState = state;
        if (! instrumentLoader)
        {
            warnings.add (u ("No se puede cargar el instrumento «") + ref.name + u ("» en este momento: suena el incluido."));
            return;
        }
        std::weak_ptr<bool> weak = alive;
        std::weak_ptr<MidiInstrument> weakTarget = target;
        const double sr = sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0;
        instrumentLoader (ref, sr, maxChunk,
            [this, weak, weakTarget, ref, state] (std::unique_ptr<instruments::Instrument> instrument, const juce::String& error)
            {
                auto mi = weakTarget.lock();
                if (weak.lock() == nullptr || mi == nullptr)
                    return;
                if (instrument == nullptr)      // pendingState se queda: guardar no pierde los ajustes del plugin
                {
                    warnings.add (u ("No se pudo cargar el instrumento «") + ref.name + juce::String::fromUTF8 (amt::i18n::tr ("»: ")) + error + u (". Suena el incluido."));
                    sendChangeMessage();
                    return;
                }
                if (ref.program >= 0)
                    instrument->selectProgram (ref.program);
                if (state.getSize() > 0)
                    instrument->restoreState (state);
                mi->pendingState.reset();
                mi->host.setInstrument (std::move (instrument)).reset();
                mi->host.panic();
                sendChangeMessage();
            });
    }

    void StudioEngine::setTrackInstrument (int index, std::unique_ptr<instruments::Instrument> instrument, const InstrumentRef& ref, bool drumChannel)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()))
            return;
        auto& t = tracks[static_cast<size_t> (index)];
        if (t.instrument == nullptr)
            return;
        if (instrument == nullptr)
            instrument = ref.kind == "builtin-drums" ? instruments::createBuiltinDrumKit() : instruments::createBuiltinInstrument();
        t.instrument->host.setInstrument (std::move (instrument)).reset();
        t.instrument->host.panic();
        t.instrument->ref = ref;
        t.instrument->pendingState.reset();
        t.instrument->drumChannel.store (drumChannel);
        dirty = true;
        sendChangeMessage();
    }

    instruments::Instrument* StudioEngine::getTrackInstrument (int index) const
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()))
            return nullptr;
        const auto& t = tracks[static_cast<size_t> (index)];
        return t.instrument != nullptr ? t.instrument->host.getInstrument() : nullptr;
    }

    void StudioEngine::setTrackInstrumentChannel (int index, bool drumChannel)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || tracks[static_cast<size_t> (index)].instrument == nullptr)
            return;
        auto& mi = *tracks[static_cast<size_t> (index)].instrument;
        mi.host.panic();
        mi.drumChannel.store (drumChannel);
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::setTrackInstrumentProgram (int index, int program)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()))
            return;
        auto& t = tracks[static_cast<size_t> (index)];
        if (t.instrument == nullptr || t.instrument->host.getInstrument() == nullptr || program < 0)
            return;
        t.instrument->host.getInstrument()->selectProgram (program);
        t.instrument->ref.program = program;
        t.instrument->host.panic();
        dirty = true;
        sendChangeMessage();
    }

    InstrumentRef StudioEngine::getTrackInstrumentRef (int index) const
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || tracks[static_cast<size_t> (index)].instrument == nullptr)
            return {};
        return tracks[static_cast<size_t> (index)].instrument->ref;
    }

    bool StudioEngine::isDrumTrack (int index) const
    {
        return juce::isPositiveAndBelow (index, getNumTracks()) && tracks[static_cast<size_t> (index)].instrument != nullptr
               && tracks[static_cast<size_t> (index)].instrument->drumChannel.load();
    }

    void StudioEngine::playTrackNote (int index, int pitch, int velocity)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || tracks[static_cast<size_t> (index)].instrument == nullptr)
            return;
        midi::MidiEvent e;
        e.data[0] = static_cast<std::uint8_t> (velocity > 0 ? 0x90 : 0x80);
        e.data[1] = static_cast<std::uint8_t> (juce::jlimit (0, 127, pitch));
        e.data[2] = static_cast<std::uint8_t> (juce::jlimit (0, 127, velocity));
        e.size = 3;
        tracks[static_cast<size_t> (index)].instrument->notes.push (e);
    }

    juce::File StudioEngine::uniqueMidiFile (const juce::String& baseName) const
    {
        // Las tomas MIDI se escriben al guardar: el nombre no puede coincidir con el de otra aún sin escribir
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
        const auto base = safeFileName (baseName) + "-" + stamp;
        for (int i = 1; i < 100000; ++i)
        {
            const auto f = audioFolder().getChildFile (i == 1 ? base + ".mid" : base + "-" + juce::String (i) + ".mid");
            if (f.exists())
                continue;
            const bool used = std::any_of (clips.begin(), clips.end(), [&f] (const auto& c) { return c.second->file == f; });
            if (! used)
                return f;
        }
        return audioFolder().getNonexistentChildFile (base, ".mid", false);
    }

    juce::String StudioEngine::writePendingMidi()
    {
        if (pendingMidi.empty() || ! hasProject())
            return {};
        audioFolder().createDirectory();
        juce::StringArray errors;
        for (auto it = pendingMidi.begin(); it != pendingMidi.end();)
        {
            const auto clip = clips.find (*it);
            if (clip == clips.end() || ! clip->second->isMidi())
            {
                it = pendingMidi.erase (it);
                continue;
            }
            // Solo las que usa alguna pista (las de deshacer se escriben si vuelven)
            bool drums = false, used = false;
            for (const auto& t : tracks)
                for (const auto& tc : t.clips)
                    if (tc.clipId == *it)
                    {
                        used = true;
                        drums = drums || (t.instrument != nullptr && t.instrument->drumChannel.load());
                    }
            if (! used)
            {
                ++it;
                continue;
            }
            auto error = writeMidiClip (clip->second->file, *clip->second->midi, tempo.load(), beatsPerBar.load(), drums ? 9 : 0);
            if (error.isNotEmpty())
            {
                errors.add (error);
                ++it;
                continue;
            }
            it = pendingMidi.erase (it);
        }
        return errors.joinIntoString ("\n");
    }

    juce::String StudioEngine::addMidiSequence (const juce::String& trackName, const MidiSequence& sequence, std::int64_t pos)
    {
        if (! hasProject())
            return u ("Primero crea o abre un proyecto en el Estudio.");
        if (structureLocked())
            return u ("No se puede añadir mientras se graba o se exporta.");
        if (sequence.notes.empty())
            return u ("No hay notas que añadir.");
        if (getNumTracks() >= maxTracks)
            return u ("El proyecto ya tiene el máximo de pistas.");
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : (sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0);
        const int index = addTrack (trackName, TrackSource::midi, 0, false);
        if (index < 0)
            return u ("No se pudo crear la pista.");
        if (clipsSampleRate <= 0.0)
            clipsSampleRate = sr;
        auto clip = makeMidiClip (sequence, sr);
        clip->id = nextClipId();
        clip->file = uniqueMidiFile (trackName);
        clips[clip->id] = clip;
        pendingMidi.insert (clip->id);
        TrackClip tc;
        tc.clipId = clip->id;
        tc.start = std::max<std::int64_t> (0, pos);
        tc.length = clip->length();
        // Pista y toma son un solo paso de deshacer (el de "añadir pista" ya está guardado)
        tracks[static_cast<size_t> (index)].clips.push_back (tc);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return saveProject();
    }

    int StudioEngine::addMidiClip (int trackIndex, std::int64_t start, std::int64_t length)
    {
        if (! hasProject() || structureLocked() || ! juce::isPositiveAndBelow (trackIndex, getNumTracks())
            || ! tracks[static_cast<size_t> (trackIndex)].isMidi() || length <= 0)
            return -1;
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : (sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0);
        if (clipsSampleRate <= 0.0)
            clipsSampleRate = sr;
        MidiSequence seq;
        seq.length = static_cast<double> (length) / sr;
        auto clip = makeMidiClip (std::move (seq), sr);
        clip->id = nextClipId();
        clip->file = uniqueMidiFile (tracks[static_cast<size_t> (trackIndex)].name);
        clips[clip->id] = clip;
        pendingMidi.insert (clip->id);
        pushUndo (u ("Nueva toma MIDI"));
        auto& t = tracks[static_cast<size_t> (trackIndex)];
        TrackClip tc;
        tc.clipId = clip->id;
        tc.start = std::max<std::int64_t> (0, start);
        tc.length = clip->length();
        t.clips.push_back (tc);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return static_cast<int> (t.clips.size()) - 1;
    }

    juce::String StudioEngine::importMidi (int trackIndex, const juce::File& file, std::int64_t pos)
    {
        if (! hasProject())
            return u ("Primero crea o abre un proyecto.");
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("Elige una pista.");
        if (structureLocked())
            return u ("No se puede importar mientras se graba o se exporta.");
        auto& t = tracks[static_cast<size_t> (trackIndex)];
        if (! t.isMidi())
            return u ("Los archivos MIDI van en una pista MIDI (Añadir pista → MIDI).");
        if (file.getSize() > 16 * 1024 * 1024)
            return u ("El archivo MIDI es demasiado grande.");
        juce::MemoryBlock data;
        if (! file.loadFileAsData (data))
            return u ("No se puede leer ") + file.getFullPathName();
        MidiSequence seq;
        std::string why;
        bool drums = false;
        if (! readSequenceMidi (static_cast<const std::uint8_t*> (data.getData()), data.getSize(), seq, why, &drums))
            return file.getFileName() + ": " + juce::String::fromUTF8 (why.c_str());

        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : (sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0);
        if (clipsSampleRate <= 0.0)
            clipsSampleRate = sr;
        auto clip = makeMidiClip (std::move (seq), sr);
        clip->id = nextClipId();
        clip->file = uniqueMidiFile (file.getFileNameWithoutExtension());
        clips[clip->id] = clip;
        pendingMidi.insert (clip->id);
        pushUndo (u ("Importar MIDI"));
        // Una batería (canal 10) en una pista vacía con el sonido incluido: pasa a la batería incluida
        if (drums && t.clips.empty() && t.instrument->ref.kind == "builtin")
        {
            t.instrument->host.setInstrument (instruments::createBuiltinDrumKit()).reset();
            t.instrument->ref = { "builtin-drums", {}, u ("Batería incluida"), -1 };
            t.instrument->drumChannel.store (true);
        }
        TrackClip tc;
        tc.clipId = clip->id;
        tc.start = std::max<std::int64_t> (0, pos);
        tc.length = clip->length();
        t.clips.push_back (tc);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return {};
    }

    juce::String StudioEngine::replaceClipMidi (int trackIndex, int clipId, const MidiSequence& sequence,
                                                const juce::String& undoDescription, int* newClipId)
    {
        if (! hasProject() || ! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("No hay ninguna pista.");
        if (structureLocked())
            return u ("No se puede cambiar mientras se graba o se exporta.");
        const auto old = clips.find (clipId);
        if (old == clips.end() || ! old->second->isMidi())
            return u ("La toma MIDI ya no existe.");
        if (sequence.notes.size() > maxNotes)
            return u ("Demasiadas notas en una toma.");

        const auto oldLength = old->second->length();
        auto seq = sequence;
        seq.length = std::max (seq.length, static_cast<double> (oldLength) / old->second->sampleRate);
        auto clip = makeMidiClip (std::move (seq), old->second->sampleRate);
        clip->id = nextClipId();
        auto base = old->second->file.getFileNameWithoutExtension();
        if (base.length() > 16 && base[base.length() - 16] == '-' && base[base.length() - 7] == '-'
            && base.substring (base.length() - 15).removeCharacters ("-").containsOnly ("0123456789"))
            base = base.dropLastCharacters (16);
        clip->file = uniqueMidiFile (base.isNotEmpty() ? base : juce::String ("midi"));
        clips[clip->id] = clip;
        pendingMidi.insert (clip->id);

        pushUndo (undoDescription);
        const auto newLength = clip->length();
        for (auto& tc : tracks[static_cast<size_t> (trackIndex)].clips)
            if (tc.clipId == clipId)
            {
                tc.clipId = clip->id;
                if (tc.offset + tc.length >= oldLength)
                    tc.length = newLength - tc.offset;      // llegaba hasta el final: sigue llegando
                tc.length = std::clamp<std::int64_t> (tc.length, 1, std::max<std::int64_t> (1, newLength - tc.offset));
            }
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        if (newClipId != nullptr)
            *newClipId = clip->id;
        return {};
    }

    juce::String StudioEngine::exportClipMidi (int trackIndex, int clipIndex, const juce::File& file) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("No hay ninguna pista.");
        const auto& t = tracks[static_cast<size_t> (trackIndex)];
        if (! juce::isPositiveAndBelow (clipIndex, static_cast<int> (t.clips.size())))
            return u ("No hay ninguna toma.");
        const auto& placed = t.clips[static_cast<size_t> (clipIndex)];
        const auto data = clips.find (placed.clipId);
        if (data == clips.end() || ! data->second->isMidi())
            return u ("No es una toma MIDI.");
        const double sr = data->second->sampleRate;
        const double from = static_cast<double> (placed.offset) / sr, to = static_cast<double> (placed.offset + placed.length) / sr;
        MidiSequence out;
        out.length = to - from;
        for (const auto& n : data->second->midi->notes)
            if (n.start >= from && n.start < to)
                out.notes.push_back ({ n.start - from, std::min (n.length, to - n.start), n.pitch, n.velocity });
        out.normalise();
        return writeMidiClip (file, out, tempo.load(), beatsPerBar.load(), isDrumTrack (trackIndex) ? 9 : 0);
    }
}
