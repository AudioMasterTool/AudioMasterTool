#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <vector>

namespace amt::dsp
{
    using PitchClasses = std::array<float, 12>;    // 0 = Do ... 11 = Si

    /**
        Cromagrama de una grabación (C++ puro, con tests).

        1. Se pasa a mono y se diezma a unos 11-12 kHz (filtro FIR de fase lineal).
        2. Afinación: media circular de la desviación en cents de los picos espectrales
           (interpolación parabólica) entre 100 Hz y 2 kHz, ponderada por su nivel.
        3. Espectro por semitonos (afinado con lo anterior): agudos de Do3 a Fa#6 con
           ventanas de unos 370 ms, graves de La1 a Mi3 con ventanas de unos 740 ms.
           Compresión logarítmica y resta de la media local de una octava para quedarse con
           los picos tonales (la percusión y el ruido de banda ancha se cancelan).
        4. Se pliega en 12 clases de altura. Una trama cada ~46 ms.
    */
    struct Chromagram
    {
        double framesPerSecond = 0.0;
        double tuningCents = 0.0;                 // desviación de La4 respecto a 440 Hz (-50..50)
        std::vector<PitchClasses> treble;         // sin normalizar
        std::vector<PitchClasses> bass;
        std::vector<float> levelDb;               // nivel RMS de cada trama (dBFS)

        std::size_t numFrames() const noexcept { return treble.size(); }
        double frameTime (std::size_t frame) const noexcept { return framesPerSecond > 0.0 ? static_cast<double> (frame) / framesPerSecond : 0.0; }
    };

    /** Señal diezmada para el análisis (frecuencia resultante en outRate, entre 11 y 16 kHz si se puede). */
    std::vector<float> decimateForAnalysis (const float* mono, std::size_t length, double sampleRate, double& outRate);

    /** Afinación (cents respecto a La4 = 440 Hz) de una señal ya diezmada. 0 si no hay picos. */
    double estimateTuning (const std::vector<float>& signal, double rate);

    /**
        Cromagrama de una señal ya diezmada. 'progress' (opcional) recibe 0..1 y devuelve false
        para cancelar (el resultado queda vacío).
    */
    Chromagram computeChroma (const std::vector<float>& signal, double rate, double tuningCents,
                              const std::function<bool (double)>& progress = {});

    /** Media de las tramas de [fromSeconds, toSeconds) (al menos la trama más cercana). */
    PitchClasses averageChroma (const std::vector<PitchClasses>& frames, double framesPerSecond,
                                double fromSeconds, double toSeconds);
}
