#pragma once

#include "ai/AudioTools.h"

#include <memory>
#include <optional>
#include <utility>

namespace amt::ai
{
    /**
        Proyecto del Estudio abierto entre llamadas (sin tarjeta de sonido: el motor se prepara a
        48 kHz y solo se usa para editar y mezclar). Si alguien cambia el proyecto en disco (el
        programa, otra IA), se vuelve a abrir antes de la siguiente orden.

        Hilos: se usa desde un solo hilo a la vez (el de las herramientas del servidor MCP).
    */
    class ComposeSession
    {
    public:
        ComposeSession();
        ~ComposeSession();

        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    /**
        Herramientas para componer una canción entera en un proyecto del Estudio: pistas MIDI con
        instrumentos, acordes, bajo, batería y melodías escritas, estructura (copiar compases),
        mezcla con los pedales del programa y exportación. Mismas reglas de seguridad que el resto:
        solo se escribe dentro de las carpetas permitidas.
    */
    namespace compose_tools
    {
        void addDefinitions (juce::Array<juce::var>& list);
        bool isKnown (const juce::String& name);
        /** «Am», «F# minor», «Sol mayor»: tónica (0 = Do) y si es menor. */
        std::optional<std::pair<int, bool>> parseKeyName (const juce::String& text);
        /** Las que cambian el proyecto en el momento y pueden ir en un batch. */
        bool canBatch (const juce::String& name);
        ToolOutcome call (const juce::String& name, const juce::var& args, const ToolContext& context, const Progress& progress);
        /** Pone en su proyecto lo que se haya terminado de cantar y nadie haya preguntado (al cerrar el servidor MCP). */
        void finishPending (const ToolContext& context);
    }
}
