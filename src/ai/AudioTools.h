#pragma once

#include <juce_core/juce_core.h>

#include <functional>
#include <memory>

namespace amt::ai
{
    /**
        Herramientas de audio para usar sin interfaz: desde la línea de órdenes o desde una IA
        (servidor MCP). Cada herramienta recibe sus argumentos como un objeto JSON y devuelve un
        objeto JSON.

        Seguridad:
        - Las rutas tienen que ser completas.
        - Con carpetas permitidas, solo se lee y se escribe dentro de ellas. Sin carpetas
          permitidas, se puede leer en cualquier sitio pero no se escribe nada.
        - Nunca se sobrescribe un archivo: si el destino existe, se usa un nombre libre
          ("Canción (2).wav") y el resultado dice cuál. El original nunca se toca, salvo las
          etiquetas con write_tags, que es lo que pide esa herramienta (y se escriben sobre una
          copia que se comprueba antes de sustituir al original).
    */
    class ComposeSession;
    class BackgroundJobs;

    struct ToolContext
    {
        juce::Array<juce::File> allowedFolders;
        juce::File ffmpegFolder;                 // vacía: se busca como en el conversor
        juce::File libraryFile;                  // library.xml del programa (instrumentos SFZ y SoundFont instalados)
        /** Proyecto abierto entre llamadas (servidor MCP). Sin él, cada llamada abre el proyecto otra vez. */
        std::shared_ptr<ComposeSession> compose;
        juce::File voiceFolder;                  // banco de voz ya descomprimido (vacío: la voz instalada con el programa)
        juce::File musicFolder;                  // motor y modelos de música con IA (vacío: los instalados con el programa)
        /** Trabajos en segundo plano (servidor MCP). Sin ellos, las exportaciones se esperan hasta el final. */
        std::shared_ptr<BackgroundJobs> jobs;
    };

    struct ToolOutcome
    {
        bool isError = false;
        juce::var data;                          // objeto con el resultado (o { "error": ... })
        juce::String text;                       // resumen para leer
    };

    /** 0..1; devuelve false para cancelar. */
    using Progress = std::function<bool (double)>;

    /** Definiciones de las herramientas (formato de MCP: name, title, description, inputSchema, annotations). */
    juce::var toolDefinitions();

    bool isKnownTool (const juce::String& name);

    /** Ejecuta una herramienta. Bloquea (puede tardar): llamar desde un hilo de trabajo. */
    ToolOutcome callTool (const juce::String& name, const juce::var& arguments, const ToolContext& context,
                          const Progress& progress = {});

    /** true si 'file' está dentro de alguna de las carpetas (o es una de ellas), tras resolver enlaces. */
    bool isInsideFolders (const juce::File& file, const juce::Array<juce::File>& folders);

    /** "Pop / rock" -> "pop-rock", "Clásica / orquesta" -> "clasica-orquesta". */
    juce::String slugify (const juce::String& text);
}
