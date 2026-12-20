#include "media/WebDownloader.h"
#include "i18n/I18n.h"

#include "core/ErrorText.h"
#include "library/ContentCatalog.h"
#include "modules/converter/FfmpegTools.h"

#include <juce_cryptography/juce_cryptography.h>

#include <atomic>
#include <thread>

namespace amt::media
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

       #if JUCE_WINDOWS
        constexpr const char* assetName = "yt-dlp.exe";
       #else
        constexpr const char* assetName = "yt-dlp";
       #endif

        juce::String fetchText (const juce::String& url, int& status)
        {
            auto in = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                             .withConnectionTimeoutMs (20000)
                                                             .withNumRedirectsToFollow (10)
                                                             .withStatusCode (&status)
                                                             .withExtraHeaders ("User-Agent: AudioMasterTool\r\n"));
            if (in == nullptr || status != 200)
                return {};
            return in->readEntireStreamAsString();
        }

        /** Lee la salida del proceso línea a línea mientras corre. */
        template <typename OnLine>
        int runProcess (juce::ChildProcess& process, const std::function<bool()>& shouldStop, OnLine&& onLine)
        {
            std::string pending;   // bytes: una letra con tilde puede llegar partida
            // La lectura puede quedarse esperando: un vigilante aparte mata el proceso si se cancela
            std::atomic<bool> finished { false }, stopped { false };
            std::thread watcher ([&]
            {
                while (! finished.load())
                {
                    if (shouldStop && shouldStop())
                    {
                        stopped.store (true);
                        process.kill();
                        return;
                    }
                    juce::Thread::sleep (100);
                }
            });
            struct Join { std::atomic<bool>& f; std::thread& t; ~Join() { f.store (true); if (t.joinable()) t.join(); } } join { finished, watcher };
            for (;;)
            {
                if (stopped.load())
                    return -2;
                // Byte a byte: en Windows readProcessOutput no vuelve hasta llenar el búfer pedido
                // (o hasta que el proceso termina), y el progreso llegaría a saltos.
                char c = 0;
                if (process.readProcessOutput (&c, 1) == 1)
                {
                    if (c == '\n' || c == '\r')
                    {
                        const auto line = externalText (pending.data(), pending.size()).trim();
                        pending.clear();
                        if (line.isNotEmpty())
                            onLine (line);
                    }
                    else if (pending.size() < 65536)
                    {
                        pending.push_back (c);
                    }
                    continue;
                }
                if (! process.isRunning())
                    break;
                juce::Thread::sleep (20);
            }
            if (const auto last = externalText (pending.data(), pending.size()).trim(); last.isNotEmpty())
                onLine (last);
            if (stopped.load())
                return -2;
            return static_cast<int> (process.getExitCode());
        }
    }

    juce::File toolsFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("AudioMasterTool").getChildFile ("Herramientas");
    }

    juce::File ytDlpExecutable()
    {
        return toolsFolder().getChildFile (assetName);
    }

    juce::String ytDlpVersion()
    {
        const auto exe = ytDlpExecutable();
        if (! exe.existsAsFile())
            return {};
        juce::ChildProcess p;
        if (! p.start (juce::StringArray { exe.getFullPathName(), "--ignore-config", "--version" }, juce::ChildProcess::wantStdOut))
            return {};
        const auto out = p.readAllProcessOutput().trim();
        if (! p.waitForProcessToFinish (20000))
        {
            p.kill();
            return {};
        }
        // Una versión es "AAAA.MM.DD" (opcionalmente con más números)
        return out.containsOnly ("0123456789.") && out.length() <= 20 ? out : juce::String();
    }

    juce::String installYtDlp (const std::function<bool (double, const juce::String&)>& progress, const juce::String& releaseBase)
    {
        auto report = [&progress] (double p, const juce::String& t) { return ! progress || progress (p, t); };
        if (! library::isAllowedDownloadUrl ((releaseBase + "/").toStdString()))
            return u ("Dirección no válida.");
        if (! report (-1.0, u ("Consultando la última versión de yt-dlp...")))
            return u ("Cancelado.");

        // Huellas publicadas con la versión
        int status = 0;
        const auto sums = fetchText (releaseBase + "/SHA2-256SUMS", status);
        if (status != 200)
            return status == 0 ? u ("No se pudo conectar con GitHub.") : u ("GitHub respondió con el código ") + juce::String (status) + ".";
        juce::String expected;
        for (const auto& line : juce::StringArray::fromLines (sums))
        {
            const auto t = line.trim();
            const auto hash = t.upToFirstOccurrenceOf (" ", false, false).toLowerCase();
            const auto name = t.fromFirstOccurrenceOf (" ", false, false).trim().trimCharactersAtStart ("*");
            if (name == assetName && hash.length() == 64 && hash.containsOnly ("0123456789abcdef"))
                expected = hash;
        }
        if (expected.isEmpty())
            return u ("La versión publicada no trae la huella de ") + assetName + ".";

        // Programa
        status = 0;
        auto in = juce::URL (releaseBase + "/" + assetName)
                      .createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                              .withConnectionTimeoutMs (20000)
                                              .withNumRedirectsToFollow (10)
                                              .withStatusCode (&status)
                                              .withExtraHeaders ("User-Agent: AudioMasterTool\r\n"));
        if (in == nullptr || status != 200)
            return u ("No se pudo descargar yt-dlp (código ") + juce::String (status) + ").";
        juce::MemoryOutputStream data;
        const juce::int64 total = in->getTotalLength();
        juce::HeapBlock<char> buffer (1 << 16);
        while (! in->isExhausted())
        {
            const int n = in->read (buffer.get(), 1 << 16);
            if (n < 0)
                return u ("Error de red durante la descarga.");
            if (n == 0)
            {
                if (in->isExhausted())
                    break;
                juce::Thread::sleep (5);
                continue;
            }
            data.write (buffer.get(), static_cast<size_t> (n));
            if (data.getDataSize() > 200u * 1024u * 1024u)
                return u ("La descarga es mayor de lo esperado.");
            if (! report (total > 0 ? static_cast<double> (data.getDataSize()) / static_cast<double> (total) : -1.0, u ("Descargando yt-dlp...")))
                return u ("Cancelado.");
        }
        const auto hash = juce::SHA256 (data.getData(), data.getDataSize()).toHexString();
        if (! hash.equalsIgnoreCase (expected))
            return u ("yt-dlp descargado no coincide con su huella SHA-256. No se ha instalado.");

        const auto folder = toolsFolder();
        if (! folder.createDirectory())
            return u ("No se puede crear ") + folder.getFullPathName();
        juce::TemporaryFile temp (ytDlpExecutable());
        if (! temp.getFile().replaceWithData (data.getData(), data.getDataSize()) || ! temp.overwriteTargetFileWithTemporary())
            return u ("No se pudo guardar yt-dlp.");
       #if ! JUCE_WINDOWS
        ytDlpExecutable().setExecutePermission (true);
       #endif
        return {};
    }

    bool isValidMediaUrl (const juce::String& url)
    {
        const auto t = url.trim();
        if (t.length() < 10 || t.length() > 2000)
            return false;
        if (! (t.startsWithIgnoreCase ("https://") || t.startsWithIgnoreCase ("http://")))
            return false;
        for (auto c : t)
            if (c <= 32 || c == 127 || c == '"' || c == '<' || c == '>' || c == '\\' || c == '`')
                return false;
        const auto host = t.fromFirstOccurrenceOf ("://", false, false).upToFirstOccurrenceOf ("/", false, false);
        return host.isNotEmpty() && ! host.startsWithChar ('-');
    }

    double parseProgressLine (const juce::String& line)
    {
        if (! line.startsWith ("AMTPROGRESS"))
            return -1.0;
        const auto value = line.fromFirstOccurrenceOf ("AMTPROGRESS", false, false).trim().upToFirstOccurrenceOf ("%", false, false).trim();
        if (value.isEmpty() || ! value.containsOnly ("0123456789."))
            return -1.0;
        return juce::jlimit (0.0, 1.0, value.getDoubleValue() / 100.0);
    }

    WebDownloadOutcome downloadFromWeb (const WebDownloadRequest& request,
                                        const std::function<bool (double, const juce::String&)>& progress)
    {
        WebDownloadOutcome outcome;
        const auto exe = ytDlpExecutable();
        if (! exe.existsAsFile())
        {
            outcome.error = u ("yt-dlp no está instalado.");
            return outcome;
        }
        const auto url = request.url.trim();
        if (! isValidMediaUrl (url))
        {
            outcome.error = u ("La dirección no es válida (tiene que empezar por https://).");
            return outcome;
        }
        const auto tools = modules::converter::locateTools (request.ffmpegFolder);
        if (! tools.isValid())
        {
            outcome.error = u ("Hace falta FFmpeg (indica su carpeta en el Conversor).");
            return outcome;
        }
        if (! request.outputFolder.createDirectory())
        {
            outcome.error = u ("No se puede crear ") + request.outputFolder.getFullPathName();
            return outcome;
        }

        juce::StringArray args { exe.getFullPathName(),
                                 "--ignore-config", "--no-playlist", "--newline", "--no-mtime", "--windows-filenames",
                                 "--encoding", "utf-8",   // en Windows, si no, escribe en la página de códigos del sistema
                                 "--ffmpeg-location", tools.ffmpeg.getParentDirectory().getFullPathName(),
                                 "-P", request.outputFolder.getFullPathName(),
                                 "-o", "%(title).100B [%(id)s].%(ext)s",
                                 "--print", "after_move:AMTFILE %(filepath)s", "--no-simulate", "--progress",
                                 "--progress-template", "download:AMTPROGRESS %(progress._percent_str)s" };
        switch (request.format)
        {
            case WebFormat::audioMp3: args.addArray ({ "-x", "--audio-format", "mp3", "--audio-quality", "0" }); break;
            case WebFormat::audioWav: args.addArray ({ "-x", "--audio-format", "wav" }); break;
            case WebFormat::video:    args.addArray ({ "-f", "bv*+ba/b", "--merge-output-format", "mp4" }); break;
        }
        args.add ("--");   // lo que sigue es la dirección, nunca una opción
        args.add (url);

        juce::ChildProcess process;
        if (! process.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
        {
            outcome.error = u ("No se pudo ejecutar yt-dlp.");
            return outcome;
        }
        juce::String lastError;
        bool cancelled = false;
        const int code = runProcess (process, [&progress, &cancelled]
        {
            cancelled = progress && ! progress (-2.0, {});
            return cancelled;
        }, [&] (const juce::String& line)
        {
            const double p = parseProgressLine (line);
            if (p >= 0.0)
            {
                if (progress)
                    progress (p, u ("Descargando... ") + juce::String (juce::roundToInt (p * 100.0)) + " %");
            }
            else if (line.startsWith ("AMTFILE "))
            {
                const auto path = line.fromFirstOccurrenceOf ("AMTFILE ", false, false).trim();
                if (juce::File::isAbsolutePath (path))
                    outcome.file = juce::File (path);
            }
            else if (line.startsWith ("[ExtractAudio]") || line.startsWith ("[Merger]"))
            {
                if (progress)
                    progress (-1.0, line.startsWith ("[Merger]") ? u ("Uniendo audio y vídeo...") : u ("Extrayendo el audio..."));
            }
            else if (line.startsWith ("ERROR:"))
            {
                lastError = line.fromFirstOccurrenceOf ("ERROR:", false, false).trim();
            }
        });

        if (code == -2 || cancelled)
        {
            outcome.error = u ("Cancelado.");
            outcome.file = juce::File();
            return outcome;
        }
        if (code != 0 || outcome.file == juce::File() || ! outcome.file.existsAsFile()
            || ! outcome.file.isAChildOf (request.outputFolder))
        {
            outcome.error = lastError.isNotEmpty() ? u ("yt-dlp: ") + lastError.substring (0, 400)
                                                   : u ("La descarga no se completó (código ") + juce::String (code) + ").";
            outcome.file = juce::File();
            return outcome;
        }
        return outcome;
    }

    // =====================================================================================
    WebDownloadOutcome extractAudio (const juce::File& video, WebFormat format, const juce::File& outputFolder,
                                     const juce::File& ffmpegFolder, const std::function<bool (double, const juce::String&)>& progress)
    {
        namespace conv = modules::converter;
        WebDownloadOutcome outcome;
        if (format == WebFormat::video)
        {
            outcome.error = u ("Elige MP3 o WAV.");
            return outcome;
        }
        if (! video.existsAsFile())
        {
            outcome.error = u ("No existe el archivo.");
            return outcome;
        }
        const auto tools = conv::locateTools (ffmpegFolder);
        if (! tools.isValid())
        {
            outcome.error = u ("Hace falta FFmpeg (indica su carpeta en el Conversor).");
            return outcome;
        }
        if (! outputFolder.createDirectory())
        {
            outcome.error = u ("No se puede crear ") + outputFolder.getFullPathName();
            return outcome;
        }

        conv::ProcessRegistry registry;
        std::atomic<bool> finished { false }, cancelled { false };
        std::thread watcher ([&]
        {
            while (! finished.load())
            {
                if (progress && ! progress (-2.0, {}))
                {
                    cancelled = true;
                    registry.cancelAll();
                    return;
                }
                juce::Thread::sleep (100);
            }
        });
        struct Join
        {
            std::atomic<bool>& done;
            std::thread& thread;
            ~Join() { done = true; if (thread.joinable()) thread.join(); }
        } join { finished, watcher };

        if (progress)
            progress (-1.0, u ("Leyendo el vídeo..."));
        const auto probe = conv::runProbe (tools.ffprobe, video, registry);
        if (cancelled.load())
        {
            outcome.error = u ("Cancelado.");
            return outcome;
        }
        if (! probe.ok)
        {
            outcome.error = probe.error.isNotEmpty() ? probe.error : u ("El archivo no tiene audio que se pueda leer.");
            return outcome;
        }
        if (! probe.info.hasAudio)
        {
            outcome.error = u ("El vídeo no tiene pista de audio.");
            return outcome;
        }

        conv::ConversionRequest request;
        request.ffmpeg = tools.ffmpeg;
        request.input = video;
        request.settings.format = format == WebFormat::audioMp3 ? convert::OutputFormat::mp3 : convert::OutputFormat::wav;
        request.settings.quality = format == WebFormat::audioMp3 ? 0    // 320 kbps
                                                                 : 1;   // WAV de 24 bits
        request.durationSeconds = probe.info.durationSeconds;
        const auto extension = juce::String (convert::formatInfo (request.settings.format).extension);
        request.output = outputFolder.getNonexistentChildFile (juce::File::createLegalFileName (video.getFileNameWithoutExtension()), extension, false);
        if (request.output == video)   // imposible con getNonexistentChildFile, pero nunca se escribe sobre el original
        {
            outcome.error = u ("La salida coincide con el vídeo.");
            return outcome;
        }

        const auto result = conv::runConversion (request, registry, [&progress] (double fraction, double)
        {
            if (progress)
                progress (fraction, juce::String::fromUTF8 (amt::i18n::tr ("Sacando el audio...")));
        });
        if (cancelled.load() || result.result == conv::ConversionOutcome::Result::cancelled)
        {
            outcome.error = u ("Cancelado.");
            return outcome;
        }
        if (result.result != conv::ConversionOutcome::Result::done || ! request.output.existsAsFile())
        {
            outcome.error = result.message.isNotEmpty() ? result.message : u ("FFmpeg no pudo sacar el audio.");
            return outcome;
        }
        outcome.file = request.output;
        return outcome;
    }
}
