#pragma once

#include <juce_core/juce_core.h>

#include <functional>

/**
    Copiar un proyecto entero («Guardar como») y empaquetarlo en un zip para dárselo a alguien.
    Sin interfaz y sin motor: trabaja con lo guardado en disco. Todo bloquea (hilo de trabajo).
*/
namespace amt::studio
{
    /** Avance de 0 a 1; devuelve false para cancelar. */
    using KeepGoing = std::function<bool (double progress)>;

    /** La carpeta, si no existe, o la primera libre: "nombre (2)", "nombre (3)"... Un punto en el nombre ("Canción 11.15") no es una extensión. */
    juce::File freeFolder (const juce::File& wanted);

    /**
        Copia a una carpeta nueva todo lo del proyecto menos project.xml (lo escribe después
        StudioEngine::continueIn), los autoguardados y las copias de seguridad. Si falla o se cancela, no deja nada.
    */
    juce::String copyProjectFiles (const juce::File& from, const juce::File& to, const KeepGoing& keepGoing);

    struct PackageOptions
    {
        /** Meter en el zip los SFZ y SoundFont que quien lo reciba no pueda descargar desde el programa. */
        bool includeInstruments = true;
        /** El instrumento (ruta portátil "library:paquete/...") está en el catálogo descargable. */
        std::function<bool (const juce::String& location)> isDownloadable;
    };

    struct PackageReport
    {
        int files = 0;
        juce::int64 bytes = 0;               // lo que ocupa el zip
        juce::StringArray included;          // instrumentos que van dentro
        juce::StringArray downloadable;      // los descargará quien lo abra
        juce::StringArray notIncluded;       // plugins e instrumentos que tendrá que conseguir
        juce::StringArray missing;           // tomas cuyo archivo no está en la carpeta
    };

    /**
        Zip con la última versión guardada del proyecto y solo lo que usa: sus tomas (con los datos para volver a
        editarlas), sus notas y, si se pide, sus instrumentos, a los que el project.xml del zip apunta dentro del
        propio proyecto. El original no cambia.
    */
    juce::String packProject (const juce::File& projectFolder, const juce::File& zipFile, const PackageOptions& options,
                              const KeepGoing& keepGoing, PackageReport& report);

    /**
        Descomprime un proyecto en una carpeta nueva dentro de 'parent' (con el nombre del zip). Rechaza los zip que no
        son un proyecto y las rutas que saldrían de esa carpeta. Si falla o se cancela, no deja nada.
    */
    juce::String unpackProject (const juce::File& zipFile, const juce::File& parent, const KeepGoing& keepGoing, juce::File& projectFolder);
}
