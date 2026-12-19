#include "dsp/PitchSmoother.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp
{
    namespace
    {
        constexpr int silentFramesBeforeReset = 4;
    }

    double PitchSmoother::push (double frequencyHz) noexcept
    {
        // Si la nueva lectura está muy lejos (más de 3 semitonos) de lo que
        // había, el usuario ha cambiado de nota: se empieza de cero para que la
        // respuesta sea inmediata.
        if (count > 0 && std::abs (12.0 * std::log2 (frequencyHz / lastValue)) > 3.0)
            reset();

        silentFrames = 0;
        history[static_cast<size_t> (writeIndex)] = frequencyHz;
        writeIndex = (writeIndex + 1) % historySize;
        count = std::min (count + 1, historySize);

        // Ordenación por inserción: como máximo 5 elementos.
        std::array<double, historySize> sorted {};
        for (int i = 0; i < count; ++i)
        {
            const double value = history[static_cast<size_t> (i)];
            int j = i;
            for (; j > 0 && sorted[static_cast<size_t> (j - 1)] > value; --j)
                sorted[static_cast<size_t> (j)] = sorted[static_cast<size_t> (j - 1)];
            sorted[static_cast<size_t> (j)] = value;
        }

        const int mid = count / 2;
        lastValue = (count % 2 == 1) ? sorted[static_cast<size_t> (mid)]
                                     : 0.5 * (sorted[static_cast<size_t> (mid - 1)] + sorted[static_cast<size_t> (mid)]);
        return lastValue;
    }

    void PitchSmoother::pushSilence() noexcept
    {
        if (++silentFrames >= silentFramesBeforeReset)
            reset();
    }

    std::optional<double> PitchSmoother::current() const noexcept
    {
        if (count == 0)
            return std::nullopt;
        return lastValue;
    }

    void PitchSmoother::reset() noexcept
    {
        count = 0;
        writeIndex = 0;
        silentFrames = 0;
        lastValue = 0.0;
    }
}
