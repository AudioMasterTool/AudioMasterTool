#include "dsp/TapTempo.h"

#include <algorithm>

namespace amt::dsp
{
    std::optional<double> TapTempo::tap (double timeSeconds) noexcept
    {
        if (count > 0)
        {
            const double gap = timeSeconds - times[static_cast<size_t> (count - 1)];
            if (gap <= 0.0 || gap > resetAfterSeconds)
                reset();
        }

        if (count == static_cast<int> (times.size()))
        {
            std::rotate (times.begin(), times.begin() + 1, times.end());
            --count;
        }

        times[static_cast<size_t> (count++)] = timeSeconds;

        if (count < 2)
            return std::nullopt;

        const double span = times[static_cast<size_t> (count - 1)] - times[0];
        const double averageInterval = span / (count - 1);
        return std::clamp (60.0 / averageInterval, minBpm, maxBpm);
    }

    void TapTempo::reset() noexcept
    {
        count = 0;
    }
}
