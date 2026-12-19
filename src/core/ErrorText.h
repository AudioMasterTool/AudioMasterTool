#pragma once

#include <juce_core/juce_core.h>

#include <exception>

namespace amt
{
    /**
        Texto de un mensaje de error que viene de fuera (excepciones de bibliotecas, del
        sistema...). En Windows suelen venir en la página de códigos del sistema y no en
        UTF-8 ("No hay suficientes recursos..."): juce::String::fromUTF8 los rechazaría.
        Si el texto es UTF-8 válido se usa tal cual; si no, se convierte desde la página de
        códigos de Windows (o como Latin-1 en otros sistemas).
    */
    juce::String errorText (const char* message);

    /**
        Lo mismo para texto de otro programa con su longitud (salida de yt-dlp, FFmpeg...):
        UTF-8 si lo es; si no, la página de códigos de Windows (o Latin-1).
    */
    juce::String externalText (const char* data, size_t size);

    inline juce::String errorText (const std::exception& e) { return errorText (e.what()); }
}
