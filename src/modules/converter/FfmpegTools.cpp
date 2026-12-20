#include "modules/converter/FfmpegTools.h"
#include "i18n/I18n.h"

#include "core/ErrorText.h"
#include "core/Paths.h"

#include <cmath>

namespace amt::modules::converter
{
    namespace
    {
        juce::StringArray toStringArray (const juce::File& executable, const std::vector<std::string>& args)
        {
            juce::StringArray result;
            result.add (executable.getFullPathName());
            for (const auto& a : args)
                result.add (juce::String::fromUTF8 (a.c_str()));
            return result;
        }

        juce::String firstLines (const juce::String& text, int maxLines)
        {
            juce::StringArray lines;
            lines.addLines (text.trim());
            lines.removeEmptyStrings();
            while (lines.size() > maxLines)
                lines.remove (0);
            return lines.joinIntoString ("\n");
        }
    }

    juce::String executableName (const juce::String& baseName)
    {
       #if JUCE_WINDOWS
        return baseName + ".exe";
       #else
        return baseName;
       #endif
    }

    ToolPaths toolsInFolder (const juce::File& folder)
    {
        if (folder == juce::File())
            return {};
        return { folder.getChildFile (executableName ("ffmpeg")),
                 folder.getChildFile (executableName ("ffprobe")) };
    }

    ToolPaths locateTools (const juce::File& customFolder)
    {
        juce::Array<juce::File> candidates;

        if (customFolder != juce::File())
            candidates.add (customFolder);

        const auto exeDir = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
        candidates.add (exeDir.getChildFile ("ffmpeg"));
        candidates.add (exeDir);

       #if JUCE_WINDOWS
        const juce::String separator (";");
       #else
        const juce::String separator (":");
       #endif

        juce::StringArray pathEntries;
        pathEntries.addTokens (juce::SystemStats::getEnvironmentVariable ("PATH", {}), separator, "\"");
        pathEntries.trim();
        pathEntries.removeEmptyStrings();

        for (const auto& entry : pathEntries)
            if (const auto folder = fileFromPath (entry); folder != juce::File())
                candidates.add (folder);

        for (const auto& folder : candidates)
        {
            auto tools = toolsInFolder (folder);
            if (tools.isValid())
                return tools;
        }

        return {};
    }

    // =========================================================================
    bool ProcessRegistry::add (juce::ChildProcess& process)
    {
        const juce::ScopedLock sl (lock);
        if (cancelled.load())
            return false;
        processes.addIfNotAlreadyThere (&process);
        return true;
    }

    void ProcessRegistry::remove (juce::ChildProcess& process)
    {
        const juce::ScopedLock sl (lock);
        processes.removeAllInstancesOf (&process);
    }

    void ProcessRegistry::cancelAll()
    {
        const juce::ScopedLock sl (lock);
        cancelled.store (true);
        for (auto* p : processes)
            p->kill();
    }

    void ProcessRegistry::reset()
    {
        const juce::ScopedLock sl (lock);
        cancelled.store (false);
    }

    // =========================================================================
    ProbeOutcome runProbe (const juce::File& ffprobe, const juce::File& input, ProcessRegistry& registry)
    {
        ProbeOutcome outcome;

        const auto args = toStringArray (ffprobe, convert::buildProbeArguments (input.getFullPathName().toStdString()));

        juce::ChildProcess process;
        if (! process.start (args, juce::ChildProcess::wantStdOut))
        {
            outcome.error = juce::String::fromUTF8 (amt::i18n::tr ("No se pudo ejecutar ffprobe."));
            return outcome;
        }

        if (! registry.add (process))
        {
            process.kill();
            outcome.error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
            return outcome;
        }

        const auto text = process.readAllProcessOutput();
        process.waitForProcessToFinish (5000);
        const auto exitCode = process.getExitCode();
        registry.remove (process);

        if (registry.isCancelled())
        {
            outcome.error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
            return outcome;
        }

        if (exitCode != 0)
        {
            outcome.error = juce::String::fromUTF8 (amt::i18n::tr ("No es un archivo de audio o vídeo válido."));
            return outcome;
        }

        outcome.info = convert::parseProbeOutput (text.toStdString());
        outcome.ok = true;
        return outcome;
    }

    juce::File temporaryFileFor (const juce::File& output)
    {
        return output.getSiblingFile (output.getFileName() + ".amtpart");
    }

    ConversionOutcome runConversion (const ConversionRequest& request,
                                     ProcessRegistry& registry,
                                     const std::function<void (double, double)>& onProgress)
    {
        using Result = ConversionOutcome::Result;
        ConversionOutcome outcome;

        if (registry.isCancelled())
        {
            outcome.result = Result::cancelled;
            return outcome;
        }

        const auto temp = temporaryFileFor (request.output);
        temp.deleteFile();   // restos de una ejecución anterior interrumpida

        std::vector<std::string> args;
        try
        {
            args = convert::buildFfmpegArguments (request.input.getFullPathName().toStdString(),
                                                  temp.getFullPathName().toStdString(),
                                                  request.settings, request.rawInput);
        }
        catch (const std::exception& e)
        {
            outcome.message = errorText (e);
            return outcome;
        }

        juce::ChildProcess process;
        if (! process.start (toStringArray (request.ffmpeg, args),
                             juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr))
        {
            outcome.message = juce::String::fromUTF8 (amt::i18n::tr ("No se pudo ejecutar ffmpeg."));
            return outcome;
        }

        if (! registry.add (process))
        {
            process.kill();
            process.waitForProcessToFinish (5000);
            temp.deleteFile();
            outcome.result = Result::cancelled;
            return outcome;
        }

        convert::ProgressParser parser;
        double lastReported = -2.0;
        auto lastReportTime = juce::Time::getMillisecondCounter();

        // Se lee byte a byte: readProcessOutput espera hasta llenar el búfer pedido,
        // y ffmpeg solo escribe unas pocas líneas por segundo.
        char c = 0;
        while (process.readProcessOutput (&c, 1) == 1)
        {
            parser.feed (std::string_view (&c, 1));

            if (c == '\n' && std::abs (parser.processedSeconds() - lastReported) > 1.0e-6 && onProgress != nullptr)
            {
                const auto now = juce::Time::getMillisecondCounter();
                if (now - lastReportTime >= 100)
                {
                    lastReported = parser.processedSeconds();
                    lastReportTime = now;
                    onProgress (convert::progressFraction (lastReported, request.durationSeconds), lastReported);
                }
            }
        }

        parser.flush();
        process.waitForProcessToFinish (10000);
        const auto exitCode = process.getExitCode();
        registry.remove (process);

        if (registry.isCancelled())
        {
            temp.deleteFile();
            outcome.result = Result::cancelled;
            return outcome;
        }

        if (exitCode != 0 || ! temp.existsAsFile())
        {
            temp.deleteFile();
            auto details = firstLines (juce::String::fromUTF8 (parser.messages().c_str()), 3);
            outcome.message = details.isNotEmpty() ? details
                                                   : juce::String::fromUTF8 (amt::i18n::tr ("ffmpeg ha terminado con el código ")) + juce::String (exitCode) + ".";
            return outcome;
        }

        // moveFileTo sustituye el destino si existe (solo llega aquí con la política "Sobrescribir").
        if (! temp.moveFileTo (request.output))
        {
            temp.deleteFile();
            outcome.message = juce::String::fromUTF8 (amt::i18n::tr ("No se pudo guardar ")) + request.output.getFullPathName()
                            + juce::String::fromUTF8 (amt::i18n::tr (" (¿está abierto en otro programa?)."));
            return outcome;
        }

        if (onProgress != nullptr)
            onProgress (1.0, parser.processedSeconds());

        outcome.result = Result::done;
        return outcome;
    }
}
