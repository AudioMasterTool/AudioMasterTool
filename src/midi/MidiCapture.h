#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace amt::midi
{
    /**
        Memoria de lo último que se ha tocado en los teclados MIDI aunque no se estuviera grabando, para
        poder convertirlo en una toma después («Capturar lo tocado»).

        El hilo de audio apunta cada mensaje con push(); la interfaz lo lee con pending(). No hay bloqueos ni
        reservas de memoria en el hilo de audio: si se llena, lo más antiguo se pierde.
    */
    class MidiCapture
    {
    public:
        struct Event
        {
            std::int64_t time = 0;           // reloj propio: muestras desde que se abrió el programa
            std::int64_t song = -1;          // posición de la canción, o -1 si estaba parada
            std::uint16_t session = 0;       // cambia al reproducir, parar o saltar
            std::uint16_t pass = 0;          // vuelta del bucle dentro de esa reproducción
            std::uint8_t status = 0, data1 = 0, data2 = 0;

            bool isNoteOn() const noexcept  { return (status & 0xf0) == 0x90 && data2 > 0; }
            bool isNoteOff() const noexcept { return (status & 0xf0) == 0x80 || ((status & 0xf0) == 0x90 && data2 == 0); }
        };

        static constexpr std::size_t capacity = 1u << 15;

        MidiCapture() : slots (std::make_unique<Slot[]> (capacity)) {}

        /** Hilo de audio. Solo se guardan las notas y el pedal de sostenido (lo que acaba en una toma). */
        void push (const Event& e) noexcept
        {
            const bool pedal = (e.status & 0xf0) == 0xb0 && (e.data1 == 64 || e.data1 == 120 || e.data1 == 123);
            if (! e.isNoteOn() && ! e.isNoteOff() && ! pedal)
                return;
            const auto n = written.load (std::memory_order_relaxed);
            // Se anuncia antes de escribir: quien lea a la vez sabe que ese hueco ya no vale
            claimed.store (n + 1, std::memory_order_relaxed);
            std::atomic_thread_fence (std::memory_order_release);
            auto& s = slots[static_cast<std::size_t> (n) & (capacity - 1)];
            s.time.store (e.time, std::memory_order_relaxed);
            s.song.store (e.song, std::memory_order_relaxed);
            s.rest.store (static_cast<std::uint64_t> (e.session) << 40 | static_cast<std::uint64_t> (e.pass) << 24
                              | static_cast<std::uint64_t> (e.status) << 16 | static_cast<std::uint64_t> (e.data1) << 8 | e.data2,
                          std::memory_order_relaxed);
            written.store (n + 1, std::memory_order_release);
            if (e.isNoteOn())
                lastNote.store (n + 1, std::memory_order_release);
        }

        /** Interfaz: lo tocado desde el último discard(), en orden. */
        std::vector<Event> pending() const
        {
            const auto end = written.load (std::memory_order_acquire);
            const auto begin = std::max (floor.load(), end > capacity ? end - capacity : 0);
            std::vector<Event> events;
            events.reserve (static_cast<std::size_t> (end - begin));
            for (auto i = begin; i < end; ++i)
            {
                const auto& s = slots[static_cast<std::size_t> (i) & (capacity - 1)];
                Event e;
                e.time = s.time.load (std::memory_order_relaxed);
                e.song = s.song.load (std::memory_order_relaxed);
                const auto rest = s.rest.load (std::memory_order_relaxed);
                e.session = static_cast<std::uint16_t> (rest >> 40);
                e.pass = static_cast<std::uint16_t> (rest >> 24);
                e.status = static_cast<std::uint8_t> (rest >> 16);
                e.data1 = static_cast<std::uint8_t> (rest >> 8);
                e.data2 = static_cast<std::uint8_t> (rest);
                events.push_back (e);
            }
            // Lo que el audio haya podido pisar mientras se copiaba, fuera
            std::atomic_thread_fence (std::memory_order_acquire);
            const auto now = claimed.load (std::memory_order_relaxed);
            const auto firstSafe = now > capacity ? now - capacity : 0;
            if (firstSafe > begin)
                events.erase (events.begin(), events.begin() + static_cast<std::ptrdiff_t> (std::min (firstSafe, end) - begin));
            return events;
        }

        /** Interfaz: hay alguna nota sin capturar. */
        bool hasNotes() const noexcept { return lastNote.load (std::memory_order_acquire) > floor.load(); }
        /** Interfaz: olvida lo tocado hasta ahora (ya se ha capturado, o se empieza a grabar). */
        void discard() noexcept { floor.store (written.load (std::memory_order_acquire)); }

    private:
        struct Slot
        {
            std::atomic<std::int64_t> time { 0 }, song { 0 };
            std::atomic<std::uint64_t> rest { 0 };
        };
        std::unique_ptr<Slot[]> slots;
        std::atomic<std::uint64_t> written { 0 }, claimed { 0 }, lastNote { 0 }, floor { 0 };
    };

    /** Mensaje de una frase capturada, en muestras. */
    struct CapturedMessage
    {
        std::int64_t position = 0;           // de la canción (onSong) o desde el principio de la frase
        std::uint8_t status = 0, data1 = 0, data2 = 0;
    };

    struct CapturedPhrase
    {
        bool onSong = false;                 // se tocó con la canción sonando: 'position' es la de la canción
        std::int64_t end = 0;                // donde acaba (la última nota soltada, o la vuelta del bucle)
        std::vector<CapturedMessage> messages;
    };

    /**
        La última interpretación de esos mensajes. Si se tocó con la canción sonando, todo lo de esa reproducción
        (una frase por vuelta del bucle, en orden); si estaba parada, lo tocado desde la última pausa de más de
        'gap' muestras. 'loopEnd' es donde da la vuelta el bucle.
    */
    std::vector<CapturedPhrase> lastPerformance (const std::vector<MidiCapture::Event>& events, std::int64_t gap, std::int64_t loopEnd);
}
