#pragma once

#include "ai/AudioTools.h"

#include <initializer_list>
#include <optional>
#include <utility>

/**
    Piezas comunes de las herramientas sin interfaz (audio y composición): resultados,
    lectura y validación de argumentos, comprobación de rutas y esquemas JSON de MCP.
*/
namespace amt::ai::support
{
    juce::String u (const char* s);

    /** Número finito para JSON (NaN o infinito no son JSON válido). */
    juce::var num (double v, int decimals = 2);

    juce::DynamicObject::Ptr obj();
    ToolOutcome fail (const juce::String& message);
    ToolOutcome ok (juce::DynamicObject::Ptr o, const juce::String& summary);

    // --- Argumentos -------------------------------------------------------------------------
    /** Texto (error si falta y es obligatorio, o si no es texto). */
    std::optional<juce::String> text (const juce::var& args, const char* key, juce::String& error, bool required = true);
    /** Número opcional dentro de un rango. */
    std::optional<double> number (const juce::var& args, const char* key, double lo, double hi, juce::String& error);
    std::optional<bool> flag (const juce::var& args, const char* key, juce::String& error);
    /** Rechaza argumentos que la herramienta no conoce (suelen ser errores de la IA). */
    juce::String unknownArguments (const juce::var& args, std::initializer_list<const char*> known);

    // --- Rutas --------------------------------------------------------------------------------
    juce::File resolved (const juce::File& f);
    /** " Carpetas permitidas: A; B." para los errores de ruta (la IA no siempre ve las instrucciones del servidor). */
    juce::String allowedFoldersHint (const ToolContext& ctx);
    /** Archivo que se lee: ruta completa, existe y (si hay carpetas permitidas) está dentro. */
    juce::String checkInput (const ToolContext& ctx, const juce::String& path, juce::File& out);
    /** Destino de una escritura: dentro de las carpetas permitidas, nunca el original y nunca encima de otro. */
    juce::String checkOutput (const ToolContext& ctx, const juce::String& path, const juce::File& input, juce::File& out);

    /** Progreso de un tramo [from, to] de una tarea. */
    Progress range (const Progress& p, double from, double to);

    // --- Esquemas -----------------------------------------------------------------------------
    juce::var prop (const char* type, const juce::String& description);
    juce::var enumProp (std::initializer_list<const char*> values, const juce::String& description);
    juce::var enumProp (const juce::StringArray& values, const juce::String& description);
    juce::var schema (std::initializer_list<std::pair<const char*, juce::var>> properties, std::initializer_list<const char*> required);
    juce::var tool (const char* name, const juce::String& title, const juce::String& description, juce::var input,
                    bool readOnly, bool destructive);
}
