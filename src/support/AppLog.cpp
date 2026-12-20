#include "support/AppLog.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

namespace amt::support
{
    namespace
    {
        constexpr const char* crashMarker = "=== FALLO GRAVE ===";
        constexpr juce::int64 maxLogBytes = 2 * 1024 * 1024;
        constexpr int keptCloseLogs = 5;

        struct State
        {
            juce::CriticalSection lock;
            std::FILE* file = nullptr;
            juce::int64 written = 0;
            bool truncated = false;
            bool running = false;
            juce::File dir;
            PreviousSession previous;
        };

        State& state()
        {
            static State s;
            return s;
        }

        std::FILE* openFile (const juce::File& f, const char* mode)
        {
           #if JUCE_WINDOWS
            const juce::String wideMode (mode);
            return _wfopen (f.getFullPathName().toWideCharPointer(), wideMode.toWideCharPointer());
           #else
            return std::fopen (f.getFullPathName().toRawUTF8(), mode);
           #endif
        }

        juce::String timestamp()
        {
            return juce::Time::getCurrentTime().formatted ("%H:%M:%S");
        }

        /** Escribe sin tomar el cerrojo (para el manejador de fallos, que no debe bloquearse). */
        void rawWrite (State& s, const juce::String& text)
        {
            if (s.file == nullptr)
                return;
            const char* utf8 = text.toRawUTF8();
            std::fputs (utf8, s.file);
            std::fflush (s.file);
        }

        void writeLine (const juce::String& line)
        {
            auto& s = state();
            const juce::ScopedLock sl (s.lock);
            if (s.file == nullptr || s.truncated)
                return;
            const auto text = timestamp() + " " + line.replace ("\r", "").replace ("\n", "\n         ") + "\n";
            const auto bytes = static_cast<juce::int64> (text.getNumBytesAsUTF8());
            if (s.written + bytes > maxLogBytes)
            {
                rawWrite (s, timestamp() + " (registro recortado: demasiado largo)\n");
                s.truncated = true;
                return;
            }
            s.written += bytes;
            rawWrite (s, text);
        }

        void crashHandler (void*)
        {
            auto& s = state();
            // Sin cerrojo: otro hilo puede tenerlo cuando el programa se cae
            rawWrite (s, "\n" + juce::String (crashMarker) + "\n" + timestamp() + "\n" + juce::SystemStats::getStackBacktrace() + "\n");
        }

        void terminateHandler()
        {
            juce::String what = "terminate";
            if (auto current = std::current_exception())
            {
                try
                {
                    std::rethrow_exception (current);
                }
                catch (const std::exception& e)
                {
                    what = juce::String ("std::exception: ") + e.what();
                }
                catch (...)
                {
                    what = juce::String::fromUTF8 ("excepción desconocida");
                }
            }
            AppLog::writeCrash (what);
            std::abort();
        }

        juce::String crashDetailsIn (const juce::File& log)
        {
            const auto text = log.loadFileAsString();
            const auto at = text.indexOf (crashMarker);
            if (at < 0)
                return {};
            return text.substring (at + static_cast<int> (std::strlen (crashMarker))).trim().substring (0, 6000);
        }
    }

    void AppLog::start (const juce::File& settingsFolder, const juce::String& version, const juce::String& language)
    {
        auto& s = state();
        {
            const juce::ScopedLock sl (s.lock);
            if (s.running)
                return;
            s.dir = settingsFolder.getChildFile ("Registros");
            s.dir.createDirectory();

            const auto marker = s.dir.getChildFile ("en-curso");
            const auto current = s.dir.getChildFile ("sesion.log");
            const auto pending = s.dir.getChildFile ("pendiente.txt");
            PreviousSession prev;

            if (marker.existsAsFile())
            {
                prev.unexpectedClose = true;
                prev.started = marker.loadFileAsString().trim();
                if (current.existsAsFile())
                {
                    const auto stamp = current.getLastModificationTime().formatted ("%Y-%m-%d_%H-%M-%S");
                    auto target = s.dir.getChildFile ("cierre-" + stamp + ".log");
                    target = target.getNonexistentSibling (false);
                    if (current.moveFileTo (target))
                    {
                        prev.log = target;
                        pending.replaceWithText (target.getFileName());
                    }
                }
                marker.deleteFile();
            }
            else if (current.existsAsFile())
            {
                current.moveFileTo (s.dir.getChildFile ("sesion-anterior.log"));
            }

            // Informe pendiente de una vez anterior (se dijo «ahora no»)
            if (pending.existsAsFile())
            {
                const auto file = s.dir.getChildFile (juce::File::createLegalFileName (pending.loadFileAsString().trim()));
                if (file.existsAsFile())
                {
                    prev.pendingReport = true;
                    if (prev.log == juce::File())
                        prev.log = file;
                }
                else
                    pending.deleteFile();
            }
            if (prev.log.existsAsFile())
                prev.crashDetails = crashDetailsIn (prev.log);

            // Solo los últimos registros de cierres inesperados
            auto closes = s.dir.findChildFiles (juce::File::findFiles, false, "cierre-*.log");
            std::sort (closes.begin(), closes.end(), [] (const juce::File& a, const juce::File& b)
                       { return a.getLastModificationTime() > b.getLastModificationTime(); });
            for (int i = keptCloseLogs; i < closes.size(); ++i)
                if (closes[i] != prev.log)
                    closes[i].deleteFile();

            s.previous = prev;
            marker.replaceWithText (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S"));
            s.file = openFile (current, "wb");
            s.written = 0;
            s.truncated = false;
            s.running = s.file != nullptr;
        }

        if (! s.running)
            return;
        juce::SystemStats::setApplicationCrashHandler (crashHandler);
        std::set_terminate (terminateHandler);

        write ("AudioMasterTool " + version + juce::String::fromUTF8 (" · ") + juce::SystemStats::getOperatingSystemName()
               + (juce::SystemStats::isOperatingSystem64Bit() ? " (64 bits)" : "") + juce::String::fromUTF8 (" · idioma ") + language);
        if (s.previous.unexpectedClose)
            write (juce::String::fromUTF8 ("La sesión anterior (") + s.previous.started + juce::String::fromUTF8 (") no se cerró bien"));
    }

    void AppLog::stop()
    {
        auto& s = state();
        write ("Cierre normal");
        const juce::ScopedLock sl (s.lock);
        if (s.file != nullptr)
        {
            std::fclose (s.file);
            s.file = nullptr;
        }
        if (s.running)
            s.dir.getChildFile ("en-curso").deleteFile();
        s.running = false;
    }

    void AppLog::write (const juce::String& line)
    {
        writeLine (line);
    }

    void AppLog::writeCrash (const juce::String& details)
    {
        auto& s = state();
        rawWrite (s, "\n" + juce::String (crashMarker) + "\n" + timestamp() + "\n" + details + "\n"
                         + juce::SystemStats::getStackBacktrace() + "\n");
    }

    const PreviousSession& AppLog::previous()
    {
        return state().previous;
    }

    void AppLog::markPreviousHandled()
    {
        auto& s = state();
        const juce::ScopedLock sl (s.lock);
        s.previous.pendingReport = false;
        s.previous.unexpectedClose = false;
        s.dir.getChildFile ("pendiente.txt").deleteFile();
    }

    juce::String AppLog::currentText()
    {
        auto& s = state();
        const juce::ScopedLock sl (s.lock);
        if (s.file != nullptr)
            std::fflush (s.file);
        return s.dir.getChildFile ("sesion.log").loadFileAsString();
    }

    juce::File AppLog::folder()
    {
        return state().dir;
    }

    bool AppLog::isRunning()
    {
        return state().running;
    }
}
