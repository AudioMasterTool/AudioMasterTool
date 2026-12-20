// AudioMasterToolCLI: las herramientas de audio sin interfaz, para scripts y para IAs (servidor MCP).

#include "i18n/LanguageSetup.h"
#include "ai/AudioTools.h"
#include "i18n/I18n.h"
#include "ai/ComposeTools.h"
#include "ai/McpServer.h"
#include "core/Paths.h"

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>

#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>

#if JUCE_WINDOWS
 #include <fcntl.h>
 #include <io.h>
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <shellapi.h>
#endif

namespace
{
    using namespace amt;

    juce::String u (const char* s) { return juce::String::fromUTF8 (amt::i18n::tr (s)); }

    /** Argumentos en Unicode (en Windows, argv no trae bien las rutas con acentos). */
    juce::StringArray commandLineArguments (int argc, char* argv[])
    {
        juce::StringArray args;
       #if JUCE_WINDOWS
        juce::ignoreUnused (argc, argv);
        int count = 0;
        if (auto** wide = CommandLineToArgvW (GetCommandLineW(), &count))
        {
            for (int i = 1; i < count; ++i)
                args.add (juce::String (wide[i]));
            LocalFree (wide);
        }
       #else
        for (int i = 1; i < argc; ++i)
            args.add (juce::String::fromUTF8 (argv[i]));
       #endif
        return args;
    }

    void writeLine (const juce::String& text)
    {
        const auto* utf8 = text.toRawUTF8();
        std::fwrite (utf8, 1, std::strlen (utf8), stdout);
        std::fputc ('\n', stdout);
        std::fflush (stdout);
    }

    void writeError (const juce::String& text)
    {
        const auto* utf8 = text.toRawUTF8();
        std::fwrite (utf8, 1, std::strlen (utf8), stderr);
        std::fputc ('\n', stderr);
        std::fflush (stderr);
    }

    juce::PropertiesFile::Options settingsOptions()
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "AudioMasterTool";
        options.filenameSuffix = ".settings";
        options.folderName = "AudioMasterTool";
        options.osxLibrarySubFolder = "Application Support";
        return options;
    }

    /** Catálogo de la biblioteca del programa (instrumentos SFZ y SoundFont): junto a sus ajustes. */
    juce::File libraryFromSettings()
    {
        return settingsOptions().getDefaultFile().getParentDirectory().getChildFile ("library.xml");
    }

    /** Idioma: --lang es|en, si no el elegido en el programa y, si no hay ajustes, el del sistema. */
    void setupLanguage (const juce::StringArray& args)
    {
        if (const int lang = args.indexOf ("--lang"); lang >= 0 && lang + 1 < args.size())
        {
            i18n::applyLanguage (i18n::languageFromCode (args[lang + 1].toStdString()));
            return;
        }
        auto options = settingsOptions();
        const auto file = options.getDefaultFile();
        if (! file.existsAsFile())
        {
            i18n::applyLanguage (i18n::systemLanguage());
            return;
        }
        options.millisecondsBeforeSaving = -1;          // solo lectura: nunca guarda
        juce::PropertiesFile settings (file, options);
        i18n::applyLanguage (i18n::savedLanguage (&settings));
    }

    /** Carpeta de FFmpeg elegida en el conversor del programa (si hay ajustes guardados). */
    juce::File ffmpegFromSettings()
    {
        auto options = settingsOptions();
        const auto file = options.getDefaultFile();
        if (! file.existsAsFile())
            return {};
        options.millisecondsBeforeSaving = -1;          // solo lectura: nunca guarda
        juce::PropertiesFile settings (file, options);
        return fileFromPath (settings.getValue ("converter.ffmpegFolder"));
    }

    void printHelp()
    {
        writeLine (juce::String ("AudioMasterToolCLI " JUCE_APPLICATION_VERSION_STRING) + u (
            " — herramientas de audio sin interfaz (salida en JSON)\n"
            "\n"
            "Uso:\n"
            "  AudioMasterToolCLI info <archivo>                Formato y duración\n"
            "  AudioMasterToolCLI analyze <archivo>             Tempo, compás, tonalidad, acordes y sonoridad\n"
            "  AudioMasterToolCLI loudness <archivo>            Sonoridad EBU R128 y pico real\n"
            "  AudioMasterToolCLI tags <archivo>                Etiquetas\n"
            "  AudioMasterToolCLI presets                       Estilos de masterizado\n"
            "  AudioMasterToolCLI call <herramienta> '<json>'   Cualquier herramienta con sus argumentos\n"
            "  AudioMasterToolCLI --list-tools                  Herramientas y sus argumentos (JSON Schema)\n"
            "  AudioMasterToolCLI --mcp                         Servidor MCP por stdio (para asistentes de IA)\n"
            "\n"
            "Para componer (create_project, add_track, write_chords, write_bass, write_drums, write_notes, copy_bars,\n"
            "set_track, set_master, render_mix...) usa \"call\" o el servidor MCP; --list-tools da sus argumentos.\n"
            "\n"
            "Opciones:\n"
            "  --allow <carpeta>   Permite leer y escribir solo dentro de esa carpeta (se puede repetir).\n"
            "                      Sin --allow se puede leer en cualquier sitio pero no se escribe nada.\n"
            "  --ffmpeg <carpeta>  Carpeta de ffmpeg y ffprobe (por defecto, la del conversor del programa).\n"
            "  --library <archivo> library.xml con los instrumentos SFZ/SoundFont (por defecto, el del programa).\n"
            "  --lang es|en        Idioma de los mensajes (por defecto, el del programa).\n"
            "\n"
            "Nunca se sobrescribe un archivo ni se toca el original (salvo las etiquetas con write_tags).\n"
            "Código de salida: 0 si va bien, 1 si la herramienta falla, 2 si los argumentos no son válidos."));
    }

    int runTool (const juce::String& name, const juce::var& args, const ai::ToolContext& ctx)
    {
        if (! ai::isKnownTool (name))
        {
            writeError (u ("Herramienta desconocida: ") + name + u (". Usa --list-tools."));
            return 2;
        }
        const auto outcome = ai::callTool (name, args, ctx, [] (double) { return true; });
        writeLine (juce::JSON::toString (outcome.data, juce::JSON::FormatOptions{}.withMaxDecimalPlaces (6)));
        return outcome.isError ? 1 : 0;
    }

    int runMcp (const ai::ToolContext& ctx)
    {
        ai::McpServer server (ctx, [] (const juce::String& line) { writeLine (line); }, JUCE_APPLICATION_VERSION_STRING);
        std::string line;
        while (std::getline (std::cin, line))
            server.handleLine (juce::String::fromUTF8 (line.data(), static_cast<int> (line.size())));
        // El cliente cerró la entrada: se terminan las respuestas pendientes y se sale
        server.waitUntilIdle();
        return 0;
    }
}

int main (int argc, char* argv[])
{
   #if JUCE_WINDOWS
    // Sin conversión de saltos de línea: MCP usa "\n" y los datos van en UTF-8
    _setmode (_fileno (stdin), _O_BINARY);
    _setmode (_fileno (stdout), _O_BINARY);
   #endif

    const auto args = commandLineArguments (argc, argv);
    setupLanguage (args);
    ai::ToolContext ctx;
    juce::StringArray rest;
    bool mcp = false, listTools = false;
    juce::File ffmpeg;
    for (int i = 0; i < args.size(); ++i)
    {
        const auto& a = args[i];
        if (a == "--library")
        {
            if (i + 1 >= args.size() || ! fileFromPath (args[i + 1]).existsAsFile())
            {
                writeError (u ("Falta el archivo library.xml después de --library (usa una ruta completa)."));
                return 2;
            }
            ctx.libraryFile = fileFromPath (args[++i]);
        }
        else if (a == "--allow" || a == "--ffmpeg")
        {
            if (i + 1 >= args.size())
            {
                writeError (u ("Falta la carpeta después de ") + a);
                return 2;
            }
            const auto folder = fileFromPath (args[++i]);
            if (! folder.isDirectory())
            {
                writeError (u ("No existe la carpeta «") + args[i] + u ("» (usa una ruta completa)."));
                return 2;
            }
            if (a == "--allow")
                ctx.allowedFolders.add (folder);
            else
                ffmpeg = folder;
        }
        else if (a == "--lang")
        {
            if (i + 1 >= args.size() || (args[i + 1] != "es" && args[i + 1] != "en"))
            {
                writeError (u ("Después de --lang va es o en."));
                return 2;
            }
            ++i;   // ya aplicado en setupLanguage
        }
        else if (a == "--mcp")                         mcp = true;
        else if (a == "--list-tools")                  listTools = true;
        else if (a == "--help" || a == "-h" || a == "/?") { printHelp(); return 0; }
        else if (a == "--version")                     { writeLine (JUCE_APPLICATION_VERSION_STRING); return 0; }
        else                                            rest.add (a);
    }
    ctx.ffmpegFolder = ffmpeg != juce::File() ? ffmpeg : ffmpegFromSettings();
    if (ctx.libraryFile == juce::File())
        ctx.libraryFile = libraryFromSettings();
    // El proyecto que se compone queda abierto entre llamadas (y se cierra antes de salir)
    ctx.compose = std::make_shared<ai::ComposeSession>();

    if (mcp)
    {
        if (! rest.isEmpty())
        {
            writeError (u ("--mcp no admite más órdenes."));
            return 2;
        }
        return runMcp (ctx);
    }
    if (listTools)
    {
        writeLine (juce::JSON::toString (ai::toolDefinitions()));
        return 0;
    }
    if (rest.isEmpty())
    {
        printHelp();
        return 2;
    }

    const auto command = rest[0];
    auto pathArgs = [&rest] (const char* key)
    {
        auto o = juce::DynamicObject::Ptr (new juce::DynamicObject());
        o->setProperty (key, rest[1]);
        return juce::var (o.get());
    };
    if ((command == "info" || command == "analyze" || command == "loudness" || command == "tags") && rest.size() == 2)
    {
        const char* tool = command == "info" ? "audio_info" : command == "analyze" ? "analyze_audio"
                         : command == "loudness" ? "measure_loudness" : "read_tags";
        return runTool (tool, pathArgs ("path"), ctx);
    }
    if (command == "presets" && rest.size() == 1)
        return runTool ("list_mastering_presets", {}, ctx);
    if (command == "call" && (rest.size() == 2 || rest.size() == 3))
    {
        juce::var parsed (new juce::DynamicObject());
        if (rest.size() == 3)
        {
            if (const auto r = juce::JSON::parse (rest[2], parsed); r.failed() || ! parsed.isObject())
            {
                writeError (u ("Los argumentos tienen que ser un objeto JSON: ") + r.getErrorMessage());
                return 2;
            }
        }
        return runTool (rest[1], parsed, ctx);
    }
    writeError (u ("Orden no válida. Usa --help."));
    return 2;
}
