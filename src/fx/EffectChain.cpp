#include "fx/EffectChain.h"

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
        for (int i = 0; i < effect->numParams(); ++i)
        {
            auto* p = xml->createNewChildElement ("PARAM");
            p->setAttribute ("id", juce::String (d.params[static_cast<size_t> (i)].id));
            p->setAttribute ("value", static_cast<double> (effect->getParam (i)));
        }
        return xml;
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
        slot->setBypassed (xml.getBoolAttribute ("bypass", false));
        slot->setKeyTrack (xml.getIntAttribute ("keyTrack", ChainSlot::noKeyTrack));
        return slot;
    }

    // =====================================================================================
    PluginSlot::PluginSlot (std::unique_ptr<juce::AudioPluginInstance> instance, juce::String id)
        : plugin (std::move (instance)), identifier (std::move (id))
    {
        jassert (plugin != nullptr);
    }

    PluginSlot::~PluginSlot()
    {
        if (plugin != nullptr)
            plugin->releaseResources();
    }

    void PluginSlot::prepare (double sr, int bs)
    {
        // Se pide estéreo; si el plugin no lo acepta, se queda con su disposición por defecto.
        const auto stereo = juce::AudioChannelSet::stereo();
        juce::AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (stereo);
        layout.outputBuses.add (stereo);
        if (plugin->checkBusesLayoutSupported (layout))
            plugin->setBusesLayout (layout);

        maxBlock = std::max (bs, 32);
        plugin->setRateAndBufferSizeDetails (sr, maxBlock);
        plugin->prepareToPlay (sr, maxBlock);

        const int channels = std::max ({ 2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels() });
        buffer.setSize (channels, maxBlock, false, true, false);
        midi.ensureSize (256);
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
        const int inputs = plugin->getTotalNumInputChannels();
        const int outputs = plugin->getTotalNumOutputChannels();

        for (int offset = 0; offset < n; offset += maxBlock)
        {
            const int chunk = std::min (maxBlock, n - offset);
            buffer.clear (0, chunk);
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
    }

    juce::String MissingPluginSlot::getName() const
    {
        return state.getStringAttribute ("name", state.getStringAttribute ("id"));
    }

    std::unique_ptr<juce::XmlElement> MissingPluginSlot::saveState() const
    {
        auto xml = std::make_unique<juce::XmlElement> (state);
        xml->setAttribute ("bypass", isBypassed());
        return xml;
    }

    std::unique_ptr<juce::XmlElement> PluginSlot::saveState() const
    {
        auto xml = std::make_unique<juce::XmlElement> ("PLUGIN");
        xml->setAttribute ("id", identifier);
        xml->setAttribute ("name", plugin->getName());
        xml->setAttribute ("bypass", isBypassed());
        juce::MemoryBlock state;
        plugin->getStateInformation (state);
        xml->setAttribute ("state", state.toBase64Encoding());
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

    void EffectChain::insert (int index, std::unique_ptr<ChainSlot> slot)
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
        index = juce::jlimit (0, size(), index);
        slots.insert (slots.begin() + index, std::move (slot));
        publishSnapshot();
    }

    std::unique_ptr<ChainSlot> EffectChain::remove (int index)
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
        retired.clear();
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
            xml->addChildElement (s->saveState().release());
        return xml;
    }

    std::unique_ptr<juce::XmlElement> EffectChain::savePreset() const
    {
        auto xml = saveState();
        for (auto* pedal : xml->getChildWithTagNameIterator ("PEDAL"))
            if (pedal->getIntAttribute ("keyTrack") > 0)
                pedal->removeAttribute ("keyTrack");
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
                if (auto slot = createBuiltinSlot (*child))
                    insert (size(), std::move (slot));
            }
            else if (child->hasTagName ("PLUGIN"))
            {
                auto slot = std::make_unique<MissingPluginSlot> (*child);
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
        plugin->restoreState (*slots[static_cast<size_t> (index)]->saveState());
        insert (index, std::move (plugin));
        retired.push_back (remove (index + 1));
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
        for (auto* slot : reader->slots)
        {
            const float* keyLeft = nullptr;
            const float* keyRight = nullptr;
            if (keys != nullptr && slot->acceptsKey())
                if (const int id = slot->getKeyTrack(); id != ChainSlot::ownKeyTrack)
                    keys->getKey (id, numSamples, keyLeft, keyRight);
            slot->run (left, right, numSamples, keyLeft, keyRight);
        }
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
