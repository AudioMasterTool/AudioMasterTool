#pragma once

#include "instruments/Instrument.h"

#include <optional>

namespace amt::instruments
{
    /**
        Los instrumentos suenan a volúmenes muy distintos (un SFZ puede quedar 15-20 dB por debajo de un SoundFont).
        Se toca cada uno una vez, sin tiempo real, y se mide su sonoridad para dar una ganancia que los iguale.
    */
    constexpr double matchedNoteLufs = -23.0, matchedDrumsLufs = -20.0;

    /** Sonoridad momentánea máxima (LUFS) de unas notas sueltas con fuerza 100; nullopt si no suena nada. El instrumento queda preparado a 48 kHz y en silencio. */
    std::optional<double> measureInstrument (Instrument& instrument, bool drums);

    /**
        Ganancia (dB, de -12 a +18) para que quede como los demás. La medida se recuerda en 'cache' (JSON) mientras el
        archivo no cambie. nullopt si no se ha podido medir.
    */
    std::optional<float> matchGainDb (Instrument& instrument, const juce::File& source, int program, bool drums, const juce::File& cache);
}
