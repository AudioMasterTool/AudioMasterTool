#pragma once

#include <juce_core/juce_core.h>

namespace amt::dj
{
    // Tonalidades en la rueda Camelot («8A», «8B»), para mezclar en tonos compatibles
    juce::String camelot (int tonic, bool minor);
    /** Lee «Am», «F#», «Abm», «8A», «1m» (Open Key) o «La menor»: devuelve el código Camelot o vacío. */
    juce::String camelotFromText (const juce::String& text);
    /** Mismo código, ±1 en la rueda con la misma letra o relativa (mismo número). */
    bool camelotCompatible (const juce::String& a, const juce::String& b);
    /** Código con el tono subido o bajado: cada semitono son 7 pasos de la rueda. */
    juce::String shiftCamelot (const juce::String& code, int semitones);
    /** Para ordenar: 1A, 1B, 2A... (0 si no hay). */
    int camelotOrder (const juce::String& code);
    /** ¿Tempos mezclables? A menos de un 6 % (también al doble o a la mitad). */
    bool bpmCompatible (double a, double b);
}
