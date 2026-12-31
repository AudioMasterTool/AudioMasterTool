#pragma once

#include "studio/TempoMap.h"

#include <algorithm>
#include <cstdint>

namespace amt::studio
{
    /** Dónde va la canción en el trozo que se va a calcular, para lo que toca sincronizado (pedales, instrumentos y plugins). */
    struct SongPlace
    {
        double bpm = 120.0;
        double beat = -1.0;                     // pulso en el que empieza el trozo; negativo: la canción está parada

        // Lo que además se cuenta a los plugins. El mapa solo vale mientras dura el trozo
        const TempoMap* map = nullptr;
        std::int64_t position = 0;              // muestra de la canción
        double sampleRate = 0.0;
        bool playing = false, recording = false;
        bool looping = false;
        std::int64_t loopStart = 0, loopEnd = 0;

        struct Moment
        {
            double bpm = 120.0, beat = 0.0, barBeat = 0.0;      // barBeat: pulso en el que empieza el compás
            int beatsPerBar = 4;
            std::int64_t sample = 0;
        };

        /** El momento de la canción 'ahead' muestras después (lo que retrasan los pedales que quedan). Sin mapa, solo el tempo. */
        Moment at (std::int64_t ahead) const noexcept
        {
            Moment m;
            m.bpm = bpm;
            m.beat = std::max (0.0, beat);
            if (map == nullptr || sampleRate <= 0.0)
                return m;
            m.sample = position + (playing ? ahead : 0);
            if (playing && looping && loopEnd > loopStart && position < loopEnd && m.sample >= loopEnd)
                m.sample = loopStart + (m.sample - loopEnd) % (loopEnd - loopStart);
            const double seconds = static_cast<double> (m.sample) / sampleRate;
            m.bpm = map->bpmAtSeconds (seconds);
            m.beat = map->beatAtSeconds (seconds);
            m.beatsPerBar = map->beatsPerBarAtSeconds (seconds);
            m.barBeat = m.beat - map->positionAtBeat (m.beat).beat;
            return m;
        }

        /** El trozo ha terminado: sin que se vuelva a decir nada, la canción está parada. */
        void finish() noexcept
        {
            beat = -1.0;
            map = nullptr;
            playing = recording = false;
        }
    };
}
