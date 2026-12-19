#pragma once

#include <vector>

namespace amt::dsp
{
    enum class ClickSound
    {
        Electronic = 0, ///< Pitido senoidal.
        Woodblock,      ///< Bloque de madera.
        HiHat,          ///< Charles cerrado (ruido filtrado).
        count
    };

    enum class ClickType
    {
        Accent = 0,  ///< Primer tiempo / tiempo acentuado.
        Beat,        ///< Tiempo normal.
        Subdivision, ///< Subdivisión dentro del tiempo.
        count
    };

    /**
        Genera los sonidos del metrónomo por síntesis. No se usan muestras
        externas, así que no hay ningún problema de licencias.
    */
    std::vector<float> synthesiseClick (ClickSound sound, ClickType type, double sampleRate);
}
