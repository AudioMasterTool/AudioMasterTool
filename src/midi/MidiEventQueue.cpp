#include "midi/MidiEventQueue.h"

namespace amt::midi
{
    namespace
    {
        std::size_t nextPowerOfTwo (std::size_t n)
        {
            std::size_t p = 1;
            while (p < n)
                p <<= 1;
            return p;
        }
    }

    MidiEventQueue::MidiEventQueue (std::size_t requestedCapacity)
        : buffer (nextPowerOfTwo (requestedCapacity < 2 ? 2 : requestedCapacity)),
          mask (buffer.size() - 1)
    {
    }

    bool MidiEventQueue::push (const MidiEvent& event)
    {
        const std::lock_guard<std::mutex> guard (producerLock);

        const auto write = head.load (std::memory_order_relaxed);
        const auto read = tail.load (std::memory_order_acquire);

        if (write - read >= buffer.size())
        {
            dropped.fetch_add (1, std::memory_order_relaxed);
            return false;
        }

        buffer[write & mask] = event;
        head.store (write + 1, std::memory_order_release);
        return true;
    }

    void MidiEventQueue::clear() noexcept
    {
        tail.store (head.load (std::memory_order_acquire), std::memory_order_release);
    }

    int shortMessageLength (std::uint8_t status) noexcept
    {
        if (status < 0x80)
            return 0;

        switch (status & 0xf0)
        {
            case 0x80: case 0x90: case 0xa0: case 0xb0: case 0xe0: return 3;
            case 0xc0: case 0xd0: return 2;
            default: break;
        }

        switch (status)
        {
            case 0xf1: case 0xf3: return 2;   // MTC, selección de canción
            case 0xf2: return 3;              // posición de canción
            case 0xf6: case 0xf8: case 0xfa: case 0xfb: case 0xfc: case 0xfe: case 0xff: return 1;
            default: return 0;                // SysEx (0xf0/0xf7) y no definidos
        }
    }
}
