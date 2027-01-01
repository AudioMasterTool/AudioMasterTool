// La mesa del estudio: buses y envíos, automatización, tempo, congelar pistas y deshacer.
// (El transporte, las tomas, el proyecto y la exportación están en StudioEngine.cpp.)
#include "studio/StudioEngine.h"

#include "studio/ClipStretch.h"

#include "i18n/I18n.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace amt::studio
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        /** Cambios seguidos del mismo mando con menos de esto entre medias son un solo paso de deshacer. */
        constexpr juce::uint32 sameGestureMs = 1000;

        /** Mandos de un pedal (o solo 'onlyParam'). */
        void appendPedalInfo (std::vector<StudioEngine::AutomationInfo>& list, const fx::ChainSlot& slot, int position, const std::string* onlyParam)
        {
            const auto prefix = juce::String (position + 1) + ". " + slot.getName() + juce::String::fromUTF8 (" · ");
            for (const auto& p : slot.getAutomatableParams())
            {
                if (onlyParam != nullptr && p.id != *onlyParam)
                    continue;
                StudioEngine::AutomationInfo info;
                info.id = { AutomationTarget::pedal, slot.getUid(), p.id };
                info.name = prefix + (slot.isPlugin() ? p.name : juce::String::fromUTF8 (amt::i18n::trc ("efecto", p.name.toRawUTF8())));
                info.min = p.min;
                info.max = p.max;
                info.unit = p.unit;
                info.fixed = p.fixed;
                for (const auto& c : p.choices)
                    info.choices.add (u (c.toRawUTF8()));
                info.shape = p.stepped ? AutomationShape::stepped
                           : (p.unit == "Hz" || p.unit == "ms") && p.min > 0.0f ? AutomationShape::logarithmic
                                                                                : AutomationShape::linear;
                list.push_back (std::move (info));
            }
        }

        /** Punto que se guarda si el mando llevaba quieto más de esto (para que la curva no se incline sola). */
        constexpr double holdSeconds = 0.03;
    }

    // =====================================================================================
    // Encaminamiento (hilo de audio)
    // =====================================================================================
    StudioEngine::PathDelays StudioEngine::pathDelays (const Arrangement& arr, const ProcessOrder& order) noexcept
    {
        PathDelays down {};
        if (! arr.hasBuses)
            return down;
        // De abajo arriba: un bus se calcula antes que lo que le llega
        for (int k = order.count; --k >= 0;)
        {
            const auto i = static_cast<size_t> (order.index[static_cast<size_t> (k)]);
            const auto& t = arr.tracks[i];
            auto through = [&] (int bus) { return arr.tracks[static_cast<size_t> (bus)].latency() + down[static_cast<size_t> (bus)]; };
            int longest = t.output >= 0 ? through (t.output) : 0;
            for (const auto& send : t.sends)
                longest = std::max (longest, through (send.bus));
            down[i] = std::min (longest, maxPathDelay);
        }
        return down;
    }

    std::int64_t StudioEngine::longestTrackLatency (const Arrangement* arr) noexcept
    {
        int longest = 0;
        if (arr != nullptr)
        {
            const auto down = pathDelays (*arr, processOrder (*arr, -1));
            for (size_t i = 0; i < std::min (arr->tracks.size(), down.size()); ++i)
                longest = std::max (longest, arr->tracks[i].latency() + down[i]);
        }
        return longest;
    }

    StudioEngine::SoloFlow StudioEngine::soloFlow (const Arrangement& arr, const ProcessOrder& order, const TrackSet& soloed) noexcept
    {
        SoloFlow flow;
        for (int k = 0; k < order.count; ++k)
        {
            const auto i = static_cast<size_t> (order.index[static_cast<size_t> (k)]);
            const auto& t = arr.tracks[i];
            if (soloed.has (i))
                flow.fromAbove.add (i);
            if (! flow.fromAbove.has (i))
                continue;
            if (t.output >= 0)
                flow.fromAbove.add (static_cast<size_t> (t.output));
            for (const auto& send : t.sends)
                flow.fromAbove.add (static_cast<size_t> (send.bus));
        }
        for (int k = order.count; --k >= 0;)
        {
            const auto i = static_cast<size_t> (order.index[static_cast<size_t> (k)]);
            const auto& t = arr.tracks[i];
            bool below = soloed.has (i) || (t.output >= 0 && flow.below.has (static_cast<size_t> (t.output)));
            for (const auto& send : t.sends)
                below = below || (t.isBus() && flow.below.has (static_cast<size_t> (send.bus)));
            if (below && t.isBus())
                flow.below.add (i);
        }
        return flow;
    }

    void StudioEngine::applyAutomation (const RtTrack& t, std::int64_t pos, int n) noexcept
    {
        bool pedals = false;
        for (const auto& lane : t.lanes)
        {
            if (lane.touched->load())
                continue;                       // el usuario lo está moviendo
            // El volumen llega al final del trozo con el valor de su final (con rampa): sigue la recta sin escalones
            const auto end = pos + n;
            switch (lane.target)
            {
                case AutomationTarget::volume: t.controls->volume.store (automationValueAt (lane.points, lane.shape, end)); break;
                case AutomationTarget::pan:    t.controls->pan.store (automationValueAt (lane.points, lane.shape, end)); break;
                case AutomationTarget::mute:   t.controls->mute.store (automationValueAt (lane.points, lane.shape, end) >= 0.5f); break;
                case AutomationTarget::send:   lane.level->store (automationValueAt (lane.points, lane.shape, end)); break;
                case AutomationTarget::pedal:  pedals = true; break;
                case AutomationTarget::instrument:
                    if (t.midi != nullptr)
                        t.midi->host.setParameter (lane.param, automationValueAt (lane.points, lane.shape, pos + t.latency()));
                    break;
            }
        }
        if (pedals)
            t.chain->forEachSlot ([&] (fx::ChainSlot& slot, int remaining)
            {
                for (const auto& lane : t.lanes)
                    if (lane.target == AutomationTarget::pedal && lane.item == slot.getUid() && ! lane.touched->load())
                        slot.setAutomatable (lane.param, automationValueAt (lane.points, lane.shape, pos + remaining));
            });
    }

    void StudioEngine::processMaster (const Arrangement* arr, float* left, float* right, int n, std::int64_t pos, bool isPlaying) noexcept
    {
        if (arr != nullptr && ! arr->masterLanes.empty())
        {
            const auto out = pos - masterChain->latencySamples();      // lo que sale ahora de los pedales del máster
            for (const auto& lane : arr->masterLanes)
                if (lane.target == AutomationTarget::volume && ! lane.touched->load())
                    masterVolume.store (automationValueAt (lane.points, lane.shape, isPlaying ? out + n : pos));
            masterChain->forEachSlot ([&] (fx::ChainSlot& slot, int remaining)
            {
                for (const auto& lane : arr->masterLanes)
                    if (lane.target == AutomationTarget::pedal && lane.item == slot.getUid() && ! lane.touched->load())
                        slot.setAutomatable (lane.param, automationValueAt (lane.points, lane.shape, isPlaying ? out + remaining : pos));
            });
        }
        // Los pedales del máster no se compensan: lo que entra ahora en cada uno ya ha pasado por los de delante
        if (arr != nullptr)
            masterChain->setTransport (transportAt (arr->tempo, pos - (isPlaying ? masterChain->latencySamples() : 0), isPlaying, ! exporting.load()));
        masterChain->process (left, right, n);

        const float target = masterVolume.load();
        if (masterGain < 0.0f)
            masterGain = target;
        mixBuffer.applyGainRamp (0, n, masterGain, target);
        masterGain = target;
    }

    // =====================================================================================
    // Calcular sin tiempo real (exportar, congelar)
    // =====================================================================================
    bool StudioEngine::pauseForRender()
    {
        if (exporting.exchange (true))
            return false;
        // Pausar el estudio en el hilo de audio
        suspended.store (true, std::memory_order_seq_cst);
        while (processing.load (std::memory_order_seq_cst))
            juce::Thread::yield();
        if (midiSink != nullptr)
            midiSink->silenceAll();

        takeDiskFailures();         // solo cuentan los de ahora

        // Las pistas que no dependen de otra se calculan a la vez, una en cada hilo. Los plugins se quedan en
        // este: hay algunos que no llevan bien cambiar de hilo.
        independentTracks = {};
        if (auto* a = arrangement.get())
        {
            for (size_t i = 0; i < std::min (a->tracks.size(), static_cast<size_t> (maxTracks)); ++i)
            {
                const auto& t = a->tracks[i];
                bool alone = ! t.isBus() && ! t.isControl();
                if (t.midi != nullptr)
                    if (auto* instrument = t.midi->host.getInstrument())
                    {
                        instrument->setOffline (true);
                        alone = alone && instrument->kind() != instruments::Instrument::Kind::plugin;
                    }
                for (const auto& f : t.clipFx)
                    f.fx->chain->forEachSlot ([&alone] (fx::ChainSlot& slot, int) { alone = alone && ! slot.isPlugin(); });
                t.chain->visitKeyTracks ([&alone] (int) { alone = false; });
                t.chain->forEachSlot ([&alone] (fx::ChainSlot& slot, int) { alone = alone && ! slot.isPlugin(); });
                if (alone)
                    independentTracks.add (i);
            }
            const int count = independentTracks.size();
            const int threads = std::min (count, renderThreads > 0 ? renderThreads : static_cast<int> (std::max (1u, std::thread::hardware_concurrency())));
            if (threads > 1)
            {
                renderPool = std::make_unique<WorkerPool> (threads - 1);
                aheadBuffer.setSize (2 * maxTracks, maxChunk);
            }
        }
        return true;
    }

    SongPlace StudioEngine::transportAt (const TempoMap& map, std::int64_t pos, bool moving, bool live) const noexcept
    {
        SongPlace place;
        place.sampleRate = clipsSampleRateRt.load();
        const double seconds = static_cast<double> (pos) / place.sampleRate;
        place.bpm = map.bpmAtSeconds (seconds);
        place.beat = moving ? std::max (0.0, map.beatAtSeconds (seconds)) : -1.0;
        place.map = &map;
        place.position = pos;
        place.playing = moving;
        place.recording = moving && live && recordingActive;
        place.loopStart = loopStart.load();
        place.loopEnd = loopEnd.load();
        place.looping = live && loopsNow() && place.loopEnd - place.loopStart >= minClipLength;
        return place;
    }

    void StudioEngine::renderTrackSource (const RtTrack& t, const TempoMap& tempoMapOf, const fx::KeySource& keys, float* left, float* right, int n,
                                          std::int64_t pos, int ahead) noexcept
    {
        const juce::ScopedNoDenormals noDenormals;
        juce::FloatVectorOperations::clear (left, n);
        juce::FloatVectorOperations::clear (right, n);
        if (! t.lanes.empty())
            applyAutomation (t, pos + ahead, n);
        const auto place = transportAt (tempoMapOf, pos + ahead);
        t.chain->setTransport (place);
        if (t.midi != nullptr)
            t.midi->host.setTransport (place, t.latency());
        if (t.midi != nullptr)
            processMidiTrack (t, nullptr, {}, left, right, n, pos, ahead, pos, true, true, tempoMapOf, true);
        else
        {
            readSegments (t, left, right, 0, pos + t.latency() + ahead, n, true);
            processClipFx (t, tempoMapOf, left, right, n, pos + t.latency() + ahead, true);
        }
        if (! t.frozen)
            t.chain->process (left, right, n, &keys);
    }

    TrackSet StudioEngine::renderAhead (const Arrangement& arr, const ProcessOrder& order, const PathDelays& ahead,
                                             const fx::KeySource& keys, int n, std::int64_t pos) noexcept
    {
        std::array<int, maxTracks> list {};
        int count = 0;
        TrackSet done;
        for (int k = 0; k < order.count; ++k)
        {
            const int i = order.index[static_cast<size_t> (k)];
            if (independentTracks.has (static_cast<size_t> (i)))
            {
                list[static_cast<size_t> (count++)] = i;
                done.add (static_cast<size_t> (i));
            }
        }
        if (renderPool == nullptr || count < 2)
            return {};
        // Los punteros se piden aquí, una vez: pedirlos cambia un aviso interno del búfer y no se puede hacer desde varios hilos
        float* const* channels = aheadBuffer.getArrayOfWritePointers();
        renderPool->run (count, [&] (int k)
        {
            const int i = list[static_cast<size_t> (k)];
            renderTrackSource (arr.tracks[static_cast<size_t> (i)], arr.tempo, keys, channels[2 * i], channels[2 * i + 1],
                               n, pos, ahead[static_cast<size_t> (i)]);
        });
        return done;
    }

    StudioEngine::OfflineScope StudioEngine::scopeFor (const Arrangement& arr, const TrackSet& soloed) const noexcept
    {
        OfflineScope scope;
        scope.soloed = soloed;
        const auto flow = soloFlow (arr, processOrder (arr, -1), soloed);
        // Lo que se oye: lo que lleva algo del grupo y lo que entra en un bus del grupo
        auto heard = flow.fromAbove | flow.below;
        for (size_t i = 0; i < arr.tracks.size(); ++i)
        {
            const auto& t = arr.tracks[i];
            bool into = t.output >= 0 && flow.below.has (static_cast<size_t> (t.output));
            for (const auto& send : t.sends)
                into = into || flow.below.has (static_cast<size_t> (send.bus));
            if (into)
                heard.add (i);
        }
        // Y lo que hace falta aunque no se oiga: las pistas que mandan en un sidechain y lo que llega a ellas
        scope.wanted = processOrder (arr, -1, heard).wanted;
        const auto unheard = scope.wanted - heard;
        for (size_t i = 0; i < arr.tracks.size(); ++i)
            if (arr.tracks[i].isBus() && unheard.has (i))
                scope.keyBuses.add (i);
        return scope;
    }

    void StudioEngine::resetForRender() noexcept
    {
        if (auto* a = arrangement.get())
        {
            for (const auto& t : a->tracks)
            {
                t.chain->settle();
                t.chain->reset();
                for (const auto& f : t.clipFx)
                {
                    f.fx->chain->settle();
                    f.fx->chain->reset();
                    f.fx->nextRead = -1;
                    f.fx->tailLeft = 0;
                    f.fx->last[0] = f.fx->last[1] = 0.0f;
                }
                t.controls->gainLeft = t.controls->gainRight = -1.0f;   // sin rampa al empezar
                if (t.controls->outputDelay != nullptr)
                    t.controls->outputDelay->reset();
                if (t.midi != nullptr)
                {
                    // El audio está parado: se puede tocar el estado del hilo de audio
                    t.midi->host.panic();
                    t.midi->sounding.fill (false);
                    t.midi->resetLive();
                    t.midi->effects.reset();
                    t.midi->expectedPosition = -1;
                }
            }
            for (const auto& send : a->sends)
            {
                send->gainLeft = send->gainRight = -1.0f;
                send->delay.reset();
            }
        }
        masterChain->settle();
        masterChain->reset();
        masterGain = -1.0f;
    }

    std::int64_t StudioEngine::renderStart (const Arrangement& arr, std::int64_t from, std::int64_t preroll, int chunk) const noexcept
    {
        if (from <= 0)
            return -preroll;
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : sampleRate.load();
        // Ocho segundos para que reverbs, ecos y compresores lleguen como estarían; y desde el principio de las
        // notas que ya sonaran entonces, porque una nota no se puede empezar por la mitad
        auto start = from - static_cast<std::int64_t> (sr * 8.0);
        for (const auto& t : arr.tracks)
        {
            std::array<std::int64_t, 128> on;
            on.fill (-1);
            for (const auto& e : t.midiEvents)
            {
                const int type = e.status & 0xf0;
                auto& at = on[e.data1 & 0x7f];
                if (type == 0x90 && e.position < from - static_cast<std::int64_t> (sr * 8.0))
                    at = e.position;
                else if (type == 0x80)
                {
                    if (at >= 0 && e.position > from - static_cast<std::int64_t> (sr * 8.0))
                        start = std::min (start, at);
                    at = -1;
                }
            }
        }
        // Los trozos caen donde caerían en la canción entera (la automatización se mira al final de cada uno)
        const auto steps = std::max<std::int64_t> (0, start + preroll) / chunk;
        return steps * chunk - preroll;
    }

    void StudioEngine::advanceForRender (std::int64_t samples) noexcept
    {
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : sampleRate.load();
        if (samples <= 0 || sr <= 0.0)
            return;
        const double seconds = static_cast<double> (samples) / sr;
        if (auto* a = arrangement.get())
            for (const auto& t : a->tracks)
            {
                t.chain->advance (seconds);
                for (const auto& f : t.clipFx)
                    f.fx->chain->advance (seconds);
                if (t.midi != nullptr)
                    if (auto* instrument = t.midi->host.getInstrument())
                        instrument->advance (seconds);
            }
        masterChain->advance (seconds);
    }

    juce::String StudioEngine::resumeAfterRender()
    {
        resetForRender();
        const auto unread = takeDiskFailures();
        trimDiskReserve();
        renderPool.reset();
        aheadBuffer.setSize (0, 0);
        if (auto* a = arrangement.get())
            for (const auto& t : a->tracks)
                if (t.midi != nullptr)
                    if (auto* instrument = t.midi->host.getInstrument())
                        instrument->setOffline (false);
        suspended.store (false, std::memory_order_seq_cst);
        exporting.store (false);
        return unread;
    }

    // =====================================================================================
    // Buses y envíos
    // =====================================================================================
    bool StudioEngine::dependsOn (int trackId, int otherId) const
    {
        std::vector<int> pending { trackId }, seen;
        while (! pending.empty())
        {
            const int id = pending.back();
            pending.pop_back();
            if (id == otherId)
                return true;
            if (std::find (seen.begin(), seen.end(), id) != seen.end())
                continue;
            seen.push_back (id);
            const int index = trackIndexForId (id);
            if (index < 0)
                continue;
            const auto& t = tracks[static_cast<size_t> (index)];
            for (const int key : t.chain->getKeyTracks())
                pending.push_back (key);
            if (t.isBus())
                for (const auto& from : tracks)
                    if (from.outputBus == id || std::any_of (from.sends.begin(), from.sends.end(), [id] (const Send& s) { return s.busId == id; }))
                        pending.push_back (from.id);
        }
        return false;
    }

    bool StudioEngine::routeWouldLoop (int trackIndex, int busId) const
    {
        return juce::isPositiveAndBelow (trackIndex, getNumTracks()) && dependsOn (tracks[static_cast<size_t> (trackIndex)].id, busId);
    }

    bool StudioEngine::setTrackOutput (int trackIndex, int busId)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked() || tracks[static_cast<size_t> (trackIndex)].isControl())
            return false;
        if (busId != 0)
        {
            const int bus = trackIndexForId (busId);
            if (bus < 0 || ! tracks[static_cast<size_t> (bus)].isBus() || routeWouldLoop (trackIndex, busId))
                return false;
        }
        if (tracks[static_cast<size_t> (trackIndex)].outputBus == busId)
            return true;
        pushUndo (u ("Cambiar la salida de la pista"));
        tracks[static_cast<size_t> (trackIndex)].outputBus = busId;
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return true;
    }

    const Send* StudioEngine::findSend (int trackIndex, int busId) const
    {
        if (juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            for (const auto& send : tracks[static_cast<size_t> (trackIndex)].sends)
                if (send.busId == busId && send.output == 0)
                    return &send;
        return nullptr;
    }

    int StudioEngine::addSend (int trackIndex, int busId)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked())
            return -1;
        auto& sends = tracks[static_cast<size_t> (trackIndex)].sends;
        int own = 0;
        for (size_t i = 0; i < sends.size(); ++i)
        {
            if (sends[i].output != 0)
                continue;
            if (sends[i].busId == busId)
                return static_cast<int> (i);
            ++own;
        }
        const int bus = trackIndexForId (busId);
        if (tracks[static_cast<size_t> (trackIndex)].isControl() || bus < 0 || ! tracks[static_cast<size_t> (bus)].isBus() || own >= maxSends || routeWouldLoop (trackIndex, busId))
            return -1;
        pushUndo (u ("Añadir envío"));
        Send send;
        send.busId = busId;
        sends.push_back (std::move (send));
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return static_cast<int> (sends.size()) - 1;
    }

    void StudioEngine::removeSend (int trackIndex, int busId)
    {
        if (findSend (trackIndex, busId) == nullptr || structureLocked())
            return;
        pushUndo (u ("Quitar envío"));
        auto& t = tracks[static_cast<size_t> (trackIndex)];
        std::erase_if (t.sends, [busId] (const Send& s) { return s.busId == busId && s.output == 0; });
        std::erase_if (t.automation, [busId] (const AutomationLane& l) { return l.id.target == AutomationTarget::send && l.id.item == busId; });
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::setSendPreFader (int trackIndex, int busId, bool preFader)
    {
        const auto* send = findSend (trackIndex, busId);
        if (send == nullptr || exporting.load() || send->controls->preFader.load() == preFader)
            return;
        beginMixerChange ({}, u ("Cambiar envío"));
        send->controls->preFader.store (preFader);
        dirty = true;
        sendChangeMessage();
    }

    // =====================================================================================
    // Salidas separadas de un instrumento: envíos que cogen la señal del plugin en vez de la de la pista
    // =====================================================================================
    Send StudioEngine::makeOutputSend (int busId, int output)
    {
        Send send;
        send.busId = busId;
        send.output = output;
        send.controls->level.store (1.0f);
        send.controls->preFader.store (true);
        send.controls->tap = std::make_unique<juce::AudioBuffer<float>> (2, maxChunk);
        send.controls->tap->clear();
        return send;
    }

    juce::StringArray StudioEngine::getInstrumentOutputs (int trackIndex) const
    {
        const auto* instrument = getTrackInstrument (trackIndex);
        auto names = instrument != nullptr ? instrument->extraOutputs() : juce::StringArray();
        while (names.size() > maxInstrumentOutputs)
            names.remove (names.size() - 1);
        return names;
    }

    int StudioEngine::getInstrumentOutputBus (int trackIndex, int output) const
    {
        if (juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            for (const auto& send : tracks[static_cast<size_t> (trackIndex)].sends)
                if (send.output == output && output > 0)
                    return send.busId;
        return 0;
    }

    bool StudioEngine::usesInstrumentOutputs (int trackIndex) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return false;
        const auto& sends = tracks[static_cast<size_t> (trackIndex)].sends;
        return std::any_of (sends.begin(), sends.end(), [] (const Send& s) { return s.output != 0; });
    }

    juce::String StudioEngine::separateInstrumentOutputs (int trackIndex, const std::vector<int>& outputs)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || ! tracks[static_cast<size_t> (trackIndex)].isMidi())
            return u ("Elige una pista MIDI.");
        if (structureLocked())
            return u ("No se puede cambiar mientras se graba o se exporta.");
        if (tracks[static_cast<size_t> (trackIndex)].isFrozen())
            return u ("La pista está congelada: descongélala antes.");
        const auto names = getInstrumentOutputs (trackIndex);
        std::vector<int> wanted;
        for (const int output : outputs)
            if (output >= 1 && output <= names.size() && getInstrumentOutputBus (trackIndex, output) == 0
                && std::find (wanted.begin(), wanted.end(), output) == wanted.end())
                wanted.push_back (output);
        if (wanted.empty())
            return {};
        if (getNumTracks() + static_cast<int> (wanted.size()) > maxTracks)
            return u ("El proyecto ya tiene el máximo de pistas.");

        const int trackId = tracks[static_cast<size_t> (trackIndex)].id;
        asOneUndo ([&]
        {
            int after = trackIndex;
            for (const int output : wanted)
            {
                const int bus = addBus (names[output - 1].substring (0, 60));
                if (bus < 0)
                    return;
                const int busId = tracks[static_cast<size_t> (bus)].id;
                placeTrack (bus, after, true);
                after = trackIndexForId (busId);
                auto& source = tracks[static_cast<size_t> (trackIndexForId (trackId))];
                auto& made = tracks[static_cast<size_t> (after)];
                // Con el color, el volumen y el destino de la pista
                made.colour = source.colour;
                made.outputBus = source.outputBus;
                made.controls->volume.store (source.controls->volume.load());
                source.sends.push_back (makeOutputSend (busId, output));
            }
        });
        undoStack.back().description = u ("Separar las salidas del instrumento");
        changed();
        return {};
    }

    void StudioEngine::dropBusReferences (int busId)
    {
        for (auto& t : tracks)
        {
            if (t.outputBus == busId)
                t.outputBus = 0;
            std::erase_if (t.sends, [busId] (const Send& s) { return s.busId == busId; });
            std::erase_if (t.automation, [busId] (const AutomationLane& l) { return l.id.target == AutomationTarget::send && l.id.item == busId; });
        }
    }

    // =====================================================================================
    // Automatización
    // =====================================================================================
    std::vector<StudioEngine::RtLane> StudioEngine::realtimeLanes (const std::vector<AutomationLane>& lanes, const fx::EffectChain& chain,
                                                                   const std::vector<Send>* sends, const instruments::Instrument* instrument)
    {
        std::vector<RtLane> out;
        for (const auto& lane : lanes)
        {
            if (! lane.active())
                continue;
            RtLane rt { lane.id.target, lane.id.item, 0, lane.shape, lane.points, lane.touched, nullptr };
            if (lane.id.target == AutomationTarget::pedal)
            {
                const auto* slot = chain.findSlot (lane.id.item);
                rt.param = slot != nullptr ? slot->automatableIndex (lane.id.param) : -1;
                if (rt.param < 0)
                    continue;                       // el plugin aún se está cargando
            }
            else if (lane.id.target == AutomationTarget::instrument)
            {
                rt.param = instrument != nullptr ? instrument->parameterIndex (lane.id.param) : -1;
                if (rt.param < 0)
                    continue;
            }
            else if (lane.id.target == AutomationTarget::send)
            {
                if (sends != nullptr)
                    for (const auto& send : *sends)
                        if (send.busId == lane.id.item)
                            rt.level = &send.controls->level;
                if (rt.level == nullptr)
                    continue;
            }
            out.push_back (std::move (rt));
        }
        return out;
    }

    std::vector<AutomationLane>* StudioEngine::automationOf (int trackIndex) noexcept
    {
        if (trackIndex == masterIndex)
            return &masterAutomation;
        return juce::isPositiveAndBelow (trackIndex, getNumTracks()) ? &tracks[static_cast<size_t> (trackIndex)].automation : nullptr;
    }

    fx::EffectChain* StudioEngine::chainOf (int trackIndex) const noexcept
    {
        if (trackIndex == masterIndex)
            return masterChain.get();
        return juce::isPositiveAndBelow (trackIndex, getNumTracks()) ? tracks[static_cast<size_t> (trackIndex)].chain.get() : nullptr;
    }

    const std::vector<AutomationLane>& StudioEngine::getAutomation (int trackIndex) const
    {
        static const std::vector<AutomationLane> none;
        if (trackIndex == masterIndex)
            return masterAutomation;
        return juce::isPositiveAndBelow (trackIndex, getNumTracks()) ? tracks[static_cast<size_t> (trackIndex)].automation : none;
    }

    const AutomationLane* StudioEngine::findAutomation (int trackIndex, const AutomationId& id) const
    {
        for (const auto& lane : getAutomation (trackIndex))
            if (lane.id == id)
                return &lane;
        return nullptr;
    }

    bool StudioEngine::isAutomated (int trackIndex, const AutomationId& id) const
    {
        const auto* lane = findAutomation (trackIndex, id);
        return lane != nullptr && lane->active();
    }

    std::vector<StudioEngine::AutomationInfo> StudioEngine::getMixerControls (int trackIndex) const
    {
        std::vector<AutomationInfo> list;
        if (chainOf (trackIndex) == nullptr)
            return list;
        const auto linear = AutomationShape::linear;
        list.push_back ({ { AutomationTarget::volume, 0, {} }, u ("Volumen"), 0.0f, 1.5f, linear, "gain", {} });
        if (trackIndex != masterIndex)
        {
            const auto& t = tracks[static_cast<size_t> (trackIndex)];
            if (t.isControl())
            {
                list.push_back ({ { AutomationTarget::mute, 0, {} }, u ("Silencio"), 0.0f, 1.0f, AutomationShape::stepped, {}, { u ("Suena"), u ("En silencio") } });
                return list;
            }
            list.push_back ({ { AutomationTarget::pan, 0, {} }, u ("Panorama"), -1.0f, 1.0f, linear, "pan", {} });
            list.push_back ({ { AutomationTarget::mute, 0, {} }, u ("Silencio"), 0.0f, 1.0f, AutomationShape::stepped, {}, { u ("Suena"), u ("En silencio") } });
            if (const auto* instrument = getTrackInstrument (trackIndex))
                for (const auto& p : instrument->parameters())
                {
                    AutomationInfo info;
                    info.id = { AutomationTarget::instrument, 0, p.id };
                    info.name = instrument->name() + juce::String::fromUTF8 (" · ") + juce::String::fromUTF8 (amt::i18n::trc ("efecto", p.name));
                    info.min = p.min;
                    info.max = p.max;
                    info.unit = juce::String::fromUTF8 (p.unit);
                    for (const auto* c : p.choices)
                        info.choices.add (u (c));
                    const std::string_view unit (p.unit);
                    info.shape = p.toggle || ! p.choices.empty() ? AutomationShape::stepped
                               : (unit == "Hz" || unit == "ms") && p.min > 0.0f ? AutomationShape::logarithmic : linear;
                    list.push_back (std::move (info));
                }
            for (const auto& send : t.sends)
                if (const int bus = trackIndexForId (send.busId); bus >= 0 && send.output == 0)
                    list.push_back ({ { AutomationTarget::send, send.busId, {} }, u ("Envío a ") + tracks[static_cast<size_t> (bus)].name, 0.0f, 1.5f, linear, "gain", {} });
        }
        return list;
    }

    std::vector<StudioEngine::AutomationInfo> StudioEngine::getAutomatable (int trackIndex) const
    {
        auto list = getMixerControls (trackIndex);
        if (const auto* chain = chainOf (trackIndex))
            for (int i = 0; i < chain->size(); ++i)
                appendPedalInfo (list, *chain->getSlot (i), i, nullptr);
        std::erase_if (list, [] (const AutomationInfo& info) { return info.fixed; });
        return list;
    }

    juce::String StudioEngine::formatAutomation (const AutomationInfo& info, float value)
    {
        if (! info.choices.isEmpty())
            return info.choices[juce::jlimit (0, info.choices.size() - 1, juce::roundToInt (value))];
        auto text = [&info, value]() -> juce::String
        {
            const double v = value;
            if (info.unit == "gain")
                return v < 0.0005 ? juce::String ("-inf dB") : juce::String (juce::Decibels::gainToDecibels (v), 1) + " dB";
            if (info.unit == "pan")
                return std::abs (v) < 0.01 ? u ("Centro") : (v < 0.0 ? u ("Izq. ") : u ("Der. ")) + juce::String (juce::roundToInt (std::abs (v) * 100.0)) + " %";
            if (info.unit == "%")
                return juce::String (juce::roundToInt (v * 100.0)) + " %";
            if (info.unit == "Hz" && v >= 1000.0)
                return juce::String (v / 1000.0, 2) + " kHz";
            const float range = info.max - info.min;
            return juce::String (v, range <= 2.0f ? 2 : range <= 60.0f ? 1 : 0) + (info.unit.isNotEmpty() ? " " + info.unit : juce::String());
        }();
        return text.replaceCharacter ('.', info.unit == "pan" ? '.' : ',');
    }

    std::optional<StudioEngine::AutomationInfo> StudioEngine::describeAutomation (int trackIndex, const AutomationId& id) const
    {
        if (id.target == AutomationTarget::pedal)
        {
            // Solo ese pedal: un plugin puede tener miles de mandos y esto se llama al arrastrar
            if (const auto* chain = chainOf (trackIndex))
                for (int i = 0; i < chain->size(); ++i)
                    if (const auto* slot = chain->getSlot (i); slot->getUid() == id.item)
                    {
                        std::vector<AutomationInfo> found;
                        appendPedalInfo (found, *slot, i, &id.param);
                        if (! found.empty())
                            return std::move (found.front());
                    }
            return std::nullopt;
        }
        for (auto& info : getMixerControls (trackIndex))
            if (info.id == id)
                return std::move (info);
        return std::nullopt;
    }

    bool StudioEngine::setAutomationPoints (int trackIndex, const AutomationId& id, std::vector<AutomationPoint> points, const juce::String& description)
    {
        auto* lanes = automationOf (trackIndex);
        if (lanes == nullptr || structureLocked())
            return false;
        const auto existing = std::find_if (lanes->begin(), lanes->end(), [&id] (const AutomationLane& l) { return l.id == id; });
        if (points.empty())
        {
            if (existing == lanes->end())
                return false;
            pushUndo (description);
            lanes->erase (existing);
        }
        else
        {
            AutomationLane lane;
            if (existing != lanes->end())
            {
                lane = *existing;
            }
            else
            {
                const auto info = describeAutomation (trackIndex, id);
                if (! info || info->fixed)
                    return false;
                lane.id = id;
                lane.min = info->min;
                lane.max = info->max;
                lane.shape = info->shape;
            }
            lane.points = std::move (points);
            cleanAutomation (lane);
            if (lane.points.empty())
                return false;
            pushUndo (description);
            if (existing != lanes->end())
                *existing = std::move (lane);
            else
                lanes->push_back (std::move (lane));
        }
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return true;
    }

    void StudioEngine::setAutomationEnabled (int trackIndex, const AutomationId& id, bool enabled)
    {
        auto* lanes = automationOf (trackIndex);
        if (lanes == nullptr || structureLocked())
            return;
        for (auto& lane : *lanes)
            if (lane.id == id && lane.enabled != enabled)
            {
                pushUndo (enabled ? u ("Encender automatización") : u ("Apagar automatización"));
                lane.enabled = enabled;
                rebuildArrangement();
                dirty = true;
                sendChangeMessage();
                return;
            }
    }

    void StudioEngine::setAutomationWrite (bool w)
    {
        if (automationWrite == w)
            return;
        while (! gestures.empty())
        {
            const auto g = gestures.back();
            endControlGesture (g.trackId == 0 ? masterIndex : trackIndexForId (g.trackId), g.id);
            if (! gestures.empty() && gestures.back().trackId == g.trackId && gestures.back().id == g.id)
                gestures.pop_back();                // su pista ya no existe
        }
        automationWrite = w;
        sendChangeMessage();
    }

    float StudioEngine::getControlValue (int trackIndex, const AutomationId& id) const
    {
        const auto* chain = chainOf (trackIndex);
        if (chain == nullptr)
            return 0.0f;
        if (id.target == AutomationTarget::pedal)
        {
            const auto* slot = chain->findSlot (id.item);
            return slot != nullptr ? slot->getAutomatable (slot->automatableIndex (id.param)) : 0.0f;
        }
        if (trackIndex == masterIndex)
            return masterVolume.load();
        const auto& c = *tracks[static_cast<size_t> (trackIndex)].controls;
        switch (id.target)
        {
            case AutomationTarget::pan:  return c.pan.load();
            case AutomationTarget::mute: return c.mute.load() ? 1.0f : 0.0f;
            case AutomationTarget::send:
            {
                const auto* send = findSend (trackIndex, id.item);
                return send != nullptr ? send->controls->level.load() : 0.0f;
            }
            case AutomationTarget::instrument:
            {
                const auto* instrument = getTrackInstrument (trackIndex);
                return instrument != nullptr ? instrument->getParameter (instrument->parameterIndex (id.param)) : 0.0f;
            }
            case AutomationTarget::volume:
            case AutomationTarget::pedal: break;
        }
        return c.volume.load();
    }

    void StudioEngine::setControlValue (int trackIndex, const AutomationId& id, float value)
    {
        auto* chain = chainOf (trackIndex);
        if (chain == nullptr)
            return;
        if (id.target == AutomationTarget::pedal)
        {
            if (auto* slot = chain->findSlot (id.item))
                slot->setAutomatable (slot->automatableIndex (id.param), value);
            return;
        }
        if (trackIndex == masterIndex)
        {
            masterVolume.store (value);
            return;
        }
        auto& c = *tracks[static_cast<size_t> (trackIndex)].controls;
        switch (id.target)
        {
            case AutomationTarget::volume: c.volume.store (value); break;
            case AutomationTarget::pan:    c.pan.store (value); break;
            case AutomationTarget::mute:   c.mute.store (value >= 0.5f); break;
            case AutomationTarget::send:
                if (const auto* send = findSend (trackIndex, id.item))
                    send->controls->level.store (value);
                break;
            case AutomationTarget::instrument:
                if (auto* instrument = getTrackInstrument (trackIndex))
                    instrument->setParameter (instrument->parameterIndex (id.param), value);
                break;
            case AutomationTarget::pedal: break;
        }
    }

    std::int64_t StudioEngine::audiblePosition() const noexcept
    {
        // Quien mueve el mando reacciona a lo que oye, que va por detrás de lo que se está calculando
        const auto now = position.load();
        return std::max<std::int64_t> (0, playing.load() ? now - outputLatency.load() : now);
    }

    void StudioEngine::moveOneControl (int trackIndex, const AutomationId& id, float value, const juce::String& undoKey)
    {
        const auto info = describeAutomation (trackIndex, id);
        if (! info || ! std::isfinite (value) || exporting.load())
            return;
        if ((id.target == AutomationTarget::pedal || id.target == AutomationTarget::instrument) && trackIndex != masterIndex && tracks[static_cast<size_t> (trackIndex)].isFrozen())
            return;
        value = std::clamp (value, info->min, info->max);
        // Grabando tomas no se escribe automatización: la estructura está cerrada
        const bool writing = automationWrite && ! structureLocked() && ! info->fixed;
        if (isAutomated (trackIndex, id) && ! writing)
            return;
        const int trackId = trackIndex == masterIndex ? 0 : tracks[static_cast<size_t> (trackIndex)].id;
        if (! writing)
        {
            beginMixerChange (undoKey.isNotEmpty() ? undoKey : juce::String (automationKey (id.target)) + ":" + juce::String (trackId) + ":" + juce::String (id.item) + ":" + juce::String (id.param),
                              u ("Mover ") + info->name);
            setControlValue (trackIndex, id, value);
            dirty = true;
            return;
        }

        const auto active = std::find_if (gestures.begin(), gestures.end(), [&] (const Gesture& g) { return g.trackId == trackId && g.id == id; });
        if (active != gestures.end())
        {
            writeGesturePoint (*active, value);
            setControlValue (trackIndex, id, value);
        }
        else
        {
            Gesture once { trackId, id, getControlValue (trackIndex, id), false, 0, {} };     // un clic, la rueda del ratón, un valor escrito
            writeGesturePoint (once, value);
            setControlValue (trackIndex, id, value);
            commitGesture (once);
        }
    }

    void StudioEngine::beginOneGesture (int trackIndex, const AutomationId& id)
    {
        if (chainOf (trackIndex) == nullptr || exporting.load())
            return;
        lastMixerKey.clear();               // cada arrastre es su paso de deshacer
        if (! automationWrite || structureLocked())
            return;
        const int trackId = trackIndex == masterIndex ? 0 : tracks[static_cast<size_t> (trackIndex)].id;
        if (std::none_of (gestures.begin(), gestures.end(), [&] (const Gesture& g) { return g.trackId == trackId && g.id == id; }))
            gestures.push_back ({ trackId, id, getControlValue (trackIndex, id), false, 0, {} });
    }

    void StudioEngine::endOneGesture (int trackIndex, const AutomationId& id)
    {
        lastMixerKey.clear();
        const int trackId = trackIndex == masterIndex ? 0
                          : juce::isPositiveAndBelow (trackIndex, getNumTracks()) ? tracks[static_cast<size_t> (trackIndex)].id : -1;
        const auto it = std::find_if (gestures.begin(), gestures.end(), [&] (const Gesture& g) { return g.trackId == trackId && g.id == id; });
        if (it == gestures.end())
            return;
        auto gesture = std::move (*it);
        gestures.erase (it);
        if (! gesture.moved)
            return;
        if (playing.load())
            writeGesturePoint (gesture, gesture.recorded.back().value);      // hasta que se soltó, quieto ahí
        commitGesture (gesture);
    }

    void StudioEngine::writeGesturePoint (Gesture& g, float value)
    {
        const auto at = audiblePosition();
        const int index = g.trackId == 0 ? masterIndex : trackIndexForId (g.trackId);
        const auto* lane = findAutomation (index, g.id);
        if (g.moved && playing.load() && at < g.recorded.back().position)
        {
            // Se volvió atrás (bucle, salto): lo escrito hasta ahora se queda y se empieza otro tramo
            const auto trackId = g.trackId;
            const auto id = g.id;
            commitGesture (g);
            g = Gesture { trackId, id, getControlValue (index, id), false, 0, {} };
            lane = findAutomation (index, g.id);
        }
        if (! g.moved)
        {
            g.moved = true;
            g.from = at;
            if (lane != nullptr)
                lane->touched->store (true);
        }
        if (! playing.load())
        {
            g.from = at;
            g.recorded = { { at, value } };     // parado: un punto en el cursor
            return;
        }
        const auto hold = static_cast<std::int64_t> (std::max (1.0, sampleRate.load() * holdSeconds));
        if (! g.recorded.empty() && at - g.recorded.back().position > hold)
            g.recorded.push_back ({ at - 1, g.recorded.back().value });
        g.recorded.push_back ({ at, value });
    }

    void StudioEngine::commitGesture (Gesture& g)
    {
        const int index = g.trackId == 0 ? masterIndex : trackIndexForId (g.trackId);
        auto* lanes = automationOf (index);
        const auto info = describeAutomation (index, g.id);
        auto release = [&]
        {
            if (const auto* lane = findAutomation (index, g.id))
                lane->touched->store (false);
        };
        if (lanes == nullptr || ! info || g.recorded.empty() || structureLocked())
        {
            release();
            return;
        }
        pushUndo (u ("Escribir automatización: ") + info->name);
        setInSnapshot (undoStack.back(), index, g.id, g.before);
        auto it = std::find_if (lanes->begin(), lanes->end(), [&g] (const AutomationLane& l) { return l.id == g.id; });
        if (it == lanes->end())
        {
            AutomationLane lane;
            lane.id = g.id;
            lane.min = info->min;
            lane.max = info->max;
            lane.shape = info->shape;
            lanes->push_back (std::move (lane));
            it = std::prev (lanes->end());
        }
        it->enabled = true;
        const auto to = g.recorded.back().position;
        if (to == g.from)
            setAutomationPoint (it->points, to, g.recorded.back().value);        // parado o un clic: un punto y ya está
        else
            {
            const float range = it->shape == AutomationShape::logarithmic ? std::log (it->max / it->min) : it->max - it->min;
            writeAutomation (it->points, it->shape, g.from, to, std::move (g.recorded), it->shape == AutomationShape::stepped ? 0.0f : range * 0.002f);
        }
        cleanAutomation (*it);
        rebuildArrangement();
        release();
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::chainStructureChanged (int trackIndex)
    {
        auto* lanes = automationOf (trackIndex);
        const auto* chain = chainOf (trackIndex);
        if (lanes == nullptr || chain == nullptr)
            return;
        std::erase_if (*lanes, [&] (AutomationLane& lane)
        {
            if (const auto info = describeAutomation (trackIndex, lane.id))
            {
                lane.min = info->min;
                lane.max = info->max;
                lane.shape = info->shape;
                cleanAutomation (lane);
                return lane.points.empty();
            }
            // Un plugin que se está cargando, o que no está en este equipo, conserva sus curvas
            return lane.id.target != AutomationTarget::pedal
                || dynamic_cast<const fx::MissingPluginSlot*> (chain->findSlot (lane.id.item)) == nullptr;
        });
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
    }

    // =====================================================================================
    // Tempo
    // =====================================================================================
    void StudioEngine::publishTempoMap()
    {
        tempoMapRt.publish (std::make_unique<TempoMap> (tempoMap));
    }

    void StudioEngine::setTempo (double bpm)
    {
        setTempoMap (tempoMap.withInitial (bpm, tempoMap.getInitialBeatsPerBar()), u ("Cambiar el tempo"));
    }

    void StudioEngine::setBeatsPerBar (int beats)
    {
        setTempoMap (tempoMap.withInitial (tempoMap.getInitialBpm(), beats), u ("Cambiar el compás"));
    }

    double StudioEngine::projectSampleRate() const noexcept
    {
        return clipsSampleRate > 0.0 ? clipsSampleRate : (sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0);
    }

    namespace
    {
        /** Adónde va cada momento de la canción al cambiar el tempo: cada posición se queda en su pulso. */
        struct TempoMove
        {
            const TempoMap& from;
            const TempoMap& to;
            double sampleRate;

            double seconds (double t) const
            {
                // Las que ya caían en la rejilla (a menos de una muestra) se clavan en ella: así cambiar el tempo
                // muchas veces no las va moviendo.
                constexpr double grid = 960.0;
                const double beat = from.beatAtSeconds (t);
                const double snapped = std::round (beat * grid) / grid;
                return to.secondsAtBeat (std::abs (from.secondsAtBeat (snapped) - t) * sampleRate < 0.75 ? snapped : beat);
            }
            std::int64_t sample (std::int64_t s) const
            {
                return static_cast<std::int64_t> (std::llround (seconds (static_cast<double> (s) / sampleRate) * sampleRate));
            }
        };

        /** La toma de un plan: de las que suenan (carril 0) o de un carril. */
        template <typename TrackType>
        auto placeOf (TrackType& t, const StudioEngine::TempoAudioPlan::Placement& p) -> decltype (t.clips.data())
        {
            if (p.lane > t.lanes.size())
                return nullptr;
            auto& list = p.lane == 0 ? t.clips : t.lanes[p.lane - 1].clips;
            return p.clip < list.size() ? &list[p.clip] : nullptr;
        }

        std::int64_t scaled (std::int64_t samples, double ratio) { return static_cast<std::int64_t> (std::llround (static_cast<double> (samples) * ratio)); }
    }

    juce::String StudioEngine::planTempoAudio (const TempoMap& map, TempoAudioPlan& plan) const
    {
        plan = TempoAudioPlan();
        plan.map = map;
        plan.sampleRate = projectSampleRate();
        if (! hasProject() || map == tempoMap)
            return {};
        const TempoMove move { tempoMap, map, plan.sampleRate };
        std::vector<juce::File> taken;
        for (const auto& t : tracks)
        {
            if (t.isMidi() || ! t.takesClips() || ! t.followTempo)
                continue;
            // Las que suenan y las de los carriles, seguidas
            std::vector<std::pair<size_t, size_t>> places;
            for (size_t k = 0; k < t.clips.size(); ++k)
                places.emplace_back (0, k);
            for (size_t l = 0; l < t.lanes.size(); ++l)
                for (size_t k = 0; k < t.lanes[l].clips.size(); ++k)
                    places.emplace_back (l + 1, k);
            for (const auto& [lane, k] : places)
            {
                const auto& tc = lane == 0 ? t.clips[k] : t.lanes[lane - 1].clips[k];
                const auto found = clips.find (tc.clipId);
                if (found == clips.end() || found->second->isMidi() || tc.length <= 0)
                    continue;
                const auto start = move.sample (tc.start), end = std::max (start + 1, move.sample (tc.end()));
                if (start == tc.start && std::abs (end - tc.end()) <= 1)
                    continue;
                if (t.isFrozen())
                    return u ("La pista «") + t.name + u ("» está congelada: descongélala para que su audio siga al tempo.");

                const auto& data = found->second;
                const double local = static_cast<double> (end - start) / static_cast<double> (tc.length);
                double total = data->stretchRatio * local;
                if (std::abs (total - 1.0) < 1.0e-5)
                    total = 1.0;
                if (total < minStretchRatio || total > maxStretchRatio)
                    return u ("El audio de «") + t.name + u ("» tendría que durar menos de la cuarta parte o más de cuatro veces lo que dura el original: no se puede estirar tanto.");
                const bool stretched = data->stretchSource != juce::File() && data->stretchSource.existsAsFile();
                const auto original = stretched ? data->stretchSource : data->file;
                const double ratio = stretched ? total : local;

                // Varios trozos de la misma toma comparten el audio estirado
                size_t render = 0;
                while (render < plan.renders.size() && ! (plan.renders[render].sourceFile == original && std::abs (plan.renders[render].ratio - ratio) < 1.0e-5))
                    ++render;
                if (render == plan.renders.size())
                {
                    TempoAudioPlan::Render r;
                    r.sourceFile = original;
                    r.ratio = ratio;
                    if (! stretched)
                        r.source = data;
                    else
                        for (const auto& [id, other] : clips)
                            if (other->file == original)
                                r.source = other;
                    r.result = std::make_shared<ClipData>();
                    r.result->sampleRate = plan.sampleRate;
                    if (juce::exactlyEqual (ratio, 1.0))
                        r.result->file = original;
                    else
                    {
                        // El nombre, el de la original sin su fecha
                        auto base = original.getFileNameWithoutExtension();
                        if (base.length() > 16 && base[base.length() - 16] == '-' && base.substring (base.length() - 15).removeCharacters ("-").containsOnly ("0123456789"))
                            base = base.dropLastCharacters (16);
                        r.result->file = uniqueAudioFile (base + "-tempo");
                        for (int i = 2; std::find (taken.begin(), taken.end(), r.result->file) != taken.end() || r.result->file.exists(); ++i)
                            r.result->file = uniqueAudioFile (base + "-tempo" + juce::String (i));
                        taken.push_back (r.result->file);
                        r.result->stretchSource = original;
                        r.result->stretchRatio = ratio;
                    }
                    plan.renders.push_back (std::move (r));
                }

                TempoAudioPlan::Placement p;
                p.trackId = t.id;
                p.lane = lane;
                p.clip = k;
                p.render = render;
                p.before = p.after = tc;
                p.after.start = start;
                p.after.length = end - start;
                p.after.offset = scaled (tc.offset, local);
                p.after.fadeIn = scaled (tc.fadeIn, local);
                p.after.fadeOut = scaled (tc.fadeOut, local);
                plan.placements.push_back (p);
            }
        }
        return {};
    }

    juce::String StudioEngine::renderTempoAudio (TempoAudioPlan& plan, const std::function<bool (double)>& keepGoing)
    {
        const auto discard = [&plan]
        {
            for (auto& r : plan.renders)
                if (r.result->stretchSource != juce::File())
                    r.result->file.deleteFile();
        };
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        for (size_t i = 0; i < plan.renders.size(); ++i)
        {
            if (keepGoing != nullptr && ! keepGoing (static_cast<double> (i) / static_cast<double> (plan.renders.size())))
            {
                discard();
                return u ("Cancelado.");
            }
            auto& r = plan.renders[i];
            juce::String error;
            if (r.source == nullptr)
                r.source = loadClip (formats, r.sourceFile, plan.sampleRate, 0, error);
            if (r.source == nullptr)
            {
                discard();
                return error;
            }
            if (juce::exactlyEqual (r.ratio, 1.0))
            {
                r.result->memory = r.source->memory;
                r.result->stream = r.source->stream;
            }
            else
            {
                PlacedClip whole;
                whole.length = r.source->length();
                const auto original = r.source->samples();
                if (original == nullptr)
                {
                    discard();
                    return u ("Error al leer el audio: ") + r.source->file.getFileName();
                }
                // Se queda en memoria hasta volver a abrir el proyecto: su archivo puede borrarse si se deshace
                r.result->setAudio (std::move (stretchClip (*original, plan.sampleRate, whole, r.ratio, 0.0).audio));
                error = r.result->file.getParentDirectory().createDirectory().failed() ? u ("No se puede crear la carpeta del audio.")
                                                                                        : writeWav (r.result->file, *r.result->memory, plan.sampleRate, true);
                if (error.isNotEmpty())
                {
                    discard();
                    return error;
                }
            }
            if (! computePeaks (*r.result))
            {
                discard();
                return u ("Error al leer el audio: ") + r.result->file.getFileName();
            }
        }
        // Que ningún trozo se salga del audio calculado (el redondeo puede dejarlo una muestra más largo)
        for (auto& p : plan.placements)
        {
            const auto available = plan.renders[p.render].result->length();
            p.after.offset = std::clamp<std::int64_t> (p.after.offset, 0, std::max<std::int64_t> (0, available - 1));
            p.after.length = std::clamp<std::int64_t> (p.after.length, 1, available - p.after.offset);
            static_cast<PlacedClip&> (p.after) = clampFades (p.after);
        }
        return {};
    }

    juce::String StudioEngine::setTempoMap (const TempoMap& map, const juce::String& description)
    {
        TempoAudioPlan none;
        return changeTempoMap (map, description, none);
    }

    juce::String StudioEngine::setTempoMap (const TempoMap& map, const juce::String& description, TempoAudioPlan plan)
    {
        // Por si algo ha cambiado mientras se calculaba
        bool valid = plan.map == map && std::abs (plan.sampleRate - projectSampleRate()) < 0.5;
        for (const auto& p : plan.placements)
        {
            const int index = trackIndexForId (p.trackId);
            const auto* place = index >= 0 ? placeOf (tracks[static_cast<size_t> (index)], p) : nullptr;
            valid = valid && place != nullptr && *place == p.before && plan.renders[p.render].result->length() > 0;
        }
        auto error = valid ? changeTempoMap (map, description, plan) : u ("La canción ha cambiado mientras se estiraba el audio. Vuelve a poner el tempo.");
        if (error.isNotEmpty())
            for (auto& r : plan.renders)
                if (r.result->stretchSource != juce::File())
                    r.result->file.deleteFile();
        return error;
    }

    void StudioEngine::setTrackFollowsTempo (int index, bool follows)
    {
        if (! juce::isPositiveAndBelow (index, getNumTracks()) || tracks[static_cast<size_t> (index)].followTempo == follows)
            return;
        tracks[static_cast<size_t> (index)].followTempo = follows;
        dirty = true;
        sendChangeMessage();
    }

    void StudioEngine::dropLooseAudio()
    {
        // Lo estirado para un tempo que ya no está y que no llegó a guardarse no se queda ocupando disco. Si se vuelve
        // a él (deshacer), sigue en memoria y se escribe al guardar.
        for (auto it = looseAudio.begin(); it != looseAudio.end();)
        {
            const bool used = std::any_of (tracks.begin(), tracks.end(), [id = *it] (const Track& t)
            {
                bool found = false;
                t.forEachClipList ([id, &found] (const std::vector<TrackClip>& list)
                { found = found || std::any_of (list.begin(), list.end(), [id] (const TrackClip& c) { return c.clipId == id; }); });
                return found;
            });
            if (used)
            {
                ++it;
                continue;
            }
            if (const auto clip = clips.find (*it); clip != clips.end())
            {
                clip->second->file.deleteFile();
                pendingAudio.insert (*it);
            }
            it = looseAudio.erase (it);
        }
    }

    juce::String StudioEngine::writePendingAudio()
    {
        for (auto it = pendingAudio.begin(); it != pendingAudio.end();)
        {
            const auto clip = clips.find (*it);
            const bool used = std::any_of (tracks.begin(), tracks.end(), [id = *it] (const Track& t)
            {
                bool found = false;
                t.forEachClipList ([id, &found] (const std::vector<TrackClip>& list)
                { found = found || std::any_of (list.begin(), list.end(), [id] (const TrackClip& c) { return c.clipId == id; }); });
                return found;
            });
            if (clip != clips.end() && ! used)
            {
                ++it;
                continue;
            }
            if (clip != clips.end() && clip->second->memory != nullptr)
                if (const auto error = writeWav (clip->second->file, *clip->second->memory, clip->second->sampleRate, true); error.isNotEmpty())
                    return error;
            it = pendingAudio.erase (it);
        }
        return {};
    }

    juce::String StudioEngine::changeTempoMap (const TempoMap& map, const juce::String& description, TempoAudioPlan& plan)
    {
        if (map == tempoMap)
            return {};
        if (structureLocked())
            return u ("No se puede cambiar mientras se graba o se exporta.");
        const bool move = (midiFollowsTempo || ! plan.isEmpty()) && hasProject();
        if (move && midiFollowsTempo)
            for (const auto& t : tracks)
                if (t.isMidi() && t.isFrozen())
                    return u ("La pista «") + t.name + u ("» está congelada: descongélala para que sus notas sigan al tempo.");

        if (hasProject())
            beginMixerChange ("tempo", description);
        const auto old = std::exchange (tempoMap, map);
        if (move)
        {
            const TempoMove tempo { old, tempoMap, projectSampleRate() };
            const double sr = tempo.sampleRate;
            auto movedSeconds = [&tempo] (double seconds) { return tempo.seconds (seconds); };
            auto moved = [&tempo] (std::int64_t sample) { return tempo.sample (sample); };
            auto moveLanes = [&moved] (std::vector<AutomationLane>& lanes)
            {
                for (auto& lane : lanes)
                {
                    for (auto& p : lane.points)
                        p.position = moved (p.position);
                    cleanAutomation (lane);
                }
            };

            for (auto& t : tracks)
            {
                if (! t.isMidi())
                {
                    // Con audio, sus curvas van con el audio
                    if ((t.clips.empty() && ! t.isFrozen()) || std::any_of (plan.placements.begin(), plan.placements.end(), [&t] (const auto& p) { return p.trackId == t.id; }))
                        moveLanes (t.automation);
                    continue;
                }
                if (! midiFollowsTempo)
                    continue;
                moveLanes (t.automation);
                std::map<std::pair<int, std::int64_t>, int> done;       // la misma toma en el mismo sitio (un carril y lo elegido de él)
                std::vector<TrackClip*> places;
                t.forEachClipList ([&places] (std::vector<TrackClip>& list) { for (auto& tc : list) places.push_back (&tc); });
                for (auto* place : places)
                {
                    auto& tc = *place;
                    const auto it = clips.find (tc.clipId);
                    if (it == clips.end() || ! it->second->isMidi())
                        continue;
                    const auto& data = *it->second;
                    // La toma entera, también lo recortado: se puede volver a estirar después
                    const double origin = static_cast<double> (tc.start - tc.offset) / sr;
                    const double newOrigin = movedSeconds (origin);
                    const auto key = std::make_pair (tc.clipId, tc.start - tc.offset);
                    const auto put = [&] (const ClipData& movedClip, int id)
                    {
                        const auto start = moved (tc.start), end = moved (tc.end());
                        const auto offset = std::max<std::int64_t> (0, start - static_cast<std::int64_t> (std::llround (newOrigin * sr)));
                        tc.clipId = id;
                        tc.start = start;
                        tc.offset = std::min (offset, std::max<std::int64_t> (0, movedClip.length() - 1));
                        tc.length = std::clamp<std::int64_t> (end - start, 1, movedClip.length() - tc.offset);
                    };
                    if (const auto known = done.find (key); known != done.end())
                    {
                        put (*clips.at (known->second), known->second);
                        continue;
                    }
                    MidiSequence seq;
                    seq.length = movedSeconds (origin + data.midi->length) - newOrigin;
                    for (const auto& n : data.midi->notes)
                    {
                        const double start = movedSeconds (origin + n.start) - newOrigin;
                        auto bend = n.bend;
                        for (auto& p : bend)
                            p.seconds = movedSeconds (origin + n.start + p.seconds) - newOrigin - start;
                        seq.notes.push_back ({ start, std::max (minNoteLength, movedSeconds (origin + n.start + n.length) - newOrigin - start), n.pitch, n.velocity, std::move (bend) });
                    }
                    for (auto c : data.midi->controls)
                    {
                        c.seconds = movedSeconds (origin + c.seconds) - newOrigin;
                        seq.controls.push_back (c);
                    }
                    seq.normalise();
                    auto clip = makeMidiClip (std::move (seq), data.sampleRate);
                    clip->id = nextClipId();
                    clip->file = uniqueMidiFile (t.name);
                    clips[clip->id] = clip;
                    pendingMidi.insert (clip->id);
                    done[key] = clip->id;
                    put (*clip, clip->id);
                }
            }
            for (auto& render : plan.renders)
            {
                auto known = std::find_if (clips.begin(), clips.end(), [&render] (const auto& c) { return c.second->file == render.result->file; });
                if (known != clips.end())
                {
                    render.result = known->second;        // vuelve a durar lo que la original, que sigue aquí
                    continue;
                }
                render.result->id = nextClipId();
                clips[render.result->id] = render.result;
                if (render.result->stretchSource != juce::File())
                    looseAudio.insert (render.result->id);
            }
            for (const auto& p : plan.placements)
            {
                auto& target = *placeOf (tracks[static_cast<size_t> (trackIndexForId (p.trackId))], p);
                target = p.after;
                target.clipId = plan.renders[p.render].result->id;
            }
            dropLooseAudio();
            moveLanes (masterAutomation);
            for (auto& m : markers)
                m.position = moved (m.position);
            loopStart.store (moved (loopStart.load()));
            loopEnd.store (moved (loopEnd.load()));
        }
        rebuildArrangement();           // también lleva el tempo, para los pedales que van con él
        publishTempoMap();
        dirty = true;
        sendChangeMessage();
        return {};
    }

    // =====================================================================================
    // Congelar
    // =====================================================================================
    juce::String StudioEngine::clipsLocked (int trackIndex) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return {};
        const auto& t = tracks[static_cast<size_t> (trackIndex)];
        if (t.isBus())
            return u ("Un bus no lleva tomas: suma lo que le mandan otras pistas.");
        if (t.isControl())
            return u ("Una carpeta o un VCA no llevan tomas: mandan en otras pistas.");
        if (t.isFrozen())
            return u ("La pista está congelada: descongélala para cambiar sus tomas o sus pedales.");
        return {};
    }

    juce::String StudioEngine::canFreeze (int trackIndex) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()))
            return u ("Elige una pista.");
        if (const auto locked = clipsLocked (trackIndex); locked.isNotEmpty())
            return locked;
        if (structureLocked())
            return u ("No se puede cambiar mientras se graba o se exporta.");
        if (tracks[static_cast<size_t> (trackIndex)].clips.empty())
            return u ("La pista no tiene ninguna toma que congelar.");
        if (usesInstrumentOutputs (trackIndex))
            return u ("El instrumento de esta pista tiene salidas en otros buses: congelada, esos buses se quedarían en silencio. Quita antes esos buses.");
        return {};
    }

    juce::String StudioEngine::renderFrozen (int trackIndex, const std::function<bool (double)>& keepGoing, FrozenRender& result)
    {
        if (auto problem = canFreeze (trackIndex); problem.isNotEmpty())
            return problem;
        const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : sampleRate.load();
        if (sr <= 0.0)
            return u ("No hay frecuencia de muestreo.");
        const auto file = uniqueAudioFile (tracks[static_cast<size_t> (trackIndex)].name + u (" congelada"));
        result.trackId = tracks[static_cast<size_t> (trackIndex)].id;
        if (! pauseForRender())
            return u ("Ya hay una exportación en marcha.");

        const auto* arr = arrangement.get();
        const auto& t = arr->tracks[static_cast<size_t> (trackIndex)];
        std::int64_t end = 0;
        for (const auto& seg : t.segments)
            end = std::max (end, seg.start + seg.length);

        juce::String error;
        if (end <= 0)
            error = u ("La pista no tiene ninguna toma que congelar.");
        std::unique_ptr<juce::AudioFormatWriter> writer;
        if (error.isEmpty())
        {
            writer = createWavWriter (file, sr, 2, true);
            if (writer == nullptr)
                error = u ("No se puede crear el archivo: ") + file.getFullPathName();
        }
        if (error.isEmpty())
        {
            // Como al exportar: se empieza antes del 0 lo que retrasan los pedales y se quita del principio (de
            // los suyos ya sale adelantada lo que retrasan los buses por los que pasa), y al final se sigue hasta que la cola (reverb, delay) queda en silencio
            const juce::ScopedNoDenormals noDenormals;
            resetForRender();
            const auto preroll = longestTrackLatency (arr);
            const auto lead = preroll - pathDelays (*arr, processOrder (*arr, -1))[static_cast<size_t> (trackIndex)];
            const auto silenceNeeded = static_cast<std::int64_t> (sr * 0.5);
            const auto total = end + static_cast<std::int64_t> (sr * 20.0);
            constexpr float silenceLevel = 3.1623e-5f;     // -90 dBFS
            const int chunk = arr->chunkSize();
            const LiveSources none {};
            std::int64_t skip = lead, silentRun = 0;
            int unused = 0;
            for (std::int64_t pos = -preroll; pos < total; pos += chunk)
            {
                const int n = static_cast<int> (std::min<std::int64_t> (chunk, total - pos));
                float* left = mixBuffer.getWritePointer (0);
                float* right = mixBuffer.getWritePointer (1);
                juce::FloatVectorOperations::clear (left, n);
                juce::FloatVectorOperations::clear (right, n);
                processChunk (arr, nullptr, nullptr, 0, 0, none, left, right, n, pos, true, true, unused, trackIndex, true);

                const int drop = static_cast<int> (std::min<std::int64_t> (skip, n));
                skip -= drop;
                const float* data[2] = { left + drop, right + drop };
                if (drop < n && ! writer->writeFromFloatArrays (data, 2, n - drop))
                {
                    error = u ("Error al escribir el archivo exportado (¿disco lleno?).");
                    break;
                }
                if (pos + n > end)
                {
                    const auto l = mixBuffer.findMinMax (0, 0, n), r = mixBuffer.findMinMax (1, 0, n);
                    const float peak = std::max ({ std::abs (l.getStart()), std::abs (l.getEnd()), std::abs (r.getStart()), std::abs (r.getEnd()) });
                    silentRun = peak < silenceLevel ? silentRun + n : 0;
                    if (silentRun >= silenceNeeded)
                        break;
                }
                if (keepGoing && ! keepGoing (juce::jlimit (0.0, 1.0, static_cast<double> (pos + n) / static_cast<double> (end + silenceNeeded))))
                {
                    error = u ("Congelación cancelada.");
                    break;
                }
            }
        }
        writer.reset();
        if (const auto unread = resumeAfterRender(); error.isEmpty())
            error = unread;

        if (error.isEmpty())
        {
            juce::AudioFormatManager reader;
            reader.registerBasicFormats();
            result.clip = openClip (reader, file, sr, streamFromDisk.load(), error);
        }
        if (error.isNotEmpty() || result.clip == nullptr)
        {
            file.deleteFile();
            return error.isNotEmpty() ? error : u ("No se pudo leer el audio congelado.");
        }
        return {};
    }

    juce::String StudioEngine::applyFrozen (const FrozenRender& render)
    {
        const int index = trackIndexForId (render.trackId);
        if (render.clip == nullptr || index < 0)
            return u ("La pista ya no existe.");
        if (const auto problem = canFreeze (index); problem.isNotEmpty())
            return problem;
        if (render.clip->length() < minClipLength)
            return u ("La pista no tiene ninguna toma que congelar.");
        render.clip->id = nextClipId();
        clips[render.clip->id] = render.clip;
        pushUndo (render.mastered ? u ("Masterizar pista") : u ("Congelar pista"));
        auto& t = tracks[static_cast<size_t> (index)];
        TrackClip placed;
        placed.clipId = render.clip->id;
        placed.length = render.clip->length();
        t.frozenClips = { placed };
        t.mastered = render.mastered;
        t.controls->armed.store (false);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return {};
    }

    juce::String StudioEngine::applyMastered (int trackId, const juce::AudioBuffer<float>& audio, double gainDb)
    {
        const int index = trackIndexForId (trackId);
        if (index < 0)
            return u ("La pista ya no existe.");
        if (const auto problem = canFreeze (index); problem.isNotEmpty())
            return problem;
        FrozenRender render;
        render.trackId = trackId;
        render.mastered = true;
        render.clip = std::make_shared<ClipData>();
        juce::AudioBuffer<float> louder;
        louder.makeCopyOf (audio);
        louder.applyGain (static_cast<float> (std::pow (10.0, gainDb / 20.0)));
        render.clip->setAudio (std::move (louder));
        render.clip->sampleRate = projectSampleRate();
        render.clip->file = uniqueAudioFile (tracks[static_cast<size_t> (index)].name + u (" masterizada"));
        computePeaks (*render.clip);
        if (const auto error = writeWav (render.clip->file, *render.clip->memory, render.clip->sampleRate, true); error.isNotEmpty())
            return error;
        keepOnDisk (*render.clip);
        const auto error = applyFrozen (render);
        if (error.isNotEmpty())
            render.clip->file.deleteFile();
        return error;
    }

    bool StudioEngine::unfreeze (int trackIndex)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked() || ! tracks[static_cast<size_t> (trackIndex)].isFrozen())
            return false;
        pushUndo (u ("Descongelar pista"));
        tracks[static_cast<size_t> (trackIndex)].frozenClips.clear();
        tracks[static_cast<size_t> (trackIndex)].mastered = false;
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return true;
    }

    // =====================================================================================
    // Deshacer
    // =====================================================================================
    StudioEngine::Snapshot StudioEngine::captureSnapshot (const juce::String& description) const
    {
        Snapshot s;
        s.description = description;
        s.tracks = tracks;
        for (const auto& t : tracks)
        {
            MixState mix;
            mix.volume = t.controls->volume.load();
            mix.pan = t.controls->pan.load();
            mix.mute = t.controls->mute.load();
            mix.solo = t.controls->solo.load();
            for (const auto& send : t.sends)
                mix.sends.push_back ({ send.controls->level.load(), send.controls->preFader.load() });
            mix.chain = t.chain->captureState();
            if (const auto* instrument = t.instrument != nullptr ? t.instrument->host.getInstrument() : nullptr)
                for (int i = 0; i < static_cast<int> (instrument->parameters().size()); ++i)
                    mix.instrument.push_back (instrument->getParameter (i));
            if (t.instrument != nullptr)
            {
                mix.program = t.instrument->ref.program;
                mix.drumKit = t.instrument->ref.drumKit;
                mix.drumChannel = t.instrument->drumChannel.load();
            }
            s.mix.push_back (std::move (mix));
        }
        s.markers = markers;
        s.masterAutomation = masterAutomation;
        s.masterChain = masterChain->captureState();
        s.masterVolume = masterVolume.load();
        s.tempoMap = tempoMap;
        s.loopStart = loopStart.load();
        s.loopEnd = loopEnd.load();
        s.groups = trackGroups;
        for (const auto& [id, fx] : clipFx)
            s.clipFx[id] = { fx, fx->chain->captureState() };
        return s;
    }

    void StudioEngine::setInSnapshot (Snapshot& s, int trackIndex, const AutomationId& id, float value) const
    {
        const bool master = trackIndex == masterIndex;
        if (! master && ! juce::isPositiveAndBelow (trackIndex, static_cast<int> (s.mix.size())))
            return;
        if (id.target == AutomationTarget::pedal)
        {
            auto& chain = master ? s.masterChain : s.mix[static_cast<size_t> (trackIndex)].chain;
            for (auto& item : chain.items)
                if (const int param = item.slot->automatableIndex (id.param); item.slot->getUid() == id.item && param >= 0 && param < static_cast<int> (item.values.size()))
                    item.values[static_cast<size_t> (param)] = value;
            return;
        }
        if (master)
        {
            s.masterVolume = value;
            return;
        }
        auto& mix = s.mix[static_cast<size_t> (trackIndex)];
        switch (id.target)
        {
            case AutomationTarget::volume: mix.volume = value; break;
            case AutomationTarget::pan:    mix.pan = value; break;
            case AutomationTarget::mute:   mix.mute = value >= 0.5f; break;
            case AutomationTarget::send:
            {
                const auto& sends = s.tracks[static_cast<size_t> (trackIndex)].sends;
                for (size_t i = 0; i < sends.size() && i < mix.sends.size(); ++i)
                    if (sends[i].busId == id.item)
                        mix.sends[i].level = value;
                break;
            }
            case AutomationTarget::instrument:
                if (const auto* instrument = getTrackInstrument (trackIndex))
                    if (const int param = instrument->parameterIndex (id.param); param >= 0 && param < static_cast<int> (mix.instrument.size()))
                        mix.instrument[static_cast<size_t> (param)] = value;
                break;
            case AutomationTarget::pedal: break;
        }
    }

    void StudioEngine::pushUndo (const juce::String& description)
    {
        lastMixerKey.clear();
        undoStack.push_back (captureSnapshot (description));
        ++undoPushes;
        if (undoStack.size() > maxUndoSteps)
            undoStack.erase (undoStack.begin());
        redoStack.clear();
    }

    void StudioEngine::beginMixerChange (const juce::String& key, const juce::String& description)
    {
        if (! hasProject() || exporting.load())
            return;
        const auto now = juce::Time::getMillisecondCounter();
        const bool same = key.isNotEmpty() && key == lastMixerKey && now - lastMixerTime < sameGestureMs && ! undoStack.empty();
        if (! same)
            pushUndo (description);
        lastMixerKey = key;
        lastMixerTime = now;
    }

    void StudioEngine::restoreSnapshot (Snapshot snapshot)
    {
        // Las cadenas de pistas que vuelven (deshacer "quitar pista") se preparan antes de publicarlas
        const double sr = sampleRate.load();
        if (sr > 0.0)
            for (auto& t : snapshot.tracks)
            {
                const bool live = std::any_of (tracks.begin(), tracks.end(), [&t] (const Track& x) { return x.chain == t.chain; });
                if (! live)
                {
                    t.chain->prepare (sr, std::min (blockSize.load(), maxChunk));
                    if (t.instrument != nullptr)
                        t.instrument->host.prepare (sr, maxChunk);
                }
                // Un instrumento que vuelve a una pista que sigue: puede haber cambiado la frecuencia desde entonces
                else if (t.instrument != nullptr && std::none_of (tracks.begin(), tracks.end(), [&t] (const Track& x) { return x.instrument == t.instrument; }))
                    t.instrument->host.prepare (sr, maxChunk);
            }
        for (size_t i = 0; i < snapshot.tracks.size() && i < snapshot.mix.size(); ++i)
        {
            const auto& t = snapshot.tracks[i];
            const auto& mix = snapshot.mix[i];
            t.controls->volume.store (mix.volume);
            t.controls->pan.store (mix.pan);
            t.controls->mute.store (mix.mute);
            t.controls->solo.store (mix.solo);
            for (size_t k = 0; k < t.sends.size() && k < mix.sends.size(); ++k)
            {
                t.sends[k].controls->level.store (mix.sends[k].level);
                t.sends[k].controls->preFader.store (mix.sends[k].preFader);
            }
            t.chain->applyState (mix.chain);
            if (t.instrument != nullptr)
            {
                auto& mi = *t.instrument;
                auto* instrument = mi.host.getInstrument();
                if (mi.ref.program != mix.program || mi.ref.drumKit != mix.drumKit || mi.drumChannel.load() != mix.drumChannel)
                    mi.host.panic();
                if (instrument != nullptr && mi.ref.program != mix.program)
                    instrument->selectProgram (std::max (0, mix.program));
                if (instrument != nullptr && mi.ref.drumKit != mix.drumKit && mix.drumKit >= 0)
                    instrument->selectDrumKit (mix.drumKit);
                mi.ref.program = mix.program;
                mi.ref.drumKit = mix.drumKit;
                mi.drumChannel.store (mix.drumChannel);
            }
            // (si desde entonces ha cambiado de instrumento, sus mandos son otros)
            if (auto* instrument = t.instrument != nullptr ? t.instrument->host.getInstrument() : nullptr;
                instrument != nullptr && instrument->parameters().size() == mix.instrument.size())
                for (size_t k = 0; k < mix.instrument.size(); ++k)
                    instrument->setParameter (static_cast<int> (k), mix.instrument[k]);
        }
        std::map<int, std::shared_ptr<ClipFx>> restoredFx;
        for (auto& [id, saved] : snapshot.clipFx)
        {
            if (const auto live = clipFx.find (id); sr > 0.0 && (live == clipFx.end() || live->second != saved.first))
                saved.first->chain->prepare (sr, std::min (blockSize.load(), maxChunk));
            saved.first->chain->applyState (saved.second);
            restoredFx[id] = saved.first;
        }
        clipFx = std::move (restoredFx);
        trackGroups = std::move (snapshot.groups);
        masterChain->applyState (snapshot.masterChain);
        masterVolume.store (snapshot.masterVolume);
        masterAutomation = std::move (snapshot.masterAutomation);
        markers = std::move (snapshot.markers);
        if (! (snapshot.tempoMap == tempoMap))
        {
            tempoMap = snapshot.tempoMap;
            loopStart.store (snapshot.loopStart);       // el bucle se movió con el tempo
            loopEnd.store (snapshot.loopEnd);
            publishTempoMap();
        }
        {
            const juce::ScopedLock sl (prepareLock);
            tracks = std::move (snapshot.tracks);
        }
        gestures.clear();
        for (const auto& t : tracks)
            for (const auto& lane : t.automation)
                lane.touched->store (false);
        for (const auto& lane : masterAutomation)
            lane.touched->store (false);
        lastMixerKey.clear();
        rebuildArrangement();
        // Los que se habían descargado para no gastar memoria, otra vez desde su archivo
        std::vector<std::pair<int, InstrumentRef>> reload;
        for (const auto& t : tracks)
            if (t.instrument != nullptr && t.instrument->parked)
            {
                t.instrument->parked = false;
                reload.emplace_back (t.id, t.instrument->ref);
            }
        for (const auto& [id, ref] : reload)
            loadTrackInstrument (id, ref, tracks[static_cast<size_t> (trackIndexForId (id))].instrument->pendingState);
        parkOldInstruments();
        dirty = true;
        sendChangeMessage();
    }

    bool StudioEngine::undo()
    {
        if (! canUndo())
            return false;
        auto step = std::move (undoStack.back());
        undoStack.pop_back();
        redoStack.push_back (captureSnapshot (step.description));
        restoreSnapshot (std::move (step));
        return true;
    }

    bool StudioEngine::redo()
    {
        if (! canRedo())
            return false;
        auto step = std::move (redoStack.back());
        redoStack.pop_back();
        undoStack.push_back (captureSnapshot (step.description));
        restoreSnapshot (std::move (step));
        return true;
    }
}
