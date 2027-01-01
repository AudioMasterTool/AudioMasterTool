#include "studio/StudioEngine.h"
#include "core/DataFolder.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "dsp/ClickSynth.h"
#include "dsp/Mastering.h"
#include "dsp/fx/Effect.h"
#include "instruments/Instrument.h"
#include "library/PortablePath.h"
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
        /** El volumen del instrumento, con su corrección (0,8 es el de siempre). */
        void applyInstrumentGain (MidiInstrument& instrument, const InstrumentRef& ref)
        {
            instrument.host.setGain (0.8f * std::pow (10.0f, ref.gainDb / 20.0f));
        }

        constexpr int projectVersion = 8;     // 2: buses, envíos, automatización, congeladas y cambios de tempo. 3: sintetizador, baterías elegidas
                                              // e inflexiones. 4: rutas de instrumentos que valen en cualquier ordenador. 5: efectos MIDI
                                              // e impulsos. 6: más de 32 pistas (las versiones anteriores perderían las de más).
                                              // 7: carpetas, VCA, grupos, carriles de tomas y pedales de toma. 8: teclado y equipo MIDI
                                              // por pista, y salidas separadas de un instrumento
        constexpr int presetVersion = 5;
        constexpr size_t tracksBeforeVersion6 = 32;
        static_assert (projectVersion >= library::portable::projectVersionWithPortablePaths);

        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        void writeDevice (juce::XmlElement& xml, const MidiDevice& device)
        {
            if (device.identifier.isNotEmpty()) xml.setAttribute ("device", device.identifier);
            if (device.name.isNotEmpty())       xml.setAttribute ("name", device.name);
        }
        MidiDevice readDevice (const juce::XmlElement& xml) { return { xml.getStringAttribute ("device"), xml.getStringAttribute ("name") }; }

        const char* sourceKey (TrackSource s) noexcept
        {
            switch (s)
            {
                case TrackSource::none:       return "none";
                case TrackSource::input:      return "input";
                case TrackSource::instrument: return "instrument";
                case TrackSource::drums:      return "drums";
                case TrackSource::system:     return "system";
                case TrackSource::midi:       return "midi";
                case TrackSource::bus:        return "bus";
                case TrackSource::folder:     return "folder";
                case TrackSource::vca:        return "vca";
            }
            return "none";
        }

        TrackSource sourceFromKey (const juce::String& key) noexcept
        {
            if (key == "input")      return TrackSource::input;
            if (key == "instrument") return TrackSource::instrument;
            if (key == "drums")      return TrackSource::drums;
            if (key == "system")     return TrackSource::system;
            if (key == "midi")       return TrackSource::midi;
            if (key == "bus")        return TrackSource::bus;
            if (key == "folder")     return TrackSource::folder;
            if (key == "vca")        return TrackSource::vca;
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

        void removeChildren (juce::XmlElement& parent, std::initializer_list<const char*> tags)
        {
            for (const auto* tag : tags)
                parent.deleteAllChildElementsWithTagName (tag);
        }

        /** Cambia las rutas de los archivos que usan los pedales de una cadena guardada. */
        template <typename Fn>
        void mapPedalFiles (juce::XmlElement& chain, Fn&& change)
        {
            for (auto* pedal : chain.getChildWithTagNameIterator ("PEDAL"))
                if (const auto file = pedal->getStringAttribute ("file"); file.isNotEmpty())
                    pedal->setAttribute ("file", change (file));
        }

        /** La cadena tal como se guarda en un proyecto: lo que está en su carpeta, con ruta desde ella. */
        std::unique_ptr<juce::XmlElement> chainForProject (const fx::EffectChain& chain, const juce::File& projectFolder)
        {
            auto xml = chain.saveState();
            mapPedalFiles (*xml, [&projectFolder] (const juce::String& file)
            {
                return library::portable::toPortable (library::portable::resolve (file, projectFolder), projectFolder);
            });
            return xml;
        }

        std::vector<fx::EffectChain::PendingPlugin> restoreFromProject (fx::EffectChain& chain, const juce::XmlElement& saved, const juce::File& projectFolder)
        {
            juce::XmlElement xml (saved);
            mapPedalFiles (xml, [&projectFolder] (const juce::String& file) { return library::portable::resolve (file, projectFolder); });
            return chain.restoreBuiltins (xml);
        }

        void writeMidiEffectsTo (juce::XmlElement& xml, const MidiEffectSettings& s)
        {
            xml.setAttribute ("key", s.key);
            xml.setAttribute ("scale", s.scale);
            xml.setAttribute ("scaleOn", s.scaleOn);
            xml.setAttribute ("chordOn", s.chordOn);
            xml.setAttribute ("chord", static_cast<int> (s.chord));
            xml.setAttribute ("inversion", s.inversion);
            xml.setAttribute ("bass", s.bass);
            xml.setAttribute ("strum", s.strumMs);
            xml.setAttribute ("arpOn", s.arpOn);
            xml.setAttribute ("pattern", static_cast<int> (s.pattern));
            xml.setAttribute ("rate", s.rate);
            xml.setAttribute ("octaves", s.octaves);
            xml.setAttribute ("gate", s.gate);
            xml.setAttribute ("swing", s.swing);
            xml.setAttribute ("latch", s.latch);
        }

    }

    MidiEffectSettings readMidiEffects (const juce::XmlElement& xml)
    {
        const MidiEffectSettings d;
        MidiEffectSettings s;
        s.key = xml.getIntAttribute ("key", d.key);
        s.scale = xml.getIntAttribute ("scale", d.scale);
        s.scaleOn = xml.getBoolAttribute ("scaleOn", false);
        s.chordOn = xml.getBoolAttribute ("chordOn", false);
        s.chord = static_cast<ChordShape> (juce::jlimit (0, numChordShapes - 1, xml.getIntAttribute ("chord", static_cast<int> (d.chord))));
        s.inversion = xml.getIntAttribute ("inversion", d.inversion);
        s.bass = xml.getBoolAttribute ("bass", false);
        s.strumMs = xml.getDoubleAttribute ("strum", d.strumMs);
        s.arpOn = xml.getBoolAttribute ("arpOn", false);
        s.pattern = static_cast<ArpPattern> (juce::jlimit (0, numArpPatterns - 1, xml.getIntAttribute ("pattern", static_cast<int> (d.pattern))));
        s.rate = xml.getIntAttribute ("rate", d.rate);
        s.octaves = xml.getIntAttribute ("octaves", d.octaves);
        s.gate = xml.getDoubleAttribute ("gate", d.gate);
        s.swing = xml.getDoubleAttribute ("swing", d.swing);
        s.latch = xml.getBoolAttribute ("latch", false);
        s.clamp();
        return s;
    }

    namespace
    {
        /** Pedales que una versión anterior a la 0.43 no conoce (los perdería al guardar). */
        bool usesImpulses (const fx::EffectChain& chain)
        {
            for (int i = 0; i < chain.size(); ++i)
                if (chain.getSlot (i)->usesFile())
                    return true;
            return false;
        }

        /** Un instrumento guardado dentro de este proyecto no estará dentro del que use la plantilla: se guarda dónde está. */
        void detachFromProject (juce::XmlElement& track, const juce::File& projectFolder)
        {
            if (auto* ix = track.getChildByName ("INSTRUMENT"))
                ix->setAttribute ("location", library::portable::toPortable (library::portable::resolve (ix->getStringAttribute ("location"), projectFolder)));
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
            case TrackSource::system:     return "Audio del ordenador";
            case TrackSource::midi:       return "MIDI (notas)";
            case TrackSource::bus:        return "Bus";
            case TrackSource::folder:     return "Carpeta";
            case TrackSource::vca:        return "VCA";
        }
        return "";
    }

    MidiInstrument::MidiInstrument()
    {
        buffer.ensureSize (8192);
        effected.ensureSize (8192);
        effectInput.reserve (4096);
    }

    StudioEngine::StudioEngine()
    {
        formats.registerBasicFormats();
        writerThread.startThread (juce::Thread::Priority::high);
        trackBuffer.clear();
        mixBuffer.clear();
        for (auto& p : masterPeaks)
            p.store (0.0f);
        publishTempoMap();
        disk.setPlace ([this]
        {
            // Como loopsNow(), pero desde otro hilo: grabando se da por hecho que puede haber bucle (leer de más no molesta)
            return DiskStreamer::Place { position.load(), loopEnabled.load() || recordSessionLoops.load(), loopStart.load(), loopEnd.load() };
        });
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
        for (auto& [id, fx] : clipFx)
        {
            fx->chain->prepare (sr, std::min (bs > 0 ? bs : maxChunk, maxChunk));
            fx->nextRead = -1;
        }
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
    StudioEngine::Transport StudioEngine::beginBlock (int numSamples) noexcept
    {
        const bool waits = playHeld && command.load() == static_cast<int> (Command::play);
        switch (waits ? Command::none : static_cast<Command> (command.exchange (static_cast<int> (Command::none))))
        {
            case Command::play:
                ++captureSession;
                capturePass = 0;
                meterReset.store (true);
                position.store (commandPosition.load());
                recordingActive = commandRecord.load();
                recordingLoop = recordingActive && commandRecordLoop.load();
                countingIn = recordingActive && position.load() < recordStartPos.load();
                clickVoice = nullptr;
                playing.store (true);
                break;
            case Command::stop:
                ++captureSession;
                playing.store (false);
                position.store (commandPosition.load());
                recordingActive = false;
                countingIn = false;
                clickVoice = nullptr;
                break;
            case Command::locate:
                ++captureSession;
                capturePass = 0;
                position.store (commandPosition.load());
                countingIn = false;
                break;
            case Command::none:
                break;
        }
        Transport transport { playing.load() && ! suspended.load(), position.load(), {}, 0.0 };
        const RtPublisher<TempoMap>::Reader map (tempoMapRt);
        if (const double sr = sampleRate.load(); map && sr > 0.0)
        {
            transport.beats = map->spanAt (transport.position, numSamples, sr);
            transport.beatEnd = map->beatAt (transport.position + numSamples, sr);
            transport.beatsPerBar = map->beatsPerBarAtSeconds (static_cast<double> (transport.position) / sr);
        }
        transport.recordsDrums = transport.playing && recordingActive && recordsDrums.load();
        return transport;
    }

    std::optional<StudioEngine::PendingPlay> StudioEngine::pendingPlay() const noexcept
    {
        const double sr = sampleRate.load();
        const RtPublisher<TempoMap>::Reader map (tempoMapRt);
        if (command.load() != static_cast<int> (Command::play) || ! map || sr <= 0.0)
            return {};
        const double seconds = static_cast<double> (commandPosition.load()) / sr;
        return PendingPlay { map->beatAtSeconds (seconds), map->bpmAtSeconds (seconds), map->beatsPerBarAtSeconds (seconds) };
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

        disk.beginAudio();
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
            int n = std::min (arr ? arr->chunkSize() : maxChunk, numSamples - offset);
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
                live.systemLeft != nullptr ? live.systemLeft + offset : nullptr,
                live.systemRight != nullptr ? live.systemRight + offset : nullptr,
                live.systemLatency,
                live.midi, offset, offset + n < numSamples ? offset + n : std::numeric_limits<int>::max(),
                live.midiSources, live.midiDelay, live.blockOffset + offset
            };
            midiInputDelay.store (live.midiDelay, std::memory_order_relaxed);
            if (midiSink != nullptr && arr)
            {
                // Al dar la vuelta a un bucle de pulsos enteros, los equipos siguen contando sin pararse
                const double sr = sampleRate.load();
                const double around = looping ? arr->tempo.beatAt (le, sr) - arr->tempo.beatAt (ls, sr) : 0.5;
                clockOut.process (arr->tempo, isPlaying, pos, n, sr, std::abs (around - std::round (around)) < 0.002,
                                  [&] (int at, const std::uint8_t* data, int size) { midiSink->sendClock (chunk.blockOffset + at, data, size); });
            }
            systemLatency.store (live.systemLatency, std::memory_order_relaxed);
            captureLiveMidi (live, offset, n, pos, isPlaying);
            processChunk (arr.get(), session.get(), inputs, numInputs, offset, chunk,
                          left, right, n, pos, isPlaying, false, used);
            processMaster (arr.get(), left, right, n, pos, isPlaying);

            // Sonoridad de lo que sale (sin el metrónomo)
            if (meterReset.exchange (false))
                meter.reset();
            meter.process (left, right, n);

            raisePeak (masterPeaks[0], peakOf (left, n));
            raisePeak (masterPeaks[1], peakOf (right, n));
            masterTap.push (left, right, n);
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
                {
                    pos = ls;
                    ++capturePass;
                }
            }
            offset += n;
        }

        if (isPlaying)
            position.store (pos);

        loudMomentary.store (meter.momentaryLufs());
        loudShort.store (meter.shortTermLufs());
        loudIntegrated.store (meter.integratedLufs());
        loudPeak.store (meter.truePeakDb());

        disk.endAudio();
        processing.store (false, std::memory_order_seq_cst);
        return used;
    }

    void StudioEngine::captureLiveMidi (const LiveSources& live, int from, int count, std::int64_t pos, bool isPlaying) noexcept
    {
        // Al grabar ya queda en las tomas
        if (live.midi != nullptr && ! recordingActive)
            for (const auto meta : *live.midi)
            {
                if (meta.numBytes < 2 || meta.samplePosition < from || meta.samplePosition >= from + count)
                    continue;
                const int at = meta.samplePosition - from;
                midiCapture.push ({ captureClock + at, isPlaying ? pos + at : -1, captureSession, capturePass,
                                    meta.data[0], meta.data[1], meta.numBytes > 2 ? meta.data[2] : std::uint8_t { 0 } });
            }
        captureClock += count;
    }

    void StudioEngine::TrackKeys::getKey (int trackId, int, const float*& left, const float*& right) const noexcept
    {
        for (size_t i = 0; i < arrangement.tracks.size(); ++i)
            if (arrangement.tracks[i].trackId == trackId && ready.has (i))
            {
                left = buffer.getReadPointer (static_cast<int> (2 * i));
                right = buffer.getReadPointer (static_cast<int> (2 * i + 1));
                return;
            }
        left = right = silence.data();
    }

    StudioEngine::ProcessOrder StudioEngine::processOrder (const Arrangement& arr, int onlyTrack, const TrackSet& onlyThese) noexcept
    {
        ProcessOrder order;
        const auto count = std::min (arr.tracks.size(), static_cast<size_t> (maxTracks));
        std::array<TrackSet, maxTracks> needs {};
        std::array<TrackSet, maxTracks> keysOf {};
        for (size_t i = 0; i < count; ++i)
        {
            const auto& t = arr.tracks[i];
            if (! t.frozen)
                t.chain->visitKeyTracks ([&] (int id)
                {
                    for (size_t k = 0; k < count; ++k)
                        if (k != i && arr.tracks[k].trackId == id)
                            keysOf[i].add (k);
                });
            needs[i] |= keysOf[i];
            // Un bus va después de todo lo que le llega
            if (t.output >= 0)
                needs[static_cast<size_t> (t.output)].add (i);
            for (const auto& send : t.sends)
                needs[static_cast<size_t> (send.bus)].add (i);
        }

        // Qué hay que procesar: todas, o una sola y las que necesita (también las de las que necesita)
        if (! onlyThese.empty())
        {
            // Estas, más las que mandan en sus sidechain (y todo lo que necesitan esas)
            TrackSet extra;
            for (bool more = true; more;)
            {
                const auto before = extra;
                for (auto i = onlyThese.next (0); i < count; i = onlyThese.next (i + 1))
                    extra |= keysOf[i] - onlyThese;
                for (auto i = extra.next (0); i < count; i = extra.next (i + 1))
                    extra |= needs[i] - onlyThese;
                more = ! (extra == before);
            }
            order.wanted = onlyThese | extra;
        }
        else if (onlyTrack < 0)
        {
            order.wanted = TrackSet::first (count);
        }
        else if (static_cast<size_t> (onlyTrack) < count)
        {
            order.wanted.add (static_cast<size_t> (onlyTrack));
            for (bool more = true; more;)
            {
                const auto before = order.wanted;
                for (auto i = before.next (0); i < count; i = before.next (i + 1))
                    order.wanted |= needs[i];
                more = ! (order.wanted == before);
            }
        }

        // En el orden de siempre, salvo las que esperan a otra. Si hay un círculo (solo en un proyecto
        // editado a mano), se rompe por la primera: su sidechain recibe silencio.
        TrackSet done;
        for (auto left = order.wanted; ! left.empty();)
        {
            auto next = left.next (0);
            for (auto i = next; i < count; i = left.next (i + 1))
                if ((needs[i] - done).empty())
                {
                    next = i;
                    break;
                }
            done.add (next);
            left.remove (next);
            order.keys |= keysOf[next];
            order.index[static_cast<size_t> (order.count++)] = static_cast<int> (next);
        }
        return order;
    }

    void StudioEngine::processChunk (const Arrangement* arr, RecordSession* session,
                                     const float* const* inputs, int numInputs, int inputOffset, const LiveSources& live,
                                     float* mixLeft, float* mixRight, int n, std::int64_t pos, bool isPlaying,
                                     bool forExport, int& used, int onlyTrack, bool beforeFader,
                                     const OfflineScope* scope) noexcept
    {
        if (arr == nullptr)
            return;

        // Una sola pista (exportar pistas por separado): los solos no cuentan
        TrackSet soloed;
        if (scope != nullptr && (scope->ignoreSolo || ! scope->soloed.empty()))
            soloed = scope->ignoreSolo ? TrackSet {} : scope->soloed;
        else if (onlyTrack < 0)
            for (size_t i = 0; i < std::min (arr->tracks.size(), static_cast<size_t> (maxTracks)); ++i)
                if (const auto& t = arr->tracks[i]; t.controls->solo.load()
                    || std::any_of (t.masters.begin(), t.masters.end(), [] (const TrackControls* m) { return m->solo.load(); }))
                    soloed.add (i);
        const bool anySolo = ! soloed.empty();
        const TrackSet keyBuses = scope != nullptr ? scope->keyBuses : TrackSet {};
        const auto law = static_cast<PanLaw> (panLaw.load());

        float* left = trackBuffer.getWritePointer (0);
        float* right = trackBuffer.getWritePointer (1);

        auto inputPointer = [&] (int channel) -> const float*
        {
            if (inputs == nullptr || ! juce::isPositiveAndBelow (channel, numInputs) || inputs[channel] == nullptr)
                return nullptr;
            return inputs[channel] + inputOffset;
        };

        const auto all = processOrder (*arr, -1);
        const bool some = onlyTrack >= 0 || (scope != nullptr && ! scope->wanted.empty());
        const auto order = some ? processOrder (*arr, onlyTrack, scope != nullptr ? scope->wanted : TrackSet {}) : all;
        const auto ahead = pathDelays (*arr, all);
        const auto solo = anySolo ? soloFlow (*arr, all, soloed) : SoloFlow {};
        TrackKeys keys (*arr, keyBuffer, zeroBlock);

        // Carpetas y VCA: sus curvas, antes que las pistas en las que mandan
        for (const auto& t : arr->tracks)
            if (t.isControl() && ! t.lanes.empty())
                applyAutomation (t, pos, isPlaying ? n : 0);

        if (arr->hasBuses)
            for (size_t i = 0; i < arr->tracks.size(); ++i)
                if (arr->tracks[i].isBus())
                {
                    busBuffer.clear (static_cast<int> (2 * i), 0, n);
                    busBuffer.clear (static_cast<int> (2 * i + 1), 0, n);
                }

        // Al exportar, las pistas independientes se calculan a la vez; luego se mezclan aquí en el orden de siempre
        // (así la suma da exactamente lo mismo)
        const auto already = forExport && isPlaying && renderPool != nullptr ? renderAhead (*arr, order, ahead, keys, n, pos) : TrackSet {};

        for (int step = 0; step < order.count; ++step)
        {
            const auto i = static_cast<size_t> (order.index[static_cast<size_t> (step)]);
            const auto& t = arr->tracks[i];
            if (t.isControl())
                continue;
            auto& c = *t.controls;
            const int down = ahead[i];
            const bool calculated = already.has (i);
            if (calculated)
            {
                juce::FloatVectorOperations::copy (left, aheadBuffer.getReadPointer (static_cast<int> (2 * i)), n);
                juce::FloatVectorOperations::copy (right, aheadBuffer.getReadPointer (static_cast<int> (2 * i + 1)), n);
            }
            else if (t.isBus())
            {
                juce::FloatVectorOperations::copy (left, busBuffer.getReadPointer (static_cast<int> (2 * i)), n);
                juce::FloatVectorOperations::copy (right, busBuffer.getReadPointer (static_cast<int> (2 * i + 1)), n);
            }
            else
            {
                juce::FloatVectorOperations::clear (left, n);
                juce::FloatVectorOperations::clear (right, n);
            }
            if (! t.lanes.empty() && ! calculated)
                applyAutomation (t, pos + down, isPlaying ? n : 0);

            Take* take = (! forExport && session != nullptr && i < session->takes.size()) ? session->takes[i].get() : nullptr;
            const bool recordingThis = take != nullptr && recordingActive && isPlaying;
            // Lo que ya había en la pista suena hasta donde se empieza a grabar (y después del tramo, si es solo un tramo)
            const bool replacing = recordingThis && session->capturing (n);

            if (isPlaying && ! calculated)
            {
                const auto place = transportAt (arr->tempo, pos + down, true, ! forExport);
                t.chain->setTransport (place);
                if (t.midi != nullptr)
                    t.midi->host.setTransport (place, t.latency());
            }
            else if (! calculated)
            {
                const auto place = transportAt (arr->tempo, pos, false);        // parada, pero con su tempo
                t.chain->setTransport (place);
                if (t.midi != nullptr)
                    t.midi->host.setTransport (place);
            }
            if (t.midi != nullptr && ! calculated)
            {
                // Pista MIDI: sus notas y lo que se toca pasan por su propio instrumento
                processMidiTrack (t, recordingThis ? take : nullptr, live, left, right, n, pos, down,
                                  recordingThis ? session->time : pos, isPlaying && ! replacing, forExport, arr->tempo, isPlaying,
                                  ! t.isSilenced() && (! anySolo || solo.fromAbove.has (i) || (t.output >= 0 && solo.below.has (static_cast<size_t> (t.output)))));
                if (! forExport && c.armed.load())
                    used |= usedInstrument;     // el teclado suena por la pista, no directo
            }

            // Tomas grabadas (la pista que se está grabando no reproduce las suyas). Se leen
            // adelantadas lo que retrasan sus pedales (afinador, plugins...): así suenan en su sitio.
            // En directo, con fundidos cortos donde la lectura empieza, se para o salta.
            if (! forExport && t.midi == nullptr && ! t.isBus())
            {
                readTrackDeclicked (t, arr->tempo, left, right, n, pos, down, isPlaying && ! replacing);
            }
            else if (isPlaying && t.midi == nullptr && ! t.isBus() && ! calculated)
            {
                const auto readPos = pos + t.latency() + down;
                // Con bucle, lo que se lee por delante del final del bucle es el principio del bucle
                const auto ls = loopStart.load(), le = loopEnd.load();
                const bool wrap = ! forExport && loopsNow() && le - ls >= minClipLength && pos < le && readPos + n > le;
                if (wrap && readPos < le)
                {
                    const auto first = static_cast<int> (le - readPos);
                    readSegments (t, left, right, 0, readPos, first, forExport);
                    readSegments (t, left, right, first, ls, n - first, forExport);
                    processClipFx (t, arr->tempo, left, right, first, readPos, forExport);
                    processClipFx (t, arr->tempo, left + first, right + first, n - first, ls, forExport);
                }
                else if (wrap)
                {
                    readSegments (t, left, right, 0, ls + (readPos - le), n, forExport);
                    processClipFx (t, arr->tempo, left, right, n, ls + (readPos - le), forExport);
                }
                else
                {
                    readSegments (t, left, right, 0, readPos, n, forExport);
                    processClipFx (t, arr->tempo, left, right, n, readPos, forExport);
                }
            }

            // Entrada en directo
            const float* liveLeft = nullptr;
            const float* liveRight = nullptr;
            if (! forExport && ! t.frozen)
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
                else if (t.source == TrackSource::system && live.systemLeft != nullptr && c.armed.load())
                {
                    liveLeft = live.systemLeft;
                    liveRight = live.systemRight != nullptr ? live.systemRight : live.systemLeft;
                }
            }

            // Medidor de entrada: con la pista armada se ve lo que se va a grabar (antes de fader y efectos)
            if (liveLeft != nullptr && c.armed.load() && ! forExport)
                raisePeak (c.inputPeak, std::max (peakOf (liveLeft, n), peakOf (liveRight, n)));

            // Lo del ordenador ya se está oyendo: escucharlo también aquí sería un eco
            if (liveLeft != nullptr && c.armed.load() && c.monitor.load() && t.source != TrackSource::system)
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

            if (! t.frozen && ! calculated)
                t.chain->process (left, right, n, &keys);

            // La sigue algún sidechain: su señal, antes de volumen y silencio
            if (order.keys.has (i))
            {
                keyBuffer.copyFrom (static_cast<int> (2 * i), 0, left, n);
                keyBuffer.copyFrom (static_cast<int> (2 * i + 1), 0, right, n);
                keys.ready.add (i);
            }
            if (beforeFader && static_cast<int> (i) == onlyTrack)
            {
                juce::FloatVectorOperations::add (mixLeft, left, n);        // congelar: tal como sale de los pedales
                juce::FloatVectorOperations::add (mixRight, right, n);
                continue;
            }

            // Volumen, panorama y silencio
            const float audible = t.isSilenced() ? 0.0f : 1.0f;
            const auto fader = panGains (law, c.volume.load() * t.controlGain(), c.pan.load());
            // Con algo en solo pasa lo que lleva algo en solo, y lo que va a un bus en solo
            auto passes = [&] (int destination)
            {
                return ! anySolo || solo.fromAbove.has (i)
                       || (destination >= 0 && (solo.below.has (static_cast<size_t> (destination)) || keyBuses.has (static_cast<size_t> (destination))));
            };
            auto applyRamp = [n] (float* data, float& from, float to)
            {
                if (from < 0.0f)            // primer trozo de una exportación: el volumen ya está en su sitio
                    from = to;
                const float slope = (to - from) / static_cast<float> (n);
                if (std::abs (slope) <= 0.0f)
                    juce::FloatVectorOperations::multiply (data, to, n);
                else
                    for (int k = 0; k < n; ++k)
                        data[k] *= from + slope * static_cast<float> (k);
                from = to;
            };
            // Lo que llega a un bus tiene que ir adelantado lo que él retrasa; si va más, espera
            auto delayFor = [&] (int destination)
            {
                return down - (destination >= 0 ? arr->tracks[static_cast<size_t> (destination)].latency() + ahead[static_cast<size_t> (destination)] : 0);
            };
            auto addToBus = [&] (int destination, const float* l, const float* r)
            {
                juce::FloatVectorOperations::add (busBuffer.getWritePointer (2 * destination), l, n);
                juce::FloatVectorOperations::add (busBuffer.getWritePointer (2 * destination + 1), r, n);
            };

            // Envíos (antes de tocar la señal con el volumen de la pista)
            for (const auto& send : t.sends)
            {
                if (! order.wanted.has (static_cast<size_t> (send.bus)))
                    continue;               // exportando otra pista: a ese bus no lo escucha nadie
                auto& s = *send.controls;
                const float level = passes (send.bus) ? audible * s.level.load() : 0.0f;
                const bool pre = send.output > 0 || s.preFader.load();
                const float* fromLeft = send.output > 0 ? s.tap->getReadPointer (0) : left;
                const float* fromRight = send.output > 0 ? s.tap->getReadPointer (1) : right;
                float* sl = sendBuffer.getWritePointer (0);
                float* sr = sendBuffer.getWritePointer (1);
                juce::FloatVectorOperations::copy (sl, fromLeft, n);
                juce::FloatVectorOperations::copy (sr, fromRight, n);
                applyRamp (sl, s.gainLeft, pre ? level : level * fader.first);
                applyRamp (sr, s.gainRight, pre ? level : level * fader.second);
                // Una salida del instrumento no pasa por los pedales de la pista: espera lo que ellos retrasan
                s.delay.process (sl, sr, n, delayFor (send.bus) + (send.output > 0 ? t.latency() : 0));
                addToBus (send.bus, sl, sr);
            }

            const float open = passes (t.output) ? audible : 0.0f;
            applyRamp (left, c.gainLeft, open * fader.first);
            applyRamp (right, c.gainRight, open * fader.second);

            if (! forExport)
            {
                const float peakL = peakOf (left, n), peakR = peakOf (right, n);
                raisePeak (c.peakLeft, peakL);
                raisePeak (c.peakRight, peakR);
                for (auto* m : t.masters)
                {
                    raisePeak (m->peakLeft, peakL);
                    raisePeak (m->peakRight, peakR);
                }
            }

            const bool toBus = t.output >= 0;
            if (scope != nullptr && scope->splitAll)
            {
                scope->split->copyFrom (static_cast<int> (2 * i), 0, left, n);
                scope->split->copyFrom (static_cast<int> (2 * i + 1), 0, right, n);
            }
            if (onlyTrack >= 0 && (toBus ? ! order.wanted.has (static_cast<size_t> (t.output)) : static_cast<int> (i) != onlyTrack))
                continue;                   // solo hacía falta para un sidechain o un bus
            if (c.outputDelay != nullptr)
                c.outputDelay->process (left, right, n, delayFor (t.output));
            if (toBus)
                addToBus (t.output, left, right);
            else
            {
                juce::FloatVectorOperations::add (mixLeft, left, n);
                juce::FloatVectorOperations::add (mixRight, right, n);
                if (scope != nullptr && scope->split != nullptr && ! scope->splitAll)
                {
                    scope->split->copyFrom (static_cast<int> (2 * i), 0, left, n);
                    scope->split->copyFrom (static_cast<int> (2 * i + 1), 0, right, n);
                }
            }
        }
    }

    void StudioEngine::readTrackDeclicked (const RtTrack& t, const TempoMap& tempo, float* left, float* right, int n,
                                           std::int64_t pos, int ahead, bool reading) noexcept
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
            const auto readPos = pos + t.latency() + ahead;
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
                readSegments (t, newL, newR, 0, readPos, first, false);
                readSegments (t, newL, newR, first, ls, n - first, false);
                processClipFx (t, tempo, left, right, first, readPos, false);
                processClipFx (t, tempo, left + first, right + first, n - first, ls, false);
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
                readSegments (t, newL, newR, 0, ls + (readPos - le), n, false);
                processClipFx (t, tempo, left, right, n, ls + (readPos - le), false);
                c.nextRead = ls + (readPos - le) + n;
            }
            else
            {
                readSegments (t, newL, newR, 0, readPos, n, false);
                processClipFx (t, tempo, left, right, n, readPos, false);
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
            stopClipFx (t);
        }

        // Cola que se apaga (coseno): la que venía de antes y, si empieza otra, desde su sitio
        auto renderTail = [&] (int from, int count)
        {
            if (count <= 0)
                return;
            juce::FloatVectorOperations::clear (tailL + from, count);
            juce::FloatVectorOperations::clear (tailR + from, count);
            readSegments (t, tailL, tailR, from, c.tailRead, count, false);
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

        fadeClipTails (t, left, right, n);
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
                                     std::int64_t readPos, int n, bool canWait) noexcept
    {
        for (const auto& s : t.segments)
            if (s.fx == nullptr)
                readSegment (s, left + destOffset, right + destOffset, readPos, n, canWait);
    }

    void StudioEngine::readSegment (const RtSegment& s, float* left, float* right, std::int64_t readPos, int n, bool canWait) noexcept
    {
        const auto from = std::max (readPos, s.start);
        const auto to = std::min (readPos + n, s.start + s.length);
        if (from >= to || s.clip->isMidi())
            return;
        if (s.clip->stream == nullptr)
        {
            mixSegment (s, *s.clip->memory, s.offset + (from - s.start), left + (from - readPos), right + (from - readPos), from, static_cast<int> (to - from));
            return;
        }

        // Desde el disco: por bloques. En directo no se espera nunca; si uno no ha llegado, silencio
        auto& stream = *s.clip->stream;
        for (auto at = from; at < to;)
        {
            const auto source = s.offset + (at - s.start);
            const auto block = source / ClipStream::blockFrames;
            const auto inBlock = source - block * ClipStream::blockFrames;
            const auto count = static_cast<int> (std::min (to - at, ClipStream::blockFrames - inBlock));
            std::shared_ptr<const ClipStream::Block> held;
            const ClipStream::Block* audio = nullptr;
            if (canWait)
            {
                held = stream.wait (block);
                audio = held.get();
            }
            else
            {
                audio = stream.loaded (block);
            }
            if (audio != nullptr)
                mixSegment (s, *audio, inBlock, left + (at - readPos), right + (at - readPos), at, count);
            else
                disk.missed();
            at += count;
        }
    }

    void StudioEngine::mixSegment (const RtSegment& s, const juce::AudioBuffer<float>& audio, std::int64_t source, float* left, float* right,
                                   std::int64_t from, int count) noexcept
    {
        const float* l = audio.getReadPointer (0, static_cast<int> (source));
        const float* r = audio.getReadPointer (audio.getNumChannels() > 1 ? 1 : 0, static_cast<int> (source));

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
            juce::FloatVectorOperations::addWithMultiply (left, l, s.gain, count);
            juce::FloatVectorOperations::addWithMultiply (right, r, s.gain, count);
            return;
        }
        for (int i = 0; i < count; ++i)
        {
            float g = clipGainAt (s.placed, inClip + i);
            if (inCrossfade)
                g *= crossfadeGain (s.length, s.xfadeIn, s.xfadeOut, inSegment + i);
            left[i] += l[i] * g;
            right[i] += r[i] * g;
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
            const int at = destOffset + static_cast<int> (it->position - readPos);
            if (it->status == noteBendStatus)
            {
                instruments::addNoteBend (buffer, channel, it->data1, it->cents, at);
                mi.bent[it->data1 & 0x7f] = it->cents != 0;
                continue;
            }
            if ((it->status & 0xf0) == 0xb0)
            {
                const std::uint8_t control[3] = { static_cast<std::uint8_t> (0xb0 | channel), it->data1, it->data2 };
                buffer.addEvent (control, 3, at);
                mi.controlsUsed[it->data1 & 0x7f] = true;
                continue;
            }
            const bool on = (it->status & 0xf0) == 0x90 && it->data2 > 0;
            const std::uint8_t bytes[3] = { static_cast<std::uint8_t> ((it->status & 0xf0) | channel), it->data1, it->data2 };
            buffer.addEvent (bytes, 3, at);
            mi.sounding[it->data1 & 0x7f] = on;
        }
    }

    void StudioEngine::chaseExpression (const RtTrack& t, juce::MidiBuffer& buffer, std::int64_t readPos) noexcept
    {
        auto& mi = *t.midi;
        const int channel = mi.drumChannel.load() ? 9 : 0;
        std::array<int, 128> values;
        values.fill (-1);
        for (const auto& e : t.midiEvents)
            if ((e.status & 0xf0) == 0xb0)
            {
                auto& value = values[e.data1 & 0x7f];
                if (e.position < readPos)
                    value = e.data2;
                else if (value < 0)
                    value = defaultControlValue (e.data1);
            }
        for (int c = 0; c < 128; ++c)
        {
            if (std::exchange (mi.bent[static_cast<size_t> (c)], false))
                instruments::addNoteBend (buffer, channel, c, 0, 0);
            auto& used = mi.controlsUsed[static_cast<size_t> (c)];
            int value = values[static_cast<size_t> (c)];
            if (value < 0 && used)
                value = defaultControlValue (c);            // lo movió una toma que ya no está
            if (value < 0)
                continue;
            const std::uint8_t bytes[3] = { static_cast<std::uint8_t> (0xb0 | channel), static_cast<std::uint8_t> (c), static_cast<std::uint8_t> (value) };
            buffer.addEvent (bytes, 3, 0);
            used = values[static_cast<size_t> (c)] >= 0;
        }
    }

    void StudioEngine::processMidiTrack (const RtTrack& t, Take* take, const LiveSources& live, float* left, float* right, int n,
                                         std::int64_t pos, int ahead, std::int64_t recordTime, bool playClips, bool forExport,
                                         const TempoMap& tempo, bool songRuns, bool heard) noexcept
    {
        auto& mi = *t.midi;
        auto& buffer = mi.buffer;
        buffer.clear();
        const bool outside = t.external && ! forExport && midiSink != nullptr && t.outputPort > 0;
        const bool withEffects = t.midiEffects.active() || mi.effects.busy();
        const int lead = t.latency() + ahead;               // lo que se adelantan las notas de las tomas a lo que se oye
        if (outside && ! heard && mi.wasHeard)
            midiSink->silence (t.outputPort, t.outputChannel);
        mi.wasHeard = heard;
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
            const auto readPos = pos + t.latency() + ahead;
            int count = n;
            const auto ls = loopStart.load(), le = loopEnd.load();
            if (! forExport && loopsNow() && le - ls >= minClipLength && pos < le)
                count = static_cast<int> (std::clamp<std::int64_t> (le - readPos, 0, n));
            if (pos != mi.expectedPosition)
                chaseExpression (t, buffer, readPos);
            if (count > 0)
                addScheduledMidi (t, buffer, 0, readPos, count);
            mi.expectedPosition = pos + n;
        }
        else
        {
            mi.expectedPosition = -1;
        }
        if (outside && ! withEffects)
            sendOutside (t, buffer, live.blockOffset, lead, heard);

        if (! forExport)
        {
            // Lo que se toca va al equipo de fuera sin esperar a nada (con efectos MIDI, sale con lo demás)
            const auto playNow = [&] (std::uint8_t status, std::uint8_t d1, std::uint8_t d2)
            {
                const auto type = static_cast<std::uint8_t> (status & 0xf0);
                if (! outside || withEffects || type < 0x80 || type == 0xf0 || (! heard && type == 0x90 && d2 > 0))
                    return;
                const std::uint8_t bytes[3] = { static_cast<std::uint8_t> (type | t.outputChannel), d1, d2 };
                midiSink->sendNow (t.outputPort, bytes, type == 0xc0 || type == 0xd0 ? 2 : 3);
            };
            // Teclados (armada): suena si se escucha la entrada y se graba si toca. Lo que ya
            // sonaba se puede soltar siempre: si la pista se desarma, deja de escuchar o termina
            // de grabar con una tecla o el pedal pisados, su apagado llega igual al instrumento.
            const bool armed = t.controls->armed.load();
            const bool audible = armed && (t.controls->monitor.load() || take != nullptr);
            if (live.midi != nullptr && (armed || mi.liveHeldCount > 0 || mi.liveSustain))
            {
                int number = -1;
                for (const auto meta : *live.midi)
                {
                    ++number;
                    const auto* d = meta.data;
                    if (meta.numBytes < 1 || meta.samplePosition < live.midiFrom || meta.samplePosition >= live.midiTo)
                        continue;
                    const int sample = std::clamp (meta.samplePosition - live.midiFrom, 0, n - 1);
                    const std::uint8_t d1 = meta.numBytes > 1 ? d[1] : 0, d2 = meta.numBytes > 2 ? d[2] : 0;
                    const auto type = static_cast<std::uint8_t> (d[0] & 0xf0);
                    const bool noteOn = type == 0x90 && d2 > 0;
                    const bool noteOff = type == 0x80 || (type == 0x90 && d2 == 0);
                    const bool pedal = type == 0xb0 && d1 == 64;
                    const bool everythingOff = type == 0xb0 && (d1 == 120 || d1 == 123);
                    auto& held = mi.liveHeld[static_cast<size_t> (d1 & 0x7f)];
                    auto& heldBy = mi.liveHeldBy[static_cast<size_t> (d1 & 0x7f)];
                    // El teclado en pantalla (0) toca siempre; los demás, si son los de esta pista
                    const std::uint16_t from = live.midiSources != nullptr ? live.midiSources[number] : std::uint16_t { 0 };
                    const bool mine = (t.inputPort == 0 || from == 0 || static_cast<int> (from) == t.inputPort)
                                      && (t.midiChannel == 0 || from == 0 || (d[0] & 0x0f) + 1 == t.midiChannel);
                    if (! mine && ! (noteOff && held && heldBy == from) && ! everythingOff && ! pedal)
                        continue;

                    bool pass = audible && mine;
                    if (! pass)
                        pass = (noteOff && held && heldBy == from) || (pedal && d2 < 64 && mi.liveSustain) || everythingOff;

                    if (pass)
                    {
                        addMessage (d[0], d1, d2, sample);
                        playNow (d[0], d1, d2);
                        if (noteOn)
                            heldBy = from;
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
                    if (take != nullptr && armed && mine)
                    {
                        const auto index = take->midiCount.load (std::memory_order_relaxed);
                        if (index < take->midiMessages.size())
                        {
                            take->midiMessages[index] = { recordTime + sample, d[0], d1, d2 };
                            take->midiCount.store (index + 1, std::memory_order_release);
                        }
                        else
                        {
                            take->overflow.store (true);
                        }
                    }
                }
            }
            // Notas de la interfaz
            mi.notes.popAll ([&] (const midi::MidiEvent& e)
            {
                if (e.size < 1)
                    return;
                addMessage (e.data[0], e.size > 1 ? e.data[1] : 0, e.size > 2 ? e.data[2] : 0, 0);
                playNow (e.data[0], e.size > 1 ? e.data[1] : 0, e.size > 2 ? e.data[2] : 0);
            });
        }
        if (take != nullptr)
            take->lastPosition.store (recordTime + n);

        std::array<instruments::InstrumentHost::ExtraOutput, maxInstrumentOutputs> extra {};
        int numExtra = 0;
        for (const auto& send : t.sends)
            if (send.output > 0 && numExtra < maxInstrumentOutputs)
            {
                auto& tap = *send.controls->tap;
                tap.clear (0, n);
                extra[static_cast<size_t> (numExtra++)] = { send.output - 1, tap.getWritePointer (0), tap.getWritePointer (1) };
            }
        float* channels[2] = { left, right };
        auto& result = applyMidiEffects (t, n, pos + lead, tempo, songRuns);
        if (outside && withEffects)
            sendOutside (t, result, live.blockOffset, lead, heard);
        if (t.external && ! t.instrumentToo)
            result.clear();                     // las notas ya están fuera: el instrumento de la pista calla
        mi.host.process (channels, 2, n, result, extra.data(), numExtra);
    }

    void StudioEngine::sendOutside (const RtTrack& t, const juce::MidiBuffer& buffer, int blockOffset, int delay, bool heard) noexcept
    {
        for (const auto m : buffer)
        {
            const int at = blockOffset + m.samplePosition + delay;
            if (int note = 0, cents = 0; instruments::readNoteBend (m.data, m.numBytes, note, cents))
            {
                // Como con un VST3: la inflexión de una nota va a la rueda, que casi siempre recorre ±2 semitonos
                const int wheel = juce::jlimit (0, 16383, 8192 + juce::roundToInt (cents * 8191.0 / 200.0));
                const std::uint8_t bytes[3] = { static_cast<std::uint8_t> (0xe0 | t.outputChannel), static_cast<std::uint8_t> (wheel & 0x7f), static_cast<std::uint8_t> (wheel >> 7) };
                midiSink->send (t.outputPort, at, bytes, 3);
                continue;
            }
            const int type = m.numBytes > 0 ? m.data[0] & 0xf0 : 0;
            if (type < 0x80 || type == 0xf0 || m.numBytes > 3 || (! heard && type == 0x90 && m.numBytes > 2 && m.data[2] > 0))
                continue;
            std::uint8_t bytes[3] = { static_cast<std::uint8_t> (type | t.outputChannel), 0, 0 };
            std::copy (m.data + 1, m.data + m.numBytes, bytes + 1);
            midiSink->send (t.outputPort, at, bytes, m.numBytes);
        }
    }

    // =====================================================================================
    // Teclados y equipos MIDI
    // =====================================================================================
    void StudioEngine::setMidiPortFinder (MidiPortFinder finder)
    {
        midiPortFinder = std::move (finder);
        midiPortsChanged();
    }

    void StudioEngine::updateMidiPorts()
    {
        if (! midiPortsStale || structureLocked())
            return;
        midiPortsStale = false;
        rebuildArrangement();
    }

    void StudioEngine::setTrackMidiInput (int index, const MidiInputChoice& wanted)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || structureLocked() || ! tracks[static_cast<size_t> (index)].isMidi())
            return;
        auto choice = wanted;
        choice.channel = juce::jlimit (0, 16, choice.channel);
        if (tracks[static_cast<size_t> (index)].midiInput == choice)
            return;
        pushUndo (u ("Cambiar la entrada MIDI"));
        tracks[static_cast<size_t> (index)].midiInput = choice;
        changed();
    }

    void StudioEngine::setTrackMidiOutput (int index, const MidiOutputChoice& wanted)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || structureLocked() || ! tracks[static_cast<size_t> (index)].isMidi())
            return;
        auto choice = wanted;
        choice.channel = juce::jlimit (1, 16, choice.channel);
        auto& t = tracks[static_cast<size_t> (index)];
        if (t.midiOutput == choice)
            return;
        pushUndo (u ("Cambiar la salida MIDI"));
        t.midiOutput = choice;
        if (t.instrument != nullptr)
            t.instrument->host.panic();         // deja de recibir notas: que no se quede ninguna sonando
        changed();
    }

    juce::StringArray StudioEngine::getExternalOnlyTracks() const
    {
        juce::StringArray names;
        for (const auto& t : tracks)
            if (t.isMidi() && ! t.isFrozen() && t.midiOutput.device.isSet() && ! t.midiOutput.instrumentToo && ! t.clips.empty() && ! t.controls->mute.load())
                names.add (t.name);
        return names;
    }

    juce::MidiBuffer& StudioEngine::applyMidiEffects (const RtTrack& t, int n, std::int64_t readPos, const TempoMap& tempo, bool songRuns) noexcept
    {
        auto& mi = *t.midi;
        if (! t.midiEffects.active() && ! mi.effects.busy())
            return mi.buffer;
        mi.effectInput.clear();
        for (const auto meta : mi.buffer)
        {
            if (mi.effectInput.size() == mi.effectInput.capacity())
                break;
            EffectMidi e;
            e.sample = meta.samplePosition;
            if (int note = 0, cents = 0; instruments::readNoteBend (meta.data, meta.numBytes, note, cents))
            {
                e.status = noteBendStatus;
                e.data1 = static_cast<std::uint8_t> (note);
                e.cents = static_cast<std::int16_t> (cents);
            }
            else
            {
                e.status = meta.data[0];
                e.data1 = meta.numBytes > 1 ? meta.data[1] : 0;
                e.data2 = meta.numBytes > 2 ? meta.data[2] : 0;
            }
            mi.effectInput.push_back (e);
        }

        struct Collector final : MidiEffects::Output
        {
            Collector (juce::MidiBuffer& b, int c) : buffer (b), channel (c) {}
            void add (const EffectMidi& e) noexcept override
            {
                if (e.status == noteBendStatus)
                {
                    instruments::addNoteBend (buffer, channel, e.data1, e.cents, e.sample);
                    return;
                }
                const auto type = static_cast<std::uint8_t> (e.status & 0xf0);
                const std::uint8_t bytes[3] = { static_cast<std::uint8_t> (type | channel), e.data1, e.data2 };
                buffer.addEvent (bytes, type == 0xc0 || type == 0xd0 ? 2 : 3, e.sample);
            }
            juce::MidiBuffer& buffer;
            const int channel;
        };
        mi.effected.clear();
        Collector out (mi.effected, mi.drumChannel.load() ? 9 : 0);
        const double sr = sampleRate.load();
        const double seconds = static_cast<double> (readPos) / std::max (1.0, sr);
        const double bpm = songRuns ? tempo.bpmAtSeconds (seconds) : tempo.getInitialBpm();
        mi.effects.process (mi.effectInput.data(), static_cast<int> (mi.effectInput.size()), n, songRuns, songRuns ? tempo.beatAtSeconds (seconds) : 0.0,
                            bpm / 60.0 / std::max (1.0, sr), sr, t.midiEffects, out);
        return mi.effected;
    }

    void StudioEngine::setMidiEffects (int trackIndex, MidiEffectSettings settings)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || exporting.load())
            return;
        auto& t = tracks[static_cast<size_t> (trackIndex)];
        settings.clamp();
        if (! t.isMidi() || t.isFrozen() || settings == t.midiEffects)
            return;
        beginMixerChange ("midifx:" + juce::String (t.id), u ("Efectos MIDI"));
        t.midiEffects = settings;
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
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
        const RtPublisher<TempoMap>::Reader map (tempoMapRt);
        if (! map)
            return;
        map->forEachBeat (pos, n, sr, [&] (int beatOffset, bool barStart)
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

    juce::StringArray StudioEngine::loadMasterPreset (const juce::XmlElement& chainXml)
    {
        if (exporting.load())
            return {};
        beginMixerChange ("preset:0", u ("Cambiar los pedales del máster"));
        return replaceChain (masterIndex, chainXml);
    }

    // =====================================================================================
    // Pistas
    // =====================================================================================
    void StudioEngine::rebuildArrangement()
    {
        adoptClips();
        auto a = std::make_unique<Arrangement>();
        a->tempo = tempoMap;
        if (const double rate = clipsSampleRate > 0.0 ? clipsSampleRate : sampleRate.load(); rate > 0.0)
            clipsSampleRateRt.store (rate);
        a->tracks.reserve (tracks.size());
        std::vector<std::pair<int, int>> outside;           // salidas MIDI y canales que se usan ahora

        for (const auto& t : tracks)
        {
            RtTrack rt;
            rt.trackId = t.id;
            rt.source = t.source;
            rt.inputChannel = t.inputChannel;
            rt.stereoInput = t.stereoInput;
            rt.controls = t.controls.get();
            rt.chain = t.chain.get();
            rt.frozen = t.isFrozen();
            rt.lanes = realtimeLanes (t.automation, *t.chain, &t.sends, t.instrument != nullptr ? t.instrument->host.getInstrument() : nullptr);
            if (rt.frozen)          // sus pedales ya están en el audio
                std::erase_if (rt.lanes, [] (const RtLane& l) { return l.target == AutomationTarget::pedal || l.target == AutomationTarget::instrument; });
            a->hasAutomation = a->hasAutomation || ! rt.lanes.empty();
            a->hasBuses = a->hasBuses || t.isBus();
            if (const int bus = trackIndexForId (t.outputBus); bus >= 0 && tracks[static_cast<size_t> (bus)].isBus())
                rt.output = bus;
            for (const auto& send : t.sends)
                if (const int bus = trackIndexForId (send.busId); bus >= 0 && tracks[static_cast<size_t> (bus)].isBus())
                {
                    if (send.output > 0 && (! t.isMidi() || t.isFrozen() || send.controls->tap == nullptr))
                        continue;
                    rt.sends.push_back ({ bus, send.controls.get(), send.output });
                    a->sends.push_back (send.controls);
                }
            const bool midiTrack = t.isMidi() && t.instrument != nullptr && ! rt.frozen;
            if (midiTrack)
            {
                rt.midi = t.instrument.get();
                rt.midiEffects = t.midiEffects;
                const auto portOf = [this] (const MidiDevice& device, bool output) { return midiPortFinder != nullptr ? midiPortFinder (device, output) : 0; };
                if (t.midiInput.device.isSet())
                    if (rt.inputPort = portOf (t.midiInput.device, false); rt.inputPort <= 0)
                        rt.inputPort = -1;
                rt.midiChannel = t.midiInput.channel;
                if (t.midiOutput.device.isSet())
                {
                    rt.external = true;
                    rt.outputPort = std::max (0, portOf (t.midiOutput.device, true));
                    rt.outputChannel = t.midiOutput.channel - 1;
                    rt.instrumentToo = t.midiOutput.instrumentToo;
                    if (rt.outputPort > 0)
                        outside.emplace_back (rt.outputPort, rt.outputChannel);
                }
            }

            // Solo las tomas cuyo audio está cargado y cuyo tramo cabe en él
            std::vector<PlacedClip> valid;
            const TakeLane* auditionedLane = nullptr;
            if (const auto heard = auditioned.find (t.id); heard != auditioned.end())
                for (const auto& lane : t.lanes)
                    if (lane.id == heard->second)
                        auditionedLane = &lane;
            for (const auto& tc : rt.frozen ? t.frozenClips : auditionedLane != nullptr ? auditionedLane->clips : t.clips)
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
                if (const auto fx = clipFx.find (placed.fx); ! rt.frozen && ! clip->isMidi() && fx != clipFx.end() && fx->second->chain->size() > 0)
                {
                    auto* own = fx->second.get();
                    rt.segments.back().fx = own;
                    auto known = std::find_if (rt.clipFx.begin(), rt.clipFx.end(), [own] (const RtClipFx& f) { return f.fx == own; });
                    if (known == rt.clipFx.end())
                    {
                        rt.clipFx.push_back ({ own, seg.start, seg.start + seg.length });
                        a->clipFx.push_back (fx->second);
                    }
                    else
                    {
                        known->from = std::min (known->from, seg.start);
                        known->to = std::max (known->to, seg.start + seg.length);
                    }
                }
                // Notas: la ganancia de la toma cambia la fuerza (±12 dB ≈ x4 / x0,25)
                if (midiTrack && clip->isMidi())
                    appendSegmentEvents (rt.midiEvents, *clip->midi, clip->sampleRate, seg.start, seg.sourceOffset, seg.length, 0,
                                         std::pow (10.0f, placed.gainDb / 20.0f));
            }
            sortScheduled (rt.midiEvents);
            if (midiTrack)
                a->instruments.push_back (t.instrument);

            for (const int index : controllersOf (static_cast<int> (&t - tracks.data())))
                rt.masters.push_back (tracks[static_cast<size_t> (index)].controls.get());
            a->controls.push_back (t.controls);
            a->chains.push_back (t.chain);
            a->tracks.push_back (std::move (rt));
        }
        a->masterLanes = realtimeLanes (masterAutomation, *masterChain, nullptr);
        a->hasAutomation = a->hasAutomation || ! a->masterLanes.empty();
        // Solo hace falta compensar caminos si hay buses. Una vez creado se queda (el audio puede estar usándolo)
        if (a->hasBuses)
            for (const auto& t : tracks)
                if (t.controls->outputDelay == nullptr)
                    t.controls->outputDelay = std::make_unique<dsp::DelayLine> (maxPathDelay);

        arrangement.publish (std::move (a));
        if (midiSink != nullptr && outside != outsideChannels)
        {
            // Lo que sonaba en un sitio que ya no se usa no tendría quien lo apagara
            const bool dropped = std::any_of (outsideChannels.begin(), outsideChannels.end(), [&outside] (const auto& o) { return std::find (outside.begin(), outside.end(), o) == outside.end(); });
            outsideChannels = outside;
            if (dropped)
                midiSink->silenceAll();
            std::vector<int> ports;
            for (const auto& [port, channel] : outside)
                ports.push_back (port);
            midiSink->usePorts (ports);
        }
        updateDiskSpans();
        startLoads (std::exchange (clonedPlugins, {}));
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
        const auto removed = tracks[static_cast<size_t> (index)];
        {
            const juce::ScopedLock sl (prepareLock);
            tracks.erase (tracks.begin() + index);
        }
        dropBusReferences (removed.id);
        dropTrackReferences (removed);
        rebuildArrangement();       // tras esto el audio ya no usa la pista
        // El audio de sus tomas sigue en memoria y en la carpeta Audio: se puede deshacer.

        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::moveTrack (int from, int to)
    {
        placeTrack (from, juce::jlimit (0, std::max (0, getNumTracks() - 1), to), to > from);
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
        // Un bus lo es desde que se crea: otras pistas pueden estar saliendo por él
        const bool otherKind = source == TrackSource::bus || source == TrackSource::folder || source == TrackSource::vca;
        if (! current.takesClips() || otherKind || current.isFrozen())
            return;
        pushUndo (u ("Cambiar la entrada de la pista"));
        auto& t = tracks[static_cast<size_t> (index)];
        if (source == TrackSource::midi && t.instrument == nullptr)
            t.instrument = createMidiInstrument();
        else if (source != TrackSource::midi)
        {
            t.instrument.reset();
            std::erase_if (t.sends, [] (const Send& s) { return s.output != 0; });
            t.midiInput = {};
            t.midiOutput = {};
        }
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
        return dependsOn (sourceTrackId, tracks[static_cast<size_t> (trackIndex)].id);
    }

    std::unique_ptr<juce::XmlElement> StudioEngine::createTrackPreset (int index) const
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()))
            return nullptr;
        const auto& t = tracks[static_cast<size_t> (index)];
        const auto project = createXml();
        for (auto* tx : project->getChildWithTagNameIterator ("TRACK"))
        {
            if (tx->getIntAttribute ("id") != t.id)
                continue;
            auto xml = std::make_unique<juce::XmlElement> (*tx);
            xml->setTagName ("AMTTRACK");
            xml->setAttribute ("version", presetVersion);
            for (const auto* name : { "id", "output", "mute", "solo", "folder", "vca", "group", "collapsed", "showLanes" })
                xml->removeAttribute (name);
            removeChildren (*xml, { "CLIP", "LANE", "FROZEN", "AUTOMATION", "CHAIN" });
            xml->addChildElement (t.chain->savePreset().release());
            detachFromProject (*xml, projectFolder);
            // Los buses, por su nombre: en otra canción tendrán otro número
            const auto busName = [this] (int id) { const int bus = trackIndexForId (id); return bus >= 0 ? tracks[static_cast<size_t> (bus)].name : juce::String(); };
            if (t.outputBus != 0)
                xml->setAttribute ("outputName", busName (t.outputBus));
            for (auto* sx = xml->getChildByName ("SEND"); sx != nullptr;)     // los buses de las salidas del instrumento son de esta canción
            {
                auto* next = sx->getNextElementWithTagName ("SEND");
                if (sx->hasAttribute ("instrumentOutput"))
                    xml->removeChildElement (sx, true);
                sx = next;
            }
            for (auto* sx : xml->getChildWithTagNameIterator ("SEND"))
            {
                sx->setAttribute ("busName", busName (sx->getIntAttribute ("bus")));
                sx->removeAttribute ("bus");
            }
            return xml;
        }
        return nullptr;
    }

    int StudioEngine::addTrackFromPreset (const juce::XmlElement& preset, juce::String& error)
    {
        if (! preset.hasTagName ("AMTTRACK"))
            error = u ("No es un preset de pista.");
        else if (preset.getIntAttribute ("version", 0) > projectVersion)
            error = u ("El preset se creó con una versión más nueva del programa.");
        else if (! hasProject())
            error = u ("Primero crea o abre un proyecto.");
        else if (structureLocked())
            error = u ("No se puede añadir mientras se graba o se exporta.");
        else if (getNumTracks() >= maxTracks)
            error = u ("El proyecto ya tiene el máximo de pistas.");
        if (error.isNotEmpty())
            return -1;

        pushUndo (u ("Añadir pista"));
        Track t;
        t.id = ++lastTrackId;
        PendingLoads pending;
        readTrackSettings (t, preset, pending);
        {
            const juce::ScopedLock sl (prepareLock);
            tracks.push_back (std::move (t));
        }
        const int index = getNumTracks() - 1;
        // Se conecta a los buses que se llamen igual, si los hay
        auto& added = tracks.back();
        const auto busNamed = [this, index] (const juce::String& name)
        {
            for (int i = 0; i < index; ++i)
                if (const auto& bus = tracks[static_cast<size_t> (i)]; bus.isBus() && bus.name == name && ! routeWouldLoop (index, bus.id))
                    return bus.id;
            return 0;
        };
        if (const auto name = preset.getStringAttribute ("outputName"); name.isNotEmpty())
            added.outputBus = busNamed (name);
        for (auto* sx : preset.getChildWithTagNameIterator ("SEND"))
            if (const int bus = busNamed (sx->getStringAttribute ("busName")); bus != 0 && static_cast<int> (added.sends.size()) < maxSends && findSend (index, bus) == nullptr)
            {
                Send send;
                send.busId = bus;
                send.controls->level.store (juce::jlimit (0.0f, 1.5f, static_cast<float> (sx->getDoubleAttribute ("level", 0.5))));
                send.controls->preFader.store (sx->getBoolAttribute ("pre", false));
                added.sends.push_back (std::move (send));
            }
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        startLoads (std::move (pending));
        return index;
    }

    juce::String StudioEngine::applyTrackPreset (int index, const juce::XmlElement& preset)
    {
        if (! preset.hasTagName ("AMTTRACK"))
            return u ("No es un preset de pista.");
        if (preset.getIntAttribute ("version", 0) > projectVersion)
            return u ("El preset se creó con una versión más nueva del programa.");
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || structureLocked())
            return u ("No se puede cambiar la pista ahora.");
        auto& t = tracks[static_cast<size_t> (index)];
        if (t.isFrozen())
            return u ("La pista está congelada: descongélala antes.");
        const bool midi = preset.getStringAttribute ("source") == sourceKey (TrackSource::midi);
        if (midi != t.isMidi())
            return midi ? u ("Ese preset es de una pista MIDI y esta es de audio.") : u ("Ese preset es de una pista de audio y esta es MIDI.");

        // Se lee en una pista suelta: así sus valores pasan por los mismos límites que al abrir un proyecto
        Track loose;
        loose.id = t.id;
        PendingLoads pending;
        readTrackSettings (loose, preset, pending);
        lastMixerKey.clear();
        beginMixerChange ({}, u ("Poner un preset de pista"));
        t.controls->volume.store (loose.controls->volume.load());
        t.controls->pan.store (loose.controls->pan.load());
        t.colour = loose.colour;
        if (const auto* chainXml = preset.getChildByName ("CHAIN"))
            replaceChain (index, *chainXml);
        if (midi)
        {
            if (! pending.instruments.empty())
            {
                // Mientras carga (o si falta) suena el incluido
                auto& [id, ref, state] = pending.instruments.front();
                swapInstrument (index, nullptr, {}, loose.instrument->drumChannel.load());
                applyInstrumentGain (*tracks[static_cast<size_t> (index)].instrument, ref);
                loadTrackInstrument (id, ref, std::move (state));
            }
            else
                swapInstrument (index, loose.instrument->host.setInstrument (nullptr), loose.instrument->ref, loose.instrument->drumChannel.load());
        }
        dirty = true;
        rebuildArrangement();
        sendChangeMessage();
        return {};
    }

    juce::StringArray StudioEngine::loadChainPreset (int trackIndex, const juce::XmlElement& chainXml)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || exporting.load() || tracks[static_cast<size_t> (trackIndex)].isFrozen())
            return {};
        beginMixerChange ("preset:" + juce::String (tracks[static_cast<size_t> (trackIndex)].id), u ("Cambiar los pedales"));
        return replaceChain (trackIndex, chainXml);
    }

    juce::StringArray StudioEngine::replaceChain (int trackIndex, const juce::XmlElement& chainXml)
    {
        const bool master = trackIndex == masterIndex;
        auto& chain = master ? *masterChain : *tracks[static_cast<size_t> (trackIndex)].chain;
        auto* lanes = automationOf (trackIndex);

        // Los pedales nuevos estrenan identificador: la curva del segundo EQ pasa al segundo EQ, etc.
        auto kinds = [&chain]
        {
            std::vector<std::pair<juce::String, int>> list;          // pedal y su identificador, en orden
            for (int i = 0; i < chain.size(); ++i)
            {
                auto* slot = chain.getSlot (i);
                if (auto* builtin = dynamic_cast<fx::BuiltinSlot*> (slot))
                    list.emplace_back (builtin->getEffect().descriptor().id, slot->getUid());
                else
                    list.emplace_back ("plugin:" + slot->getName(), slot->getUid());
            }
            return list;
        };
        const auto before = kinds();
        std::map<int, juce::String> names;                           // curva (por posición) y cómo se llama
        for (size_t i = 0; i < lanes->size(); ++i)
            if ((*lanes)[i].id.target == AutomationTarget::pedal)
                if (const auto info = describeAutomation (trackIndex, (*lanes)[i].id))
                    names[static_cast<int> (i)] = info->name;

        chain.clear();
        auto pending = chain.restoreBuiltins (chainXml);
        const auto after = kinds();
        juce::StringArray lost;
        for (size_t i = 0; i < lanes->size(); ++i)
        {
            auto& id = (*lanes)[i].id;
            if (id.target != AutomationTarget::pedal)
                continue;
            int place = 0;                  // qué número hacía entre los de su clase
            juce::String kind;
            for (const auto& [name, uid] : before)
                if (uid == id.item)
                    kind = name;
            for (const auto& [name, uid] : before)
            {
                if (uid == id.item)
                    break;
                place += name == kind ? 1 : 0;
            }
            int found = 0;
            for (const auto& [name, uid] : after)
                if (name == kind && place-- == 0)
                    found = uid;
            id.item = found;
            if (found == 0 && names.count (static_cast<int> (i)) > 0)
                lost.add (names[static_cast<int> (i)]);
        }

        if (! pending.empty())
            restorePlugins (master ? masterId : tracks[static_cast<size_t> (trackIndex)].id, std::move (pending));
        chainStructureChanged (trackIndex);         // quita las que se han quedado sin pedal
        return lost;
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
        if (! juce::isPositiveAndBelow (clipIndex, static_cast<int> (t.clips.size())) || t.isFrozen())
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
        if (! juce::isPositiveAndBelow (clipIndex, static_cast<int> (t.clips.size())) || t.isFrozen())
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
        return juce::isPositiveAndBelow (clipIndex, static_cast<int> (t.clips.size())) && ! t.isFrozen() ? &t : nullptr;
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
        if (const auto locked = clipsLocked (trackIndex); locked.isNotEmpty())
            return locked;
        const auto old = clips.find (clipId);
        if (old == clips.end())
            return u ("La toma ya no existe.");
        if (old->second->isMidi())
            return u ("Es una toma MIDI: sus notas se editan en el piano roll.");
        if (audio.getNumSamples() != old->second->length())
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
        clip->setAudio (audio);
        computePeaks (*clip);
        keepOnDisk (*clip);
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
        return openClip (formats, file, sr, streamFromDisk.load(), error);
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
        const auto c = fittedEdit (current, edited);
        const bool grows = growsMidi (current, edited);
        if (c == current && ! grows)
            return;
        pushUndo (description);
        current = grows ? grownMidi (current, edited, t->name) : c;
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
        for (auto& pieces : c.tracks)
            for (auto& p : pieces)
                p.uid = 0;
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
        clip.uid = 0;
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
        for (int t = firstTrack; t <= lastTrack; ++t)
            if (tracks[static_cast<size_t> (t)].isFrozen())
                return false;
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
        return ripplePaste (c, firstTrack, at, Ripple::off, description);
    }

    bool StudioEngine::ripplePaste (const Clipboard& c, int firstTrack, std::int64_t at, Ripple ripple, const juce::String& description)
    {
        if (c.isEmpty() || structureLocked() || ! hasProject())
            return false;
        for (const auto& pieces : c.tracks)
            for (const auto& p : pieces)
                if (clips.find (p.clipId) == clips.end())
                    return false;     // de otro proyecto
        firstTrack = std::max (0, firstTrack);
        for (size_t k = 0; k < c.tracks.size(); ++k)
            if (const int t = firstTrack + static_cast<int> (k); t < getNumTracks() && ! c.tracks[k].empty() && clipsLocked (t).isNotEmpty())
                return false;
        pushUndo (description);
        at = std::max<std::int64_t> (0, at);
        if (ripple != Ripple::off)
        {
            // Se hace sitio: lo que empieza ahí o después se retrasa (una toma que pasa por ahí se parte)
            for (int t = 0; t < getNumTracks(); ++t)
                if (ripple == Ripple::all || (t >= firstTrack && t < firstTrack + static_cast<int> (c.tracks.size())))
                {
                    auto& track = tracks[static_cast<size_t> (t)];
                    track.forEachClipList ([&] (std::vector<TrackClip>& list) { studio::insertTime (list, at, c.length, edgeFadeSamples()); });
                    studio::insertTime (track.frozenClips, at, c.length, edgeFadeSamples());
                    shiftAutomation (track, at, c.length);
                }
            if (ripple == Ripple::all)
            {
                for (auto& lane : masterAutomation)
                    insertAutomationTime (lane.points, lane.shape, at, c.length);
                for (auto& m : markers)
                    if (m.position >= at)
                        m.position += c.length;
            }
        }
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
        std::map<int, int> newGroups, newFx;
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
            renewCopies (pieces, newGroups, newFx);
            if (! c.loose)
                studio::pasteClips (target.clips, pieces, at, c.length, edgeFadeSamples());
            else if (target.takesClips() && ! target.isFrozen())
                for (auto piece : pieces)
                {
                    piece.start += at;
                    target.clips.push_back (piece);
                }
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
        {
            t.forEachClipList ([&] (std::vector<TrackClip>& list) { studio::removeTime (list, from, to, edgeFadeSamples()); });
            studio::removeTime (t.frozenClips, from, to, edgeFadeSamples());
            for (auto& lane : t.automation)
                removeAutomationTime (lane.points, lane.shape, from, to);
        }
        for (auto& lane : masterAutomation)
            removeAutomationTime (lane.points, lane.shape, from, to);
        // Compases enteros: los cambios de tempo de después se van con ellos
        if (const auto cut = tempoMap.withoutTime (from, to, clipsSampleRate > 0.0 ? clipsSampleRate : 48000.0))
        {
            tempoMap = *cut;
            publishTempoMap();
        }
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
        at = std::max<std::int64_t> (0, at);
        for (auto& t : tracks)
        {
            t.forEachClipList ([&] (std::vector<TrackClip>& list) { studio::insertTime (list, at, length, edgeFadeSamples()); });
            studio::insertTime (t.frozenClips, at, length, edgeFadeSamples());
            for (auto& lane : t.automation)
                insertAutomationTime (lane.points, lane.shape, at, length);
        }
        for (auto& lane : masterAutomation)
            insertAutomationTime (lane.points, lane.shape, at, length);
        if (const auto wider = tempoMap.withTimeInserted (at, length, clipsSampleRate > 0.0 ? clipsSampleRate : 48000.0))
        {
            tempoMap = *wider;
            publishTempoMap();
        }
        for (auto& m : markers)
            if (m.position >= at)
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
        if (tracks[static_cast<size_t> (newTrack)].isMidi() != t->isMidi() || clipsLocked (newTrack).isNotEmpty())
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
        const auto end = std::clamp<std::int64_t> (edited.offset + edited.length, 0, data->second->length());
        float peak = 0.0f;
        juce::AudioBuffer<float> audio;
        constexpr std::int64_t piece = 1 << 18;
        for (auto at = std::max<std::int64_t> (0, edited.offset); at < end; at += piece)
        {
            const int n = static_cast<int> (std::min (piece, end - at));
            if (! data->second->read (audio, at, n))
                return false;
            peak = std::max (peak, audio.getMagnitude (0, n));
        }
        if (peak <= 1.0e-6f)
            return false;
        edited.gainDb = juce::jlimit (minClipGainDb, maxClipGainDb, targetDb - juce::Decibels::gainToDecibels (peak));
        setClipEdit (trackIndex, clipIndex, edited, u ("Normalizar toma"));
        return true;
    }

    std::vector<SampleRange> StudioEngine::findSounds (const ClipData& data, const TrackClip& clip, const StripSettings& settings)
    {
        const auto available = data.length();
        if (data.isMidi() || clip.offset < 0 || clip.offset >= available)
            return {};
        const auto length = std::min (clip.length, available - clip.offset);
        juce::AudioBuffer<float> audio;
        if (! data.read (audio, clip.offset, static_cast<int> (length)))
            return {};
        return soundRanges (audio.getArrayOfReadPointers(), audio.getNumChannels(), length,
                            data.sampleRate, settings, clip.gainDb);
    }

    int StudioEngine::stripSilence (int trackIndex, int clipIndex, const StripSettings& settings)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr)
            return 0;
        const auto placed = t->clips[static_cast<size_t> (clipIndex)];
        const auto data = clips.find (placed.clipId);
        if (data == clips.end() || data->second->isMidi())
            return 0;
        const auto sounds = findSounds (*data->second, placed, settings);
        const auto gaps = gapsBetween (sounds, placed.length);
        if (sounds.empty() || gaps.empty())
            return 0;
        pushUndo (u ("Quitar silencios"));
        cutGaps (t->clips, clipIndex, gaps, edgeFadeSamples());
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return static_cast<int> (sounds.size());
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
        juce::AudioBuffer<float> reversed;
        if (! old->second->read (reversed, 0, static_cast<int> (old->second->length())))
            return u ("Error al leer el audio: ") + old->second->file.getFileName();
        reversed.reverse (0, reversed.getNumSamples());
        auto edited = placed;
        edited.offset = reversed.getNumSamples() - placed.offset - placed.length;
        std::swap (edited.fadeIn, edited.fadeOut);
        if (auto error = setClipAudio (trackIndex, clipIndex, std::move (reversed), edited, u ("-al-reves"), u ("Dar la vuelta a la toma")); error.isNotEmpty())
            return error;
        return saveProject();
    }

    juce::String StudioEngine::setClipAudio (int trackIndex, int clipIndex, juce::AudioBuffer<float> audio, const TrackClip& placement,
                                             const juce::String& nameSuffix, const juce::String& undoDescription)
    {
        auto* t = trackForEdit (trackIndex, clipIndex);
        if (t == nullptr)
            return u ("No hay ninguna toma seleccionada.");
        const auto old = clips.find (t->clips[static_cast<size_t> (clipIndex)].clipId);
        if (old == clips.end() || old->second->isMidi())
            return u ("La toma ya no existe.");
        if (audio.getNumSamples() < minClipLength)
            return u ("El audio nuevo es demasiado corto.");
        const double sr = old->second->sampleRate > 0.0 ? old->second->sampleRate : clipsSampleRate;
        auto base = old->second->file.getFileNameWithoutExtension();
        if (nameSuffix.isNotEmpty() && base.endsWith (nameSuffix))
            base = base.dropLastCharacters (nameSuffix.length());
        const auto file = uniqueAudioFile (base + nameSuffix);
        if (auto error = writeWav (file, audio, sr, recordFloat.load()); error.isNotEmpty())
            return error;
        auto clip = std::make_shared<ClipData>();
        clip->id = nextClipId();
        clip->file = file;
        clip->sampleRate = sr;
        clip->setAudio (std::move (audio));
        computePeaks (*clip);
        keepOnDisk (*clip);
        const auto total = clip->length();
        clips[clip->id] = clip;

        pushUndo (undoDescription);
        TrackClip edited = placement;
        edited.clipId = clip->id;
        edited.start = std::max<std::int64_t> (0, edited.start);
        edited.offset = std::clamp<std::int64_t> (edited.offset, 0, total - minClipLength);
        edited.length = std::clamp<std::int64_t> (edited.length, minClipLength, total - edited.offset);
        t->clips[static_cast<size_t> (clipIndex)] = clampFades (edited);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return {};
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
        int index = -1;
        return placeRenderedClip (index, trackName, audio, pos, {});
    }

    juce::String StudioEngine::placeRenderedClip (int& trackIndex, const juce::String& name, const juce::AudioBuffer<float>& audio, std::int64_t pos,
                                                  const std::vector<int>& replacedClips, juce::File* newFile)
    {
        if (! hasProject())
            return u ("Primero crea o abre un proyecto en el Estudio.");
        if (structureLocked())
            return u ("No se puede añadir mientras se graba o se exporta.");
        if (audio.getNumSamples() <= 0)
            return u ("No hay audio que añadir.");
        const bool newTrack = trackIndex < 0;
        if (newTrack && getNumTracks() >= maxTracks)
            return u ("El proyecto ya tiene el máximo de pistas.");
        if (! newTrack)
        {
            if (trackIndex >= getNumTracks())
                return u ("Elige una pista.");
            if (tracks[static_cast<size_t> (trackIndex)].isMidi())
                return u ("El audio va en una pista de audio, no en una MIDI.");
            if (const auto locked = clipsLocked (trackIndex); locked.isNotEmpty())
                return locked;
        }

        const double sr = sampleRate.load() > 0.0 ? sampleRate.load() : clipsSampleRate;
        if (sr <= 0.0)
            return u ("No hay dispositivo de audio activo.");
        if (clipsSampleRate > 0.0 && ! clips.empty() && std::abs (clipsSampleRate - sr) > 0.5)
            return u ("El dispositivo ha cambiado de frecuencia: espera a que se recargue el proyecto.");

        const auto file = uniqueAudioFile (name);
        if (auto error = writeWav (file, audio, sr, recordFloat.load()); error.isNotEmpty())
            return error;

        auto clip = std::make_shared<ClipData>();
        clip->id = nextClipId();
        clip->file = file;
        clip->sampleRate = sr;
        clip->setAudio (audio);
        computePeaks (*clip);
        keepOnDisk (*clip);

        if (newTrack)
        {
            // Pista y toma son un solo paso de deshacer (el de "añadir pista")
            const int index = addTrack (name, TrackSource::none, 0, false);
            if (index < 0)
                return u ("No se pudo crear la pista.");
            trackIndex = index;
        }
        else
            pushUndo (replacedClips.empty() ? u ("Añadir toma") : u ("Cambiar toma"));
        if (clipsSampleRate <= 0.0)
            clipsSampleRate = sr;
        clips[clip->id] = clip;
        TrackClip placed;
        placed.clipId = clip->id;
        placed.start = std::max<std::int64_t> (0, pos);
        placed.length = clip->length();
        auto& list = tracks[static_cast<size_t> (trackIndex)].clips;
        const auto isReplaced = [&replacedClips] (const TrackClip& c)
        { return std::find (replacedClips.begin(), replacedClips.end(), c.clipId) != replacedClips.end(); };
        if (const auto old = std::find_if (list.begin(), list.end(), isReplaced); old != list.end())
            placed.gainDb = old->gainDb;
        list.erase (std::remove_if (list.begin(), list.end(), isReplaced), list.end());
        list.insert (std::find_if (list.begin(), list.end(), [&placed] (const TrackClip& c) { return c.start > placed.start; }), placed);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        if (newFile != nullptr)
            *newFile = file;
        return saveProject();
    }

    juce::String StudioEngine::layTakes (int trackIndex, const juce::String& name, const juce::String& undoDescription,
                                         const std::vector<juce::AudioBuffer<float>>& takes, std::int64_t position, std::vector<juce::File>& files)
    {
        if (! hasProject() || ! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("Elige una pista.");
        if (structureLocked())
            return u ("No se puede añadir mientras se graba o se exporta.");
        if (! tracks[static_cast<size_t> (trackIndex)].takesClips() || tracks[static_cast<size_t> (trackIndex)].isMidi())
            return u ("El audio va en una pista de audio, no en una MIDI.");
        if (const auto locked = clipsLocked (trackIndex); locked.isNotEmpty())
            return locked;
        const double sr = sampleRate.load() > 0.0 ? sampleRate.load() : clipsSampleRate;
        if (sr <= 0.0)
            return u ("No hay dispositivo de audio activo.");
        std::vector<std::shared_ptr<ClipData>> made;
        const auto discard = [&made] { for (const auto& c : made) c->file.deleteFile(); };
        for (const auto& audio : takes)
        {
            auto clip = std::make_shared<ClipData>();
            clip->file = uniqueAudioFile (name);
            clip->sampleRate = sr;
            if (const auto error = audio.getNumSamples() > 0 ? writeWav (clip->file, audio, sr, recordFloat.load()) : u ("No hay audio que añadir."); error.isNotEmpty())
            {
                discard();
                return error;
            }
            clip->id = nextClipId();
            clip->setAudio (audio);
            computePeaks (*clip);
            keepOnDisk (*clip);
            made.push_back (std::move (clip));
        }
        if (made.empty())
            return u ("No hay audio que añadir.");
        pushUndo (undoDescription);
        auto& list = tracks[static_cast<size_t> (trackIndex)].clips;
        for (auto clip = made.rbegin(); clip != made.rend(); ++clip)       // la última de la lista es la que tapa
        {
            TrackClip placed;
            placed.clipId = (*clip)->id;
            placed.start = std::max<std::int64_t> (0, position);
            placed.length = (*clip)->length();
            clips[(*clip)->id] = *clip;
            list.push_back (placed);
        }
        for (const auto& clip : made)
            files.push_back (clip->file);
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
        // Puede haber tomas sin escribir todavía: tampoco se repite su nombre
        const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
        auto file = audioFolder().getNonexistentChildFile (safeFileName (baseName) + "-" + stamp, ".wav", false);
        for (int i = 2; i < 100000 && (file.exists() || std::any_of (clips.begin(), clips.end(), [&file] (const auto& c) { return c.second->file == file; })); ++i)
            file = audioFolder().getChildFile (safeFileName (baseName) + "-" + stamp + "-" + juce::String (i) + ".wav");
        return file;
    }

    juce::String StudioEngine::importAudio (int trackIndex, const juce::File& file, std::int64_t pos)
    {
        AudioImport incoming;
        if (hasProject() && juce::isPositiveAndBelow (trackIndex, getNumTracks()) && file.hasFileExtension (".mid;.midi;.smf"))
        {
            if (structureLocked())
                return u ("No se puede importar mientras se graba o se exporta.");
            if (const auto locked = clipsLocked (trackIndex); locked.isNotEmpty())
                return locked;
            return importMidi (trackIndex, file, pos);
        }
        if (const auto error = startAudioImport (trackIndex, file, incoming); error.isNotEmpty())
            return error;
        if (const auto error = convertAudioImport (incoming, {}); error.isNotEmpty())
            return error;
        return finishAudioImport (trackIndex, incoming, pos);
    }

    juce::String StudioEngine::startAudioImport (int trackIndex, const juce::File& file, AudioImport& incoming) const
    {
        if (! hasProject())
            return u ("Primero crea o abre un proyecto.");
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("Elige una pista.");
        if (structureLocked())
            return u ("No se puede importar mientras se graba o se exporta.");
        if (const auto locked = clipsLocked (trackIndex); locked.isNotEmpty())
            return locked;
        if (tracks[static_cast<size_t> (trackIndex)].isMidi())
            return u ("Es una pista MIDI: importa un archivo .mid o pon el audio en una pista de audio.");
        incoming = {};
        incoming.source = file;
        // Copia dentro del proyecto para que sea autónomo
        incoming.destination = uniqueAudioFile (file.getFileNameWithoutExtension());
        incoming.sampleRate = sampleRate.load() > 0.0 ? sampleRate.load() : (clipsSampleRate > 0.0 ? clipsSampleRate : 48000.0);
        incoming.floatingPoint = recordFloat.load();
        incoming.fromDisk = streamFromDisk.load();
        return {};
    }

    juce::String StudioEngine::convertAudioImport (AudioImport& incoming, const std::function<bool (double)>& keepGoing)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        double seconds = 0.0;
        if (const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (incoming.source)); reader != nullptr && reader->sampleRate > 0.0)
            seconds = static_cast<double> (reader->lengthInSamples) / reader->sampleRate;

        juce::String error;
        if (incoming.fromDisk && seconds >= minStreamSeconds && seconds <= maxClipMinutes * 60.0)
        {
            // Largo: se convierte y se copia por trozos, sin cargarlo entero
            error = convertToWav (formats, incoming.source, incoming.destination, incoming.sampleRate, incoming.floatingPoint, keepGoing);
            if (error.isEmpty())
                if (incoming.clip = openClip (formats, incoming.destination, incoming.sampleRate, true, error); incoming.clip == nullptr)
                    incoming.destination.deleteFile();
            return error;
        }
        incoming.clip = loadClip (formats, incoming.source, incoming.sampleRate, 0, error);
        if (incoming.clip == nullptr)
            return error + u ("\nFormatos admitidos: WAV, AIFF, FLAC, OGG") +
                   u (" (para otros, conviértelo antes con el Conversor).");
        if (error = writeWav (incoming.destination, *incoming.clip->memory, incoming.sampleRate, incoming.floatingPoint); error.isNotEmpty())
            incoming.clip = nullptr;
        else
            incoming.clip->file = incoming.destination;
        return error;
    }

    juce::String StudioEngine::finishAudioImport (int trackIndex, const AudioImport& incoming, std::int64_t pos)
    {
        AudioImport now;
        auto error = incoming.clip == nullptr ? u ("No hay audio que añadir.") : startAudioImport (trackIndex, incoming.source, now);
        if (error.isEmpty() && std::abs (now.sampleRate - incoming.sampleRate) > 0.5)
            error = u ("El dispositivo ha cambiado de frecuencia: espera a que se recargue el proyecto.");
        if (error.isEmpty() && ! incoming.destination.isAChildOf (projectFolder))
            error = u ("El archivo no es de este proyecto: ") + incoming.destination.getFullPathName();
        if (error.isNotEmpty())
        {
            incoming.destination.deleteFile();
            return error;
        }
        const auto& clip = incoming.clip;
        clip->id = nextClipId();
        if (clipsSampleRate <= 0.0)
            clipsSampleRate = incoming.sampleRate;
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
        disk.prepare (start, diskWaitMs);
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
                {
                    const double beat = tempoMap.beatAt (session->from, sr);
                    start = std::max<std::int64_t> (0, tempoMap.sampleAtBeat (beat - tempoMap.beatsPerBarOfBar (tempoMap.positionAtBeat (beat).bar), sr));
                }
                session->recordStart = std::max (start, session->from);
            }
        }

        const auto offset = static_cast<std::int64_t> (latencyOffsetMs.load() * 0.001 * sr);
        int armedCount = 0;

        for (const auto& t : tracks)
        {
            std::unique_ptr<Take> take;
            if (t.controls->armed.load() && t.source != TrackSource::none && t.takesClips() && ! t.isFrozen())
            {
                take = std::make_unique<Take>();
                take->trackId = t.id;
                take->source = t.source;
                if (t.isMidi())
                {
                    // MIDI: los mensajes se guardan en memoria (el audio no reserva) y se pasan a notas al parar.
                    // Quien toca reacciona a lo que oye: se resta la latencia de salida.
                    take->midiMessages.resize (1u << 17);
                    take->latency = outputLatency.load() + midiInputDelay.load();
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
                              : t.source == TrackSource::system     ? systemLatency.load()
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

        recordsDrums.store (std::any_of (session->takes.begin(), session->takes.end(), [] (const auto& t) { return t != nullptr && t->source == TrackSource::drums; }));
        if (armedCount == 0)
            return u ("Arma al menos una pista con entrada, instrumento o MIDI (botón de grabar de la pista).");

        if (clipsSampleRate <= 0.0)
            clipsSampleRate = sr;

        // La cuenta previa va al tempo de donde se empieza, y cae en los pulsos que oirá el metrónomo
        const double startBeat = tempoMap.beatAt (start, sr);
        const auto countIn = start - tempoMap.sampleAtBeat (startBeat - tempoMap.beatsPerBarAtSeconds (static_cast<double> (start) / sr) * countInBars.load(), sr);
        session->time = start - countIn;
        recordStartPos.store (start);
        midiCapture.discard();
        deviceInterrupted.store (false);
        commandRecordLoop.store (session->mode == RecordMode::loopTakes);
        recordSessionLoops.store (session->mode == RecordMode::loopTakes);
        disk.prepare (start - countIn, diskWaitMs);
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
        if (playing.load())
            disk.prepare (pos, diskWaitMs);         // parado, se lee mientras tanto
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
        recordSessionLoops.store (false);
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
                    job->loaded[i] = openClip (formats, take->file, job->sampleRate, streamFromDisk.load(), error);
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

            // Parada en la cuenta previa o al momento: un hilo de toma que no se ve pero estorba
            if (written < static_cast<std::int64_t> (sr * 0.05) || track == nullptr)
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

        if (added)
            for (auto& t : tracks)
                if (! t.lanes.empty())
                    if (const auto old = std::find_if (before.begin(), before.end(), [&t] (const Track& b) { return b.id == t.id; }); old != before.end())
                        for (size_t k = old->clips.size(); k < t.clips.size(); ++k)
                        {
                            // Con carriles, cada pasada va también al suyo
                            int id = 0;
                            for (const auto& lane : t.lanes)
                                id = std::max (id, lane.id);
                            t.lanes.push_back ({ id + 1, u ("Toma ") + juce::String (id + 1), { t.clips[k] }, {} });
                        }
        rebuildArrangement();
        if (added)
        {
            pushUndo (u ("Grabar"));
            undoStack.back().tracks = std::move (before);       // las pistas, como estaban antes de poner las tomas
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
                clip = openClip (formats, wav, rate, streamFromDisk.load(), error);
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
                index = addTrack ((name.isNotEmpty() ? name + " " : juce::String()) + u ("(recuperada)"), TrackSource::input, 0, clip->numChannels() > 1);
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

    // =====================================================================================
    // Tomas desde el disco
    // =====================================================================================
    void StudioEngine::keepOnDisk (ClipData& clip) const
    {
        if (streamFromDisk.load())
            clip.moveToDisk();
    }

    void StudioEngine::updateDiskSpans()
    {
        std::vector<DiskStreamer::Span> spans;
        if (const auto* a = arrangement.get())
            for (const auto& t : a->tracks)
                for (const auto& s : t.segments)
                    if (s.clip->stream != nullptr)
                        spans.push_back ({ s.clip->stream, s.start, s.length, s.offset });
        disk.setSpans (std::move (spans), clipsSampleRate);
    }

    void StudioEngine::trimDiskReserve()
    {
        if (const auto* a = arrangement.get())
            for (const auto& clip : a->clips)
                if (clip->stream != nullptr)
                    clip->stream->trim();
    }

    juce::String StudioEngine::takeDiskFailures()
    {
        juce::StringArray names;
        if (const auto* a = arrangement.get())
            for (const auto& clip : a->clips)
                if (clip->stream != nullptr && clip->stream->takeFailure())
                    names.addIfNotAlreadyThere (clip->file.getFileName());
        return names.isEmpty() ? juce::String() : u ("No se puede leer el audio de estas tomas (¿disco desconectado o archivo movido?): ") + names.joinIntoString (", ");
    }

    juce::String StudioEngine::takeDiskWarning()
    {
        const int misses = disk.getMisses();
        const bool late = misses > missesReported;
        missesReported = misses;
        if (exporting.load())
            return {};              // lo dice la exportación al acabar
        if (const auto failed = takeDiskFailures(); failed.isNotEmpty())
            return failed;
        return late ? u ("El disco no llega a tiempo: a alguna toma larga le ha faltado un trozo al sonar (al exportar no pasa). "
                         "Si se repite, pasa el proyecto a un disco más rápido o quita «Leer las tomas largas desde el disco» en Transporte → Latencia.")
                    : juce::String();
    }

    juce::StringArray StudioEngine::takeWarnings()
    {
        auto w = warnings;
        warnings.clear();
        return w;
    }

    // =====================================================================================
    // Proyecto
    // =====================================================================================
    juce::File StudioEngine::defaultProjectsFolder()
    {
        return amt::folders::root().getChildFile ("Proyectos");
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
            disk.setSpans ({}, 0.0);
            tracks.clear();
        }
        if (midiSink != nullptr && ! outsideChannels.empty())
        {
            midiSink->silenceAll();
            midiSink->usePorts ({});
            outsideChannels.clear();
        }
        masterChain->clear();
        dropLooseAudio();
        clips.clear();
        pendingAudio.clear();
        pendingMidi.clear();
        clipboard = {};
        undoStack.clear();
        redoStack.clear();
        loopEnabled.store (false);
        loopStart.store (0);
        loopEnd.store (0);
        markers.clear();
        masterAutomation.clear();
        gestures.clear();
        trackGroups.clear();
        clipFx.clear();
        auditioned.clear();
        linkBase.clear();
        lastGroupId = lastClipUid = lastClipGroup = lastClipFx = 0;
        automationWrite = false;
        lastMixerKey.clear();
        tempoMap = TempoMap();
        publishTempoMap();
        midiFollowsTempo = false;
        audioTempo = AudioTempo::ask;
        recordMode = RecordMode::normal;
        projectFolder = juce::File();
        dirty = false;
        lastTrackId = lastClipId = 0;
        clipsSampleRate = 0.0;
        position.store (0);
        playStart.store (0);
        sendChangeMessage();
    }

    juce::String StudioEngine::startNewProject (const juce::File& folder)
    {
        if (folder.exists() && ! folder.isDirectory())
            return u ("Ya existe un archivo con ese nombre.");
        if (folder.getChildFile ("project.xml").exists())
            return u ("Ya hay un proyecto en esa carpeta.");
        if (! folder.createDirectory() || ! folder.getChildFile ("Audio").createDirectory())
            return u ("No se puede crear la carpeta del proyecto: ") + folder.getFullPathName();

        closeProject();
        projectFolder = folder;
        return {};
    }

    juce::String StudioEngine::newProject (const juce::File& folder, bool usualTracks)
    {
        if (const auto error = startNewProject (folder); error.isNotEmpty())
            return error;
        clipsSampleRate = sampleRate.load();
        midiFollowsTempo = true;
        masterVolume.store (1.0f);      // no el del proyecto que hubiera abierto
        recordFloat.store (true);
        panLaw.store (static_cast<int> (PanLaw::constantPowerCentre));

        if (usualTracks)
        {
            addTrack (u ("Guitarra"), TrackSource::input, 0, false);
            addTrack (u ("Voz"), TrackSource::input, 0, false);
            addTrack (u ("Teclado"), TrackSource::midi, 0, false);
        }
        undoStack.clear();   // un proyecto nuevo empieza sin nada que deshacer

        dirty = true;
        return saveProject();
    }

    juce::String StudioEngine::newProject (const juce::File& folder, const juce::XmlElement& projectTemplate)
    {
        if (! projectTemplate.hasTagName ("AMTPROJECT"))
            return u ("No es una plantilla de AudioMasterTool.");
        if (projectTemplate.getIntAttribute ("version", 0) > projectVersion)
            return u ("La plantilla se creó con una versión más nueva del programa.");
        if (const auto error = startNewProject (folder); error.isNotEmpty())
            return error;
        const auto problems = restoreFromXml (projectTemplate);
        undoStack.clear();
        dirty = true;
        const auto error = saveProject();
        return error.isNotEmpty() ? error : problems;
    }

    std::unique_ptr<juce::XmlElement> StudioEngine::createTemplate() const
    {
        auto xml = createXml();
        removeChildren (*xml, { "TEMPO", "MARKER", "CLIPFX" });
        for (const auto* name : { "cursor", "loop", "loopStart", "loopEnd", "recordMode" })
            xml->removeAttribute (name);
        if (auto* master = xml->getChildByName ("MASTER"))
            removeChildren (*master, { "AUTOMATION" });
        for (auto* tx : xml->getChildWithTagNameIterator ("TRACK"))
        {
            removeChildren (*tx, { "CLIP", "LANE", "FROZEN", "AUTOMATION" });
            detachFromProject (*tx, projectFolder);
        }
        return xml;
    }

    juce::String StudioEngine::continueIn (const juce::File& folder)
    {
        if (! hasProject())
            return u ("No hay ningún proyecto abierto.");
        if (structureLocked())
            return u ("Espera a que termine de grabar o de exportar.");
        if (folder == projectFolder)
            return saveProject();
        if (folder.getChildFile ("project.xml").exists())
            return u ("Ya hay un proyecto en esa carpeta.");

        const auto before = projectFolder;
        const auto move = [this] (const juce::File& from, const juce::File& to)
        {
            for (auto& [id, clip] : clips)
            {
                if (clip->file.isAChildOf (from))
                {
                    const auto copy = to.getChildFile (clip->file.getRelativePathFrom (from));
                    if (clip->stream != nullptr && clip->stream->getFile() == clip->file)
                        clip->stream->relocate (copy);
                    clip->file = copy;
                }
                if (clip->stretchSource.isAChildOf (from))
                    clip->stretchSource = to.getChildFile (clip->stretchSource.getRelativePathFrom (from));
            }
            for (auto& t : tracks)
                if (t.instrument != nullptr)
                    if (const auto file = fileFromPath (t.instrument->ref.location); file != juce::File() && file.isAChildOf (from))
                        if (const auto moved = to.getChildFile (file.getRelativePathFrom (from)); moved.existsAsFile())
                            t.instrument->ref.location = moved.getFullPathName();
            const auto movePedals = [&from, &to] (fx::EffectChain& chain)
            {
                for (int i = 0; i < chain.size(); ++i)
                    if (const auto file = fileFromPath (chain.getSlot (i)->getFile()); file != juce::File() && file.isAChildOf (from))
                        if (const auto moved = to.getChildFile (file.getRelativePathFrom (from)); moved.existsAsFile())
                            chain.getSlot (i)->setFile (moved.getFullPathName());
            };
            for (auto& t : tracks)
                movePedals (*t.chain);
            movePedals (*masterChain);
            for (auto& [id, fx] : clipFx)
                movePedals (*fx->chain);
            projectFolder = to;
        };
        move (before, folder);
        if (const auto error = saveProject(); error.isNotEmpty())
        {
            move (folder, before);
            return error;
        }
        // Lo que no estaba guardado allí ya está aquí: que el de antes no ofrezca recuperarlo
        before.getChildFile ("project.autosave.xml").deleteFile();
        return {};
    }

    std::unique_ptr<juce::XmlElement> StudioEngine::createXml() const
    {
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : 48000.0;
        auto xml = std::make_unique<juce::XmlElement> ("AMTPROJECT");
        xml->setAttribute ("tempo", tempoMap.getInitialBpm());
        xml->setAttribute ("beatsPerBar", tempoMap.getInitialBeatsPerBar());
        xml->setAttribute ("midiFollowsTempo", midiFollowsTempo);
        if (audioTempo != AudioTempo::ask)
            xml->setAttribute ("audioTempo", audioTempo == AudioTempo::follow ? "follow" : "stay");
        for (const auto& c : tempoMap.getChanges())
        {
            auto* cx = xml->createNewChildElement ("TEMPO");
            cx->setAttribute ("bar", c.bar);
            cx->setAttribute ("bpm", c.bpm);
            cx->setAttribute ("beatsPerBar", c.beatsPerBar);
        }
        // Una versión anterior del programa abriría mal (y perdería al guardar) lo que no conoce: solo en ese
        // caso el proyecto pide la nueva
        const bool needsNew = ! tempoMap.isConstant() || ! masterAutomation.empty()
                              || std::any_of (tracks.begin(), tracks.end(), [] (const Track& t)
                                 { return t.isBus() || t.isFrozen() || ! t.automation.empty() || ! t.sends.empty() || t.outputBus != 0; });
        const bool needsPortable = std::any_of (tracks.begin(), tracks.end(), [this] (const Track& t)
            { return t.instrument != nullptr && library::portable::isPortable (library::portable::toPortable (t.instrument->ref.location, projectFolder)); });
        const bool needsSynth = std::any_of (tracks.begin(), tracks.end(), [this] (const Track& t)
        {
            if (t.instrument != nullptr && (t.instrument->ref.kind == "synth" || t.instrument->ref.drumKit >= 0 || std::abs (t.instrument->ref.gainDb) > 0.0f))
                return true;
            return std::any_of (t.clips.begin(), t.clips.end(), [this] (const TrackClip& tc)
            {
                const auto it = clips.find (tc.clipId);
                return it != clips.end() && it->second->isMidi()
                       && (! it->second->midi->controls.empty()
                           || std::any_of (it->second->midi->notes.begin(), it->second->midi->notes.end(), [] (const MidiNote& n) { return ! n.bend.empty(); }));
            });
        });
        const bool needsMidiEffects = std::any_of (tracks.begin(), tracks.end(), [] (const Track& t) { return ! (t.midiEffects == MidiEffectSettings {}); });
        const bool needsImpulses = usesImpulses (*masterChain) || std::any_of (tracks.begin(), tracks.end(), [] (const Track& t) { return usesImpulses (*t.chain); });
        std::set<int> usedFx;
        for (const auto& t : tracks)
            t.forEachClipList ([this, &usedFx] (const std::vector<TrackClip>& list)
            {
                for (const auto& tc : list)
                    if (const auto fx = clipFx.find (tc.fx); fx != clipFx.end() && fx->second->chain->size() > 0)
                        usedFx.insert (tc.fx);
            });
        const bool needsFolders = ! usedFx.empty() || ! trackGroups.empty() || std::any_of (tracks.begin(), tracks.end(), [] (const Track& t)
            { return t.isControl() || t.folder != 0 || t.vca != 0 || ! t.lanes.empty()
                     || std::any_of (t.clips.begin(), t.clips.end(), [] (const TrackClip& c) { return c.group != 0; }); });
        const bool needsConnections = std::any_of (tracks.begin(), tracks.end(), [] (const Track& t)
            { return ! (t.midiInput == MidiInputChoice {}) || ! (t.midiOutput == MidiOutputChoice {}) || std::any_of (t.sends.begin(), t.sends.end(), [] (const Send& s) { return s.output != 0; }); });
        xml->setAttribute ("version", needsConnections ? 8 : needsFolders ? 7 : tracks.size() > tracksBeforeVersion6 ? 6 : needsImpulses || needsMidiEffects ? 5 : needsPortable ? library::portable::projectVersionWithPortablePaths : needsSynth ? 3 : needsNew ? 2 : 1);

        auto writeAutomationTo = [sr] (juce::XmlElement& parent, const std::vector<AutomationLane>& lanes)
        {
            for (const auto& lane : lanes)
            {
                auto* ax = parent.createNewChildElement ("AUTOMATION");
                ax->setAttribute ("target", automationKey (lane.id.target));
                if (lane.id.item != 0)       ax->setAttribute ("item", lane.id.item);
                if (! lane.id.param.empty()) ax->setAttribute ("param", juce::String::fromUTF8 (lane.id.param.c_str()));
                if (! lane.enabled)          ax->setAttribute ("enabled", false);
                ax->setAttribute ("min", static_cast<double> (lane.min));
                ax->setAttribute ("max", static_cast<double> (lane.max));
                ax->setAttribute ("shape", automationShapeKey (lane.shape));
                juce::StringArray points;
                for (const auto& p : lane.points)
                    // posición:valor y, si el tramo hasta el siguiente no es recto, ":s" (salto) o ":c" y cuánto se dobla
                    points.add (juce::String (static_cast<double> (p.position) / sr, 6) + ":" + juce::String (p.value, 6)
                                + (p.segment == AutomationSegment::step ? juce::String (":s")
                                   : p.segment == AutomationSegment::curve ? ":c" + juce::String (p.bend, 5) : juce::String()));
                ax->setAttribute ("points", points.joinIntoString (" "));
            }
        };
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

        auto* masterXml = xml->createNewChildElement ("MASTER");
        masterXml->addChildElement (chainForProject (*masterChain, projectFolder).release());
        writeAutomationTo (*masterXml, masterAutomation);

        for (const auto& g : trackGroups)
        {
            auto* gx = xml->createNewChildElement ("GROUP");
            gx->setAttribute ("id", g.id);
            gx->setAttribute ("name", g.name);
            gx->setAttribute ("mix", g.linkMix);
            gx->setAttribute ("edit", g.linkEdit);
        }
        for (const int id : usedFx)
        {
            auto* fxXml = xml->createNewChildElement ("CLIPFX");
            fxXml->setAttribute ("id", id);
            fxXml->addChildElement (chainForProject (*clipFx.at (id)->chain, projectFolder).release());
        }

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
            if (! t.followTempo)
                tx->setAttribute ("followTempo", false);
            if (t.isMastered())
                tx->setAttribute ("mastered", true);
            if (const int height = t.controls->viewHeight.load(); height > 0)
                tx->setAttribute ("height", height);
            if (t.folder != 0) tx->setAttribute ("folder", t.folder);
            if (t.vca != 0)    tx->setAttribute ("vca", t.vca);
            if (t.group != 0)  tx->setAttribute ("group", t.group);
            if (t.controls->viewCollapsed.load()) tx->setAttribute ("collapsed", true);
            if (t.controls->viewLanes.load() && ! t.lanes.empty()) tx->setAttribute ("showLanes", true);
            tx->addChildElement (chainForProject (*t.chain, projectFolder).release());
            if (t.outputBus != 0)
                tx->setAttribute ("output", t.outputBus);
            for (const auto& send : t.sends)
            {
                auto* sx = tx->createNewChildElement ("SEND");
                sx->setAttribute ("bus", send.busId);
                if (send.output != 0)
                {
                    sx->setAttribute ("instrumentOutput", send.output);
                    continue;
                }
                sx->setAttribute ("level", static_cast<double> (send.controls->level.load()));
                sx->setAttribute ("pre", send.controls->preFader.load());
            }
            writeAutomationTo (*tx, t.automation);
            if (! (t.midiEffects == MidiEffectSettings {}))
                writeMidiEffectsTo (*tx->createNewChildElement ("MIDIFX"), t.midiEffects);
            if (! (t.midiInput == MidiInputChoice {}))
            {
                auto* mx = tx->createNewChildElement ("MIDIIN");
                writeDevice (*mx, t.midiInput.device);
                mx->setAttribute ("channel", t.midiInput.channel);
            }
            if (t.midiOutput.device.isSet())
            {
                auto* mx = tx->createNewChildElement ("MIDIOUT");
                writeDevice (*mx, t.midiOutput.device);
                mx->setAttribute ("channel", t.midiOutput.channel);
                mx->setAttribute ("instrument", t.midiOutput.instrumentToo);
            }
            if (t.instrument != nullptr)
            {
                auto* ix = tx->createNewChildElement ("INSTRUMENT");
                const auto& ref = t.instrument->ref;
                ix->setAttribute ("kind", ref.kind);
                ix->setAttribute ("location", library::portable::toPortable (ref.location, projectFolder));
                ix->setAttribute ("name", ref.name);
                ix->setAttribute ("program", ref.program);
                ix->setAttribute ("drums", t.instrument->drumChannel.load());
                if (ref.drumKit >= 0)
                    ix->setAttribute ("drumKit", ref.drumKit);
                if (std::abs (ref.gainDb) > 0.0f)
                    ix->setAttribute ("gain", static_cast<double> (ref.gainDb));
                if (auto* inst = t.instrument->host.getInstrument();
                    inst != nullptr && (inst->kind() == instruments::Instrument::Kind::plugin || ! inst->parameters().empty()))
                {
                    const auto state = inst->saveState();
                    if (state.getSize() > 0)
                        ix->setAttribute ("state", state.toBase64Encoding());
                    if (const auto id = inst->pluginClassId(); id.isNotEmpty())
                        ix->setAttribute ("class", id);
                }
                else if (t.instrument->pendingState.getSize() > 0)
                {
                    ix->setAttribute ("state", t.instrument->pendingState.toBase64Encoding());   // aún cargando: no se pierde
                }
            }

            auto writeClip = [&] (juce::XmlElement& parent, const TrackClip& tc, const char* tag)
            {
                const auto it = clips.find (tc.clipId);
                if (it == clips.end())
                    return;
                auto* cx = parent.createNewChildElement (tag);
                cx->setAttribute ("file", it->second->file.getRelativePathFrom (projectFolder).replaceCharacter ('\\', '/'));
                if (const auto& original = it->second->stretchSource; original.isAChildOf (projectFolder))
                {
                    cx->setAttribute ("source", original.getRelativePathFrom (projectFolder).replaceCharacter ('\\', '/'));
                    cx->setAttribute ("stretch", it->second->stretchRatio);
                }
                cx->setAttribute ("start", static_cast<double> (tc.start) / sr);
                cx->setAttribute ("offset", static_cast<double> (tc.offset) / sr);
                cx->setAttribute ("length", static_cast<double> (tc.length) / sr);
                if (tc.fadeIn > 0)  cx->setAttribute ("fadeIn", static_cast<double> (tc.fadeIn) / sr);
                if (tc.fadeOut > 0) cx->setAttribute ("fadeOut", static_cast<double> (tc.fadeOut) / sr);
                if (std::abs (tc.gainDb) > 1.0e-4f) cx->setAttribute ("gain", static_cast<double> (tc.gainDb));
                if (tc.group != 0) cx->setAttribute ("group", tc.group);
                if (usedFx.count (tc.fx) != 0) cx->setAttribute ("fx", tc.fx);
            };
            for (const auto& tc : t.clips)
                writeClip (*tx, tc, "CLIP");
            for (const auto& lane : t.lanes)
            {
                auto* lx = tx->createNewChildElement ("LANE");
                lx->setAttribute ("id", lane.id);
                lx->setAttribute ("name", lane.name);
                for (const auto& tc : lane.clips)
                    writeClip (*lx, tc, "CLIP");
                for (const auto& missing : lane.missing)
                    lx->addChildElement (new juce::XmlElement (*missing));
            }
            for (const auto& tc : t.frozenClips)
                writeClip (*tx, tc, "FROZEN");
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
        if (auto error = writePendingAudio(); error.isNotEmpty())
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
                // Un proyecto de antes de la v0.36 guardaba la ruta completa de cada instrumento, con el nombre de
                // usuario: también se cambia en sus copias, que viajan con la carpeta
                if (fullPathsInBackups)
                {
                    for (const auto& backup : backups.findChildFiles (juce::File::findFiles, false, "project *.xml"))
                        library::portable::convertProjectFile (backup, true);
                    fullPathsInBackups = false;
                }
            }
        }

        juce::TemporaryFile temp (file);
        if (! createXml()->writeTo (temp.getFile()) || ! temp.overwriteTargetFileWithTemporary())
            return u ("No se pudo guardar el proyecto en ") + file.getFullPathName();

        dirty = false;
        for (const auto& t : tracks)
            t.forEachClipList ([this] (const std::vector<TrackClip>& list)
            {
                for (const auto& tc : list)
                    looseAudio.erase (tc.clipId);        // ya son del proyecto guardado
            });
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
        if (auto error = writePendingAudio(); error.isNotEmpty())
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

    juce::String StudioEngine::openSnapshot (const juce::File& folder, const juce::String& projectXml)
    {
        auto xml = juce::XmlDocument::parse (projectXml);
        if (xml == nullptr || ! xml->hasTagName ("AMTPROJECT") || xml->getIntAttribute ("version", 0) > projectVersion)
            return u ("No es un proyecto de AudioMasterTool: ") + folder.getFullPathName();
        closeProject();
        projectFolder = folder;
        auto problems = restoreFromXml (*xml);
        dirty = false;
        return problems;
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
        if (auto error = writePendingAudio(); error.isNotEmpty())
            return error;
        auto xml = createXml();
        const auto folder = projectFolder;
        looseAudio.clear();             // se vuelve a abrir lo mismo: sus archivos hacen falta
        closeProject();
        projectFolder = folder;
        auto error = restoreFromXml (*xml);
        dirty = wasDirty;
        sendChangeMessage();
        return error;
    }

    void StudioEngine::readTrackSettings (Track& t, const juce::XmlElement& tx, PendingLoads& pending)
    {
        t.name = tx.getStringAttribute ("name", u ("Pista ") + juce::String (t.id)).substring (0, 60);
        t.colour = juce::Colour::fromString (tx.getStringAttribute ("colour", colourForIndex (getNumTracks()).toString()));
        t.source = sourceFromKey (tx.getStringAttribute ("source"));
        t.inputChannel = juce::jlimit (0, 63, tx.getIntAttribute ("input", 0));
        t.stereoInput = tx.getBoolAttribute ("stereo", false);
        t.followTempo = tx.getBoolAttribute ("followTempo", true);
        t.mastered = tx.getBoolAttribute ("mastered", false);
        t.controls->volume.store (juce::jlimit (0.0f, 1.5f, static_cast<float> (tx.getDoubleAttribute ("volume", 0.8))));
        t.controls->pan.store (juce::jlimit (-1.0f, 1.0f, static_cast<float> (tx.getDoubleAttribute ("pan", 0.0))));
        t.controls->mute.store (tx.getBoolAttribute ("mute", false));
        t.controls->solo.store (tx.getBoolAttribute ("solo", false));
        t.controls->monitor.store (tx.getBoolAttribute ("monitor", true));
        if (const int height = tx.getIntAttribute ("height", 0); height > 0)
            t.controls->viewHeight.store (juce::jlimit (TrackControls::minViewHeight, TrackControls::maxViewHeight, height));
        t.controls->viewCollapsed.store (tx.getBoolAttribute ("collapsed", false));
        t.controls->viewLanes.store (tx.getBoolAttribute ("showLanes", false));

        if (sampleRate.load() > 0.0)
            t.chain->prepare (sampleRate.load(), std::min (blockSize.load(), maxChunk));
        if (auto* chainXml = tx.getChildByName ("CHAIN"))
        {
            auto plugins = restoreFromProject (*t.chain, *chainXml, projectFolder);
            if (! plugins.empty())
                pending.plugins.emplace_back (t.id, std::move (plugins));
        }
        if (t.isMidi())
        {
            t.instrument = createMidiInstrument();
            if (const auto* fx = tx.getChildByName ("MIDIFX"))
                t.midiEffects = readMidiEffects (*fx);
            if (const auto* mx = tx.getChildByName ("MIDIIN"))
                t.midiInput = { readDevice (*mx), juce::jlimit (0, 16, mx->getIntAttribute ("channel", 0)) };
            if (const auto* mx = tx.getChildByName ("MIDIOUT"))
                t.midiOutput = { readDevice (*mx), juce::jlimit (1, 16, mx->getIntAttribute ("channel", 1)), mx->getBoolAttribute ("instrument", false) };
            if (auto* ix = tx.getChildByName ("INSTRUMENT"))
            {
                InstrumentRef ref;
                ref.kind = ix->getStringAttribute ("kind", "builtin");
                const auto storedLocation = ix->getStringAttribute ("location");
                ref.location = library::portable::resolve (storedLocation, projectFolder);
                if (! library::portable::isPortable (storedLocation) && library::portable::isPortable (library::portable::toPortable (storedLocation, projectFolder)))
                    fullPathsInBackups = true;
                ref.name = ix->getStringAttribute ("name");
                ref.program = ix->getIntAttribute ("program", -1);
                ref.drumKit = juce::jlimit (-1, 127, ix->getIntAttribute ("drumKit", -1));
                ref.gainDb = juce::jlimit (-24.0f, 24.0f, static_cast<float> (ix->getDoubleAttribute ("gain", 0.0)));
                applyInstrumentGain (*t.instrument, ref);
                t.instrument->drumChannel.store (ix->getBoolAttribute ("drums", false));
                juce::MemoryBlock state;
                if (ix->hasAttribute ("state"))
                    state.fromBase64Encoding (ix->getStringAttribute ("state"));
                if (ref.kind == "builtin-drums")
                {
                    t.instrument->host.setInstrument (instruments::createBuiltinDrumKit()).reset();
                    t.instrument->ref = ref;
                }
                else if (ref.kind == "synth")
                {
                    auto synth = instruments::createSynthInstrument();
                    synth->selectProgram (ref.program);
                    synth->restoreState (state);
                    t.instrument->host.setInstrument (std::move (synth)).reset();
                    t.instrument->ref = ref;
                }
                else if (ref.kind != "builtin" && ref.location.isNotEmpty())
                {
                    pending.instruments.emplace_back (t.id, ref, std::move (state));
                }
            }
        }
    }

    void StudioEngine::startLoads (PendingLoads pending)
    {
        for (auto& [trackId, plugins] : pending.plugins)
            restorePlugins (trackId, std::move (plugins));
        for (auto& [trackId, ref, state] : pending.instruments)
            loadTrackInstrument (trackId, ref, std::move (state));
    }

    juce::String StudioEngine::restoreFromXml (const juce::XmlElement& xml)
    {
        const double sr = sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0;
        clipsSampleRate = sr;
        juce::StringArray problems;

        std::vector<TempoChange> tempoChanges;
        for (auto* cx : xml.getChildWithTagNameIterator ("TEMPO"))
            tempoChanges.push_back ({ cx->getIntAttribute ("bar", 0), cx->getDoubleAttribute ("bpm", 100.0), cx->getIntAttribute ("beatsPerBar", 4) });
        tempoMap = TempoMap (xml.getDoubleAttribute ("tempo", 100.0), xml.getIntAttribute ("beatsPerBar", 4), std::move (tempoChanges));
        publishTempoMap();
        midiFollowsTempo = xml.getBoolAttribute ("midiFollowsTempo", false);     // los de antes, como estaban
        audioTempo = ! xml.hasAttribute ("audioTempo") ? AudioTempo::ask : xml.getStringAttribute ("audioTempo") == "follow" ? AudioTempo::follow : AudioTempo::stay;
        auto readAutomationFrom = [sr] (const juce::XmlElement& parent, std::vector<AutomationLane>& lanes)
        {
            for (auto* ax : parent.getChildWithTagNameIterator ("AUTOMATION"))
            {
                AutomationLane lane;
                if (! automationFromKey (ax->getStringAttribute ("target").toStdString(), lane.id.target))
                    continue;
                lane.id.item = ax->getIntAttribute ("item", 0);
                lane.id.param = ax->getStringAttribute ("param").toStdString();
                lane.enabled = ax->getBoolAttribute ("enabled", true);
                lane.min = static_cast<float> (ax->getDoubleAttribute ("min", 0.0));
                lane.max = std::max (lane.min, static_cast<float> (ax->getDoubleAttribute ("max", 1.0)));
                lane.shape = automationShapeFromKey (ax->getStringAttribute ("shape").toStdString());
                for (const auto& text : juce::StringArray::fromTokens (ax->getStringAttribute ("points"), " ", {}))
                {
                    const auto parts = juce::StringArray::fromTokens (text, ":", {});
                    if (parts.size() < 2)
                        continue;
                    AutomationPoint p { static_cast<std::int64_t> (std::llround (parts[0].getDoubleValue() * sr)), parts[1].getFloatValue() };
                    if (parts[2].startsWithChar ('s'))
                        p.segment = AutomationSegment::step;
                    else if (parts[2].startsWithChar ('c'))
                    {
                        p.segment = AutomationSegment::curve;
                        p.bend = parts[2].substring (1).getFloatValue();
                    }
                    lane.points.push_back (p);
                }
                cleanAutomation (lane);
                const bool repeated = std::any_of (lanes.begin(), lanes.end(), [&lane] (const AutomationLane& l) { return l.id == lane.id; });
                if (! lane.points.empty() && ! repeated)
                    lanes.push_back (std::move (lane));
            }
        };
        clickEnabled.store (xml.getBoolAttribute ("click", true));
        recordFloat.store (xml.getBoolAttribute ("recordFloat", true));
        clickVolume.store (juce::jlimit (0.0f, 1.0f, static_cast<float> (xml.getDoubleAttribute ("clickVolume", 0.7))));
        countInBars.store (juce::jlimit (0, 4, xml.getIntAttribute ("countIn", 1)));
        // Proyectos anteriores: balance (como sonaban)
        panLaw.store (juce::jlimit (0, 2, xml.getIntAttribute ("panLaw", static_cast<int> (PanLaw::balance))));
        masterVolume.store (juce::jlimit (0.0f, 1.5f, static_cast<float> (xml.getDoubleAttribute ("master", 1.0))));

        PendingLoads pendingLoads;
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

        trackGroups.clear();
        for (auto* gx : xml.getChildWithTagNameIterator ("GROUP"))
            if (const int id = gx->getIntAttribute ("id", 0); id > 0 && findGroup (id) == nullptr)
            {
                trackGroups.push_back ({ id, gx->getStringAttribute ("name").substring (0, 60), gx->getBoolAttribute ("mix", true), gx->getBoolAttribute ("edit", true) });
                lastGroupId = std::max (lastGroupId, id);
            }
        for (auto* fxXml : xml.getChildWithTagNameIterator ("CLIPFX"))
            if (const int id = fxXml->getIntAttribute ("id", 0); id > 0 && clipFx.count (id) == 0)
                if (const auto* chainXml = fxXml->getChildByName ("CHAIN"))
                {
                    auto fx = std::make_shared<ClipFx>();
                    if (sampleRate.load() > 0.0)
                        fx->chain->prepare (sampleRate.load(), std::min (blockSize.load(), maxChunk));
                    if (auto plugins = restoreFromProject (*fx->chain, *chainXml, projectFolder); ! plugins.empty())
                        pendingLoads.plugins.emplace_back (clipFxOwner - id, std::move (plugins));
                    clipFx[id] = std::move (fx);
                    lastClipFx = std::max (lastClipFx, id);
                }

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
            readTrackSettings (t, *tx, pendingLoads);
            t.outputBus = std::max (0, tx->getIntAttribute ("output", 0));
            t.folder = tx->getIntAttribute ("folder", 0);
            t.vca = tx->getIntAttribute ("vca", 0);
            t.group = findGroup (tx->getIntAttribute ("group", 0)) != nullptr ? tx->getIntAttribute ("group", 0) : 0;
            for (auto* sx : tx->getChildWithTagNameIterator ("SEND"))
                if (const int output = sx->getIntAttribute ("instrumentOutput", 0); output != 0)
                {
                    if (output > 0 && output <= maxInstrumentOutputs && t.isMidi()
                        && std::none_of (t.sends.begin(), t.sends.end(), [output] (const Send& s) { return s.output == output; }))
                        t.sends.push_back (makeOutputSend (sx->getIntAttribute ("bus", 0), output));
                }
                else if (std::count_if (t.sends.begin(), t.sends.end(), [] (const Send& s) { return s.output == 0; }) < maxSends)
                {
                    Send send;
                    send.busId = sx->getIntAttribute ("bus", 0);
                    send.controls->level.store (juce::jlimit (0.0f, 1.5f, static_cast<float> (sx->getDoubleAttribute ("level", 0.5))));
                    send.controls->preFader.store (sx->getBoolAttribute ("pre", false));
                    t.sends.push_back (std::move (send));
                }
            readAutomationFrom (*tx, t.automation);

            const auto readClip = [&] (const juce::XmlElement* cx, std::vector<TrackClip>& into, std::vector<std::shared_ptr<const juce::XmlElement>>& missing)
            {
                const bool frozenPart = cx->hasTagName ("FROZEN");
                if (! frozenPart && ! cx->hasTagName ("CLIP"))
                    return;
                const auto relative = cx->getStringAttribute ("file");
                const auto file = projectFolder.getChildFile (relative);

                // Solo se aceptan archivos dentro de la carpeta del proyecto.
                if (relative.isEmpty() || ! file.isAChildOf (projectFolder))
                {
                    problems.add (u ("Ruta de toma no válida ignorada: ") + relative);
                    return;
                }

                std::shared_ptr<ClipData> clip;
                const bool midiFile = file.hasFileExtension (".mid");
                if (midiFile != (t.isMidi() && ! frozenPart) || ! t.takesClips())
                {
                    problems.add (u ("Toma que no encaja con su pista ignorada: ") + relative);
                    return;
                }
                if (auto cached = loadedFiles.find (file.getFullPathName()); cached != loadedFiles.end())
                {
                    clip = cached->second;
                }
                else
                {
                    juce::String error;
                    clip = midiFile ? loadMidiClip (file, sr, error) : openClip (formats, file, sr, streamFromDisk.load(), error);
                    if (clip == nullptr)
                    {
                        // Archivo que falta (disco sin conectar, movido...): la toma sigue en el proyecto para cuando vuelva
                        if (frozenPart)
                        {
                            // Se puede volver a calcular: la pista queda sin congelar, con sus tomas y pedales
                            problems.add (u ("Falta el audio de la pista congelada «") + t.name + u ("»: queda descongelada."));
                            return;
                        }
                        problems.add (error);
                        missing.push_back (std::make_shared<const juce::XmlElement> (*cx));
                        return;
                    }
                    clip->id = nextClipId();
                    if (const auto original = projectFolder.getChildFile (cx->getStringAttribute ("source")); cx->hasAttribute ("source") && original.isAChildOf (projectFolder))
                    {
                        clip->stretchSource = original;
                        clip->stretchRatio = juce::jlimit (0.01, 100.0, cx->getDoubleAttribute ("stretch", 1.0));
                    }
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
                tc.group = std::max (0, cx->getIntAttribute ("group", 0));
                lastClipGroup = std::max (lastClipGroup, tc.group);
                if (const int fx = cx->getIntAttribute ("fx", 0); clipFx.count (fx) != 0)
                    tc.fx = fx;
                into.push_back (clampFades (tc));
            };
            for (auto* cx : tx->getChildIterator())
            {
                if (! cx->hasTagName ("LANE"))
                {
                    readClip (cx, cx->hasTagName ("FROZEN") ? t.frozenClips : t.clips, t.missingClips);
                    continue;
                }
                TakeLane lane;
                lane.id = cx->getIntAttribute ("id", 0);
                const bool repeated = std::any_of (t.lanes.begin(), t.lanes.end(), [&lane] (const TakeLane& l) { return l.id == lane.id; });
                if (lane.id <= 0 || repeated)
                    for (lane.id = 1; std::any_of (t.lanes.begin(), t.lanes.end(), [&lane] (const TakeLane& l) { return l.id == lane.id; });)
                        ++lane.id;
                lane.name = cx->getStringAttribute ("name").substring (0, 60);
                for (auto* child : cx->getChildWithTagNameIterator ("CLIP"))
                    readClip (child, lane.clips, lane.missing);
                if (! lane.clips.empty() || ! lane.missing.empty())
                    t.lanes.push_back (std::move (lane));
            }

            {
                const juce::ScopedLock sl (prepareLock);
                tracks.push_back (std::move (t));
            }
        }

        auto newIdFor = [&newTrackIds] (int oldId)
        {
            const auto it = newTrackIds.find (oldId);
            return it != newTrackIds.end() ? it->second : 0;
        };
        static_assert (fx::ChainSlot::noKeyTrack == 0);
        for (auto& t : tracks)
        {
            t.chain->remapKeyTracks (newIdFor);
            t.outputBus = newIdFor (t.outputBus);
            t.folder = newIdFor (t.folder);
            t.vca = newIdFor (t.vca);
            for (auto& send : t.sends)
                send.busId = newIdFor (send.busId);
            for (auto& lane : t.automation)
                if (lane.id.target == AutomationTarget::send)
                    lane.id.item = newIdFor (lane.id.item);
        }
        {
            const juce::ScopedLock sl (prepareLock);
            tidyFolders();
        }
        // Salidas y envíos que no van a un bus, repetidos o que cerrarían un círculo (proyecto editado a mano)
        for (int i = 0; i < getNumTracks(); ++i)
        {
            auto& t = tracks[static_cast<size_t> (i)];
            auto isValid = [&] (int busId) { const int bus = trackIndexForId (busId); return bus >= 0 && tracks[static_cast<size_t> (bus)].isBus(); };
            const auto wantedSends = std::exchange (t.sends, {});
            const int wantedOutput = std::exchange (t.outputBus, 0);
            if (isValid (wantedOutput) && ! routeWouldLoop (i, wantedOutput))
                t.outputBus = wantedOutput;
            for (const auto& send : wantedSends)
                if (isValid (send.busId) && (send.output > 0 || findSend (i, send.busId) == nullptr) && ! routeWouldLoop (i, send.busId))
                    t.sends.push_back (send);
        }
        rebuildArrangement();
        locate (static_cast<std::int64_t> (std::max (0.0, xml.getDoubleAttribute ("cursor", 0.0)) * sr));

        if (auto* master = xml.getChildByName ("MASTER"))
            if (auto* chainXml = master->getChildByName ("CHAIN"))
            {
                auto pending = restoreFromProject (*masterChain, *chainXml, projectFolder);
                if (! pending.empty())
                    pendingLoads.plugins.emplace_back (masterId, std::move (pending));
                readAutomationFrom (*master, masterAutomation);
            }
        for (int i = masterIndex; i < getNumTracks(); ++i)
            chainStructureChanged (i);          // quita las curvas de mandos que ya no existen y lo publica todo

        startLoads (std::move (pendingLoads));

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
                    if (const auto fx = clipFx.find (clipFxOwner - trackId); trackId <= clipFxOwner - 1 && fx != clipFx.end())
                        target = fx->second->chain.get();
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
                        rebuildArrangement();           // su automatización ya sabe qué mandos mueve
                    }
                    sendChangeMessage();
                });
        }
    }

    // =====================================================================================
    // Exportación
    // =====================================================================================
    juce::String StudioEngine::exportMix (const juce::File& wavFile, const std::function<bool (double)>& keepGoing,
                                          const ExportOptions& options, ExportReport* report)
    {
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : sampleRate.load();
        if (sr <= 0.0)
            return u ("No hay frecuencia de muestreo.");

        if (! pauseForRender())
            return u ("Ya hay una exportación en marcha.");

        const auto* arr = arrangement.get();
        std::int64_t end = 0;
        if (arr != nullptr)
            for (const auto& t : arr->tracks)
                for (const auto& seg : t.segments)
                    end = std::max (end, seg.start + seg.length);

        if (end <= 0)
        {
            resumeAfterRender();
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
        const LiveSources none {};
        const int chunk = arr->chunkSize();
        const int passes = options.normalize ? 2 : 1;
        const bool partial = options.range.active();
        if (partial && options.range.from >= end)
        {
            resumeAfterRender();
            return u ("En ese tramo no hay nada: la canción acaba antes.");
        }
        const auto begin = partial ? renderStart (*arr, options.range.from, preroll, chunk) : -preroll;
        const auto wanted = partial ? options.range.to - options.range.from : std::numeric_limits<std::int64_t>::max();

        // Una pasada de mezcla: entrega cada trozo (con el máster y el volumen general) a 'sink'
        auto renderPass = [&] (int pass, const std::function<bool (float*, float*, int)>& sink) -> juce::String
        {
            const juce::ScopedNoDenormals noDenormals;
            resetForRender();
            advanceForRender (begin + preroll);
            int unused = 0;
            std::int64_t silentRun = 0;
            std::int64_t skip = partial ? options.range.from + masterLatency - begin : lead;
            std::int64_t remaining = wanted;            // lo que falta por escribir de un tramo
            const auto first = begin, last = partial ? options.range.to + masterLatency : end + silenceNeeded;
            for (std::int64_t pos = begin; partial ? remaining > 0 : pos < total; pos += chunk)
            {
                const int n = partial ? chunk : static_cast<int> (std::min<std::int64_t> (chunk, total - pos));
                float* left = mixBuffer.getWritePointer (0);
                float* right = mixBuffer.getWritePointer (1);
                juce::FloatVectorOperations::clear (left, n);
                juce::FloatVectorOperations::clear (right, n);

                processChunk (arr, nullptr, nullptr, 0, 0, none, left, right, n, pos, true, true, unused);
                processMaster (arr, left, right, n, pos, true);

                const int drop = static_cast<int> (std::min<std::int64_t> (skip, n));
                skip -= drop;
                const int count = static_cast<int> (std::min<std::int64_t> (n - drop, remaining));
                remaining -= count;
                if (count > 0 && ! sink (left + drop, right + drop, count))
                    return u ("Error al escribir el archivo exportado (¿disco lleno?).");

                if (! partial && pos + n > end + masterLatency)
                {
                    const float peak = std::max (juce::FloatVectorOperations::findMaximum (left, n), -juce::FloatVectorOperations::findMinimum (left, n));
                    const float peakR = std::max (juce::FloatVectorOperations::findMaximum (right, n), -juce::FloatVectorOperations::findMinimum (right, n));
                    silentRun = std::max (peak, peakR) < silenceLevel ? silentRun + n : 0;
                    if (silentRun >= silenceNeeded)
                        break;
                }

                const double done = (static_cast<double> (pass) + std::min (1.0, static_cast<double> (std::max<std::int64_t> (0, pos + n - first)) / static_cast<double> (std::max<std::int64_t> (1, last - first)))) / passes;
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
                    mixL.reserve (static_cast<size_t> (partial ? wanted : end + silenceNeeded));
                    mixR.reserve (static_cast<size_t> (partial ? wanted : end + silenceNeeded));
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
        if (const auto unread = resumeAfterRender(); error.isEmpty())
            error = unread;

        if (error.isNotEmpty())
            wavFile.deleteFile();
        else if (report != nullptr)
            *report = info;
        return error;
    }

    juce::String StudioEngine::exportStems (const juce::File& folder, const std::function<bool (double)>& keepGoing,
                                            bool throughMaster, juce::Array<juce::File>* files, const std::vector<StemGroup>& groups,
                                            const RenderRange& range)
    {
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : sampleRate.load();
        if (sr <= 0.0)
            return u ("No hay frecuencia de muestreo.");
        if (! folder.isDirectory() && ! folder.createDirectory())
            return u ("No se puede crear la carpeta ") + folder.getFullPathName();
        if (! pauseForRender())
            return u ("Ya hay una exportación en marcha.");
        const auto* arr = arrangement.get();
        const int chunk = arr != nullptr ? arr->chunkSize() : maxChunk;

        // Hasta dónde llegan las tomas de cada pista y, en un bus, las de lo que le llega
        std::array<std::int64_t, maxTracks> ends {};
        if (arr != nullptr)
        {
            const auto order = processOrder (*arr, -1);
            for (int k = 0; k < order.count; ++k)
            {
                const auto i = static_cast<size_t> (order.index[static_cast<size_t> (k)]);
                const auto& t = arr->tracks[i];
                for (const auto& seg : t.segments)
                    ends[i] = std::max (ends[i], seg.start + seg.length);
                if (t.isSilenced())
                    ends[i] = 0;
                if (t.output >= 0)
                    ends[static_cast<size_t> (t.output)] = std::max (ends[static_cast<size_t> (t.output)], ends[i]);
                for (const auto& send : t.sends)
                    ends[static_cast<size_t> (send.bus)] = std::max (ends[static_cast<size_t> (send.bus)], ends[i]);
            }
        }

        // Un archivo por cada salida al máster: lo que va por un bus sale en el del bus (con las demás de su
        // grupo). Así la suma de los archivos es la mezcla.
        std::int64_t end = 0;
        std::vector<int> stems;                     // pista o bus; con grupos, el número de grupo
        std::vector<OfflineScope> scopes;           // uno por grupo
        juce::String error;
        if (arr != nullptr && ! groups.empty())
        {
            for (size_t g = 0; g < groups.size() && error.isEmpty(); ++g)
            {
                TrackSet group;
                std::int64_t groupEnd = 0;
                for (const int index : groups[g].tracks)
                    if (juce::isPositiveAndBelow (index, static_cast<int> (std::min (arr->tracks.size(), static_cast<size_t> (maxTracks)))))
                    {
                        // Una carpeta o un VCA son las pistas en las que mandan
                        const auto* control = arr->tracks[static_cast<size_t> (index)].isControl() ? arr->tracks[static_cast<size_t> (index)].controls : nullptr;
                        for (size_t i = 0; i < std::min (arr->tracks.size(), static_cast<size_t> (maxTracks)); ++i)
                            if (const auto& t = arr->tracks[i]; control == nullptr ? static_cast<int> (i) == index
                                                              : std::find (t.masters.begin(), t.masters.end(), control) != t.masters.end())
                            {
                                group.add (i);
                                groupEnd = std::max (groupEnd, ends[i]);
                            }
                    }
                if (group.empty() || groupEnd <= 0)
                    error = u ("No suena nada en «") + groups[g].name + u ("»: sus pistas no tienen tomas o están en silencio.");
                stems.push_back (static_cast<int> (g));
                scopes.push_back (scopeFor (*arr, group));
                end = std::max (end, groupEnd);
            }
            // Todos duran lo que la canción, para que encajen con los que se exporten otro día
            for (const auto e : ends)
                end = std::max (end, e);
        }
        else if (arr != nullptr)
            for (size_t i = 0; i < arr->tracks.size(); ++i)
                if (ends[i] > 0 && arr->tracks[i].output < 0)
                {
                    stems.push_back (static_cast<int> (i));
                    end = std::max (end, ends[i]);
                }

        if (stems.empty() && error.isEmpty())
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
                if (! groups.empty())
                    trackName = groups[static_cast<size_t> (index)].name;
                else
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

        const auto maxTail = static_cast<std::int64_t> (sr * 20.0);
        const auto silenceNeeded = static_cast<std::int64_t> (sr * 0.5);
        constexpr float silenceLevel = 3.1623e-5f;     // -90 dBFS
        const LiveSources none {};
        // Igual que en la mezcla: los retardos de los pedales no mueven nada ni se comen el principio
        const auto preroll = longestTrackLatency (arr);
        const auto masterLatency = throughMaster ? static_cast<std::int64_t> (masterChain->latencySamples()) : 0;
        const auto total = end + masterLatency + maxTail;
        const bool partial = range.active();
        if (partial && range.from >= end && error.isEmpty())
            error = u ("En ese tramo no hay nada: la canción acaba antes.");
        const auto begin = partial && arr != nullptr ? renderStart (*arr, range.from, preroll, chunk) : -preroll;

        // Sin el máster ni grupos basta una pasada: se aparta lo que cada una manda a la mezcla. Con el máster,
        // cada una en la suya (así sus pedales no mezclan el estado de varias); con grupos, también.
        const bool together = groups.empty() && ! throughMaster;
        juce::AudioBuffer<float> split;
        if (together && error.isEmpty())
            split.setSize (std::max (2, 2 * static_cast<int> (arr->tracks.size())), maxChunk);
        const size_t passes = together ? std::min<size_t> (1, outputs.size()) : outputs.size();
        for (size_t k = 0; k < passes && error.isEmpty(); ++k)
        {
            const juce::ScopedNoDenormals noDenormals;
            resetForRender();
            advanceForRender (begin + preroll);
            OfflineScope scope = groups.empty() ? OfflineScope {} : scopes[k];
            if (together)
            {
                scope.ignoreSolo = true;
                scope.split = &split;
            }
            int unused = 0;
            std::int64_t silentRun = 0;
            std::int64_t skip = partial ? range.from + masterLatency - begin : preroll + masterLatency;
            std::int64_t remaining = partial ? range.to - range.from : std::numeric_limits<std::int64_t>::max();
            const auto last = partial ? range.to + masterLatency : end + silenceNeeded;
            for (std::int64_t pos = begin; partial ? remaining > 0 : pos < total; pos += chunk)
            {
                const int n = partial ? chunk : static_cast<int> (std::min<std::int64_t> (chunk, total - pos));
                float* left = mixBuffer.getWritePointer (0);
                float* right = mixBuffer.getWritePointer (1);
                juce::FloatVectorOperations::clear (left, n);
                juce::FloatVectorOperations::clear (right, n);
                if (together)
                    split.clear();
                processChunk (arr, nullptr, nullptr, 0, 0, none, left, right, n, pos, true, true, unused,
                              groups.empty() && ! together ? stems[k] : -1, false, &scope);
                if (throughMaster)
                    processMaster (arr, left, right, n, pos, true);
                const int drop = static_cast<int> (std::min<std::int64_t> (skip, n));
                skip -= drop;
                const int count = static_cast<int> (std::min<std::int64_t> (n - drop, remaining));
                remaining -= count;

                float peak = 0.0f;
                for (size_t o = together ? 0 : k; o < (together ? outputs.size() : k + 1) && error.isEmpty(); ++o)
                {
                    const auto& source = together ? split : mixBuffer;
                    const int channel = together ? 2 * stems[o] : 0;
                    const float* data[2] = { source.getReadPointer (channel) + drop, source.getReadPointer (channel + 1) + drop };
                    if (count > 0 && ! outputs[o].writer->writeFromFloatArrays (data, 2, count))
                        error = u ("Error al escribir el archivo exportado (¿disco lleno?).");
                    outputs[o].written += count;
                    for (int c = channel; c < channel + 2; ++c)
                    {
                        const auto extremes = source.findMinMax (c, 0, n);
                        peak = std::max ({ peak, std::abs (extremes.getStart()), std::abs (extremes.getEnd()) });
                    }
                }
                if (error.isNotEmpty())
                    break;

                // Tras la última toma, la cola (reverb, delay) hasta que se queda en silencio
                if (! partial && pos + n > end + masterLatency)
                {
                    silentRun = peak < silenceLevel ? silentRun + n : 0;
                    if (silentRun >= silenceNeeded)
                        break;
                }

                const double done = (static_cast<double> (k) + std::min (1.0, static_cast<double> (std::max<std::int64_t> (0, pos + n - begin)) / static_cast<double> (std::max<std::int64_t> (1, last - begin))))
                                  / static_cast<double> (passes);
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
        if (const auto unread = resumeAfterRender(); error.isEmpty())
            error = unread;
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
        return error;
    }

    juce::String StudioEngine::renderTracks (const RenderRange& range, const TrackSink& sink, const std::function<bool (double)>& keepGoing)
    {
        if ((clipsSampleRate > 0.0 ? clipsSampleRate : sampleRate.load()) <= 0.0)
            return u ("No hay frecuencia de muestreo.");
        if (! pauseForRender())
            return u ("Ya hay una exportación en marcha.");
        const auto* arr = arrangement.get();
        std::int64_t end = 0;
        if (arr != nullptr)
            for (const auto& t : arr->tracks)
                for (const auto& seg : t.segments)
                    end = std::max (end, seg.start + seg.length);
        const auto from = range.active() ? range.from : 0;
        end = range.active() ? std::min (end, range.to) : end;
        juce::String error;
        if (end <= from)
            error = u ("No hay nada que medir en ese tramo.");
        if (error.isEmpty())
        {
            const juce::ScopedNoDenormals noDenormals;
            const int chunk = arr->chunkSize();
            const auto preroll = longestTrackLatency (arr);
            const auto begin = renderStart (*arr, from, preroll, chunk);
            juce::AudioBuffer<float> split (std::max (2, 2 * static_cast<int> (arr->tracks.size())), maxChunk);
            resetForRender();
            advanceForRender (begin + preroll);
            OfflineScope scope;
            scope.split = &split;
            scope.splitAll = true;
            const LiveSources none {};
            int unused = 0;
            for (auto pos = begin; pos < end && error.isEmpty(); pos += chunk)
            {
                split.clear();
                mixBuffer.clear();
                processChunk (arr, nullptr, nullptr, 0, 0, none, mixBuffer.getWritePointer (0), mixBuffer.getWritePointer (1), chunk, pos, true, true, unused, -1, false, &scope);
                const int skip = static_cast<int> (std::clamp<std::int64_t> (from - pos, 0, chunk));
                const int count = static_cast<int> (std::min<std::int64_t> (chunk, end - pos)) - skip;
                for (int t = 0; count > 0 && t < static_cast<int> (arr->tracks.size()) && error.isEmpty(); ++t)
                    if (! sink (t, split.getReadPointer (2 * t) + skip, split.getReadPointer (2 * t + 1) + skip, count))
                        error = u ("Exportación cancelada.");
                if (keepGoing && ! keepGoing (static_cast<double> (std::min (end, pos + chunk) - begin) / static_cast<double> (end - begin)))
                    error = u ("Exportación cancelada.");
            }
        }
        if (const auto unread = resumeAfterRender(); error.isEmpty())
            error = unread;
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
        juce::MemoryBlock pending (state);
        target->pendingState.swapWith (pending);   // asignar un bloque vacío a otro vacío es memcpy (nullptr...) en JUCE
        target->missing = false;
        if (! instrumentLoader)
        {
            target->missing = true;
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
                    mi->missing = true;
                    if (error.isNotEmpty())     // vacío: falta y ya lo cuenta quien carga (getMissingInstruments)
                        warnings.add (u ("No se pudo cargar el instrumento «") + ref.name + juce::String::fromUTF8 (amt::i18n::tr ("»: ")) + error + u (". Suena el incluido."));
                    sendChangeMessage();
                    return;
                }
                if (ref.program >= 0)
                    instrument->selectProgram (ref.program);
                if (ref.drumKit >= 0)
                    instrument->selectDrumKit (ref.drumKit);
                if (state.getSize() > 0)
                    instrument->restoreState (state);
                mi->pendingState.reset();
                mi->host.setInstrument (std::move (instrument)).reset();
                mi->host.panic();
                sendChangeMessage();
            });
    }

    void StudioEngine::parkOldInstruments()
    {
        const auto live = [this] (const std::shared_ptr<MidiInstrument>& mi)
        { return std::any_of (tracks.begin(), tracks.end(), [&mi] (const Track& t) { return t.instrument == mi; }); };
        std::vector<std::shared_ptr<MidiInstrument>> kept;
        const auto visit = [&] (const Snapshot& s)
        {
            for (const auto& t : s.tracks)
            {
                const auto& mi = t.instrument;
                if (mi == nullptr || mi->parked || live (mi) || std::find (kept.begin(), kept.end(), mi) != kept.end())
                    continue;
                // Los incluidos no ocupan apenas y no se cargan de ningún archivo
                if (mi->ref.kind == "synth" || mi->ref.kind.startsWith ("builtin") || mi->ref.location.isEmpty() || mi->missing || mi->pendingState.getSize() > 0)
                    continue;
                if (kept.size() < maxSpareInstruments)
                {
                    kept.push_back (mi);
                    continue;
                }
                if (auto* instrument = mi->host.getInstrument())
                    mi->pendingState = instrument->saveState();
                mi->host.setInstrument (nullptr).reset();
                mi->parked = true;
            }
        };
        // De lo más reciente a lo más antiguo: lo que antes se va a deshacer se queda cargado
        for (size_t i = 0; i < std::max (undoStack.size(), redoStack.size()); ++i)
        {
            if (i < undoStack.size())
                visit (undoStack[undoStack.size() - 1 - i]);
            if (i < redoStack.size())
                visit (redoStack[redoStack.size() - 1 - i]);
        }
    }

    std::vector<StudioEngine::MissingInstrument> StudioEngine::getMissingInstruments() const
    {
        std::vector<MissingInstrument> result;
        for (const auto& t : tracks)
            if (t.instrument != nullptr && t.instrument->missing)
                result.push_back ({ t.id, t.name, t.instrument->ref });
        return result;
    }

    void StudioEngine::retryInstrument (int trackId)
    {
        const int index = trackIndexForId (trackId);
        if (index < 0 || structureLocked())
            return;
        const auto& instrument = tracks[static_cast<size_t> (index)].instrument;
        if (instrument == nullptr || ! instrument->missing)
            return;
        auto ref = instrument->ref;
        ref.location = library::portable::resolve (ref.location, projectFolder);
        loadTrackInstrument (trackId, ref, instrument->pendingState);
    }

    void StudioEngine::setTrackInstrument (int index, std::unique_ptr<instruments::Instrument> instrument, const InstrumentRef& ref, bool drumChannel)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || tracks[static_cast<size_t> (index)].instrument == nullptr)
            return;
        // Ponérselo a una pista recién creada (o recién pasada a MIDI) es parte del mismo paso
        const int id = tracks[static_cast<size_t> (index)].id;
        const bool sameStep = ! undoStack.empty() && tracks[static_cast<size_t> (index)].instrument->ref.kind == "builtin"
                              && std::none_of (undoStack.back().tracks.begin(), undoStack.back().tracks.end(), [id] (const Track& t) { return t.id == id && t.instrument != nullptr; });
        if (! structureLocked() && ! sameStep)
            pushUndo (u ("Cambiar el instrumento"));
        swapInstrument (index, std::move (instrument), ref, drumChannel);
    }

    void StudioEngine::swapInstrument (int index, std::unique_ptr<instruments::Instrument> instrument, const InstrumentRef& ref, bool drumChannel)
    {
        auto& t = tracks[static_cast<size_t> (index)];
        if (t.instrument == nullptr)
            return;
        if (instrument == nullptr && ref.kind == "synth")
        {
            instrument = instruments::createSynthInstrument();
            instrument->selectProgram (std::max (0, ref.program));
        }
        if (instrument == nullptr)
            instrument = ref.kind == "builtin-drums" ? instruments::createBuiltinDrumKit() : instruments::createBuiltinInstrument();
        const bool fresh = ! structureLocked();       // grabando o exportando se cambia en el sitio: el audio tiene el de ahora
        if (fresh)
        {
            t.instrument->host.panic();
            auto next = createMidiInstrument();
            const juce::ScopedLock sl (prepareLock);
            t.instrument = std::move (next);
        }
        t.instrument->host.setInstrument (std::move (instrument)).reset();
        t.instrument->host.panic();
        t.instrument->ref = ref;
        t.instrument->pendingState.reset();
        t.instrument->missing = false;
        t.instrument->drumChannel.store (drumChannel);
        applyInstrumentGain (*t.instrument, ref);
        if (fresh)
        {
            rebuildArrangement();
            parkOldInstruments();
        }
        chainStructureChanged (index);          // las curvas de mandos que el nuevo no tiene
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
        if (! structureLocked() && mi.drumChannel.load() != drumChannel)
            pushUndo (u ("Cambiar el instrumento"));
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
        if (! structureLocked() && t.instrument->ref.program != program)
            pushUndo (u ("Cambiar el sonido"));
        t.instrument->host.getInstrument()->selectProgram (program);
        t.instrument->ref.program = program;
        t.instrument->host.panic();
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::setTrackDrumKit (int index, int program)
    {
        auto* instrument = getTrackInstrument (index);
        if (instrument == nullptr || program < 0)
            return;
        auto& target = *tracks[static_cast<size_t> (index)].instrument;
        const bool undoable = ! structureLocked() && target.ref.drumKit != program;
        if (undoable)
            pushUndo (u ("Cambiar el sonido"));
        if (! instrument->selectDrumKit (program))
        {
            if (undoable)
            {
                undoStack.pop_back();
                --undoPushes;
            }
            return;
        }
        target.ref.drumKit = program;
        target.host.panic();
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
                t.forEachClipList ([&] (const std::vector<TrackClip>& list)
                {
                    for (const auto& tc : list)
                        if (tc.clipId == *it)
                        {
                            used = true;
                            drums = drums || (t.instrument != nullptr && t.instrument->drumChannel.load());
                        }
                });
            if (! used)
            {
                ++it;
                continue;
            }
            auto error = writeMidiClip (clip->second->file, *clip->second->midi, tempoMap.withoutChanges(), 0.0, drums ? 9 : 0);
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
            || ! tracks[static_cast<size_t> (trackIndex)].isMidi() || tracks[static_cast<size_t> (trackIndex)].isFrozen() || length <= 0)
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

    juce::String StudioEngine::captureMidi (int& trackIndex)
    {
        if (! hasProject())
            return u ("Primero crea o abre un proyecto.");
        if (structureLocked())
            return u ("Espera a que termine de grabar o de exportar.");
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : (sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0);
        const auto phrases = midi::lastPerformance (midiCapture.pending(), static_cast<std::int64_t> (capturePauseSeconds * sr), loopEnd.load());
        if (phrases.empty())
            return u ("No hay nada que capturar: toca algo en el teclado MIDI y vuelve a pulsar.");

        const bool useTrack = juce::isPositiveAndBelow (trackIndex, getNumTracks()) && tracks[static_cast<size_t> (trackIndex)].isMidi()
                              && ! tracks[static_cast<size_t> (trackIndex)].isFrozen();
        if (useTrack)
            pushUndo (u ("Capturar lo tocado"));
        else
        {
            if (getNumTracks() >= maxTracks)
                return u ("El proyecto ya tiene el máximo de pistas.");
            trackIndex = addTrack (u ("MIDI") + " " + juce::String (getNumTracks() + 1), TrackSource::midi, 0, false);
            if (trackIndex < 0)
                return u ("No se pudo crear la pista.");
            undoStack.back().description = u ("Capturar lo tocado");      // pista y tomas, un solo paso
        }
        if (clipsSampleRate <= 0.0)
            clipsSampleRate = sr;

        // Quien toca con la canción reacciona a lo que oye: como al grabar, se resta la latencia de salida
        const auto latency = static_cast<std::int64_t> (outputLatency.load() + midiInputDelay.load());
        for (const auto& phrase : phrases)
        {
            std::int64_t start = std::max<std::int64_t> (0, position.load()), end = 0, shift = 0;
            if (phrase.onSong)
            {
                // La toma ocupa compases enteros: empieza en el de la primera nota y acaba en el de lo último
                shift = latency;
                const auto firstNote = std::find_if (phrase.messages.begin(), phrase.messages.end(), [] (const auto& m) { return (m.status & 0xf0) == 0x90 && m.data2 > 0; });
                const auto first = std::max<std::int64_t> (0, firstNote->position - shift);
                const double firstBar = std::floor (tempoMap.fractionalBar (tempoMap.beatAt (first, sr)) + 1.0e-6);
                start = std::max<std::int64_t> (0, tempoMap.sampleAtBeat (tempoMap.beatOfFractionalBar (firstBar), sr));
                const double lastBar = std::ceil (tempoMap.fractionalBar (tempoMap.beatAt (std::max (phrase.end - shift, first + 1), sr)) - 1.0e-6);
                end = tempoMap.sampleAtBeat (tempoMap.beatOfFractionalBar (std::max (lastBar, firstBar + 1.0)), sr);
            }
            else
                end = start + std::max<std::int64_t> (phrase.end, minClipLength);

            const auto origin = phrase.onSong ? start + shift : 0;
            std::vector<TimedMidiMessage> messages;
            messages.reserve (phrase.messages.size());
            for (const auto& m : phrase.messages)
                messages.push_back ({ std::max (0.0, static_cast<double> (m.position - origin) / sr), m.status, m.data1, m.data2 });
            auto seq = sequenceFromMessages (messages, static_cast<double> (phrase.end - origin) / sr);
            if (seq.notes.empty())
                continue;
            seq.length = std::max (seq.length, static_cast<double> (end - start) / sr);
            auto clip = makeMidiClip (std::move (seq), sr);
            auto& track = tracks[static_cast<size_t> (trackIndex)];
            clip->id = nextClipId();
            clip->file = uniqueMidiFile (track.name);
            clips[clip->id] = clip;
            pendingMidi.insert (clip->id);
            TrackClip tc;
            tc.clipId = clip->id;
            tc.start = start;
            tc.length = clip->length();
            track.clips.push_back (tc);
        }
        midiCapture.discard();
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return {};
    }

    juce::String StudioEngine::importMidi (int trackIndex, const juce::File& file, std::int64_t pos)
    {
        if (! hasProject())
            return u ("Primero crea o abre un proyecto.");
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("Elige una pista.");
        if (structureLocked())
            return u ("No se puede importar mientras se graba o se exporta.");
        if (const auto locked = clipsLocked (trackIndex); locked.isNotEmpty())
            return locked;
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

    bool StudioEngine::wantsSystemAudio() const
    {
        return std::any_of (tracks.begin(), tracks.end(), [] (const Track& t) { return t.source == TrackSource::system && ! t.isFrozen() && t.controls->armed.load(); });
    }

    bool StudioEngine::growsMidi (const TrackClip& current, const TrackClip& edited) const
    {
        const auto data = clips.find (current.clipId);
        return data != clips.end() && data->second->isMidi() && edited.offset + edited.length > data->second->length();
    }

    TrackClip StudioEngine::grownMidi (const TrackClip& current, const TrackClip& edited, const juce::String& trackName)
    {
        // Solo esta colocación: las demás de la misma toma siguen con la de antes
        const auto& data = *clips.at (current.clipId);
        auto sequence = *data.midi;
        sequence.length = std::min (maxSequenceSeconds, static_cast<double> (edited.offset + edited.length) / data.sampleRate);
        auto clip = makeMidiClip (std::move (sequence), data.sampleRate);
        clip->id = nextClipId();
        clip->file = uniqueMidiFile (trackName);
        clips[clip->id] = clip;
        pendingMidi.insert (clip->id);
        auto placed = current;
        placed.clipId = clip->id;
        return fittedEdit (placed, edited);
    }

    juce::String StudioEngine::replaceClipMidi (int trackIndex, int clipId, const MidiSequence& sequence,
                                                const juce::String& undoDescription, int* newClipId, std::optional<juce::Range<double>> show, int onlyUid)
    {
        if (! hasProject() || ! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("No hay ninguna pista.");
        if (structureLocked())
            return u ("No se puede cambiar mientras se graba o se exporta.");
        if (const auto locked = clipsLocked (trackIndex); locked.isNotEmpty())
            return locked;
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
            if (tc.clipId == clipId && (onlyUid == 0 || tc.uid == onlyUid))
            {
                tc.clipId = clip->id;
                if (tc.offset + tc.length >= oldLength)
                    tc.length = newLength - tc.offset;      // llegaba hasta el final: sigue llegando
                if (show)
                {
                    // Recortada, y lo nuevo cae fuera: se abre hasta ahí, por el lado que sea
                    const double sr = clip->sampleRate;
                    const auto from = static_cast<std::int64_t> (std::floor (show->getStart() * sr)), to = static_cast<std::int64_t> (std::ceil (show->getEnd() * sr - 1.0e-6));
                    const auto left = std::clamp<std::int64_t> (tc.offset - from, 0, std::min (tc.offset, tc.start));
                    tc.offset -= left;
                    tc.start -= left;
                    tc.length = std::max (tc.length + left, to - tc.offset);
                }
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
        return writeMidiClip (file, soundingMidi (*data->second, placed), tempoMap, static_cast<double> (placed.start) / data->second->sampleRate,
                              isDrumTrack (trackIndex) ? 9 : 0);
    }

    MidiSequence StudioEngine::soundingMidi (const ClipData& data, const TrackClip& placed)
    {
        MidiSequence out;
        if (! data.isMidi())
            return out;
        const double sr = data.sampleRate;
        const double from = static_cast<double> (placed.offset) / sr, to = static_cast<double> (placed.offset + placed.length) / sr;
        out.length = to - from;
        for (const auto& n : data.midi->notes)
            if (n.start >= from && n.start < to)
                out.notes.push_back ({ n.start - from, std::min (n.length, to - n.start), n.pitch, n.velocity, n.bend });
        std::map<int, ControlPoint> before;                 // con qué valor se entra en el tramo
        for (auto c : data.midi->controls)
        {
            c.seconds -= from;
            if (c.seconds < 0.0)
                before[c.number] = c;
            else if (c.seconds < to - from)
                out.controls.push_back (c);
        }
        for (auto& [number, c] : before)
        {
            const auto next = std::find_if (out.controls.begin(), out.controls.end(), [n = number] (const ControlPoint& p) { return p.number == n; });
            if (c.ramp && next != out.controls.end())
                c.value += (next->value - c.value) * -c.seconds / (next->seconds - c.seconds);
            c.seconds = 0.0;
            out.controls.insert (out.controls.begin(), c);
        }
        out.normalise();
        return out;
    }

    juce::String StudioEngine::writeMidiEffects (int trackIndex)
    {
        if (! hasProject() || ! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("No hay ninguna pista.");
        if (structureLocked())
            return u ("No se puede cambiar mientras se graba o se exporta.");
        if (const auto locked = clipsLocked (trackIndex); locked.isNotEmpty())
            return locked;
        auto& t = tracks[static_cast<size_t> (trackIndex)];
        if (! t.isMidi() || ! t.midiEffects.active())
            return u ("Esta pista no tiene efectos MIDI encendidos.");

        // Cada colocación, por su cuenta: el arpegio depende de en qué parte del compás cae
        auto placedClips = t.clips;
        std::vector<std::shared_ptr<ClipData>> made;
        for (auto& tc : placedClips)
        {
            const auto it = clips.find (tc.clipId);
            if (it == clips.end() || ! it->second->isMidi())
                continue;
            const auto& data = *it->second;
            auto seq = renderMidiEffects (soundingMidi (data, tc), t.midiEffects, tempoMap, static_cast<double> (tc.start) / data.sampleRate);
            if (seq.notes.size() > maxNotes)
                return u ("Demasiadas notas en una toma.");
            seq.length = static_cast<double> (tc.length) / data.sampleRate;
            auto clip = makeMidiClip (std::move (seq), data.sampleRate);
            clip->id = nextClipId();
            clip->file = uniqueMidiFile (t.name);
            clips[clip->id] = clip;
            made.push_back (clip);
            tc.clipId = clip->id;
            tc.offset = 0;
            tc.length = std::clamp<std::int64_t> (tc.length, 1, std::max<std::int64_t> (1, clip->length()));
        }
        if (made.empty())
            return u ("La pista no tiene notas que escribir.");
        for (const auto& clip : made)
            pendingMidi.insert (clip->id);
        pushUndo (u ("Escribir los efectos MIDI en las notas"));
        t.clips = std::move (placedClips);
        t.midiEffects.scaleOn = t.midiEffects.chordOn = t.midiEffects.arpOn = false;
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return {};
    }
}
