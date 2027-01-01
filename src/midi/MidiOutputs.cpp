#include "midi/MidiOutputs.h"

#include "midi/MidiEventQueue.h"

#include <algorithm>

namespace amt::midi
{
    namespace
    {
        struct SystemDevice final : MidiOutputs::Device
        {
            explicit SystemDevice (std::unique_ptr<juce::MidiOutput> o) : output (std::move (o)) {}
            void send (const std::uint8_t* data, int size) override { output->sendMessageNow (juce::MidiMessage (data, size)); }
            std::unique_ptr<juce::MidiOutput> output;
        };
    }

    MidiOutputs::MidiOutputs()
        : juce::Thread ("AMT salida MIDI"),
          opener ([] (const juce::String& identifier) -> std::unique_ptr<Device>
          {
              if (auto output = juce::MidiOutput::openDevice (identifier))
                  return std::make_unique<SystemDevice> (std::move (output));
              return nullptr;
          })
    {
    }

    MidiOutputs::~MidiOutputs()
    {
        signalThreadShouldExit();
        wake.signal();
        stopThread (2000);
        const std::scoped_lock sl (lock);
        for (auto& p : ports)
            for (int c = 0; c < 16; ++c)
                quiet (*p, c);
    }

    // =====================================================================================
    // Hilo de interfaz
    // =====================================================================================
    int MidiOutputs::portFor (const juce::String& identifier, const juce::String& name)
    {
        if (identifier.isEmpty() && name.isEmpty())
            return 0;
        // Windows puede dar otro identificador al mismo aparato en otro conector: entonces, el del mismo nombre
        auto wanted = identifier;
        const auto isPresent = [this] (const juce::String& id) { return std::any_of (present.begin(), present.end(), [&id] (const auto& d) { return d.identifier == id; }); };
        if (! isPresent (identifier))
            for (const auto& d : present)
                if (d.name == name)
                {
                    wanted = d.identifier;
                    break;
                }
        const std::scoped_lock sl (lock);
        for (std::size_t i = 0; i < ports.size(); ++i)
            if (ports[i]->identifier == wanted)
                return static_cast<int> (i) + 1;
        auto port = std::make_unique<Port>();
        port->identifier = wanted;
        port->name = name;
        ports.push_back (std::move (port));
        return static_cast<int> (ports.size());
    }

    void MidiOutputs::devicesChanged (const juce::Array<juce::MidiDeviceInfo>& available)
    {
        present = available;
        openAndClose();
    }

    juce::StringArray MidiOutputs::getProblems() const
    {
        juce::StringArray names;
        const std::scoped_lock sl (lock);
        for (const auto& p : ports)
            if (p->failed)
                names.add (p->name);
        return names;
    }

    void MidiOutputs::setClockPorts (const std::vector<juce::MidiDeviceInfo>& wanted)
    {
        std::vector<int> numbers;
        for (const auto& d : wanted)
            numbers.push_back (portFor (d.identifier, d.name));
        {
            const std::scoped_lock sl (lock);
            for (std::size_t i = 0; i < ports.size(); ++i)
                ports[i]->clock = std::find (numbers.begin(), numbers.end(), static_cast<int> (i) + 1) != numbers.end();
        }
        clockWanted.store (! numbers.empty());
        openAndClose();
    }

    bool MidiOutputs::sendsClock (const juce::String& identifier) const
    {
        const std::scoped_lock sl (lock);
        return std::any_of (ports.begin(), ports.end(), [&identifier] (const auto& p) { return p->clock && p->identifier == identifier; });
    }

    void MidiOutputs::usePorts (const std::vector<int>& numbers)
    {
        {
            const std::scoped_lock sl (lock);
            for (std::size_t i = 0; i < ports.size(); ++i)
                ports[i]->used = std::find (numbers.begin(), numbers.end(), static_cast<int> (i) + 1) != numbers.end();
        }
        openAndClose();
    }

    void MidiOutputs::openAndClose()
    {
        // Abrir y cerrar puede tardar: fuera del cerrojo, para que el hilo que manda no se pare
        struct Change { std::size_t index; bool open; juce::String identifier; };
        std::vector<Change> changes;
        {
            const std::scoped_lock sl (lock);
            for (std::size_t i = 0; i < ports.size(); ++i)
            {
                auto& p = *ports[i];
                const bool here = std::any_of (present.begin(), present.end(), [&p] (const auto& d) { return d.identifier == p.identifier; });
                const bool wanted = (p.used || p.clock) && here;
                if (! wanted)
                    p.failed = false;
                if (wanted != (p.device != nullptr))
                    changes.push_back ({ i, wanted, p.identifier });
            }
        }
        for (const auto& c : changes)
        {
            auto device = c.open ? opener (c.identifier) : nullptr;
            const std::scoped_lock sl (lock);
            auto& p = *ports[c.index];
            if (! c.open)
                for (int channel = 0; channel < 16; ++channel)
                    quiet (p, channel);
            p.failed = c.open && device == nullptr;
            std::swap (p.device, device);           // el de antes se cierra al salir de aquí
        }
        bool open = false;
        {
            const std::scoped_lock sl (lock);
            open = std::any_of (ports.begin(), ports.end(), [] (const auto& p) { return p->device != nullptr; });
        }
        anyOpen.store (open);
        if (open && ! isThreadRunning())
            startThread (juce::Thread::Priority::highest);
        wake.signal();
    }

    void MidiOutputs::silenceAll()
    {
        if (! anyOpen.load())
            return;
        allQuiet.store (true);
        wake.signal();
    }

    // =====================================================================================
    // Hilo de audio
    // =====================================================================================
    void MidiOutputs::push (const Item& item) noexcept
    {
        if (! anyOpen.load (std::memory_order_relaxed))
            return;
        const auto at = head.load (std::memory_order_relaxed);
        if (at - tail.load (std::memory_order_acquire) >= capacity)
            return;                                 // el hilo que manda lleva parado mucho rato
        queue[at & (capacity - 1)] = item;
        head.store (at + 1, std::memory_order_release);
    }

    void MidiOutputs::send (int port, int sample, const std::uint8_t* data, int size) noexcept
    {
        if (size < 1 || size > 3)
            return;
        Item item { std::max (1.0e-3, blockTime + sample * samplesToMs + offset.load (std::memory_order_relaxed)), static_cast<std::int16_t> (port), static_cast<std::uint8_t> (size), {} };
        std::copy (data, data + size, item.data);
        push (item);
    }

    void MidiOutputs::sendNow (int port, const std::uint8_t* data, int size) noexcept
    {
        if (size < 1 || size > 3)
            return;
        Item item { 0.0, static_cast<std::int16_t> (port), static_cast<std::uint8_t> (size), {} };
        std::copy (data, data + size, item.data);
        push (item);
    }

    void MidiOutputs::sendClock (int sample, const std::uint8_t* data, int size) noexcept
    {
        if (hasClock())
            send (everyClock, sample, data, size);
    }

    void MidiOutputs::silence (int port, int channel) noexcept
    {
        push ({ 0.0, static_cast<std::int16_t> (port), 0, { static_cast<std::uint8_t> (channel & 15), 0, 0 } });
    }

    // =====================================================================================
    // Hilo que manda
    // =====================================================================================
    void MidiOutputs::run()
    {
        waiting.reserve (4096);
        while (! threadShouldExit())
        {
            if (allQuiet.exchange (false))
            {
                tail.store (head.load (std::memory_order_acquire), std::memory_order_release);
                waiting.clear();
                const std::scoped_lock sl (lock);
                for (auto& p : ports)
                    for (int c = 0; c < 16; ++c)
                        quiet (*p, c);
            }

            const auto end = head.load (std::memory_order_acquire);
            for (auto at = tail.load (std::memory_order_relaxed); at != end; ++at)
            {
                const auto item = queue[at & (capacity - 1)];
                tail.store (at + 1, std::memory_order_release);
                if (item.due > 0.0)
                {
                    // Detrás de lo que tenga la misma hora: el orden en que se mandó se respeta
                    waiting.insert (std::upper_bound (waiting.begin(), waiting.end(), item, [] (const Item& a, const Item& b) { return a.due < b.due; }), item);
                    continue;
                }
                if (item.size == 0)         // silenciar: lo que estaba por salir en ese canal, tampoco
                    std::erase_if (waiting, [&item] (const Item& w) { return w.port == item.port && (w.data[0] & 0x0f) == item.data[0]; });
                deliver (item);
            }

            const double now = juce::Time::getMillisecondCounterHiRes();
            std::size_t ready = 0;
            while (ready < waiting.size() && waiting[ready].due <= now + 0.5)
                deliver (waiting[ready++]);
            waiting.erase (waiting.begin(), waiting.begin() + static_cast<std::ptrdiff_t> (ready));

            // Con algo abierto se mira cada milisegundo; si no, se duerme hasta que haga falta
            wake.wait (anyOpen.load() ? 1.0 : 1000.0);
        }
    }

    void MidiOutputs::deliver (const Item& item)
    {
        const std::scoped_lock sl (lock);
        for (std::size_t i = 0; i < ports.size(); ++i)
        {
            auto& p = *ports[i];
            if (p.device == nullptr || (item.port == everyClock ? ! p.clock : item.port != static_cast<int> (i) + 1))
                continue;
            if (item.size == 0)
            {
                quiet (p, item.data[0]);
                continue;
            }
            const int type = item.data[0] & 0xf0, channel = item.data[0] & 0x0f;
            if (type == 0x90 || type == 0x80)
                p.held[static_cast<std::size_t> (channel)][item.data[1] & 0x7f] = type == 0x90 && item.data[2] > 0;
            p.device->send (item.data, item.size);
        }
    }

    void MidiOutputs::quiet (Port& p, int channel)
    {
        if (p.device == nullptr)
            return;
        auto& notes = p.held[static_cast<std::size_t> (channel & 15)];
        if (std::none_of (notes.begin(), notes.end(), [] (bool on) { return on; }))
            return;
        const auto send = [&] (int status, int a, int b)
        {
            const std::uint8_t data[3] = { static_cast<std::uint8_t> (status | channel), static_cast<std::uint8_t> (a), static_cast<std::uint8_t> (b) };
            p.device->send (data, 3);
        };
        for (int n = 0; n < 128; ++n)
            if (std::exchange (notes[static_cast<std::size_t> (n)], false))
                send (0x80, n, 0);
        send (0xb0, 64, 0);
        send (0xb0, 123, 0);
    }
}
