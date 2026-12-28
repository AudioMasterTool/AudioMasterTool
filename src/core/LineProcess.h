#pragma once

#include "core/ErrorText.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <functional>
#include <string>
#include <thread>

namespace amt
{
    /**
        Lee la salida de un proceso línea a línea mientras corre y espera a que termine (hilo de trabajo).
        'shouldStop' se mira unas diez veces por segundo; si devuelve true, el proceso se mata.
        Devuelve su código de salida, o -2 si se ha cancelado.
    */
    template <typename OnLine>
    int runLineProcess (juce::ChildProcess& process, const std::function<bool()>& shouldStop, OnLine&& onLine)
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
