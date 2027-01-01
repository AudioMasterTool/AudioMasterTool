#pragma once

#include <algorithm>
#include <cmath>

namespace amt::midi
{
    /**
        A qué hora empieza cada bloque de audio, sin los tirones con los que llega: la tarjeta pide los bloques unas veces
        antes y otras después, y con la hora de llegada tal cual el MIDI bailaría. Hilo de audio; horas en milisegundos.
    */
    class BlockClock
    {
    public:
        void reset() noexcept { running = false; }

        /** Llega un bloque de n muestras a esa hora. Devuelve la hora a la que le tocaba. */
        double next (double now, int n, double sampleRate) noexcept
        {
            const double length = sampleRate > 0.0 ? 1000.0 * n / sampleRate : 0.0;
            if (! running || std::abs (now - expected) > std::max (30.0, 4.0 * length))
                time = now;                                     // empieza, o se ha perdido algún bloque
            else
                time = expected + smoothing * (now - expected);
            running = true;
            expected = time + length;
            return time;
        }

    private:
        static constexpr double smoothing = 0.03;
        double time = 0.0, expected = 0.0;
        bool running = false;
    };
}
