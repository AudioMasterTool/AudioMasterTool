#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <functional>
#include <vector>

namespace amt::media
{
    /** Formatos de salida de audio para guardar o exportar. */
    enum class AudioFileFormat { wav24, wav16, flac, mp3 };

    /** ".wav", ".flac" o ".mp3". */
    juce::String extensionFor (AudioFileFormat format);

    /** Nombre corto para menús ("WAV 24 bits", ...). */
    juce::String labelFor (AudioFileFormat format);

    /** Formato que corresponde a la extensión del archivo (WAV 24 si no se reconoce). */
    AudioFileFormat formatForFile (const juce::File& file);

    /**
        Escribe audio en un archivo (bloquea: llamar desde un hilo de trabajo).
        WAV a 24 bits o a 16 con tramado, FLAC a 24 bits, MP3 a 320 kbit/s con FFmpeg
        (si no lo encuentra, guarda en WAV y lo dice en el mensaje).
        Se escribe primero a un archivo temporal junto al destino y después se sustituye,
        para no dejar el original a medias si algo falla.
        'progress' recibe 0..1; si devuelve false, se cancela.
        Devuelve el error o vacío. Si 'notice' no es nulo, recibe avisos que no son error.
        'ffmpegFolder': carpeta de FFmpeg elegida en el conversor (vacía: se busca junto al programa y en el PATH).
        Si no hay FFmpeg para el MP3, el WAV se guarda con un nombre libre: nunca encima de otro archivo.
    */
    juce::String writeAudioFile (std::vector<std::vector<float>> audio, double sampleRate, const juce::File& output,
                                 AudioFileFormat format, const std::function<bool (double)>& progress,
                                 juce::String* notice = nullptr, const juce::File& ffmpegFolder = {});
}
