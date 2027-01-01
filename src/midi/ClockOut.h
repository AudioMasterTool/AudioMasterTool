#pragma once

#include "studio/TempoMap.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace amt::midi
{
    /**
        Reloj MIDI de la canción: 24 avisos por negra, arrancar, seguir, parar y la posición (Song Position Pointer).
        Hilo de audio; sin JUCE ni reservas. Parada la canción, el reloj sigue a su tempo para que los equipos lo sepan.
    */
    class ClockOut
    {
    public:
        static constexpr std::uint8_t tick = 0xf8, start = 0xfa, resume = 0xfb, stop = 0xfc, pointer = 0xf2;

        void reset() noexcept { *this = {}; }

        /**
            n muestras a partir de 'position'. 'wholeLoop': si salta atrás es el bucle, y dura pulsos enteros (entonces los
            equipos no se paran: siguen contando). emit (muestra, datos, tamaño).
        */
        template <typename Emit>
        void process (const studio::TempoMap& map, bool playing, std::int64_t position, int n, double sampleRate, bool wholeLoop, Emit&& emit) noexcept
        {
            if (sampleRate <= 0.0 || n <= 0)
                return;
            const auto one = [&emit] (int at, std::uint8_t status) { emit (at, &status, 1); };

            if (! playing)
            {
                if (running)
                {
                    one (0, stop);
                    running = false;
                    untilTick = 0.0;
                }
                const double samplesPerTick = sampleRate * 60.0 / (24.0 * map.bpmAtSeconds (static_cast<double> (position) / sampleRate));
                untilTick = std::min (untilTick, samplesPerTick);
                for (; untilTick < n; untilTick += samplesPerTick)
                    one (static_cast<int> (untilTick), tick);
                untilTick -= n;
                return;
            }

            const double beat = map.beatAt (position, sampleRate);
            if (running && position != expected && wholeLoop)
            {
                next = static_cast<std::int64_t> (std::ceil (beat * 24.0 - 1.0e-4));
            }
            else if (! running || position != expected)
            {
                if (running)
                    one (0, stop);
                // Los equipos solo saben colocarse en semicorcheas: arrancan en la primera que venga
                const auto sixteenth = std::max<std::int64_t> (0, static_cast<std::int64_t> (std::ceil (beat * 4.0 - 1.0e-4)));
                first = sixteenth * 6;
                fromStart = sixteenth == 0;
                waiting = true;
                next = position < 0 ? static_cast<std::int64_t> (std::ceil (beat * 24.0 - 1.0e-4)) : first;     // la cuenta previa ya lleva reloj
                if (! fromStart)
                {
                    const auto place = std::min<std::int64_t> (sixteenth, 0x3fff);
                    const std::uint8_t data[3] = { pointer, static_cast<std::uint8_t> (place & 0x7f), static_cast<std::uint8_t> (place >> 7) };
                    emit (0, data, 3);
                }
            }
            running = true;

            for (;; ++next)
            {
                const auto at = map.sampleAtBeat (static_cast<double> (next) / 24.0, sampleRate) - position;
                if (at >= n)
                    break;
                const int offset = static_cast<int> (std::max<std::int64_t> (0, at));
                if (waiting && next >= first)
                {
                    one (offset, fromStart ? start : resume);
                    waiting = false;
                }
                one (offset, tick);
            }
            expected = position + n;
            untilTick = 0.0;
        }

    private:
        bool running = false, waiting = false, fromStart = false;
        std::int64_t expected = 0, next = 0, first = 0;
        double untilTick = 0.0;          // parada: muestras hasta el siguiente aviso
    };
}
