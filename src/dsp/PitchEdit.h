#pragma once

#include "dsp/PitchCorrector.h"

#include <cstdint>
#include <vector>

namespace amt::dsp
{
    /**
        Afinación a mano (estilo editor de notas): análisis del tono de una toma, división en
        notas y nueva síntesis con las notas movidas o aplanadas. C++ puro, sin tiempo real
        (trabaja con la toma entera), con tests.
    */

    /** Tono cada 'hop' muestras (centro de la ventana en k * hop). midi < 0 = sin tono. */
    struct PitchTrack
    {
        double sampleRate = 48000.0;
        int hop = 240;
        std::vector<float> midi;

        double midiAt (double sample) const noexcept;   // interpolado; < 0 si no hay tono
    };

    PitchTrack analysePitch (const float* audio, std::size_t numSamples, double sampleRate, VoiceType voice);

    /** Nota cantada: tramo con tono estable (muestras) y su altura (mediana, en MIDI con decimales). */
    struct SungNote
    {
        std::int64_t start = 0, end = 0;
        double midi = 60.0;
    };

    std::vector<SungNote> segmentNotes (const PitchTrack& track);

    /** Cambio de una nota: cuántos semitonos se mueve y cuánto se aplana (0 = como se cantó, 1 = recta). */
    struct NoteEdit
    {
        double shift = 0.0;
        double flatten = 0.0;

        bool isNeutral() const noexcept { return shift > -1.0e-4 && shift < 1.0e-4 && flatten < 1.0e-4; }
    };

    /** Lo que hace falta para que una nota quede en el semitono más cercano. */
    double shiftToNearestSemitone (const SungNote& note) noexcept;

    /**
        Nueva síntesis con las notas cambiadas (PSOLA sincronizado con el periodo real, conserva el
        timbre y la duración). Los tramos sin cambios y sin tono se copian tal cual.
        edits tiene un elemento por nota (los que falten cuentan como neutros).
    */
    std::vector<float> renderPitchEdit (const float* audio, std::size_t numSamples, double sampleRate,
                                        const PitchTrack& track, const std::vector<SungNote>& notes,
                                        const std::vector<NoteEdit>& edits);
}
