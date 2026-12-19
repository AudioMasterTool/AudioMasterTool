#pragma once

#include <juce_core/juce_core.h>

namespace amt
{
    /**
        true solo si el texto es una ruta completa en este sistema:
        "C:\..." o "\\servidor\..." en Windows, "/..." en el resto.
        juce::File::isAbsolutePath() también acepta "\carpeta" en Windows,
        pero juce::File no la admite (aviso de depuración), así que todo texto
        que venga de ajustes, del disco o del sistema se comprueba con esta función.
    */
    inline bool isFullPath (const juce::String& path)
    {
       #if JUCE_WINDOWS
        if (path.length() >= 3 && juce::CharacterFunctions::isLetter (path[0]) && path[1] == ':'
            && (path[2] == '\\' || path[2] == '/'))
            return true;
        return path.startsWith ("\\\\") || path.startsWith ("//");
       #else
        return path.startsWithChar ('/');
       #endif
    }

    /** Archivo a partir de un texto guardado; juce::File() si no es una ruta completa. */
    inline juce::File fileFromPath (const juce::String& path)
    {
        const auto trimmed = path.trim().unquoted();
        return isFullPath (trimmed) ? juce::File (trimmed) : juce::File();
    }
}
