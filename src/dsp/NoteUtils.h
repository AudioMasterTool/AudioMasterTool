#pragma once

#include <string>

namespace amt::dsp
{
    /** Resultado de convertir una frecuencia en nota temperada. */
    struct NoteInfo
    {
        int    midiNote  = 69;   ///< Nota MIDI más cercana (69 = La4).
        double cents     = 0.0;  ///< Desviación respecto a esa nota (-50..+50).
        double exactMidi = 69.0; ///< Valor MIDI continuo.
    };

    enum class NoteNaming
    {
        English,  ///< C, C#, D...
        Solfege   ///< Do, Do#, Re...
    };

    /** Notación por defecto según el idioma de la interfaz: Do Re Mi en español, C D E en inglés. */
    NoteNaming defaultNaming() noexcept;

    double   frequencyToMidi (double frequencyHz, double a4Hz) noexcept;
    double   midiToFrequency (double midiNote, double a4Hz) noexcept;
    NoteInfo analyseFrequency (double frequencyHz, double a4Hz) noexcept;

    /** Desviación en cents de una frecuencia respecto a otra de referencia. */
    double centsBetween (double frequencyHz, double referenceHz) noexcept;

    /** Octava científica (La4 = 440 Hz → 4). */
    int octaveOf (int midiNote) noexcept;

    /** Nombre de la nota sin octava. */
    std::string noteName (int midiNote, NoteNaming naming);

    /** Nombre con octava, p. ej. "E2" o "Mi2". */
    std::string noteNameWithOctave (int midiNote, NoteNaming naming);
}
