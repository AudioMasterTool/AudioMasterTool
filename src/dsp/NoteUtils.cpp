#include "dsp/NoteUtils.h"

#include "i18n/I18n.h"

#include <array>
#include <cmath>

namespace amt::dsp
{
    namespace
    {
        constexpr std::array<const char*, 12> englishNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        constexpr std::array<const char*, 12> solfegeNames { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };

        int pitchClassOf (int midiNote) noexcept
        {
            const int pc = midiNote % 12;
            return pc < 0 ? pc + 12 : pc;
        }
    }

    double frequencyToMidi (double frequencyHz, double a4Hz) noexcept
    {
        return 69.0 + 12.0 * std::log2 (frequencyHz / a4Hz);
    }

    double midiToFrequency (double midiNote, double a4Hz) noexcept
    {
        return a4Hz * std::pow (2.0, (midiNote - 69.0) / 12.0);
    }

    NoteInfo analyseFrequency (double frequencyHz, double a4Hz) noexcept
    {
        NoteInfo info;
        info.exactMidi = frequencyToMidi (frequencyHz, a4Hz);
        info.midiNote  = static_cast<int> (std::lround (info.exactMidi));
        info.cents     = (info.exactMidi - info.midiNote) * 100.0;
        return info;
    }

    double centsBetween (double frequencyHz, double referenceHz) noexcept
    {
        return 1200.0 * std::log2 (frequencyHz / referenceHz);
    }

    int octaveOf (int midiNote) noexcept
    {
        // División entera hacia abajo para soportar notas negativas.
        const int q = midiNote / 12 - ((midiNote % 12) < 0 ? 1 : 0);
        return q - 1;
    }

    std::string noteName (int midiNote, NoteNaming naming)
    {
        const auto pc = static_cast<size_t> (pitchClassOf (midiNote));
        return naming == NoteNaming::English ? englishNames[pc] : solfegeNames[pc];
    }

    std::string noteNameWithOctave (int midiNote, NoteNaming naming)
    {
        return noteName (midiNote, naming) + std::to_string (octaveOf (midiNote));
    }

    NoteNaming defaultNaming() noexcept
    {
        return i18n::isEnglish() ? NoteNaming::English : NoteNaming::Solfege;
    }
}
