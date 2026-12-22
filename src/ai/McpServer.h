#pragma once

#include "ai/AudioTools.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

namespace amt::ai
{
    /**
        Servidor MCP (Model Context Protocol) por stdio: un mensaje JSON-RPC 2.0 por línea.

        Sirve a los dos tipos de cliente (dual-era, como describe la revisión 2026-07-28):
        - Modernos (2026-07-28): cada petición lleva la versión en
          _meta["io.modelcontextprotocol/protocolVersion"]; sin saludo inicial; server/discover.
        - Antiguos (2025-11-25, 2025-06-18, 2025-03-26, 2024-11-05): saludo con initialize.

        Las herramientas se ejecutan de una en una en un hilo propio, así que se pueden cancelar
        (notifications/cancelled) y mandar el progreso (notifications/progress) mientras tanto.
        Entre llamadas solo quedan el proyecto abierto y las exportaciones en segundo plano (ToolContext).
    */
    class McpServer
    {
    public:
        /** Recibe cada mensaje de salida ya serializado (una línea, sin el salto). Se llama desde varios hilos, pero nunca a la vez. */
        using Writer = std::function<void (const juce::String&)>;

        McpServer (ToolContext context, Writer writer, juce::String version);
        ~McpServer();

        /** Procesa una línea recibida. */
        void handleLine (const juce::String& line);

        /** Espera a que terminen las herramientas que estén en marcha o en cola. */
        void waitUntilIdle();

        static constexpr const char* modernVersion = "2026-07-28";
        static juce::StringArray legacyVersions();
        static constexpr int maxQueued = 8;

    private:
        struct Job
        {
            juce::var id;
            juce::String key;
            juce::String tool;
            juce::var arguments;
            juce::var progressToken;
            bool modern = false;
            std::shared_ptr<std::atomic<bool>> cancelled;
        };

        void send (const juce::var& message);
        void sendResult (const juce::var& id, juce::DynamicObject::Ptr result, bool modern);
        void sendError (const juce::var& id, int code, const juce::String& message, const juce::var& data = {});
        void handleRequest (const juce::var& message);
        void handleNotification (const juce::var& message);
        juce::DynamicObject::Ptr capabilities() const;
        juce::String instructions() const;
        void workerLoop();
        void run (Job& job);

        ToolContext context;
        Writer writer;
        juce::String version;
        std::mutex writeLock;

        std::mutex queueLock;
        std::condition_variable queueChanged;
        std::deque<Job> queue;
        std::map<juce::String, std::shared_ptr<std::atomic<bool>>> active;   // por id, para cancelar
        bool busy = false;
        bool stopping = false;
        std::thread worker;
    };
}
