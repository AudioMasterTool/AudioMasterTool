#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace amt
{
    /**
        Reparte trabajos pequeños entre varios hilos y espera a que acaben todos (para calcular audio
        sin tiempo real; no usar en el hilo de audio). Quien llama a run() también trabaja.
    */
    class WorkerPool
    {
    public:
        /** 'helpers': hilos además del que llama. */
        explicit WorkerPool (int helpers)
        {
            for (int i = 0; i < helpers; ++i)
                threads.emplace_back ([this] { loop(); });
        }

        ~WorkerPool()
        {
            {
                const std::lock_guard<std::mutex> lock (mutex);
                stopping = true;
            }
            wake.notify_all();
            for (auto& t : threads)
                t.join();
        }

        WorkerPool (const WorkerPool&) = delete;
        WorkerPool& operator= (const WorkerPool&) = delete;

        /** Llama a work (0..count-1), cada uno en el hilo que esté libre. Vuelve cuando han acabado todos. */
        void run (int count, const std::function<void (int)>& work)
        {
            {
                const std::lock_guard<std::mutex> lock (mutex);
                current = &work;
                total = count;
                next.store (0);
                ++round;
            }
            wake.notify_all();
            take (work, count);
            // Los que hayan entrado en esta ronda terminan antes de seguir; los que despierten tarde ya no la ven
            std::unique_lock<std::mutex> lock (mutex);
            current = nullptr;
            finished.wait (lock, [this] { return inside == 0; });
        }

    private:
        void take (const std::function<void (int)>& work, int count)
        {
            for (int i = next.fetch_add (1); i < count; i = next.fetch_add (1))
                work (i);
        }

        void loop()
        {
            unsigned seen = 0;
            std::unique_lock<std::mutex> lock (mutex);
            for (;;)
            {
                wake.wait (lock, [&] { return stopping || round != seen; });
                if (stopping)
                    return;
                seen = round;
                if (current == nullptr)
                    continue;
                const auto& work = *current;
                const int count = total;
                ++inside;
                lock.unlock();
                take (work, count);
                lock.lock();
                if (--inside == 0)
                    finished.notify_all();
            }
        }

        std::vector<std::thread> threads;
        std::mutex mutex;
        std::condition_variable wake, finished;
        const std::function<void (int)>* current = nullptr;
        std::atomic<int> next { 0 };
        int total = 0, inside = 0;
        unsigned round = 0;
        bool stopping = false;
    };
}
