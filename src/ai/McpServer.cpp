#include "ai/McpServer.h"
#include "i18n/I18n.h"

#include <cmath>

namespace amt::ai
{
    namespace
    {
        constexpr const char* metaVersionKey = "io.modelcontextprotocol/protocolVersion";

        // Códigos de JSON-RPC y de MCP
        constexpr int parseError = -32700;
        constexpr int invalidRequest = -32600;
        constexpr int methodNotFound = -32601;
        constexpr int invalidParams = -32602;
        constexpr int unsupportedVersion = -32022;

        juce::String u (const char* s) { return juce::String::fromUTF8 (amt::i18n::tr (s)); }

        /** Clave de un id de JSON-RPC (número o texto) para buscar la petición al cancelar. */
        juce::String keyOf (const juce::var& id)
        {
            if (id.isString())
                return "s:" + id.toString();
            if (id.isInt() || id.isInt64())
                return "n:" + juce::String (static_cast<juce::int64> (id));
            if (id.isDouble() && std::isfinite (static_cast<double> (id)))
                return "n:" + juce::String (static_cast<juce::int64> (static_cast<double> (id)));
            return {};
        }

        bool validId (const juce::var& id)
        {
            return id.isString() || id.isInt() || id.isInt64() || (id.isDouble() && std::isfinite (static_cast<double> (id)));
        }

        juce::var metaOf (const juce::var& message)
        {
            return message.getProperty ("params", juce::var()).getProperty ("_meta", juce::var());
        }
    }

    juce::StringArray McpServer::legacyVersions()
    {
        return { "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05" };
    }

    McpServer::McpServer (ToolContext c, Writer w, juce::String v)
        : context (std::move (c)), writer (std::move (w)), version (std::move (v))
    {
        worker = std::thread ([this] { workerLoop(); });
    }

    McpServer::~McpServer()
    {
        {
            const std::lock_guard<std::mutex> lock (queueLock);
            stopping = true;
            for (auto& [key, flag] : active)
                flag->store (true);
        }
        queueChanged.notify_all();
        if (worker.joinable())
            worker.join();
    }

    void McpServer::waitUntilIdle()
    {
        std::unique_lock<std::mutex> lock (queueLock);
        queueChanged.wait (lock, [this] { return queue.empty() && ! busy; });
    }

    // =====================================================================================
    void McpServer::send (const juce::var& message)
    {
        const auto text = juce::JSON::toString (message, juce::JSON::FormatOptions{}.withSpacing (juce::JSON::Spacing::none)
                                                                                     .withMaxDecimalPlaces (6));
        const std::lock_guard<std::mutex> lock (writeLock);
        writer (text);
    }

    void McpServer::sendResult (const juce::var& id, juce::DynamicObject::Ptr result, bool modern)
    {
        if (modern)
            result->setProperty ("resultType", "complete");
        auto m = juce::DynamicObject::Ptr (new juce::DynamicObject());
        m->setProperty ("jsonrpc", "2.0");
        m->setProperty ("id", id);
        m->setProperty ("result", juce::var (result.get()));
        send (juce::var (m.get()));
    }

    void McpServer::sendError (const juce::var& id, int code, const juce::String& message, const juce::var& data)
    {
        auto e = juce::DynamicObject::Ptr (new juce::DynamicObject());
        e->setProperty ("code", code);
        e->setProperty ("message", message);
        if (! data.isVoid())
            e->setProperty ("data", data);
        auto m = juce::DynamicObject::Ptr (new juce::DynamicObject());
        m->setProperty ("jsonrpc", "2.0");
        m->setProperty ("id", validId (id) ? id : juce::var());
        m->setProperty ("error", juce::var (e.get()));
        send (juce::var (m.get()));
    }

    juce::DynamicObject::Ptr McpServer::capabilities() const
    {
        auto tools = juce::DynamicObject::Ptr (new juce::DynamicObject());
        tools->setProperty ("listChanged", false);
        auto caps = juce::DynamicObject::Ptr (new juce::DynamicObject());
        caps->setProperty ("tools", juce::var (tools.get()));
        return caps;
    }

    juce::String McpServer::instructions() const
    {
        juce::String s = u ("Herramientas de AudioMasterTool para analizar, medir, masterizar, convertir y etiquetar archivos de audio locales, "
                            "y para componer canciones enteras en un proyecto del Estudio. Usa siempre rutas completas. "
                            "Para componer: create_project (tempo y compás primero) → list_instruments y add_track → write_chords, write_bass, "
                            "write_drums y write_notes (tiempos en pulsos desde el compás indicado) → copy_bars para montar la estructura → "
                            "set_track y set_master para mezclar (list_effects), write_automation para fundidos y barridos, humanize_notes para que no suene a máquina, sing_lyrics para que una voz cante la letra (list_voices dice si está instalada), generate_music para que un modelo de IA toque las pistas con sonido más real (list_music_models dice si está instalado) → "
                            "render_mix (o render_stems), que trabaja en segundo plano: pregunta con render_status hasta que termine → analyze_audio para comprobar y master_audio para el máster. "
                            "edit_notes y write_controls retocan lo escrito, edit_clip las tomas de audio, y batch hace varias órdenes de una vez (todas o ninguna). "
                            "set_sections pone nombre a las partes: después vale \"Estribillo 2\" donde se piden compases. measure_mix dice qué tapa a la voz, compare_audio la compara con una referencia y "
                            "check_song revisa las notas. Antes de algo arriesgado: simulate true en la propia orden, duplicate_project, o undo después. "
                            "get_project, read_notes y read_automation enseñan lo que hay. El proyecto se puede abrir en el programa (Estudio → Abrir) para escucharlo y seguir a mano. ");
        if (context.allowedFolders.isEmpty())
            s << u ("Este servidor es de solo lectura: las herramientas que escriben (master_audio, convert_audio, write_tags y las de composición) están desactivadas.");
        else
        {
            juce::StringArray names;
            for (const auto& f : context.allowedFolders)
                names.add (f.getFullPathName());
            s << u ("Solo se puede leer y escribir dentro de: ") << names.joinIntoString ("; ")
              << u (". Los archivos nuevos nunca sustituyen a otros: comprueba la ruta que devuelve 'output'.");
        }
        return s;
    }

    // =====================================================================================
    void McpServer::handleLine (const juce::String& rawLine)
    {
        const auto line = rawLine.trim();
        if (line.isEmpty())
            return;
        if (line.length() > 4 * 1024 * 1024)
        {
            sendError ({}, invalidRequest, u ("Mensaje demasiado largo."));
            return;
        }
        juce::var message;
        if (const auto parsed = juce::JSON::parse (line, message); parsed.failed())
        {
            sendError ({}, parseError, "Parse error: " + parsed.getErrorMessage());
            return;
        }
        if (message.isArray())
        {
            sendError ({}, invalidRequest, u ("Los lotes de JSON-RPC no se admiten en MCP."));
            return;
        }
        if (! message.isObject() || message.getProperty ("jsonrpc", {}).toString() != "2.0")
        {
            sendError (message.getProperty ("id", {}), invalidRequest, "Invalid Request");
            return;
        }
        const auto method = message.getProperty ("method", {});
        if (! method.isString())
            return;   // respuestas del cliente (no le hacemos peticiones): se ignoran
        if (message.hasProperty ("id"))
            handleRequest (message);
        else
            handleNotification (message);
    }

    void McpServer::handleNotification (const juce::var& message)
    {
        const auto method = message.getProperty ("method", {}).toString();
        if (method == "notifications/cancelled")
        {
            const auto key = keyOf (message.getProperty ("params", {}).getProperty ("requestId", {}));
            const std::lock_guard<std::mutex> lock (queueLock);
            if (auto it = active.find (key); it != active.end())
                it->second->store (true);
        }
        // notifications/initialized y el resto: nada que hacer
    }

    void McpServer::handleRequest (const juce::var& message)
    {
        const auto id = message.getProperty ("id", {});
        if (! validId (id))
        {
            sendError ({}, invalidRequest, u ("El id tiene que ser un número o un texto."));
            return;
        }
        const auto method = message.getProperty ("method", {}).toString();
        const auto params = message.getProperty ("params", {});
        const auto requested = metaOf (message).getProperty (metaVersionKey, {});
        const bool modern = requested.isString();

        if (modern && requested.toString() != modernVersion)
        {
            auto data = juce::DynamicObject::Ptr (new juce::DynamicObject());
            juce::Array<juce::var> supported;
            supported.add (juce::String (modernVersion));
            for (const auto& v : legacyVersions())
                supported.add (v);
            data->setProperty ("supported", supported);
            data->setProperty ("requested", requested);
            sendError (id, unsupportedVersion, "Unsupported protocol version", juce::var (data.get()));
            return;
        }

        auto serverInfo = [this]
        {
            auto info = juce::DynamicObject::Ptr (new juce::DynamicObject());
            info->setProperty ("name", "audiomastertool");
            info->setProperty ("title", "AudioMasterTool");
            info->setProperty ("version", version);
            return juce::var (info.get());
        };

        if (method == "initialize")
        {
            const auto wanted = params.getProperty ("protocolVersion", {}).toString();
            const auto chosen = legacyVersions().contains (wanted) ? wanted : legacyVersions()[0];
            auto r = juce::DynamicObject::Ptr (new juce::DynamicObject());
            r->setProperty ("protocolVersion", chosen);
            r->setProperty ("capabilities", juce::var (capabilities().get()));
            r->setProperty ("serverInfo", serverInfo());
            r->setProperty ("instructions", instructions());
            sendResult (id, r, false);
            return;
        }
        if (method == "server/discover")
        {
            auto r = juce::DynamicObject::Ptr (new juce::DynamicObject());
            juce::Array<juce::var> supported;
            supported.add (juce::String (modernVersion));
            r->setProperty ("supportedVersions", supported);
            r->setProperty ("capabilities", juce::var (capabilities().get()));
            auto meta = juce::DynamicObject::Ptr (new juce::DynamicObject());
            meta->setProperty ("io.modelcontextprotocol/serverInfo", serverInfo());
            r->setProperty ("_meta", juce::var (meta.get()));
            r->setProperty ("instructions", instructions());
            sendResult (id, r, true);
            return;
        }
        if (method == "ping")
        {
            sendResult (id, new juce::DynamicObject(), modern);
            return;
        }
        if (method == "tools/list")
        {
            auto r = juce::DynamicObject::Ptr (new juce::DynamicObject());
            r->setProperty ("tools", toolDefinitions());
            sendResult (id, r, modern);
            return;
        }
        if (method == "tools/call")
        {
            const auto name = params.getProperty ("name", {});
            const auto arguments = params.getProperty ("arguments", {});
            if (! name.isString())
            {
                sendError (id, invalidParams, u ("Falta el nombre de la herramienta."));
                return;
            }
            if (! isKnownTool (name.toString()))
            {
                sendError (id, invalidParams, "Unknown tool: " + name.toString());
                return;
            }
            if (! arguments.isVoid() && ! arguments.isObject())
            {
                sendError (id, invalidParams, u ("«arguments» tiene que ser un objeto."));
                return;
            }
            Job job;
            job.id = id;
            job.key = keyOf (id);
            job.tool = name.toString();
            job.arguments = arguments;
            job.progressToken = metaOf (message).getProperty ("progressToken", {});
            job.modern = modern;
            job.cancelled = std::make_shared<std::atomic<bool>> (false);
            {
                const std::lock_guard<std::mutex> lock (queueLock);
                if (active.count (job.key) > 0)
                {
                    sendError (id, invalidRequest, u ("Ya hay una petición en marcha con ese id."));
                    return;
                }
                if (static_cast<int> (queue.size()) >= maxQueued)
                {
                    sendError (id, invalidRequest, u ("Demasiadas peticiones a la vez: espera a que terminen las anteriores."));
                    return;
                }
                active[job.key] = job.cancelled;
                queue.push_back (std::move (job));
            }
            queueChanged.notify_all();
            return;
        }
        sendError (id, methodNotFound, "Method not found: " + method);
    }

    // =====================================================================================
    void McpServer::workerLoop()
    {
        for (;;)
        {
            Job job;
            {
                std::unique_lock<std::mutex> lock (queueLock);
                queueChanged.wait (lock, [this] { return stopping || ! queue.empty(); });
                if (stopping)
                    return;
                job = std::move (queue.front());
                queue.pop_front();
                busy = true;
            }
            run (job);
            {
                const std::lock_guard<std::mutex> lock (queueLock);
                active.erase (job.key);
                busy = false;
            }
            queueChanged.notify_all();
        }
    }

    void McpServer::run (Job& job)
    {
        const bool reportProgress = job.progressToken.isString() || job.progressToken.isInt() || job.progressToken.isInt64()
                                    || job.progressToken.isDouble();
        double lastSent = -1.0;
        auto progress = [this, &job, reportProgress, &lastSent] (double p)
        {
            if (job.cancelled->load())
                return false;
            p = juce::jlimit (0.0, 1.0, p);
            if (reportProgress && p - lastSent >= 0.02)
            {
                lastSent = p;
                auto params = juce::DynamicObject::Ptr (new juce::DynamicObject());
                params->setProperty ("progressToken", job.progressToken);
                params->setProperty ("progress", std::round (p * 1000.0) / 1000.0);
                params->setProperty ("total", 1.0);
                auto m = juce::DynamicObject::Ptr (new juce::DynamicObject());
                m->setProperty ("jsonrpc", "2.0");
                m->setProperty ("method", "notifications/progress");
                m->setProperty ("params", juce::var (params.get()));
                send (juce::var (m.get()));
            }
            return true;
        };
        const auto outcome = callTool (job.tool, job.arguments, context, progress);
        if (job.cancelled->load())
            return;   // MCP: no se responde a una petición cancelada
        auto r = juce::DynamicObject::Ptr (new juce::DynamicObject());
        juce::Array<juce::var> content;
        auto text = juce::DynamicObject::Ptr (new juce::DynamicObject());
        text->setProperty ("type", "text");
        text->setProperty ("text", outcome.isError ? outcome.text
                                                   : juce::JSON::toString (outcome.data, juce::JSON::FormatOptions{}
                                                                                              .withSpacing (juce::JSON::Spacing::none)
                                                                                              .withMaxDecimalPlaces (6)));
        content.add (juce::var (text.get()));
        r->setProperty ("content", content);
        if (! outcome.isError)
            r->setProperty ("structuredContent", outcome.data);
        r->setProperty ("isError", outcome.isError);
        sendResult (job.id, r, job.modern);
    }
}
