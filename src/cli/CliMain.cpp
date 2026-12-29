// AudioMasterToolCLI: las herramientas de audio sin interfaz, para scripts y para IAs (servidor MCP).

#include "library/PortablePath.h"
#include "i18n/LanguageSetup.h"
#include "ai/AudioTools.h"
#include "i18n/I18n.h"
#include "ai/BackgroundJobs.h"
#include "ai/ComposeTools.h"
#include "ai/McpServer.h"
#include "core/Paths.h"
#include "generation/MusicModelStore.h"
#include "singing/VoiceStore.h"
#include "update/Signature.h"

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_cryptography/juce_cryptography.h>

#include <cstdio>
#include <cstring>
#include <iostream>
#include <random>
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
            "  AudioMasterToolCLI install-voice [zip]           Instala la voz que canta (pide --accept-terms)\n"
            "  AudioMasterToolCLI install-music [modelo]        Descarga el motor y un modelo de música con IA (varios GB)\n"
            "  AudioMasterToolCLI make-portable <carpeta>       Quita de los proyectos las rutas de este ordenador (enseña qué\n"
            "                                                   haría; con --write lo hace)\n"
            "  AudioMasterToolCLI release-keys <carpeta>        Crea las claves para firmar las versiones publicadas\n"
            "  AudioMasterToolCLI sign-release <paquete.zip>    Firma un paquete (clave en AMT_UPDATE_SIGNING_KEY)\n"
            "\n"
            "Para componer (create_project, add_track, write_chords, write_bass, write_drums, write_notes, copy_bars,\n"
            "set_track, set_master, render_mix...) usa \"call\" o el servidor MCP; --list-tools da sus argumentos.\n"
            "\n"
            "Opciones:\n"
            "  --allow <carpeta>   Permite leer y escribir solo dentro de esa carpeta (se puede repetir).\n"
            "                      Sin --allow se puede leer en cualquier sitio pero no se escribe nada.\n"
            "  --ffmpeg <carpeta>  Carpeta de ffmpeg y ffprobe (por defecto, la del conversor del programa).\n"
            "  --library <archivo> library.xml con los instrumentos SFZ/SoundFont (por defecto, el del programa).\n"
            "  --voice <carpeta>   Banco de voz CHiAKi ya descomprimido (por defecto, el instalado con el programa).\n"
            "  --music-ai <carpeta> Motor y modelos de música con IA (por defecto, los instalados con el programa).\n"
            "  --lang es|en        Idioma de los mensajes (por defecto, el del programa).\n"
            "\n"
            "Nunca se sobrescribe un archivo ni se toca el original (salvo las etiquetas con write_tags).\n"
            "Código de salida: 0 si va bien, 1 si la herramienta falla, 2 si los argumentos no son válidos."));
    }

    /** Descarga e instala la voz cantada (o la instala de un zip ya descargado). Solo tras aceptar sus condiciones. */
    int installVoice (bool accepted, const juce::File& zip)
    {
        const auto& voice = singing::chiaki();
        writeLine (juce::String (voice.name) + " " + voice.version + "  ·  " + voice.page);
        if (singing::installedVoice (voice) != nullptr)
        {
            writeLine (u ("La voz ya está instalada."));
            return 0;
        }
        if (! accepted)
        {
            writeError (u ("Lee sus condiciones de uso y, si las aceptas, repite la orden con --accept-terms: ") + voice.termsUrl);
            return 2;
        }
        int lastPercent = -10;
        const auto progress = [&lastPercent] (double p, const juce::String& text)
        {
            const int percent = p < 0.0 ? -1 : static_cast<int> (p * 100.0);
            if (percent < 0 || percent >= lastPercent + 5)
            {
                lastPercent = std::max (percent, lastPercent);
                writeLine ((percent >= 0 ? juce::String (percent) + " %  " : juce::String()) + text);
            }
            return true;
        };
        const auto error = zip == juce::File() ? singing::downloadVoice (voice, progress) : singing::installVoiceZip (voice, zip, progress);
        if (error.isNotEmpty())
        {
            writeError (error);
            return 1;
        }
        writeLine (u ("Voz instalada. Al publicar una canción pon el crédito: ") + voice.credit);
        return 0;
    }

    /** Descarga el motor y un modelo de música con IA (ACE-Step). Sin decir cuál, el de por defecto. */
    int installMusic (const juce::String& id)
    {
        const auto* model = id.isEmpty() ? &generation::musicModels().front() : generation::findMusicModel (id);
        if (model == nullptr)
        {
            juce::StringArray ids;
            for (const auto& m : generation::musicModels())
                ids.add (m.id);
            writeError (u ("No existe el modelo «") + id + u ("». Hay: ") + ids.joinIntoString (", ") + ".");
            return 2;
        }
        writeLine (juce::String (model->name) + "  ·  " + model->licence + "  ·  " + model->page);
        int lastPercent = -10;
        juce::String lastText;
        const auto error = generation::installMusicModel (*model, [&] (double p, const juce::String& text)
        {
            const int percent = p < 0.0 ? -1 : static_cast<int> (p * 100.0);
            if (percent >= lastPercent + 2 || (percent < 0 && text != lastText))
            {
                lastPercent = std::max (percent, lastPercent);
                writeLine ((percent >= 0 ? juce::String (percent) + " %  " : juce::String()) + text);
            }
            lastText = text;
            return true;
        });
        if (error.isNotEmpty())
        {
            writeError (error);
            return 1;
        }
        writeLine (u ("Modelo instalado. Crédito para la canción: ") + model->credit);
        return 0;
    }

    // --- Firma de las versiones publicadas ------------------------------------------------
    /**
        Crea el par de claves de las actualizaciones en 'folder': clave-actualizaciones.pub (pública:
        va en packaging/ del repositorio) y clave-actualizaciones-PRIVADA.txt (secreta: va en el
        secreto AMT_UPDATE_SIGNING_KEY de GitHub y en ningún otro sitio). No sobrescribe nada.
    */
    int createReleaseKeys (const juce::File& folder)
    {
        const auto pub = folder.getChildFile ("clave-actualizaciones.pub");
        const auto secret = folder.getChildFile ("clave-actualizaciones-PRIVADA.txt");
        if (! folder.isDirectory())
        {
            writeError (u ("No existe la carpeta «") + folder.getFullPathName() + u ("»."));
            return 2;
        }
        if (pub.exists() || secret.exists())
        {
            writeError (u ("Ya hay claves en esa carpeta; no se sobrescriben."));
            return 2;
        }
        std::random_device device;      // generador del sistema (criptográfico en Windows y Linux)
        std::array<std::uint8_t, 32> seed {};
        for (auto& b : seed)
            b = static_cast<std::uint8_t> (device() & 0xff);
        auto pair = update::keyPairFromSeed (seed);
        const auto publicHex = update::toHex (pair.publicKey.data(), pair.publicKey.size());
        const auto secretHex = update::toHex (pair.secretKey.data(), pair.secretKey.size());
        std::fill (pair.secretKey.begin(), pair.secretKey.end(), std::uint8_t { 0 });
        if (! pub.replaceWithText (juce::String (publicHex) + "\n") || ! secret.replaceWithText (juce::String (secretHex) + "\n"))
        {
            writeError (u ("No se pudieron escribir las claves."));
            return 1;
        }
        writeLine (u ("Clave pública: ") + pub.getFullPathName());
        writeLine (u ("Clave privada: ") + secret.getFullPathName()
                   + u (" (cópiala en el secreto AMT_UPDATE_SIGNING_KEY de GitHub y bórrala de aquí)"));
        return 0;
    }

    /**
        Firma un paquete con la clave privada de la variable de entorno AMT_UPDATE_SIGNING_KEY
        (así la clave no pasa por ningún archivo) y escribe <paquete>.sig junto a él.
    */
    int signRelease (const juce::File& package)
    {
        if (! package.existsAsFile())
        {
            writeError (u ("No existe el paquete «") + package.getFullPathName() + u ("»."));
            return 2;
        }
        auto secret = update::parseSecretKey (juce::SystemStats::getEnvironmentVariable ("AMT_UPDATE_SIGNING_KEY", {}).toStdString());
        if (! secret.has_value())
        {
            writeError (u ("Falta la clave privada en la variable de entorno AMT_UPDATE_SIGNING_KEY (128 cifras hexadecimales)."));
            return 2;
        }
        juce::FileInputStream in (package);
        if (! in.openedOk())
        {
            writeError (u ("No se puede leer el paquete."));
            return 1;
        }
        const auto hash = juce::SHA256 (in).toHexString();
        const auto statement = update::signedStatement (package.getFileName().toStdString(), hash.toStdString());
        const auto signature = update::sign (*secret, statement);
        std::fill (secret->begin(), secret->end(), std::uint8_t { 0 });

        // Se comprueba con la clave pública del repositorio, si está: así no se publica algo que no pasaría
        const auto pubFile = juce::File::getCurrentWorkingDirectory().getChildFile ("packaging").getChildFile ("clave-actualizaciones.pub");
        if (pubFile.existsAsFile())
        {
            const auto key = update::parsePublicKey (pubFile.loadFileAsString().trim().toStdString());
            if (! key.has_value() || ! update::verify (*key, statement, signature))
            {
                writeError (u ("La clave privada no corresponde a packaging/clave-actualizaciones.pub."));
                return 1;
            }
        }

        const auto sigFile = package.getSiblingFile (package.getFileName() + ".sig");
        if (! sigFile.replaceWithText (juce::String (update::toHex (signature.data(), signature.size())) + "\n"))
        {
            writeError (u ("No se pudo escribir la firma."));
            return 1;
        }
        writeLine (u ("Firma: ") + sigFile.getFullPathName());
        return 0;
    }

    /** Pasa a rutas portátiles los proyectos de una carpeta (y sus copias): project.xml, project_v2.xml, copias de seguridad... */
    int makePortable (const juce::File& folder, bool write, const juce::File& libraryFile)
    {
        if (! folder.isDirectory())
        {
            writeError (u ("Indica la ruta completa de una carpeta."));
            return 2;
        }
        library::portable::setLibraryFolders (library::portable::foldersFromLibraryFile (libraryFile));
        int files = 0, paths = 0, failed = 0;
        for (const auto& file : folder.findChildFiles (juce::File::findFiles, true, "project*.xml", juce::File::FollowSymlinks::no))
        {
            const int changed = library::portable::convertProjectFile (file, write);
            if (changed > 0)
            {
                ++files;
                paths += changed;
                writeLine (file.getRelativePathFrom (folder) + ": " + juce::String (changed));
            }
            else if (changed < 0)
            {
                ++failed;
                writeError (u ("No se pudo leer o escribir como proyecto: ") + file.getFullPathName());
            }
        }
        writeLine (juce::String (files) + (write ? u (" proyectos cambiados, ") : u (" proyectos por cambiar, "))
                   + juce::String (paths) + u (" rutas de instrumentos."));
        if (! write && files > 0)
            writeLine (u ("No se ha escrito nada. Añade --write para hacerlo."));
        return failed > 0 ? 1 : 0;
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
        ai::compose_tools::finishPending (ctx);      // una voz ya cantada que nadie llegó a pedir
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
    bool mcp = false, listTools = false, acceptTerms = false;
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
        else if (a == "--voice")
        {
            if (i + 1 >= args.size() || ! fileFromPath (args[i + 1]).isDirectory())
            {
                writeError (u ("Falta la carpeta de la voz después de --voice (usa una ruta completa)."));
                return 2;
            }
            ctx.voiceFolder = fileFromPath (args[++i]);
        }
        else if (a == "--music-ai")
        {
            if (i + 1 >= args.size() || ! fileFromPath (args[i + 1]).isDirectory())
            {
                writeError (u ("Falta la carpeta después de ") + a);
                return 2;
            }
            ctx.musicFolder = fileFromPath (args[++i]);
        }
        else if (a == "--accept-terms")                acceptTerms = true;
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
        ctx.jobs = std::make_shared<ai::BackgroundJobs>();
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
    if (command == "install-voice" && rest.size() <= 2)
        return installVoice (acceptTerms, rest.size() == 2 ? fileFromPath (rest[1]) : juce::File());
    if (command == "install-music" && rest.size() <= 2)
        return installMusic (rest.size() == 2 ? rest[1] : juce::String());
    if (command == "make-portable" && (rest.size() == 2 || (rest.size() == 3 && rest[2] == "--write")))
        return makePortable (fileFromPath (rest[1]), rest.size() == 3, ctx.libraryFile);
    if (command == "release-keys" && rest.size() == 2)
        return createReleaseKeys (fileFromPath (rest[1]));
    if (command == "sign-release" && rest.size() == 2)
        return signRelease (fileFromPath (rest[1]));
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
