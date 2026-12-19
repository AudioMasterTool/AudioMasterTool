#pragma once

#include "practice/PracticePlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <functional>
#include <memory>

namespace amt::practice
{
    constexpr double maxTrackMinutes = 20.0;

    /**
        Carga una canción en memoria. WAV, AIFF, FLAC, Ogg y MP3 se leen directamente;
        el resto (M4A/AAC, Opus, WMA, vídeos...) se decodifica con FFmpeg si está disponible
        ('ffmpegFolder' = carpeta elegida en el conversor, puede estar vacía).
        Bloquea: llamar desde un hilo de trabajo. 'shouldStop' permite cancelar.
    */
    std::unique_ptr<Track> loadTrack (const juce::File& file, const juce::File& ffmpegFolder, juce::String& error,
                                      const std::function<bool()>& shouldStop);

    /** Extensiones para el diálogo de abrir. */
    juce::String trackPatterns();
}
