#pragma once

#include "studio/Timeline.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace amt::studio
{
    /** Qué cuenta como silencio y cuánto se deja alrededor de lo que suena. */
    struct StripSettings
    {
        double thresholdDb = -45.0;     // por debajo, silencio
        double minSilence = 0.25;       // segundos: las pausas más cortas no se cortan
        double minSound = 0.03;         // segundos: los ruidos más cortos (un golpe en el micro) se quitan
        double before = 0.02;           // segundos que se dejan antes de cada sonido, para no comerse el ataque
        double after = 0.10;            // y después, para que la cola no se corte en seco
    };

    /** Un tramo [first, second) en muestras. */
    using SampleRange = std::pair<std::int64_t, std::int64_t>;

    /** Los tramos que suenan, en orden y sin tocarse, desde la primera muestra de 'channels'. 'gainDb': volumen de la toma. */
    std::vector<SampleRange> soundRanges (const float* const* channels, int numChannels, std::int64_t length, double sampleRate,
                                          const StripSettings& settings, float gainDb = 0.0f);

    /** Lo contrario: los silencios de [0, length) entre esos tramos. */
    std::vector<SampleRange> gapsBetween (const std::vector<SampleRange>& sounds, std::int64_t length);

    /**
        Quita de la toma 'index' los tramos 'gaps' (contados desde donde empieza). Lo que tape la toma en ellos también se
        quita: si no, en los silencios asomarían las tomas de debajo. Las de encima no se tocan.
    */
    void cutGaps (std::vector<PlacedClip>& clips, int index, const std::vector<SampleRange>& gaps, std::int64_t edgeFade);
}
