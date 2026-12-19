#pragma once

#include <vector>

namespace amt::dsp
{
    /**
        Seguimiento de pulsos por programación dinámica (Ellis, 2007, como librosa).
        C++ puro, con tests.

        A partir de la envolvente de inicios (onsetEnvelope) y un tempo de referencia,
        elige la sucesión de pulsos que más energía de inicios recoge castigando los
        intervalos que se apartan del periodo (castigo = tightness · log²(intervalo/periodo)).
        Admite tempo algo variable (grabaciones en directo). Se quitan los pulsos flojos del
        principio y del final (silencios).

        Devuelve los instantes de los pulsos en segundos, ordenados.
    */
    std::vector<double> trackBeats (const std::vector<double>& onsetEnvelope, double framesPerSecond, double bpm,
                                    double tightness = 100.0);

    /** Completa la rejilla con el periodo mediano hasta cubrir [0, durationSeconds). */
    std::vector<double> extendBeatGrid (const std::vector<double>& beats, double durationSeconds);

    /**
        Cambia la rejilla al doble de tempo (factor 2: añade los puntos medios) o a la mitad
        (factor 0.5: se queda con uno de cada dos empezando en 'phase', 0 o 1). Otros: sin cambios.
    */
    std::vector<double> rescaleBeats (const std::vector<double>& beats, double factor, int phase = 0);

    /** Tempo (BPM) a partir de la mediana de los intervalos entre pulsos. 0 si hay menos de dos. */
    double beatsTempo (const std::vector<double>& beats);
}
