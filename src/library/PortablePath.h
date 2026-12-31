#pragma once

#include <juce_core/juce_core.h>

/**
    Rutas de instrumentos que valen en cualquier ordenador.

    En los archivos que se guardan (proyectos del estudio, ritmos y partituras) no se escribe
    la ruta completa de un SFZ o un SoundFont, que solo existe en este equipo y lleva el nombre
    de usuario de Windows, sino una de estas:

        library:mc-club/mc-club-drums/mc-club-drums.sfz   dentro de la biblioteca (la carpeta y lo de dentro)
        project:Instrumentos/mio.sfz                      dentro de la carpeta del proyecto
        home:Downloads/mio.sfz                            en otra parte de la carpeta del usuario

    Al abrir se busca el archivo en este ordenador. En memoria, la ubicación de un instrumento es
    su ruta completa si el archivo está aquí y, si no, la ruta portátil (así no se pierde al guardar).
    Los identificadores de plugins no son rutas y pasan tal cual.
*/
namespace amt::library::portable
{
    /** La carpeta «Biblioteca» de la de datos (core/DataFolder.h): donde se instala el contenido descargable. */
    juce::File contentRoot();
    /** Esa y las de las carpetas de datos que se usaron antes, donde puede quedar contenido instalado. */
    juce::Array<juce::File> contentRoots();

    /** Las carpetas de muestras del usuario. Las pone quien gestiona la biblioteca (programa o servidor MCP). */
    void setLibraryFolders (const juce::Array<juce::File>& folders);
    juce::Array<juce::File> getLibraryFolders();

    /** Las carpetas guardadas en un library.xml. */
    juce::Array<juce::File> foldersFromLibraryFile (const juce::File& libraryFile);

    /** true si es una de las rutas portátiles de arriba. */
    bool isPortable (const juce::String& location);

    /** Cómo se guarda una ubicación. Una ruta fuera de la biblioteca, del proyecto y del usuario se queda como está. */
    juce::String toPortable (const juce::String& location, const juce::File& projectFolder = {});

    /**
        Ruta completa en este ordenador si el archivo está; si no, la ruta portátil. Entiende también las rutas
        completas de otro ordenador (proyectos de antes de la v0.36) cuando apuntan a una biblioteca.
    */
    juce::String resolve (const juce::String& stored, const juce::File& projectFolder = {});

    /** Paquete de la biblioteca al que apunta ("mc-club"), o vacío si no es una ruta "library:". */
    juce::String packageOf (const juce::String& location);

    /**
        Cambia las rutas de instrumentos de un proyecto guardado (AMTPROJECT) por portátiles, sin tocar nada más.
        @param write  false: solo cuenta.
        @returns      cuántas ha cambiado (o cambiaría); -1 si no es un proyecto o no se pudo escribir.
    */
    int convertProjectFile (const juce::File& xmlFile, bool write);

    /** Versión de project.xml desde la que las rutas son portátiles. */
    constexpr int projectVersionWithPortablePaths = 4;
}
