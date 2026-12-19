#pragma once

#include <string>
#include <utility>
#include <vector>

namespace amt::dsp::fx
{
    /** Un pedal dentro de un preset: tipo y valores de sus parámetros (los no indicados quedan por defecto). */
    struct PresetPedal
    {
        std::string effectId;
        std::vector<std::pair<std::string, float>> values;
        bool bypassed = false;
    };

    struct Preset
    {
        std::string name;        // UTF-8
        std::string category;    // "Guitarra", "Bajo", "Voz", "Teclados"
        std::vector<PresetPedal> pedals;
        std::string group {};        // apartado dentro de la categoría (las de voz: "Afinación", "Ambiente"...)
        std::string description {};  // qué hace, en una frase (UTF-8)
    };

    /** Presets de fábrica. */
    const std::vector<Preset>& factoryPresets();
}
