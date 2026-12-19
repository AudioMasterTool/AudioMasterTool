#include "core/InputTap.h"

#include <algorithm>
#include <cstring>

namespace amt
{
    InputTap::InputTap (int capacity)
        : fifo (capacity),
          buffer (static_cast<size_t> (capacity), 0.0f)
    {
    }

    void InputTap::write (const float* samples, int numSamples) noexcept
    {
        if (samples == nullptr || numSamples <= 0)
            return;

        const int toWrite = std::min (numSamples, fifo.getFreeSpace());
        if (toWrite <= 0)
            return;

        const auto scope = fifo.write (toWrite);
        if (scope.blockSize1 > 0)
            std::memcpy (buffer.data() + scope.startIndex1, samples, sizeof (float) * static_cast<size_t> (scope.blockSize1));
        if (scope.blockSize2 > 0)
            std::memcpy (buffer.data() + scope.startIndex2, samples + scope.blockSize1, sizeof (float) * static_cast<size_t> (scope.blockSize2));
    }

    int InputTap::read (float* destination, int maxSamples) noexcept
    {
        if (destination == nullptr || maxSamples <= 0)
            return 0;

        const int toRead = std::min (maxSamples, fifo.getNumReady());
        if (toRead <= 0)
            return 0;

        const auto scope = fifo.read (toRead);
        if (scope.blockSize1 > 0)
            std::memcpy (destination, buffer.data() + scope.startIndex1, sizeof (float) * static_cast<size_t> (scope.blockSize1));
        if (scope.blockSize2 > 0)
            std::memcpy (destination + scope.blockSize1, buffer.data() + scope.startIndex2, sizeof (float) * static_cast<size_t> (scope.blockSize2));
        return toRead;
    }

    void InputTap::clear() noexcept
    {
        const int ready = fifo.getNumReady();
        if (ready > 0)
            fifo.finishedRead (ready);
    }
}
