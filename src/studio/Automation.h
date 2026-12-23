#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace amt::studio
{
    /** Qué mueve una curva de automatización. */
    enum class AutomationTarget
    {
        volume,     // 0..1,5 lineal (pista o volumen general)
        pan,        // -1..1
        mute,       // 0 o 1
        send,       // 0..1,5 lineal; 'item' es el Track::id del bus
        pedal,      // valor real del mando (o 0..1 en un plugin); 'item' es el ChainSlot::getUid() y 'param' el mando
        instrument  // valor real de un mando del instrumento de la pista (sintetizador incluido); 'param' es el mando
    };

    /** Cómo se pasa de un punto al siguiente. */
    enum class AutomationShape
    {
        linear,         // recta
        stepped,        // salto (interruptores y listas)
        logarithmic     // recta en octavas (frecuencias y tiempos): barrer un filtro suena parejo
    };

    /** Identifica un mando automatizable dentro de una pista (o del máster). */
    struct AutomationId
    {
        AutomationTarget target = AutomationTarget::volume;
        int item = 0;
        std::string param;
        bool operator== (const AutomationId&) const = default;
    };

    /** Cómo se va de un punto al siguiente (en las listas e interruptores siempre es un salto). */
    enum class AutomationSegment
    {
        line,       // recta (en octavas, si el mando es una frecuencia o un tiempo)
        curve,      // se dobla según 'bend'
        step        // se queda en su valor y salta al llegar al siguiente
    };

    struct AutomationPoint
    {
        std::int64_t position = 0;    // muestras del proyecto
        float value = 0.0f;
        AutomationSegment segment = AutomationSegment::line;     // el tramo que empieza en este punto
        float bend = 0.0f;            // -1..1, solo en 'curve': > 0 sale despacio y acaba deprisa; < 0, al revés
        bool operator== (const AutomationPoint&) const = default;
    };

    /** Curva de un mando: recta entre puntos, y plana antes del primero y después del último. */
    struct AutomationLane
    {
        AutomationId id;
        float min = 0.0f, max = 1.0f;
        AutomationShape shape = AutomationShape::linear;
        bool enabled = true;          // apagada, el mando vuelve a moverse a mano
        std::vector<AutomationPoint> points;     // ordenados, sin dos en la misma posición
        /** Mientras se mueve el mando a mano (escribiendo), el audio no lo pisa. Compartido con el hilo de audio. */
        std::shared_ptr<std::atomic<bool>> touched = std::make_shared<std::atomic<bool>> (false);

        bool active() const noexcept { return enabled && ! points.empty(); }
    };

    /** Nombre con el que se guarda en el proyecto («volume», «pan», «mute», «send», «pedal», «instrument»). */
    const char* automationKey (AutomationTarget target) noexcept;
    bool automationFromKey (std::string_view key, AutomationTarget& target) noexcept;

    const char* automationShapeKey (AutomationShape shape) noexcept;
    AutomationShape automationShapeFromKey (std::string_view key) noexcept;

    /** Altura de un valor dentro de su rango, de 0 a 1, tal como se dibuja; y al revés. */
    double automationToUnit (AutomationShape shape, float min, float max, float value) noexcept;
    float automationFromUnit (AutomationShape shape, float min, float max, double unit) noexcept;

    /** Valor de la curva en una posición (no reserva memoria). 'points' no puede estar vacío. */
    float automationValueAt (const std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t position) noexcept;

    /** Lo doblada que está la curva más pronunciada (exponente). */
    constexpr double automationMaxBend = 8.0;

    /** Nombre del tramo ("line", "curve", "step") y al revés. */
    const char* automationSegmentKey (AutomationSegment segment) noexcept;
    bool automationSegmentFromKey (std::string_view key, AutomationSegment& segment) noexcept;

    /**
        Pone un punto en 'position' sin cambiar la curva (un tramo doblado se parte en dos que juntos
        dan lo mismo). Si ya había uno, no hace nada. Devuelve su índice.
    */
    int splitAutomation (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t position);

    /** La curva en [from, to): puntos desde 0, con uno al principio y otro en la última muestra. Vacío si no hay curva. */
    std::vector<AutomationPoint> copyAutomationRange (const std::vector<AutomationPoint>& points, AutomationShape shape,
                                                      std::int64_t from, std::int64_t to);

    /** Pone 'part' (posiciones desde 0) en [at, at + length). Fuera de ahí la curva no cambia. */
    void pasteAutomationRange (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t at, std::int64_t length,
                               const std::vector<AutomationPoint>& part);

    /**
        Quita los puntos de [from, to). Fuera la curva no cambia; dentro queda recta entre los dos
        extremos. Si todos los puntos estaban ahí, no queda ninguno (el mando vuelve a ser fijo).
    */
    void eraseAutomationRange (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t from, std::int64_t to);

    /** Pone un punto (si ya había uno ahí, lo cambia; el tramo en el que cae se conserva). Devuelve su índice. */
    int setAutomationPoint (std::vector<AutomationPoint>& points, std::int64_t position, float value);

    /** Mueve un punto sin pasar de sus vecinos. */
    void moveAutomationPoint (std::vector<AutomationPoint>& points, int index, std::int64_t position, float value);

    /**
        Sustituye lo que hay en [from, to] por lo escrito a mano ('recorded', dentro de ese tramo).
        Fuera del tramo la curva queda como estaba. Los puntos que sobran (la recta entre sus vecinos
        ya pasa por ahí, con 'tolerance' de margen; en logaritmo neperiano si la curva es logarítmica) se quitan.
    */
    void writeAutomation (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t from, std::int64_t to,
                          std::vector<AutomationPoint> recorded, float tolerance);

    /** Quita los puntos que no cambian la curva más de 'tolerance' (Ramer-Douglas-Peucker). */
    void thinAutomation (std::vector<AutomationPoint>& points, AutomationShape shape, float tolerance);

    /** Lo mismo que hacen las tomas al quitar o insertar tiempo en toda la canción. */
    void removeAutomationTime (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t from, std::int64_t to);
    void insertAutomationTime (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t at, std::int64_t length);

    /** Ordena, descarta valores no válidos y limita al rango (puntos leídos de un archivo o de fuera). */
    void cleanAutomation (AutomationLane& lane);
}
