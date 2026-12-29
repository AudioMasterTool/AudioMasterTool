#pragma once

#include "dsp/AudioEdit.h"

#include <cstddef>
#include <functional>

/**
    Quitar la reverberación de una grabación ya hecha. C++ puro, fuera de tiempo real, con tests.

    Son dos pasos sobre el espectro de cada tramo de unos 20 s:
      1. Predicción lineal (WPE, Nakatani 2010): lo que se puede deducir de lo que sonó unos 30 ms antes o más es sala,
         no sonido nuevo, y se resta. No mete ruido raro porque es un filtro.
      2. La cola que queda se baja según lo que tarda en apagarse la sala (Lebart 2001).
    El sonido directo y las primeras reflexiones se quedan: la voz no pierde cuerpo.
*/
namespace amt::dsp
{
    struct DereverbSettings
    {
        double amount = 0.7;            // 0..1
        double decaySeconds = 0.6;      // lo que tarda la sala en bajar 60 dB (0,1..8)
    };

    /** Cuánto dura la sala (segundos hasta bajar 60 dB), mirando cómo se apagan los sonidos. 0 si no hay de dónde medirlo. */
    double estimateReverbTime (const edit::Channels& audio, std::size_t from, std::size_t to, double sampleRate);

    /** Trata [from, to). false si se cancela (el audio queda como estaba) o no hay nada que hacer. */
    bool removeReverb (edit::Channels& audio, std::size_t from, std::size_t to, double sampleRate, const DereverbSettings& settings,
                       const std::function<bool (double)>& progress = {});
}
