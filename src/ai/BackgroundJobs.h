#pragma once

#include "ai/AudioTools.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace amt::ai
{
    /**
        Trabajos largos del servidor MCP (exportar una canción): se encolan, se hacen de uno en uno en un hilo
        propio y se consultan o se cancelan por su identificador. Así la petición que los pide responde al
        momento y no caduca.

        Los terminados se recuerdan mientras el servidor sigue abierto (los últimos 'maxFinished'). Al
        destruirlo se cancela lo que quede y se espera a que el trabajo en marcha recoja lo que tenga a medias.
        Todas las funciones se pueden llamar desde cualquier hilo.
    */
    class BackgroundJobs
    {
    public:
        enum class State { queued, running, done, failed, cancelled };
        static const char* key (State state) noexcept;

        struct Status
        {
            juce::String id, kind, stage;      // 'stage': qué está haciendo ahora (lo dice el trabajo)
            State state = State::queued;
            double progress = 0.0;             // 0..1
            double seconds = 0.0;              // desde que empezó (0 en la cola)
            juce::var request;                 // datos de la petición, para enseñarlos con el estado
            juce::var result;                  // si ha terminado bien
            juce::String error;                // si ha fallado
            bool finished() const noexcept { return state != State::queued && state != State::running; }
        };

        /** Lo que usa el trabajo para decir cómo va. 'progress' devuelve false cuando hay que dejarlo. */
        struct Reporter
        {
            std::function<void (const juce::String& stage)> stage;
            Progress progress;
        };
        using Work = std::function<ToolOutcome (const Reporter&)>;

        BackgroundJobs();
        ~BackgroundJobs();

        static constexpr int maxQueued = 16;
        static constexpr int maxFinished = 30;

        /**
            Encola un trabajo. 'outputs' son los archivos que va a escribir: mientras no termine, nadie más los
            puede pedir. Devuelve su identificador ("render-1-3fa2"), o vacío si la cola está llena.
        */
        juce::String start (const juce::String& kind, juce::var request, juce::Array<juce::File> outputs, Work work);

        std::optional<Status> status (const juce::String& id) const;
        std::vector<Status> list() const;                         // del más antiguo al más nuevo

        /** Pide que se deje un trabajo (en la cola, se quita). false si no existe o ya había terminado. */
        bool cancel (const juce::String& id);

        /** Espera a que termine, como mucho 'seconds' (negativo: sin límite). 'keepWaiting' puede cortar la espera. */
        std::optional<Status> wait (const juce::String& id, double seconds, const Progress& keepWaiting = {});

        /** Un nombre de archivo libre: ni existe ni lo va a escribir un trabajo pendiente. */
        juce::File freeFile (const juce::File& wanted) const;

    private:
        using Clock = std::chrono::steady_clock;
        struct Job
        {
            Status status;
            Work work;
            juce::Array<juce::File> outputs;
            Clock::time_point started {}, ended {};
            std::atomic<bool> cancelled { false };
        };

        std::shared_ptr<Job> find (const juce::String& id) const;      // con el cerrojo puesto
        Status snapshot (const Job& job) const;                        // con el cerrojo puesto
        void forgetOld();
        void loop();

        mutable std::mutex lock;
        std::condition_variable changed;
        std::deque<std::shared_ptr<Job>> jobs;
        int counter = 0;
        bool stopping = false;
        std::thread worker;
    };
}
