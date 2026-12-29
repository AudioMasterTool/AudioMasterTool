#include "plugins/Vst3Preset.h"

#include <cstring>

namespace amt::plugins
{
    namespace
    {
        constexpr int headerSize = 48;      // "VST3", versión, 32 cifras de la clase y dónde está la lista de trozos

        /** Las funciones de JUCE para pasar XML a binario son protegidas de AudioProcessor. */
        struct Access : juce::AudioProcessor
        {
            using juce::AudioProcessor::copyXmlToBinary;
            using juce::AudioProcessor::getXmlFromBinary;
        };

        bool isClassId (const juce::String& id) { return id.length() == 32 && id.containsOnly ("0123456789abcdefABCDEF"); }
    }

    juce::String vst3ClassIdOf (juce::AudioPluginInstance& plugin)
    {
        if (const auto* remote = dynamic_cast<const Vst3Class*> (&plugin))
            return remote->getVst3ClassId();
        if (const auto* client = plugin.getVST3Client())
            if (const auto preset = client->getPreset(); preset.getSize() >= headerSize)
                if (const auto id = juce::String (static_cast<const char*> (preset.getData()) + 8, 32); isClassId (id))
                    return id.toUpperCase();
        return {};
    }

    juce::String juceIdForClass (const juce::String& classId)
    {
        if (! isClassId (classId))
            return {};
        juce::uint32 hash = 0;                      // como getHashForRange (getNormalisedTUID (...)) en JUCE
        for (int i = 0; i < 4; ++i)
            hash = hash * 31 + static_cast<juce::uint32> (classId.substring (i * 8, i * 8 + 8).getHexValue64());
        return juce::String::toHexString (static_cast<int> (hash));
    }

    juce::MemoryBlock toVstPreset (const juce::String& classId, const juce::MemoryBlock& state)
    {
        if (! isClassId (classId) || state.isEmpty())
            return {};
        const auto xml = Access::getXmlFromBinary (state.getData(), static_cast<int> (state.getSize()));
        if (xml == nullptr || ! xml->hasTagName ("VST3PluginState"))
            return {};
        struct Chunk { const char* id; juce::MemoryBlock data; };
        Chunk chunks[] { { "Comp", {} }, { "Cont", {} } };
        chunks[0].data.fromBase64Encoding (xml->getChildElementAllSubText ("IComponent", {}));
        chunks[1].data.fromBase64Encoding (xml->getChildElementAllSubText ("IEditController", {}));

        juce::MemoryOutputStream out;
        out.write ("VST3", 4);
        out.writeInt (1);
        out.write (classId.toUpperCase().toRawUTF8(), 32);
        juce::int64 end = headerSize;
        int used = 0;
        for (const auto& c : chunks)
            if (! c.data.isEmpty())
            {
                end += static_cast<juce::int64> (c.data.getSize());
                ++used;
            }
        out.writeInt64 (end);
        for (const auto& c : chunks)
            out.write (c.data.getData(), c.data.getSize());
        out.write ("List", 4);
        out.writeInt (used);
        juce::int64 at = headerSize;
        for (const auto& c : chunks)
            if (! c.data.isEmpty())
            {
                out.write (c.id, 4);
                out.writeInt64 (at);
                out.writeInt64 (static_cast<juce::int64> (c.data.getSize()));
                at += static_cast<juce::int64> (c.data.getSize());
            }
        return out.getMemoryBlock();
    }

    juce::MemoryBlock fromVstPreset (const juce::MemoryBlock& preset, juce::String& classId)
    {
        classId.clear();
        const auto size = static_cast<juce::int64> (preset.getSize());
        const auto* bytes = static_cast<const char*> (preset.getData());
        if (size < headerSize || std::memcmp (bytes, "VST3", 4) != 0)
            return {};
        const auto id = juce::String (bytes + 8, 32);
        juce::MemoryInputStream in (preset, false);
        in.setPosition (40);
        const auto list = in.readInt64();
        if (! isClassId (id) || list < headerSize || list > size - 8 || std::memcmp (bytes + list, "List", 4) != 0)
            return {};
        classId = id.toUpperCase();
        in.setPosition (list + 4);
        const int count = in.readInt();
        juce::XmlElement xml ("VST3PluginState");
        for (int i = 0; i < juce::jmin (count, 128) && in.getPosition() + 20 <= size; ++i)
        {
            char name[4];
            in.read (name, 4);
            const auto at = in.readInt64(), length = in.readInt64();
            if (at < headerSize || length < 0 || at > size || length > size - at)
                return {};
            const bool component = std::memcmp (name, "Comp", 4) == 0;
            if (component || std::memcmp (name, "Cont", 4) == 0)
                xml.createNewChildElement (component ? "IComponent" : "IEditController")
                    ->addTextElement (juce::MemoryBlock (bytes + at, static_cast<std::size_t> (length)).toBase64Encoding());
        }
        juce::MemoryBlock state;
        Access::copyXmlToBinary (xml, state);
        return state;
    }
}
