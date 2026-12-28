#pragma once

#include "studio/AudioClip.h"
#include "studio/Timeline.h"

namespace amt::studio
{
    /** Límites de «Estirar o transponer» (los mismos que edit_clip en el servidor MCP). */
    constexpr double minStretchRatio = 0.25, maxStretchRatio = 4.0, maxStretchSemitones = 24.0;

    struct StretchedClip
    {
        juce::AudioBuffer<float> audio;
        PlacedClip placement;            // con el largo nuevo y offset 0
    };

    /** Lo que suena de una toma (su tramo, sin lo recortado). */
    juce::AudioBuffer<float> soundingAudio (const ClipData& data, const PlacedClip& placement);

    /**
        Cambia lo que dura (ratio 2 = el doble) y el tono (semitonos, con decimales) de un trozo de audio. Los
        fundidos se estiran con él. Bloquea: hilo de trabajo.
    */
    StretchedClip stretchClip (const juce::AudioBuffer<float>& audio, double sampleRate, const PlacedClip& placement, double ratio, double semitones);
}
