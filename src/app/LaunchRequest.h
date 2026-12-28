#pragma once

#include <juce_core/juce_core.h>

namespace amt::app
{
    /** Una canción por crear: con qué pistas, tempo y compás. */
    struct NewSong
    {
        juce::String name;
        juce::String templateId;         // una de SongTemplates, o vacío si es de un archivo
        juce::File templateFile;         // plantilla guardada por el usuario
        double bpm = 120.0;
        int beatsPerBar = 4;
    };

    /** Lo que se elige en la pantalla de arranque. */
    struct LaunchRequest
    {
        enum class Kind
        {
            enter,           // al programa, sin abrir una canción
            continueLast,    // la última canción
            openSong,        // 'file': la carpeta de una canción, su project.xml o un .zip
            newSong,
            tool             // 'tool': una página
        };
        Kind kind = Kind::enter;
        juce::File file;
        NewSong song;
        juce::String tool;
    };
}
