#pragma once

#include "dsp/AudioEdit.h"

#include <cstddef>
#include <functional>
#include <vector>

/**
    Editor espectral: cambiar solo unas frecuencias durante un rato (una tos, un pitido, un golpe en el micro) sin tocar
    lo demás. C++ puro, fuera de tiempo real, con tests.
*/
namespace amt::dsp::spectral
{
    /** Punto del dibujo tiempo-frecuencia. */
    struct Point
    {
        double seconds = 0.0, hz = 0.0;
    };

    /**
        Lo elegido en el espectro: un rectángulo, un lazo o un trazo de pincel. El pincel mide 'radiusSeconds' por
        'radiusOctaves' (o 'radiusHz' si la escala es lineal), para que en pantalla sea redondo.
    */
    struct Shape
    {
        enum class Kind { rectangle, lasso, brush };
        Kind kind = Kind::rectangle;
        std::vector<Point> points;                  // rectángulo: dos esquinas; lazo: el contorno; pincel: el recorrido
        double radiusSeconds = 0.02, radiusHz = 200.0, radiusOctaves = 0.0;

        /** Lo que abarca. */
        void bounds (double& fromSeconds, double& toSeconds, double& fromHz, double& toHz) const;
        bool isEmpty() const;
        bool contains (double seconds, double hz) const;
    };

    enum class Operation
    {
        gain,           // subir o bajar 'gainDb' (a partir de -80, borrar)
        heal,           // que se parezca a lo que hay justo antes y después en las mismas frecuencias
        isolate         // dejar solo lo elegido (en ese rato)
    };
    struct Settings
    {
        Operation operation = Operation::gain;
        double gainDb = -100.0;
        bool harmonics = false;                     // también en los múltiplos de lo elegido (un pitido con sus armónicos)
        int fftSize = 2048;                         // 512..8192: más grande separa mejor las notas; más pequeño, los golpes
    };

    constexpr double maxHealSeconds = 20.0;         // más largo no se puede deducir de los lados

    /** Aplica la operación a todos los canales. Fuera de lo elegido el audio queda idéntico. false si se cancela o no hay nada que tocar. */
    bool apply (edit::Channels& audio, double sampleRate, const std::vector<Shape>& shapes, const Settings& settings,
                const std::function<bool (double)>& progress = {});

    /**
        Niveles para dibujar: una columna por cada instante de 'samples' (centro de la ventana), con size/2+1 valores en dB
        (0 = un tono a tope). Mezcla los canales.
    */
    std::vector<std::vector<float>> levels (const std::vector<const float*>& channels, std::size_t length, const std::vector<double>& samples, int fftSize,
                                            const std::function<bool()>& shouldStop = {});
}
