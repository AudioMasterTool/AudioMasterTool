#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

namespace amt::dsp
{
    /** Retardo estéreo entero (compensación de caminos de la mezcla). process() no reserva memoria. */
    class DelayLine
    {
    public:
        explicit DelayLine (int maxDelay) : left (static_cast<std::size_t> (std::max (1, maxDelay) + 1), 0.0f), right (left.size(), 0.0f) {}

        int maxDelay() const noexcept { return static_cast<int> (left.size()) - 1; }

        void reset() noexcept
        {
            std::fill (left.begin(), left.end(), 0.0f);
            std::fill (right.begin(), right.end(), 0.0f);
            write = 0;
        }

        /** Retrasa en el sitio 'delay' muestras. Con 0 deja la señal igual (pero la recuerda). */
        void process (float* l, float* r, int n, int delay) noexcept
        {
            const auto size = left.size();
            auto read = (write + size - static_cast<std::size_t> (std::clamp (delay, 0, maxDelay()))) % size;
            for (int i = 0; i < n; ++i)
            {
                left[write] = l[i];
                right[write] = r[i];
                l[i] = left[read];
                r[i] = right[read];
                if (++write == size) write = 0;
                if (++read == size)  read = 0;
            }
        }

    private:
        std::vector<float> left, right;
        std::size_t write = 0;
    };
}
