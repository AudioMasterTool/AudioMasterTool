#pragma once

#include <string>
#include <vector>

namespace amt::dsp
{
    /** Afinación de un instrumento: cuerdas de grave a agudo como notas MIDI. */
    struct TunerPreset
    {
        std::string      id;
        std::string      displayName;
        std::vector<int> strings;   ///< Vacío = modo cromático.
    };

    /** Lista fija de afinaciones disponibles. La primera es la cromática. */
    const std::vector<TunerPreset>& getTunerPresets();

    /** Índice del preset con ese id, o 0 (cromático) si no existe. */
    int findTunerPresetIndex (const std::string& id);

    /**
        Devuelve el índice de la cuerda cuya nota está más cerca de la frecuencia,
        o -1 si el preset es cromático.
    */
    int nearestString (const TunerPreset& preset, double frequencyHz, double a4Hz);
}
