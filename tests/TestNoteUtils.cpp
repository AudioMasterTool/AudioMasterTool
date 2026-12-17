#include "TestFramework.h"
#include "dsp/NoteUtils.h"
#include "dsp/TunerPresets.h"

using namespace amt::dsp;

TEST_CASE ("NoteUtils: La4 = 440 Hz")
{
    const auto info = analyseFrequency (440.0, 440.0);
    CHECK (info.midiNote == 69);
    CHECK_NEAR (info.cents, 0.0, 1e-9);
    CHECK (noteNameWithOctave (69, NoteNaming::English) == "A4");
    CHECK (noteNameWithOctave (69, NoteNaming::Solfege) == "La4");
}

TEST_CASE ("NoteUtils: cuerdas de guitarra y octavas")
{
    CHECK (noteNameWithOctave (40, NoteNaming::English) == "E2");
    CHECK (noteNameWithOctave (60, NoteNaming::Solfege) == "Do4");
    CHECK (noteNameWithOctave (23, NoteNaming::English) == "B0");
    CHECK (octaveOf (0) == -1);
    CHECK (octaveOf (-1) == -2);
    CHECK_NEAR (midiToFrequency (40, 440.0), 82.4069, 1e-3);
}

TEST_CASE ("NoteUtils: cents y referencia distinta de 440")
{
    const auto info = analyseFrequency (440.0 * std::pow (2.0, 10.0 / 1200.0), 440.0);
    CHECK (info.midiNote == 69);
    CHECK_NEAR (info.cents, 10.0, 1e-6);

    const auto baroque = analyseFrequency (415.0, 415.0);
    CHECK (baroque.midiNote == 69);
    CHECK_NEAR (centsBetween (880.0, 440.0), 1200.0, 1e-9);
}

TEST_CASE ("TunerPresets: cuerda más cercana")
{
    const auto& presets = getTunerPresets();
    CHECK (presets.front().strings.empty());

    const auto& guitar = presets[static_cast<size_t> (findTunerPresetIndex ("guitar"))];
    CHECK (guitar.strings.size() == 6);
    CHECK (nearestString (guitar, 82.0, 440.0) == 0);   // Mi grave algo bajo
    CHECK (nearestString (guitar, 249.0, 440.0) == 4);  // Si3 ≈ 246.9 Hz
    CHECK (nearestString (guitar, 335.0, 440.0) == 5);
    CHECK (nearestString (presets.front(), 440.0, 440.0) == -1);
    CHECK (findTunerPresetIndex ("no-existe") == 0);
}
