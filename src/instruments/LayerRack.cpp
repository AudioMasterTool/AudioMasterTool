#include "instruments/LayerRack.h"

namespace amt::instruments
{
    LayerRack::LayerRack()
    {
        routed.ensureSize (64 * 1024);
        for (auto& layer : layers)
            for (auto& channel : layer.sounding)
                channel.fill (-1);
    }

    void LayerRack::prepare (double sampleRate, int maxBlockSize)
    {
        for (auto& layer : layers)
        {
            layer.host.prepare (sampleRate, maxBlockSize);
            layer.forgetNotes.store (true);
        }
    }

    void LayerRack::setRange (int layer, int lowKey, int highKey) noexcept
    {
        auto& l = layers[index (layer)];
        lowKey = juce::jlimit (0, 127, lowKey);
        l.low.store (lowKey);
        l.high.store (juce::jlimit (lowKey, 127, highKey));
    }

    void LayerRack::setOctave (int layer, int octaves) noexcept
    {
        layers[index (layer)].octave.store (juce::jlimit (-maxOctaveShift, maxOctaveShift, octaves));
    }

    void LayerRack::setMuted (int layer, bool shouldBeMuted) noexcept
    {
        auto& l = layers[index (layer)];
        if (l.muted.exchange (shouldBeMuted) != shouldBeMuted && shouldBeMuted)
        {
            l.forgetNotes.store (true);
            l.host.panic();
        }
    }

    std::unique_ptr<Instrument> LayerRack::clearLayer (int layer)
    {
        auto& l = layers[index (layer)];
        auto previous = l.host.setInstrument (nullptr);
        l.forgetNotes.store (true);
        l.low.store (0);
        l.high.store (127);
        l.octave.store (0);
        l.muted.store (false);
        return previous;
    }

    void LayerRack::playDirect (int layer, int note, int velocity)
    {
        midi::MidiEvent e;
        e.size = 3;
        e.data[0] = static_cast<std::uint8_t> (velocity > 0 ? 0x90 : 0x80);
        e.data[1] = static_cast<std::uint8_t> (juce::jlimit (0, 127, note));
        e.data[2] = static_cast<std::uint8_t> (juce::jlimit (0, 127, velocity));
        layers[index (layer)].direct.push (e);
    }

    void LayerRack::panic() noexcept
    {
        for (auto& layer : layers)
        {
            layer.forgetNotes.store (true);
            layer.host.panic();
        }
    }

    float LayerRack::consumeOutputPeak() noexcept
    {
        float peak = 0.0f;
        for (auto& layer : layers)
            peak = juce::jmax (peak, layer.host.consumeOutputPeak());
        return peak;
    }

    void LayerRack::route (Layer& layer, const juce::MidiBuffer& midi) noexcept
    {
        routed.clear();

        if (layer.forgetNotes.exchange (false))
            for (auto& channel : layer.sounding)
                channel.fill (-1);

        layer.direct.popAll ([this] (const midi::MidiEvent& e) { routed.addEvent (e.data, e.size, 0); });

        const int low = layer.low.load();
        const int high = layer.high.load();
        const int shift = 12 * layer.octave.load();
        const bool muted = layer.muted.load();

        for (const auto metadata : midi)
        {
            const auto* data = metadata.data;
            const int size = metadata.numBytes;
            if (data == nullptr || size <= 0)
                continue;

            const int type = data[0] & 0xf0;
            const auto channel = static_cast<std::uint8_t> (data[0] & 0x0f);

            if (size < 3 || (type != 0x80 && type != 0x90 && type != 0xa0))
            {
                routed.addEvent (data, size, metadata.samplePosition);
                continue;
            }

            const int key = data[1] & 0x7f;
            auto& slot = layer.sounding[channel][static_cast<std::size_t> (key)];
            const auto send = [&] (int status, int note, int value)
            {
                const std::uint8_t bytes[3] = { static_cast<std::uint8_t> (status | channel), static_cast<std::uint8_t> (note),
                                                static_cast<std::uint8_t> (value) };
                routed.addEvent (bytes, 3, metadata.samplePosition);
            };

            if (type == 0xa0)
            {
                if (slot >= 0)
                    send (0xa0, slot, data[2]);
                continue;
            }

            // La tecla se suelta (o se vuelve a pulsar): se apaga la nota con la que sonó, aunque
            // mientras tanto hayan cambiado el tramo o la octava.
            const int note = key + shift;
            const bool on = type == 0x90 && data[2] > 0;
            const bool plays = on && ! muted && key >= low && key <= high && note >= 0 && note <= 127;

            if (slot >= 0 && ! (plays && slot == note))
            {
                send (0x80, slot, on ? 0 : data[2] & 0x7f);
                slot = -1;
            }
            if (plays)
            {
                send (0x90, note, data[2]);
                slot = static_cast<std::int8_t> (note);
            }
        }
    }

    void LayerRack::process (float* const* outputs, int numOutputs, int numSamples, const juce::MidiBuffer& midi) noexcept
    {
        for (auto& layer : layers)
        {
            route (layer, midi);
            layer.host.process (outputs, numOutputs, numSamples, routed);
        }
    }
}
