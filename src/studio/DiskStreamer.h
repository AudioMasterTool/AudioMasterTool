#pragma once

#include "studio/ClipStream.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace amt::studio
{
    /**
        El hilo que lee del disco las tomas largas antes de que suenen, y suelta lo que ya no hace falta.

        Tiene siempre cargado lo que viene desde el cursor (o desde donde va la reproducción) y, con bucle, su
        principio. Lo que está más cerca de sonar se lee primero.
    */
    class DiskStreamer
    {
    public:
        /** Un trozo de la canción que sale de un archivo. */
        struct Span
        {
            std::shared_ptr<ClipStream> stream;
            std::int64_t start = 0, length = 0, offset = 0;             // en la canción; 'offset', en el archivo
        };
        struct Place
        {
            std::int64_t position = 0;
            bool looping = false;
            std::int64_t loopStart = 0, loopEnd = 0;
        };

        DiskStreamer() = default;
        ~DiskStreamer();

        /** Dónde va la canción (se llama desde el hilo de disco). Antes del primer setSpans(). */
        void setPlace (std::function<Place()> fn) { place = std::move (fn); }
        /** Lo que hay que leer ahora. Los archivos que dejan de usarse quedan cerrados al volver. */
        void setSpans (std::vector<Span> next, double sampleRate);
        bool isIdle() const noexcept { return idle.load(); }

        /** Espera (como mucho 'timeoutMs') a que esté listo lo que suena desde ahí. true si lo está. */
        bool prepare (std::int64_t position, int timeoutMs);

        // --- Hilo de audio: entre los dos, un bloque de audio que puede estar usando lo cargado
        void beginAudio() noexcept { cycle.fetch_add (1, std::memory_order_seq_cst); }
        void endAudio() noexcept   { cycle.fetch_add (1, std::memory_order_seq_cst); }
        /** Hacía falta un trozo y no había llegado: ha sonado silencio. */
        void missed() noexcept     { misses.fetch_add (1, std::memory_order_relaxed); }

        int getMisses() const noexcept { return misses.load (std::memory_order_relaxed); }
        /** Memoria de los bloques cargados ahora. */
        std::int64_t getBytes() const noexcept { return bytes.load(); }

        static constexpr double aheadSeconds = 4.0;      // lo que se lee por delante
        static constexpr double startSeconds = 0.4;      // lo que tiene que estar para empezar

    private:
        void run();
        struct Wanted { std::int64_t distance; ClipStream* stream; std::int64_t block; };
        void want (std::vector<Wanted>& list, const std::vector<Span>& from, std::int64_t begin, std::int64_t end, std::int64_t distance) const;
        void freeRetired();

        std::function<Place()> place;
        std::thread thread;
        mutable std::mutex lock;
        std::condition_variable wake, progress;
        std::vector<Span> spans;
        double rate = 48000.0;
        std::int64_t focus = -1;                          // hacia dónde se va a saltar
        std::chrono::steady_clock::time_point focusUntil {};
        bool quit = false, changed = false, newSpans = false;
        std::atomic<bool> idle { true };

        // Hilo de disco
        std::vector<std::weak_ptr<ClipStream>> known;     // los que suenan y los que aún tienen algo cargado
        struct Retired { std::unique_ptr<ClipStream::Block> block; std::uint64_t cycle; };
        std::vector<Retired> retired;

        std::atomic<std::uint64_t> cycle { 0 };           // impar: el hilo de audio está en un bloque
        std::atomic<int> misses { 0 };
        std::atomic<std::int64_t> bytes { 0 };
    };
}
