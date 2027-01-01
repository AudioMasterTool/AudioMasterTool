#include "fx/EffectChain.h"
#include "plugins/PluginBridge.h"

#include "core/Paths.h"
#include "dsp/fx/ImpulseEffect.h"
#include "fx/ImpulseFile.h"
#include "library/PortablePath.h"
#include "plugins/Vst3Preset.h"

#include <algorithm>
#include <cmath>

namespace amt::fx
{
    // =====================================================================================
    std::unique_ptr<juce::XmlElement> BuiltinSlot::saveState() const
    {
        auto xml = std::make_unique<juce::XmlElement> ("PEDAL");
        const auto& d = effect->descriptor();
        xml->setAttribute ("type", juce::String (d.id));
        xml->setAttribute ("bypass", isBypassed());
        if (getKeyTrack() != noKeyTrack)
            xml->setAttribute ("keyTrack", getKeyTrack());
        if (file.isNotEmpty())
            xml->setAttribute ("file", library::portable::toPortable (file));
        for (int i = 0; i < effect->numParams(); ++i)
        {
            auto* p = xml->createNewChildElement ("PARAM");
            p->setAttribute ("id", juce::String (d.params[static_cast<size_t> (i)].id));
            p->setAttribute ("value", static_cast<double> (effect->getParam (i)));
        }
        return xml;
    }

    bool BuiltinSlot::usesFile() const noexcept
    {
        return dynamic_cast<const dsp::fx::ImpulseEffect*> (effect.get()) != nullptr;
    }

    void BuiltinSlot::setFile (const juce::String& location)
    {
        auto* impulse = dynamic_cast<dsp::fx::ImpulseEffect*> (effect.get());
        if (impulse == nullptr || location == file)
            return;
        file = location;
        fileError.clear();
        impulse->setUserImpulse (location.isEmpty() ? nullptr : loadImpulse (fileFromPath (location), fileError));
    }

    std::vector<ChainSlot::AutomatableParam> BuiltinSlot::getAutomatableParams() const
    {
        std::vector<AutomatableParam> list;
        for (const auto& p : effect->descriptor().params)
        {
            AutomatableParam a { p.id, juce::String::fromUTF8 (p.name), p.min, p.max, p.toggle || ! p.choices.empty(), p.fixed, juce::String::fromUTF8 (p.unit), {} };
            for (const auto* c : p.choices)
                a.choices.add (juce::String::fromUTF8 (c));
            list.push_back (std::move (a));
        }
        return list;
    }

    std::unique_ptr<BuiltinSlot> createBuiltinSlot (const juce::String& effectId)
    {
        auto effect = dsp::fx::createEffect (effectId.toStdString());
        if (effect == nullptr)
            return nullptr;
        return std::make_unique<BuiltinSlot> (std::move (effect));
    }

    std::unique_ptr<BuiltinSlot> createBuiltinSlot (const juce::XmlElement& xml)
    {
        auto slot = createBuiltinSlot (xml.getStringAttribute ("type"));
        if (slot == nullptr)
            return nullptr;

        auto& effect = slot->getEffect();
        for (auto* p : xml.getChildWithTagNameIterator ("PARAM"))
        {
            const int index = effect.paramIndex (p->getStringAttribute ("id").toStdString());
            if (index >= 0)
                effect.setParam (index, static_cast<float> (p->getDoubleAttribute ("value")));
        }
        if (const auto file = xml.getStringAttribute ("file"); file.isNotEmpty())
            slot->setFile (library::portable::resolve (file));
        slot->setBypassed (xml.getBoolAttribute ("bypass", false));
        slot->setKeyTrack (xml.getIntAttribute ("keyTrack", ChainSlot::noKeyTrack));
        return slot;
    }

    // =====================================================================================
    PluginSlot::PluginSlot (std::unique_ptr<juce::AudioPluginInstance> instance, juce::String id)
        : plugin (std::move (instance)), identifier (std::move (id))
    {
        jassert (plugin != nullptr);
        // Un plugin de otro proceso ya llega con la disposición elegida (PluginWorker): aquí no cambia
        plugins::chooseLayout (*plugin, false, plugins::maxChannels);
        key = plugins::keyChannelsOf (*plugin);
        plugin->setPlayHead (&playHead);
    }

    PluginSlot::~PluginSlot()
    {
        if (plugin != nullptr)
        {
            plugin->releaseResources();
            plugin->setPlayHead (nullptr);
        }
    }

    void PluginSlot::prepare (double sr, int bs)
    {
        maxBlock = std::max (bs, 32);
        plugin->setRateAndBufferSizeDetails (sr, maxBlock);
        plugin->prepareToPlay (sr, maxBlock);

        const int channels = std::max ({ 2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels() });
        buffer.setSize (channels, maxBlock, false, true, false);
        midi.ensureSize (256);
    }

    namespace
    {
        std::string pluginParamId (const juce::AudioProcessorParameter& p)
        {
            if (const auto* hosted = dynamic_cast<const juce::HostedAudioProcessorParameter*> (&p))
                return hosted->getParameterID().toStdString();
            return std::to_string (p.getParameterIndex());
        }
    }

    std::vector<ChainSlot::AutomatableParam> PluginSlot::getAutomatableParams() const
    {
        std::vector<AutomatableParam> list;
        for (const auto* p : plugin->getParameters())
            if (p->isAutomatable())
                list.push_back ({ pluginParamId (*p), p->getName (40), 0.0f, 1.0f, p->isBoolean() || p->isDiscrete(), false, {}, {} });
        return list;
    }

    int PluginSlot::automatableIndex (const std::string& id) const
    {
        const auto& params = plugin->getParameters();
        for (int i = 0; i < params.size(); ++i)
            if (pluginParamId (*params[i]) == id)
                return i;
        return -1;
    }

    void PluginSlot::setAutomatable (int index, float value) noexcept
    {
        const auto& params = plugin->getParameters();
        if (juce::isPositiveAndBelow (index, params.size()) && std::abs (params.getUnchecked (index)->getValue() - value) > 0.0f)
            params.getUnchecked (index)->setValue (value);
    }

    float PluginSlot::getAutomatable (int index) const noexcept
    {
        const auto& params = plugin->getParameters();
        return juce::isPositiveAndBelow (index, params.size()) ? params.getUnchecked (index)->getValue() : 0.0f;
    }

    void PluginSlot::reset() noexcept
    {
        plugin->reset();
    }

    void PluginSlot::process (float* l, float* r, int n) noexcept
    {
        if (maxBlock <= 0)
            return;

        const bool mono = l == r;
        const int inputs = plugin->getMainBusNumInputChannels();
        const int outputs = plugin->getMainBusNumOutputChannels();

        for (int offset = 0; offset < n; offset += maxBlock)
        {
            const int chunk = std::min (maxBlock, n - offset);
            buffer.clear (0, chunk);
            if (key.count > 0)
            {
                // Sin otra pista elegida como clave, la suya propia
                const float* kl = (keyLeft != nullptr ? keyLeft : l) + offset;
                const float* kr = (keyLeft != nullptr ? (keyRight != nullptr ? keyRight : keyLeft) : r) + offset;
                buffer.copyFrom (key.first, 0, kl, chunk);
                if (key.count > 1)
                    buffer.copyFrom (key.first + 1, 0, kr, chunk);
                else
                {
                    buffer.addFrom (key.first, 0, kr, chunk);
                    buffer.applyGain (key.first, 0, chunk, 0.5f);
                }
            }
            playHead.set (song, songAhead + offset);
            buffer.copyFrom (0, 0, l + offset, chunk);
            if (inputs > 1)
                buffer.copyFrom (1, 0, r + offset, chunk);
            else if (! mono)
            {
                buffer.addFrom (0, 0, r + offset, chunk);
                buffer.applyGain (0, 0, chunk, 0.5f);
            }

            juce::AudioBuffer<float> view (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), chunk);
            midi.clear();
            {
                // Como el reproductor de JUCE: el plugin no procesa mientras la interfaz le cambia el estado
                // (cargar un preset, restaurar el proyecto) ni si se ha suspendido. En ese caso el bloque pasa sin
                // procesar en vez de esperar (el hilo de audio no se bloquea nunca).
                const juce::ScopedTryLock lock (plugin->getCallbackLock());
                if (lock.isLocked() && ! plugin->isSuspended())
                    plugin->processBlock (view, midi);
            }

            // Un plugin que devuelve valores no finitos (NaN, infinito) dejaría mudos o rotos los filtros y
            // medidores de detrás hasta reiniciar: ese trozo se cambia por silencio.
            for (int c = 0; c < std::min (outputs, buffer.getNumChannels()); ++c)
            {
                const float* d = buffer.getReadPointer (c);
                float sum = 0.0f;
                for (int i = 0; i < chunk; ++i)
                    sum += d[i] * 0.0f;               // 0 salvo que haya algún NaN o infinito
                if (! std::isfinite (sum))
                    buffer.clear (c, 0, chunk);
            }

            if (outputs <= 0)
                continue;

            if (mono)
            {
                juce::FloatVectorOperations::copy (l + offset, buffer.getReadPointer (0), chunk);
                if (outputs > 1)
                {
                    juce::FloatVectorOperations::add (l + offset, buffer.getReadPointer (1), chunk);
                    juce::FloatVectorOperations::multiply (l + offset, 0.5f, chunk);
                }
            }
            else
            {
                juce::FloatVectorOperations::copy (l + offset, buffer.getReadPointer (0), chunk);
                juce::FloatVectorOperations::copy (r + offset, buffer.getReadPointer (outputs > 1 ? 1 : 0), chunk);
            }
        }
        songAhead += n;         // un run() largo llega en varios trozos seguidos
    }

    // =====================================================================================
    namespace
    {
        int nextMissingToken()
        {
            static int last = 0;        // solo hilo de interfaz
            return ++last;
        }
    }

    MissingPluginSlot::MissingPluginSlot (const juce::XmlElement& savedState)
        : state (savedState), token (nextMissingToken())
    {
        setBypassed (savedState.getBoolAttribute ("bypass", false));
        setKeyTrack (savedState.getIntAttribute ("keyTrack", noKeyTrack));
    }

    juce::String MissingPluginSlot::getName() const
    {
        return state.getStringAttribute ("name", state.getStringAttribute ("id"));
    }

    std::unique_ptr<juce::XmlElement> MissingPluginSlot::saveState() const
    {
        auto xml = std::make_unique<juce::XmlElement> (state);
        xml->setAttribute ("bypass", isBypassed());
        if (getKeyTrack() != noKeyTrack)
            xml->setAttribute ("keyTrack", getKeyTrack());
        else
            xml->removeAttribute ("keyTrack");
        return xml;
    }

    std::unique_ptr<juce::XmlElement> PluginSlot::saveState() const
    {
        auto xml = std::make_unique<juce::XmlElement> ("PLUGIN");
        xml->setAttribute ("id", identifier);
        xml->setAttribute ("name", plugin->getName());
        xml->setAttribute ("bypass", isBypassed());
        if (getKeyTrack() != noKeyTrack)
            xml->setAttribute ("keyTrack", getKeyTrack());
        juce::MemoryBlock state;
        plugin->getStateInformation (state);
        xml->setAttribute ("state", state.toBase64Encoding());
        if (classId.isEmpty())
            classId = plugins::vst3ClassIdOf (*plugin);
        if (classId.isNotEmpty())
            xml->setAttribute ("class", classId);           // para reconocerlo en otros programas (DAWproject)
        return xml;
    }

    void PluginSlot::restoreState (const juce::XmlElement& xml)
    {
        juce::MemoryBlock state;
        if (state.fromBase64Encoding (xml.getStringAttribute ("state")) && state.getSize() > 0)
        {
            const juce::ScopedLock lock (plugin->getCallbackLock());   // el audio deja pasar ese bloque sin procesar
            plugin->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        }
        setBypassed (xml.getBoolAttribute ("bypass", false));
        setKeyTrack (xml.getIntAttribute ("keyTrack", noKeyTrack));
    }

    // =====================================================================================
    void ChainSlot::prepareBypass (double sampleRate, int maxBlockSize)
    {
        chunkCapacity = std::max (512, maxBlockSize);
        dryLeft.assign (static_cast<size_t> (chunkCapacity), 0.0f);
        dryRight.assign (static_cast<size_t> (chunkCapacity), 0.0f);
        // Sitio para el retardo actual con margen (un plugin puede cambiarlo); al menos 1 s.
        const int capacity = std::max (static_cast<int> (sampleRate > 0.0 ? sampleRate : 48000.0),
                                       2 * std::max (0, latencySamples()) + chunkCapacity);
        delayLeft.assign (static_cast<size_t> (capacity), 0.0f);
        delayRight.assign (static_cast<size_t> (capacity), 0.0f);
        delayPos = 0;
        mixStep = static_cast<float> (1.0 / std::max (1.0, bypassFadeSeconds * (sampleRate > 0.0 ? sampleRate : 48000.0)));
        mix = -1.0f;
        warmup = 0;
    }

    void ChainSlot::run (float* left, float* right, int numSamples, const float* keyLeft, const float* keyRight) noexcept
    {
        if (chunkCapacity <= 0)
        {
            // Sin preparar (no debería pasar): comportamiento simple
            if (! isBypassed())
            {
                setKeyInput (keyLeft, keyRight);
                process (left, right, numSamples);
            }
            return;
        }
        const bool mono = left == right;
        for (int offset = 0; offset < numSamples; offset += chunkCapacity)
        {
            const int n = std::min (chunkCapacity, numSamples - offset);
            setKeyInput (keyLeft != nullptr ? keyLeft + offset : nullptr, keyRight != nullptr ? keyRight + offset : nullptr);
            runChunk (left + offset, mono ? left + offset : right + offset, n, mono);
        }
    }

    void ChainSlot::runChunk (float* left, float* right, int n, bool mono) noexcept
    {
        const bool wantOn = ! isBypassed();
        if (mix < 0.0f)
            mix = wantOn ? 1.0f : 0.0f;       // primer bloque: sin fundido

        // Entrada retrasada lo que retrasa el pedal (la señal que suena puenteado)
        const int size = static_cast<int> (delayLeft.size());
        const int latency = std::clamp (latencySamples(), 0, size - 1);
        for (int i = 0; i < n; ++i)
        {
            delayLeft[static_cast<size_t> (delayPos)] = left[i];
            if (! mono)
                delayRight[static_cast<size_t> (delayPos)] = right[i];
            int read = delayPos - latency;
            if (read < 0)
                read += size;
            dryLeft[static_cast<size_t> (i)] = delayLeft[static_cast<size_t> (read)];
            if (! mono)
                dryRight[static_cast<size_t> (i)] = delayRight[static_cast<size_t> (read)];
            if (++delayPos >= size)
                delayPos = 0;
        }

        // Puenteado del todo: solo la entrada retrasada, sin procesar
        if (! wantOn && mix <= 0.0f)
        {
            std::copy (dryLeft.begin(), dryLeft.begin() + n, left);
            if (! mono)
                std::copy (dryRight.begin(), dryRight.begin() + n, right);
            // Al volver, el pedal empieza limpio y procesa su retardo antes de oírse
            warmup = -1;
            return;
        }

        if (warmup < 0)
        {
            if (! isPlugin())
                reset();                       // los incluidos no reservan ni bloquean al reiniciar
            warmup = latency + 64;
        }

        process (left, right, n);              // en el sitio: ahora left/right son la salida del pedal

        if (warmup > 0)
        {
            // Aún no tiene un retardo completo de señal nueva: se sigue oyendo la entrada
            const int quiet = std::min (warmup, n);
            std::copy (dryLeft.begin(), dryLeft.begin() + quiet, left);
            if (! mono)
                std::copy (dryRight.begin(), dryRight.begin() + quiet, right);
            warmup -= quiet;
            if (quiet == n)
                return;
            // Después, fundido hacia lo que se pida ahora (puede haberse vuelto a puentear mientras)
            const float target = wantOn ? 1.0f : 0.0f;
            for (int i = quiet; i < n; ++i)
            {
                mix = target > mix ? std::min (target, mix + mixStep) : std::max (target, mix - mixStep);
                left[i] = left[i] * mix + dryLeft[static_cast<size_t> (i)] * (1.0f - mix);
                if (! mono)
                    right[i] = right[i] * mix + dryRight[static_cast<size_t> (i)] * (1.0f - mix);
            }
            return;
        }

        if (wantOn && mix >= 1.0f)
            return;                            // activo del todo: tal cual

        // Fundido entre el pedal y la entrada retrasada (mismo instante en las dos)
        const float target = wantOn ? 1.0f : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            mix = target > mix ? std::min (target, mix + mixStep) : std::max (target, mix - mixStep);
            left[i] = left[i] * mix + dryLeft[static_cast<size_t> (i)] * (1.0f - mix);
            if (! mono)
                right[i] = right[i] * mix + dryRight[static_cast<size_t> (i)] * (1.0f - mix);
        }
    }

    // =====================================================================================
    EffectChain::~EffectChain()
    {
        published.publish (nullptr);
    }

    void EffectChain::prepare (double sr, int bs)
    {
        const juce::ScopedLock sl (prepareLock);
        sampleRate = sr;
        blockSize = bs;
        for (auto& s : slots)
        {
            s->prepare (sr, bs);
            s->prepareBypass (sr, bs);
            s->reset();
        }
    }

    ChainSlot* EffectChain::getSlot (int index) const noexcept
    {
        return juce::isPositiveAndBelow (index, size()) ? slots[static_cast<size_t> (index)].get() : nullptr;
    }

    ChainSlot* EffectChain::findSlot (int uid) const noexcept
    {
        for (const auto& s : slots)
            if (s->uid == uid && uid > 0)
                return s.get();
        return nullptr;
    }

    void EffectChain::insert (int index, std::shared_ptr<ChainSlot> slot)
    {
        if (slot == nullptr)
            return;

        const juce::ScopedLock sl (prepareLock);
        if (sampleRate > 0.0)
        {
            slot->prepare (sampleRate, blockSize);
            slot->prepareBypass (sampleRate, blockSize);
            slot->reset();
        }
        if (slot->uid <= 0 || findSlot (slot->uid) != nullptr)
            slot->uid = lastUid + 1;
        lastUid = std::max (lastUid, slot->uid);
        index = juce::jlimit (0, size(), index);
        slots.insert (slots.begin() + index, std::move (slot));
        publishSnapshot();
    }

    std::shared_ptr<ChainSlot> EffectChain::remove (int index)
    {
        if (! juce::isPositiveAndBelow (index, size()))
            return nullptr;

        const juce::ScopedLock sl (prepareLock);
        auto slot = std::move (slots[static_cast<size_t> (index)]);
        slots.erase (slots.begin() + index);
        publishSnapshot();      // tras esto el lector ya no lo usa
        return slot;
    }

    void EffectChain::move (int from, int to)
    {
        if (! juce::isPositiveAndBelow (from, size()))
            return;
        to = juce::jlimit (0, size() - 1, to);
        if (from == to)
            return;

        const juce::ScopedLock sl (prepareLock);
        auto slot = std::move (slots[static_cast<size_t> (from)]);
        slots.erase (slots.begin() + from);
        slots.insert (slots.begin() + to, std::move (slot));
        publishSnapshot();
    }

    void EffectChain::clear()
    {
        const juce::ScopedLock sl (prepareLock);
        published.publish (nullptr);
        slots.clear();
    }

    EffectChain::State EffectChain::captureState() const
    {
        State state;
        for (const auto& s : slots)
        {
            State::Item item { s, s->isBypassed(), s->getKeyTrack(), {}, s->getFile() };
            if (const auto* builtin = dynamic_cast<const BuiltinSlot*> (s.get()))
                for (int i = 0; i < static_cast<int> (builtin->getAutomatableParams().size()); ++i)
                    item.values.push_back (s->getAutomatable (i));
            state.items.push_back (std::move (item));
        }
        return state;
    }

    void EffectChain::applyState (const State& state)
    {
        const juce::ScopedLock sl (prepareLock);
        std::vector<std::shared_ptr<ChainSlot>> next;
        for (const auto& item : state.items)
        {
            auto slot = item.slot;
            if (const auto* missing = dynamic_cast<const MissingPluginSlot*> (slot.get()); missing != nullptr && missing->replacement != nullptr)
                slot = missing->replacement;        // el plugin terminó de cargar después de esa foto
            // Los que vuelven se preparan antes de que el audio los use
            if (std::find (slots.begin(), slots.end(), slot) == slots.end() && sampleRate > 0.0)
            {
                slot->prepare (sampleRate, blockSize);
                slot->prepareBypass (sampleRate, blockSize);
                slot->reset();
            }
            slot->setBypassed (item.bypassed);
            slot->setKeyTrack (item.keyTrack);
            for (size_t i = 0; i < item.values.size(); ++i)
                slot->setAutomatable (static_cast<int> (i), item.values[i]);
            slot->setFile (item.file);
            next.push_back (std::move (slot));
        }
        if (next != slots)
        {
            std::swap (next, slots);
            publishSnapshot();          // después de esto el audio ya no usa los que se van
        }
    }

    void EffectChain::publishSnapshot()
    {
        auto snapshot = std::make_unique<Snapshot>();
        for (auto& s : slots)
            snapshot->slots.push_back (s.get());
        published.publish (std::move (snapshot));
    }

    std::unique_ptr<juce::XmlElement> EffectChain::saveState() const
    {
        auto xml = std::make_unique<juce::XmlElement> ("CHAIN");
        for (auto& s : slots)
        {
            auto pedal = s->saveState();
            pedal->setAttribute ("uid", s->uid);
            xml->addChildElement (pedal.release());
        }
        return xml;
    }

    std::unique_ptr<juce::XmlElement> EffectChain::savePreset() const
    {
        auto xml = saveState();
        for (auto* pedal : xml->getChildIterator())
            if (pedal->getIntAttribute ("keyTrack") > 0)
                pedal->removeAttribute ("keyTrack");
        for (auto* pedal : xml->getChildIterator())
            pedal->removeAttribute ("uid");
        return xml;
    }

    void EffectChain::remapKeyTracks (const std::function<int (int)>& newIdFor)
    {
        for (auto& s : slots)
            if (const int id = s->getKeyTrack(); id > 0)
                s->setKeyTrack (newIdFor (id));
    }

    std::vector<int> EffectChain::getKeyTracks() const
    {
        std::vector<int> ids;
        for (const auto& s : slots)
            if (const int id = s->getKeyTrack(); id > 0)
                ids.push_back (id);
        return ids;
    }

    std::vector<EffectChain::PendingPlugin> EffectChain::restoreBuiltins (const juce::XmlElement& xml)
    {
        std::vector<PendingPlugin> pending;
        for (auto* child : xml.getChildIterator())
        {
            if (child->hasTagName ("PEDAL"))
            {
                if (std::shared_ptr<ChainSlot> slot = createBuiltinSlot (*child))
                {
                    slot->uid = child->getIntAttribute ("uid", 0);
                    insert (size(), std::move (slot));
                }
            }
            else if (child->hasTagName ("PLUGIN"))
            {
                auto slot = std::make_shared<MissingPluginSlot> (*child);
                slot->uid = child->getIntAttribute ("uid", 0);
                const int token = slot->getToken();
                insert (size(), std::move (slot));
                pending.push_back ({ token, child->getStringAttribute ("id"),
                                     std::make_unique<juce::XmlElement> (*child),
                                     child->getBoolAttribute ("bypass", false) });
            }
        }
        return pending;
    }

    int EffectChain::indexOfMissing (int token) const noexcept
    {
        for (int i = 0; i < size(); ++i)
            if (const auto* missing = dynamic_cast<const MissingPluginSlot*> (slots[static_cast<size_t> (i)].get()))
                if (missing->getToken() == token)
                    return i;
        return -1;
    }

    bool EffectChain::resolvePlugin (int token, std::unique_ptr<PluginSlot> plugin)
    {
        const int index = indexOfMissing (token);
        if (index < 0 || plugin == nullptr)
            return false;                       // se quitó o se cambió de preset mientras cargaba
        std::shared_ptr<ChainSlot> loaded = std::move (plugin);
        auto hole = std::static_pointer_cast<MissingPluginSlot> (slots[static_cast<size_t> (index)]);
        static_cast<PluginSlot&> (*loaded).restoreState (*hole->saveState());
        const juce::ScopedLock sl (prepareLock);
        remove (index);
        loaded->uid = hole->uid;                // la automatización de sus mandos sigue siendo suya
        insert (index, loaded);
        hole->replacement = std::move (loaded);
        return true;
    }

    void EffectChain::failPlugin (int token, const juce::String& error)
    {
        if (const int index = indexOfMissing (token); index >= 0)
            static_cast<MissingPluginSlot*> (slots[static_cast<size_t> (index)].get())->setError (error);
    }

    void EffectChain::process (float* left, float* right, int numSamples, const KeySource* keys) noexcept
    {
        const typename RtPublisher<Snapshot>::Reader reader (published);
        if (! reader)
            return;
        int ahead = 0;
        for (const auto* slot : reader->slots)
            ahead += slot->latencySamples();
        for (auto* slot : reader->slots)
        {
            const float* keyLeft = nullptr;
            const float* keyRight = nullptr;
            if (keys != nullptr && slot->acceptsKey())
                if (const int id = slot->getKeyTrack(); id != ChainSlot::ownKeyTrack)
                    keys->getKey (id, numSamples, keyLeft, keyRight);
            const int own = slot->latencySamples();
            slot->setTransport (song, ahead);
            slot->run (left, right, numSamples, keyLeft, keyRight);
            ahead -= own;
        }
        song.finish();
    }

    void EffectChain::settle()
    {
        const juce::ScopedLock sl (prepareLock);
        for (const auto& slot : slots)
            slot->settle();
    }

    void EffectChain::advance (double seconds) noexcept
    {
        const typename RtPublisher<Snapshot>::Reader reader (published);
        if (reader)
            for (auto* slot : reader->slots)
                slot->advance (seconds);
    }

    int EffectChain::latencySamples() const noexcept
    {
        int total = 0;
        {
            const typename RtPublisher<Snapshot>::Reader reader (published);
            if (reader)
                for (auto* slot : reader->slots)
                    total += slot->latencySamples();   // también puenteados: el retardo no cambia
        }
        reportedLatency.store (total, std::memory_order_relaxed);
        return total;
    }

    void EffectChain::reset() noexcept
    {
        const typename RtPublisher<Snapshot>::Reader reader (published);
        if (reader)
            for (auto* slot : reader->slots)
                slot->reset();
    }
}
