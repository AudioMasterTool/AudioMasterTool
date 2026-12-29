#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace amt::dsp
{
    /** Un ataque: dónde empieza (muestra) y cuánto destaca (0..1, el más fuerte de la grabación = 1). */
    struct Transient
    {
        std::int64_t sample = 0;
        double strength = 0.0;
    };

    /**
        Busca los ataques de una grabación (golpes de batería, notas picadas, sílabas) en mono. C++ puro, con tests.
        Mira las subidas de energía en cuatro bandas y afina cada una hasta el punto en que la onda empieza a crecer.
        'sensitivity' 0..1: más alta, encuentra también los ataques suaves.
    */
    std::vector<Transient> findTransients (const float* mono, std::size_t length, double sampleRate, double sensitivity = 0.5);
}
