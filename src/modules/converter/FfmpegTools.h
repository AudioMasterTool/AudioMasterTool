#pragma once

#include "convert/ConversionSpec.h"
#include "convert/FfmpegOutput.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <optional>

namespace amt::modules::converter
{
    /** Rutas de ffmpeg y ffprobe. */
    struct ToolPaths
    {
        juce::File ffmpeg;
        juce::File ffprobe;

        bool isValid() const { return ffmpeg.existsAsFile() && ffprobe.existsAsFile(); }
    };

    /** "ffmpeg" -> "ffmpeg.exe" en Windows. */
    juce::String executableName (const juce::String& baseName);

    /**
        Busca ffmpeg y ffprobe (los dos en la misma carpeta), por este orden:
        1. La carpeta elegida por el usuario (si no está vacía).
        2. La subcarpeta "ffmpeg" junto al ejecutable (versión incluida con el programa).
        3. La carpeta del ejecutable.
        4. Las carpetas del PATH.
    */
    ToolPaths locateTools (const juce::File& customFolder);

    /** ffmpeg y ffprobe dentro de una carpeta concreta (pueden no existir). */
    ToolPaths toolsInFolder (const juce::File& folder);

    /**
        Lleva la cuenta de los procesos en marcha para poder detenerlos todos
        desde otro hilo (botón Cancelar o cierre de la ventana). Es seguro
        usarla desde varios hilos.
    */
    class ProcessRegistry
    {
    public:
        /** Devuelve false si ya se pidió cancelar: el proceso debe detenerse. */
        bool add (juce::ChildProcess& process);
        void remove (juce::ChildProcess& process);

        /** Detiene los procesos actuales y los que intenten registrarse después. */
        void cancelAll();

        /** Permite volver a lanzar procesos tras una cancelación. */
        void reset();

        bool isCancelled() const noexcept { return cancelled.load(); }

    private:
        juce::CriticalSection lock;
        juce::Array<juce::ChildProcess*> processes;
        std::atomic<bool> cancelled { false };
    };

    struct ProbeOutcome
    {
        bool ok = false;
        convert::ProbeInfo info;
        juce::String error;
    };

    /** Ejecuta ffprobe sobre un archivo (bloquea: llamar desde un hilo de trabajo). */
    ProbeOutcome runProbe (const juce::File& ffprobe, const juce::File& input, ProcessRegistry& registry);

    struct ConversionRequest
    {
        juce::File ffmpeg;
        juce::File input;
        juce::File output;                                  // nombre final
        convert::ConversionSettings settings;
        std::optional<convert::RawInputSpec> rawInput;
        double durationSeconds = -1.0;                      // para calcular el porcentaje
    };

    struct ConversionOutcome
    {
        enum class Result { done, failed, cancelled };

        Result result = Result::failed;
        juce::String message;
    };

    /**
        Convierte un archivo (bloquea: llamar desde un hilo de trabajo).
        Escribe primero en "<salida>.amtpart" y solo al terminar bien lo
        renombra al nombre final, así un fallo o una cancelación nunca deja
        archivos a medias ni estropea uno existente.

        @param onProgress  fracción 0..1 (o -1 si no se conoce) y segundos convertidos.
    */
    ConversionOutcome runConversion (const ConversionRequest& request,
                                     ProcessRegistry& registry,
                                     const std::function<void (double fraction, double seconds)>& onProgress);

    /** Archivo temporal que se usa mientras se convierte. */
    juce::File temporaryFileFor (const juce::File& output);
}
