#include "dsp/TunerPresets.h"
#include "dsp/NoteUtils.h"

#include <cmath>
#include <limits>

namespace amt::dsp
{
    const std::vector<TunerPreset>& getTunerPresets()
    {
        static const std::vector<TunerPreset> presets {
            { "chromatic",     "Cromático",                    {} },
            { "guitar",        "Guitarra (estándar E A D G B E)", { 40, 45, 50, 55, 59, 64 } },
            { "guitar_dropd",  "Guitarra Drop D",              { 38, 45, 50, 55, 59, 64 } },
            { "guitar_halfdown","Guitarra medio tono abajo",   { 39, 44, 49, 54, 58, 63 } },
            { "guitar_dadgad", "Guitarra DADGAD",              { 38, 45, 50, 55, 57, 62 } },
            { "guitar_7",      "Guitarra 7 cuerdas",           { 35, 40, 45, 50, 55, 59, 64 } },
            { "bass4",         "Bajo 4 cuerdas",               { 28, 33, 38, 43 } },
            { "bass5",         "Bajo 5 cuerdas",               { 23, 28, 33, 38, 43 } },
            { "ukulele",       "Ukelele (G C E A)",            { 67, 60, 64, 69 } },
            { "violin",        "Violín / Mandolina",           { 55, 62, 69, 76 } },
            { "viola",         "Viola",                        { 48, 55, 62, 69 } },
            { "cello",         "Violonchelo",                  { 36, 43, 50, 57 } },
        };
        return presets;
    }

    int findTunerPresetIndex (const std::string& id)
    {
        const auto& presets = getTunerPresets();
        for (size_t i = 0; i < presets.size(); ++i)
            if (presets[i].id == id)
                return static_cast<int> (i);
        return 0;
    }

    int nearestString (const TunerPreset& preset, double frequencyHz, double a4Hz)
    {
        if (preset.strings.empty() || frequencyHz <= 0.0)
            return -1;

        const double midi = frequencyToMidi (frequencyHz, a4Hz);
        int best = -1;
        double bestDistance = std::numeric_limits<double>::max();

        for (size_t i = 0; i < preset.strings.size(); ++i)
        {
            const double distance = std::abs (midi - preset.strings[i]);
            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = static_cast<int> (i);
            }
        }
        return best;
    }
}
