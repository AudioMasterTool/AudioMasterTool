// La mesa del estudio: buses y envíos, automatización, tempo, congelar pistas y deshacer.
// (El transporte, las tomas, el proyecto y la exportación están en StudioEngine.cpp.)
#include "studio/StudioEngine.h"

#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace amt::studio
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        /** Cambios seguidos del mismo mando con menos de esto entre medias son un solo paso de deshacer. */
        constexpr juce::uint32 sameGestureMs = 1000;

        /** Punto que se guarda si el mando llevaba quieto más de esto (para que la curva no se incline sola). */
        constexpr double holdSeconds = 0.03;
    }

    // =====================================================================================
    // Encaminamiento (hilo de audio)
    // =====================================================================================
    StudioEngine::PathDelays StudioEngine::pathDelays (const Arrangement& arr) noexcept
    {
        PathDelays down {};
        if (! arr.hasBuses)
            return down;
        // De abajo arriba: un bus se calcula antes que lo que le llega
        const auto order = processOrder (arr, -1);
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
            const auto down = pathDelays (*arr);
            for (size_t i = 0; i < std::min (arr->tracks.size(), down.size()); ++i)
                longest = std::max (longest, arr->tracks[i].latency() + down[i]);
        }
        return longest;
    }

    StudioEngine::SoloFlow StudioEngine::soloFlow (const Arrangement& arr) noexcept
    {
        SoloFlow flow;
        const auto order = processOrder (arr, -1);
        auto bit = [] (int i) { return 1u << static_cast<unsigned> (i); };
        for (int k = 0; k < order.count; ++k)
        {
            const int i = order.index[static_cast<size_t> (k)];
            const auto& t = arr.tracks[static_cast<size_t> (i)];
            if (t.controls->solo.load())
                flow.fromAbove |= bit (i);
            if ((flow.fromAbove & bit (i)) == 0)
                continue;
            if (t.output >= 0)
                flow.fromAbove |= bit (t.output);
            for (const auto& send : t.sends)
                flow.fromAbove |= bit (send.bus);
        }
        for (int k = order.count; --k >= 0;)
        {
            const int i = order.index[static_cast<size_t> (k)];
            const auto& t = arr.tracks[static_cast<size_t> (i)];
            bool below = t.controls->solo.load() || (t.output >= 0 && (flow.below & bit (t.output)) != 0);
            for (const auto& send : t.sends)
                below = below || (t.isBus() && (flow.below & bit (send.bus)) != 0);
            if (below && t.isBus())
                flow.below |= bit (i);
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
                case AutomationTarget::volume: t.controls->volume.store (automationValueAt (lane.points, lane.stepped, end)); break;
                case AutomationTarget::pan:    t.controls->pan.store (automationValueAt (lane.points, lane.stepped, end)); break;
                case AutomationTarget::mute:   t.controls->mute.store (automationValueAt (lane.points, lane.stepped, end) >= 0.5f); break;
                case AutomationTarget::send:   lane.level->store (automationValueAt (lane.points, lane.stepped, end)); break;
                case AutomationTarget::pedal:  pedals = true; break;
            }
        }
        if (pedals)
            t.chain->forEachSlot ([&] (fx::ChainSlot& slot, int remaining)
            {
                for (const auto& lane : t.lanes)
                    if (lane.target == AutomationTarget::pedal && lane.item == slot.getUid() && ! lane.touched->load())
                        slot.setAutomatable (lane.param, automationValueAt (lane.points, lane.stepped, pos + remaining));
            });
    }

    void StudioEngine::processMaster (const Arrangement* arr, float* left, float* right, int n, std::int64_t pos, bool isPlaying) noexcept
    {
        if (arr != nullptr && ! arr->masterLanes.empty())
        {
            const auto out = pos - masterChain->latencySamples();      // lo que sale ahora de los pedales del máster
            for (const auto& lane : arr->masterLanes)
                if (lane.target == AutomationTarget::volume && ! lane.touched->load())
                    masterVolume.store (automationValueAt (lane.points, lane.stepped, isPlaying ? out + n : pos));
            masterChain->forEachSlot ([&] (fx::ChainSlot& slot, int remaining)
            {
                for (const auto& lane : arr->masterLanes)
                    if (lane.target == AutomationTarget::pedal && lane.item == slot.getUid() && ! lane.touched->load())
                        slot.setAutomatable (lane.param, automationValueAt (lane.points, lane.stepped, isPlaying ? out + remaining : pos));
            });
        }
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
        return true;
    }

    void StudioEngine::resetForRender() noexcept
    {
        if (auto* a = arrangement.get())
        {
            for (const auto& t : a->tracks)
            {
                t.chain->reset();
                t.controls->gainLeft = t.controls->gainRight = -1.0f;   // sin rampa al empezar
                if (t.controls->outputDelay != nullptr)
                    t.controls->outputDelay->reset();
                if (t.midi != nullptr)
                {
                    // El audio está parado: se puede tocar el estado del hilo de audio
                    t.midi->host.panic();
                    t.midi->sounding.fill (false);
                    t.midi->resetLive();
                    t.midi->expectedPosition = -1;
                }
            }
            for (const auto& send : a->sends)
            {
                send->gainLeft = send->gainRight = -1.0f;
                send->delay.reset();
            }
        }
        masterChain->reset();
        masterGain = -1.0f;
    }

    void StudioEngine::resumeAfterRender()
    {
        resetForRender();
        suspended.store (false, std::memory_order_seq_cst);
        exporting.store (false);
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
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked())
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
                if (send.busId == busId)
                    return &send;
        return nullptr;
    }

    int StudioEngine::addSend (int trackIndex, int busId)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked())
            return -1;
        auto& sends = tracks[static_cast<size_t> (trackIndex)].sends;
        for (size_t i = 0; i < sends.size(); ++i)
            if (sends[i].busId == busId)
                return static_cast<int> (i);
        const int bus = trackIndexForId (busId);
        if (bus < 0 || ! tracks[static_cast<size_t> (bus)].isBus() || static_cast<int> (sends.size()) >= maxSends || routeWouldLoop (trackIndex, busId))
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
        std::erase_if (t.sends, [busId] (const Send& s) { return s.busId == busId; });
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
                                                                   const std::vector<Send>* sends)
    {
        std::vector<RtLane> out;
        for (const auto& lane : lanes)
        {
            if (! lane.active())
                continue;
            RtLane rt { lane.id.target, lane.id.item, 0, lane.stepped, lane.points, lane.touched, nullptr };
            if (lane.id.target == AutomationTarget::pedal)
            {
                const auto* slot = chain.findSlot (lane.id.item);
                rt.param = slot != nullptr ? slot->automatableIndex (lane.id.param) : -1;
                if (rt.param < 0)
                    continue;                       // el plugin aún se está cargando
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

    std::vector<StudioEngine::AutomationInfo> StudioEngine::getAutomatable (int trackIndex) const
    {
        std::vector<AutomationInfo> list;
        const auto* chain = chainOf (trackIndex);
        if (chain == nullptr)
            return list;
        list.push_back ({ { AutomationTarget::volume, 0, {} }, u ("Volumen"), 0.0f, 1.5f, false });
        if (trackIndex != masterIndex)
        {
            const auto& t = tracks[static_cast<size_t> (trackIndex)];
            list.push_back ({ { AutomationTarget::pan, 0, {} }, u ("Panorama"), -1.0f, 1.0f, false });
            list.push_back ({ { AutomationTarget::mute, 0, {} }, u ("Silencio"), 0.0f, 1.0f, true });
            for (const auto& send : t.sends)
                if (const int bus = trackIndexForId (send.busId); bus >= 0)
                    list.push_back ({ { AutomationTarget::send, send.busId, {} }, u ("Envío a ") + tracks[static_cast<size_t> (bus)].name, 0.0f, 1.5f, false });
        }
        for (int i = 0; i < chain->size(); ++i)
        {
            const auto* slot = chain->getSlot (i);
            const auto prefix = juce::String (i + 1) + ". " + slot->getName() + juce::String::fromUTF8 (" · ");
            for (const auto& p : slot->getAutomatableParams())
                list.push_back ({ { AutomationTarget::pedal, slot->getUid(), p.id },
                                  prefix + (slot->isPlugin() ? p.name : juce::String::fromUTF8 (amt::i18n::trc ("efecto", p.name.toRawUTF8()))),
                                  p.min, p.max, p.stepped });
        }
        return list;
    }

    std::optional<StudioEngine::AutomationInfo> StudioEngine::describeAutomation (int trackIndex, const AutomationId& id) const
    {
        for (auto& info : getAutomatable (trackIndex))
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
                if (! info)
                    return false;
                lane.id = id;
                lane.min = info->min;
                lane.max = info->max;
                lane.stepped = info->stepped;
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
            case AutomationTarget::pedal: break;
        }
    }

    std::int64_t StudioEngine::audiblePosition() const noexcept
    {
        // Quien mueve el mando reacciona a lo que oye, que va por detrás de lo que se está calculando
        const auto now = position.load();
        return std::max<std::int64_t> (0, playing.load() ? now - outputLatency.load() : now);
    }

    void StudioEngine::moveControl (int trackIndex, const AutomationId& id, float value)
    {
        const auto info = describeAutomation (trackIndex, id);
        if (! info || ! std::isfinite (value) || exporting.load())
            return;
        if (id.target == AutomationTarget::pedal && trackIndex != masterIndex && tracks[static_cast<size_t> (trackIndex)].isFrozen())
            return;
        value = std::clamp (value, info->min, info->max);
        // Grabando tomas no se escribe automatización: la estructura está cerrada
        const bool writing = automationWrite && ! structureLocked();
        if (isAutomated (trackIndex, id) && ! writing)
            return;
        const int trackId = trackIndex == masterIndex ? 0 : tracks[static_cast<size_t> (trackIndex)].id;
        if (! writing)
        {
            beginMixerChange (juce::String (automationKey (id.target)) + ":" + juce::String (trackId) + ":" + juce::String (id.item) + ":" + juce::String (id.param),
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
            Gesture once { trackId, id, false, 0, {} };     // un clic, la rueda del ratón, un valor escrito
            writeGesturePoint (once, value);
            setControlValue (trackIndex, id, value);
            commitGesture (once);
        }
    }

    void StudioEngine::beginControlGesture (int trackIndex, const AutomationId& id)
    {
        if (chainOf (trackIndex) == nullptr || exporting.load())
            return;
        lastMixerKey.clear();               // cada arrastre es su paso de deshacer
        if (! automationWrite || structureLocked())
            return;
        const int trackId = trackIndex == masterIndex ? 0 : tracks[static_cast<size_t> (trackIndex)].id;
        if (std::none_of (gestures.begin(), gestures.end(), [&] (const Gesture& g) { return g.trackId == trackId && g.id == id; }))
            gestures.push_back ({ trackId, id, false, 0, {} });
    }

    void StudioEngine::endControlGesture (int trackIndex, const AutomationId& id)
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
            g = Gesture { trackId, id, false, 0, {} };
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
        auto it = std::find_if (lanes->begin(), lanes->end(), [&g] (const AutomationLane& l) { return l.id == g.id; });
        if (it == lanes->end())
        {
            AutomationLane lane;
            lane.id = g.id;
            lane.min = info->min;
            lane.max = info->max;
            lane.stepped = info->stepped;
            lanes->push_back (std::move (lane));
            it = std::prev (lanes->end());
        }
        it->enabled = true;
        const auto to = g.recorded.back().position;
        if (to == g.from)
            setAutomationPoint (it->points, to, g.recorded.back().value);        // parado o un clic: un punto y ya está
        else
            writeAutomation (it->points, it->stepped, g.from, to, std::move (g.recorded), it->stepped ? 0.0f : (it->max - it->min) * 0.002f);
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
                lane.stepped = info->stepped;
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

    juce::String StudioEngine::setTempoMap (const TempoMap& map, const juce::String& description)
    {
        if (map == tempoMap)
            return {};
        if (structureLocked())
            return u ("No se puede cambiar mientras se graba o se exporta.");
        const bool move = midiFollowsTempo && hasProject();
        if (move)
            for (const auto& t : tracks)
                if (t.isMidi() && t.isFrozen())
                    return u ("La pista «") + t.name + u ("» está congelada: descongélala para que sus notas sigan al tempo.");

        if (hasProject())
            beginMixerChange ("tempo", description);
        const auto old = std::exchange (tempoMap, map);
        if (move)
        {
            const double sr = clipsSampleRate > 0.0 ? clipsSampleRate : (sampleRate.load() > 0.0 ? sampleRate.load() : 48000.0);
            // Cada posición se queda en su pulso. Las que ya caían en la rejilla (a menos de una muestra) se
            // clavan en ella: así cambiar el tempo muchas veces no las va moviendo.
            auto beatOf = [&] (double seconds)
            {
                constexpr double grid = 960.0;
                const double beat = old.beatAtSeconds (seconds);
                const double snapped = std::round (beat * grid) / grid;
                return std::abs (old.secondsAtBeat (snapped) - seconds) * sr < 0.75 ? snapped : beat;
            };
            auto movedSeconds = [&] (double seconds) { return tempoMap.secondsAtBeat (beatOf (seconds)); };
            auto moved = [&] (std::int64_t sample)
            {
                return static_cast<std::int64_t> (std::llround (movedSeconds (static_cast<double> (sample) / sr) * sr));
            };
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
                    if (t.clips.empty() && ! t.isFrozen())      // con audio, sus curvas van con el audio
                        moveLanes (t.automation);
                    continue;
                }
                moveLanes (t.automation);
                for (auto& tc : t.clips)
                {
                    const auto it = clips.find (tc.clipId);
                    if (it == clips.end() || ! it->second->isMidi())
                        continue;
                    const auto& data = *it->second;
                    // La toma entera, también lo recortado: se puede volver a estirar después
                    const double origin = static_cast<double> (tc.start - tc.offset) / sr;
                    const double newOrigin = movedSeconds (origin);
                    MidiSequence seq;
                    seq.length = movedSeconds (origin + data.midi->length) - newOrigin;
                    for (const auto& n : data.midi->notes)
                    {
                        const double start = movedSeconds (origin + n.start) - newOrigin;
                        seq.notes.push_back ({ start, std::max (minNoteLength, movedSeconds (origin + n.start + n.length) - newOrigin - start), n.pitch, n.velocity });
                    }
                    seq.normalise();
                    auto clip = makeMidiClip (std::move (seq), data.sampleRate);
                    clip->id = nextClipId();
                    clip->file = uniqueMidiFile (t.name);
                    const auto start = moved (tc.start), end = moved (tc.end());
                    const auto offset = std::max<std::int64_t> (0, start - static_cast<std::int64_t> (std::llround (newOrigin * sr)));
                    clips[clip->id] = clip;
                    pendingMidi.insert (clip->id);
                    tc.clipId = clip->id;
                    tc.start = start;
                    tc.offset = std::min (offset, std::max<std::int64_t> (0, clip->length() - 1));
                    tc.length = std::clamp<std::int64_t> (end - start, 1, clip->length() - tc.offset);
                }
            }
            moveLanes (masterAutomation);
            for (auto& m : markers)
                m.position = moved (m.position);
            loopStart.store (moved (loopStart.load()));
            loopEnd.store (moved (loopEnd.load()));
            rebuildArrangement();
        }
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
            resetForRender();
            const auto preroll = longestTrackLatency (arr);
            const auto lead = preroll - pathDelays (*arr)[static_cast<size_t> (trackIndex)];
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
        resumeAfterRender();

        if (error.isEmpty())
        {
            juce::AudioFormatManager reader;
            reader.registerBasicFormats();
            result.clip = loadClip (reader, file, sr, 0, error);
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
        pushUndo (u ("Congelar pista"));
        auto& t = tracks[static_cast<size_t> (index)];
        TrackClip placed;
        placed.clipId = render.clip->id;
        placed.length = render.clip->length();
        t.frozenClips = { placed };
        t.controls->armed.store (false);
        rebuildArrangement();
        dirty = true;
        sendChangeMessage();
        return {};
    }

    bool StudioEngine::unfreeze (int trackIndex)
    {
        if (! juce::isPositiveAndBelow (trackIndex, getNumTracks()) || structureLocked() || ! tracks[static_cast<size_t> (trackIndex)].isFrozen())
            return false;
        pushUndo (u ("Descongelar pista"));
        tracks[static_cast<size_t> (trackIndex)].frozenClips.clear();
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
            s.mix.push_back (std::move (mix));
        }
        s.markers = markers;
        s.masterAutomation = masterAutomation;
        s.masterChain = masterChain->captureState();
        s.masterVolume = masterVolume.load();
        s.tempoMap = tempoMap;
        s.loopStart = loopStart.load();
        s.loopEnd = loopEnd.load();
        return s;
    }

    void StudioEngine::pushUndo (const juce::String& description)
    {
        lastMixerKey.clear();
        undoStack.push_back (captureSnapshot (description));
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
        }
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
