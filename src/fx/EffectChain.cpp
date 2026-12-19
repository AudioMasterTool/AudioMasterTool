#include "fx/EffectChain.h"

#include <algorithm>

namespace amt::fx
{
    // =====================================================================================
    std::unique_ptr<juce::XmlElement> BuiltinSlot::saveState() const
    {
        auto xml = std::make_unique<juce::XmlElement> ("PEDAL");
        const auto& d = effect->descriptor();
        xml->setAttribute ("type", juce::String (d.id));
        xml->setAttribute ("bypass", isBypassed());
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
            plugin->processBlock (view, midi);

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
            plugin->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        setBypassed (xml.getBoolAttribute ("bypass", false));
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

    std::vector<EffectChain::PendingPlugin> EffectChain::restoreBuiltins (const juce::XmlElement& xml)
    {
        std::vector<PendingPlugin> pending;
        int position = 0;
        for (auto* child : xml.getChildIterator())
        {
            if (child->hasTagName ("PEDAL"))
            {
                if (auto slot = createBuiltinSlot (*child))
                {
                    insert (size(), std::move (slot));
                    ++position;
                }
            }
            else if (child->hasTagName ("PLUGIN"))
            {
                pending.push_back ({ position, child->getStringAttribute ("id"),
                                     std::make_unique<juce::XmlElement> (*child),
                                     child->getBoolAttribute ("bypass", false) });
            }
        }
        return pending;
    }

    void EffectChain::process (float* left, float* right, int numSamples) noexcept
    {
        const typename RtPublisher<Snapshot>::Reader reader (published);
        if (! reader)
            return;
        for (auto* slot : reader->slots)
            if (! slot->isBypassed())
                slot->process (left, right, numSamples);
    }

    int EffectChain::latencySamples() const noexcept
    {
        int total = 0;
        {
            const typename RtPublisher<Snapshot>::Reader reader (published);
            if (reader)
                for (auto* slot : reader->slots)
                    if (! slot->isBypassed())
                        total += slot->latencySamples();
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
