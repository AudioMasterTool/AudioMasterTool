#pragma once

#include <vector>

namespace amt::dsp
{
    /**
        Cuánto se ha adelantado o retrasado una versión de una música respecto a la original (C++ puro, con
        tests). Compara los ataques (subidas de energía en tres bandas), no la forma de onda: sirve aunque la
        toquen otros instrumentos.
    */
    struct OnsetOffset
    {
        double seconds = 0.0;       // positivo: 'version' llega tarde
        double confidence = 0.0;    // 0..1: parecido de los ataques una vez colocada (por debajo de ~0,25 no hay de qué fiarse)
        double driftSeconds = 0.0;  // cuánto cambia el desfase del primer tercio al último (0 si no se puede medir)
    };

    /** Los dos en mono, a la misma frecuencia y empezando a la vez. Busca hasta 'maxSeconds' a cada lado. */
    OnsetOffset measureOnsetOffset (const std::vector<float>& reference, const std::vector<float>& version,
                                    double sampleRate, double maxSeconds = 0.25);
}
