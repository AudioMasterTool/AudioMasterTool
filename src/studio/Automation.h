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
        pedal       // valor real del mando (o 0..1 en un plugin); 'item' es el ChainSlot::getUid() y 'param' el mando
    };

    /** Identifica un mando automatizable dentro de una pista (o del máster). */
    struct AutomationId
    {
        AutomationTarget target = AutomationTarget::volume;
        int item = 0;
        std::string param;
        bool operator== (const AutomationId&) const = default;
    };

    struct AutomationPoint
    {
        std::int64_t position = 0;    // muestras del proyecto
        float value = 0.0f;
        bool operator== (const AutomationPoint&) const = default;
    };

    /** Curva de un mando: recta entre puntos, y plana antes del primero y después del último. */
    struct AutomationLane
    {
        AutomationId id;
        float min = 0.0f, max = 1.0f;
        bool stepped = false;         // interruptores y listas: salta de un valor a otro, sin rampa
        bool enabled = true;          // apagada, el mando vuelve a moverse a mano
        std::vector<AutomationPoint> points;     // ordenados, sin dos en la misma posición
        /** Mientras se mueve el mando a mano (escribiendo), el audio no lo pisa. Compartido con el hilo de audio. */
        std::shared_ptr<std::atomic<bool>> touched = std::make_shared<std::atomic<bool>> (false);

        bool active() const noexcept { return enabled && ! points.empty(); }
    };

    /** Nombre con el que se guarda en el proyecto («volume», «pan», «mute», «send», «pedal»). */
    const char* automationKey (AutomationTarget target) noexcept;
    bool automationFromKey (std::string_view key, AutomationTarget& target) noexcept;

    /** Valor de la curva en una posición (no reserva memoria). 'points' no puede estar vacío. */
    float automationValueAt (const std::vector<AutomationPoint>& points, bool stepped, std::int64_t position) noexcept;

    /** Pone un punto (si ya había uno ahí, lo cambia). Devuelve su índice. */
    int setAutomationPoint (std::vector<AutomationPoint>& points, std::int64_t position, float value);

    /** Mueve un punto sin pasar de sus vecinos. */
    void moveAutomationPoint (std::vector<AutomationPoint>& points, int index, std::int64_t position, float value);

    /**
        Sustituye lo que hay en [from, to] por lo escrito a mano ('recorded', dentro de ese tramo).
        Fuera del tramo la curva queda como estaba. Los puntos que sobran (la recta entre sus vecinos
        ya pasa por ahí, con 'tolerance' de margen) se quitan.
    */
    void writeAutomation (std::vector<AutomationPoint>& points, bool stepped, std::int64_t from, std::int64_t to,
                          std::vector<AutomationPoint> recorded, float tolerance);

    /** Quita los puntos que no cambian la curva más de 'tolerance' (Ramer-Douglas-Peucker). */
    void thinAutomation (std::vector<AutomationPoint>& points, bool stepped, float tolerance);

    /** Lo mismo que hacen las tomas al quitar o insertar tiempo en toda la canción. */
    void removeAutomationTime (std::vector<AutomationPoint>& points, bool stepped, std::int64_t from, std::int64_t to);
    void insertAutomationTime (std::vector<AutomationPoint>& points, bool stepped, std::int64_t at, std::int64_t length);

    /** Ordena, descarta valores no válidos y limita al rango (puntos leídos de un archivo o de fuera). */
    void cleanAutomation (AutomationLane& lane);
}
