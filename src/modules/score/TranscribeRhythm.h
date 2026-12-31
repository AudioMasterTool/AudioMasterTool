#pragma once

#include "i18n/I18n.h"
#include "transcription/Transcriber.h"

#include <juce_core/juce_core.h>

#include <iterator>

namespace amt::modules
{
    // Lo que comparten los dos paneles de transcripción sobre el tempo y el compás.

    struct TranscribeMeter { int beats, beatType; const char* label; };
    inline constexpr TranscribeMeter transcribeMeters[] { { 4, 4, "4/4" }, { 3, 4, "3/4" }, { 2, 4, "2/4" }, { 6, 8, "6/8" },
                                                { 12, 8, "12/8" }, { 5, 4, "5/4" }, { 7, 8, "7/8" }, { 9, 8, "9/8" },
                                                { 6, 4, "6/4" }, { 7, 4, "7/4" } };

    /** Compás de una fila del desplegable (de 1 en adelante). */
    inline const TranscribeMeter& meterFor (int id) noexcept
    {
        return transcribeMeters[static_cast<size_t> (juce::jlimit (1, static_cast<int> (std::size (transcribeMeters)), id) - 1)];
    }

    /** Fila del compás de negras con esos pulsos; 4/4 si no se sabe. */
    inline int meterIdFor (int beatsPerBar) noexcept
    {
        for (int i = 0; i < static_cast<int> (std::size (transcribeMeters)); ++i)
            if (transcribeMeters[i].beatType == 4 && transcribeMeters[i].beats == beatsPerBar)
                return i + 1;
        return 1;
    }

    inline bool isCompound (int id) noexcept { return meterFor (id).beatType == 8 && meterFor (id).beats % 3 == 0; }

    /** Duración de un compás con ese tempo (negras por minuto). */
    inline double barSeconds (double bpm, int id) noexcept
    {
        const auto& m = meterFor (id);
        return 60.0 / juce::jmax (1.0, bpm) * 4.0 * m.beats / m.beatType;
    }

    /** «Detectado: 120.0 (fiable) · 3 pulsos por compás (dudoso: compruébalo)». */
    inline juce::String rhythmSummary (const transcription::Rhythm& r)
    {
        auto u = [] (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); };
        auto trust = [&u] (bool reliable) { return reliable ? u (" (fiable)") : u (" (dudoso: compruébalo)"); };
        auto text = u ("Detectado: ") + juce::String (r.tempo.bpm, 1) + trust (r.tempo.confidence >= 0.5);
        if (r.beatsPerBar > 0)
            text << u (" · compás de ") << r.beatsPerBar << u (" pulsos") << trust (transcription::isMeterReliable (r));
        else
            text << u (" · compás sin detectar: elígelo tú");
        return text;
    }
}
