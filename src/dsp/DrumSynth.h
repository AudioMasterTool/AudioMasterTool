#pragma once

#include <optional>
#include <vector>

namespace amt::dsp
{
    /** Sonidos del kit sintetizado (no usa muestras: sin problemas de licencia). */
    enum class DrumSound
    {
        kick,
        snare,
        rim,
        clap,
        hatClosed,
        hatPedal,
        hatOpen,
        tomLow,
        tomMid,
        tomHigh,
        crash,
        ride,
        rideBell,
        cowbell,
        tambourine,
        shaker,
        count
    };

    /** Estilos de kit. */
    enum class KitStyle
    {
        acoustic,   // "Acústico": tonos y ruido más naturales
        tr808,      // "Analógico 808": bombo largo y grave, platos metálicos
        tr909,      // "Analógico 909": bombo con pegada, caja brillante
        count
    };

    const char* drumSoundName (DrumSound sound) noexcept;   // UTF-8
    const char* kitStyleName (KitStyle style) noexcept;     // UTF-8

    /** Nota MIDI General MIDI del sonido (canal 10). */
    int generalMidiNote (DrumSound sound) noexcept;

    /** Sonido del kit para una nota General MIDI (nada si no hay uno equivalente). */
    std::optional<DrumSound> soundForGeneralMidiNote (int note) noexcept;

    /** Grupo de corte: un charles cerrado o de pedal corta al abierto (0 = ninguno). */
    int chokeGroup (DrumSound sound) noexcept;

    /** Sintetiza un golpe a velocidad máxima (mono, pico ≈ 0,9). Determinista. */
    std::vector<float> synthesiseDrum (DrumSound sound, KitStyle style, double sampleRate);
}
