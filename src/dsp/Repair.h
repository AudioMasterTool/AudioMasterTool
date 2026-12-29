#pragma once

#include "dsp/AudioEdit.h"

#include <cstddef>
#include <functional>
#include <vector>

/**
    Reparar grabaciones: chasquidos y crujidos (vinilo, cortes digitales) y zumbido de la red eléctrica.
    C++ puro, fuera de tiempo real, con tests. Los tramos son [from, to) en muestras.
*/
namespace amt::dsp::repair
{
    using edit::Channels;
    using Progress = std::function<bool (double)>;     // devuelve false para cancelar

    // --- Clics ------------------------------------------------------------------------------
    struct ClickSettings
    {
        double sensitivity = 5.0;       // 1 (solo los evidentes) .. 10 (también crujidos finos; puede tocar la música)
        double longestMs = 2.0;         // lo que dure más es música (un golpe de caja), no un clic
    };
    struct ClickReport
    {
        std::size_t clicks = 0;         // huecos reparados
        std::size_t samples = 0;        // muestras rehechas, entre todos
    };
    /**
        Busca lo que no se puede predecir a partir de lo de alrededor (modelo autorregresivo por tramos) y lo sustituye
        por lo que ese mismo modelo dice que había. Todo lo demás queda idéntico, muestra a muestra.
        Devuelve false si se cancela (el audio queda como estaba).
    */
    bool removeClicks (Channels& audio, std::size_t from, std::size_t to, double sampleRate, const ClickSettings& settings,
                       ClickReport* report = nullptr, const Progress& progress = {});

    /** Máximo que rebuild() puede rehacer. */
    constexpr double maxRebuildSeconds = 0.02;
    constexpr std::size_t maxRebuildSamples = 2000;
    /** Rehace un tramo corto (un corte, un clic que no se ha detectado) a partir de lo de los lados. false si es muy largo o no hay de dónde. */
    bool rebuild (Channels& audio, std::size_t from, std::size_t to, double sampleRate);

    // --- Zumbido ----------------------------------------------------------------------------
    struct Hum
    {
        double frequency = 0.0;             // la de la red, afinada (49,98 Hz); 0: no se ha encontrado
        std::vector<int> harmonics;         // cuáles sobresalen (1 = la fundamental)
        bool found() const noexcept { return frequency > 0.0 && ! harmonics.empty(); }
        /** Con todos los armónicos hasta 'highest': alguno puede estar tapado por la música y no haberse visto. */
        static Hum upTo (double frequency, int highest);
    };
    constexpr int maxHarmonics = 40;
    /** Busca un zumbido fijo cerca de 50 y 60 Hz. Lo que cambia (un bajo) no cuenta: tiene que estar todo el rato. */
    Hum findHum (const Channels& audio, std::size_t from, std::size_t to, double sampleRate);

    struct HumSettings
    {
        Hum hum;
        double reductionDb = 40.0;          // cuánto se baja cada armónico (3..80)
        double widthHz = 1.0;               // ancho de cada corte: más ancho sigue mejor una red que baila y toca más la música
    };
    /** Quita el zumbido con cortes muy estrechos aplicados hacia delante y hacia atrás (sin girar la fase). */
    bool removeHum (Channels& audio, std::size_t from, std::size_t to, double sampleRate, const HumSettings& settings,
                    const Progress& progress = {});
}
