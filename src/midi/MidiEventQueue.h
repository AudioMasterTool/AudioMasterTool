#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>

namespace amt::midi
{
    /** Mensaje MIDI corto (nota, control, pitch bend...). Los SysEx no se transportan. */
    struct MidiEvent
    {
        std::uint8_t  data[3] {};
        std::uint8_t  size = 0;      // 1..3
        std::uint16_t source = 0;    // identificador del dispositivo de origen (0 = teclado en pantalla)
    };

    /**
        Cola de eventos MIDI hacia el hilo de audio.

        Varios productores (hilos de los dispositivos MIDI, interfaz) se
        serializan entre sí con un mutex; el único consumidor (hilo de audio)
        lee sin bloqueos ni reservas de memoria. Si la cola se llena, los
        eventos nuevos se descartan y se cuentan.
    */
    class MidiEventQueue
    {
    public:
        /** capacity se redondea a la siguiente potencia de 2. */
        explicit MidiEventQueue (std::size_t capacity = 4096);

        /** Productores (cualquier hilo excepto el de audio). Devuelve false si estaba llena. */
        bool push (const MidiEvent& event);

        /** Consumidor (hilo de audio). Llama a fn (const MidiEvent&) por cada evento, en orden. */
        template <typename Fn>
        std::size_t popAll (Fn&& fn) noexcept
        {
            const auto write = head.load (std::memory_order_acquire);
            auto read = tail.load (std::memory_order_relaxed);
            std::size_t count = 0;

            while (read != write)
            {
                fn (buffer[read & mask]);
                ++read;
                ++count;
            }

            tail.store (read, std::memory_order_release);
            return count;
        }

        /** Descarta lo pendiente (consumidor). */
        void clear() noexcept;

        std::size_t capacity() const noexcept { return buffer.size(); }
        std::uint64_t droppedCount() const noexcept { return dropped.load(); }

    private:
        std::vector<MidiEvent> buffer;
        std::size_t mask = 0;
        std::atomic<std::size_t> head { 0 };   // siguiente posición a escribir
        std::atomic<std::size_t> tail { 0 };   // siguiente posición a leer
        std::atomic<std::uint64_t> dropped { 0 };
        std::mutex producerLock;
    };

    /** Longitud de un mensaje de canal según su byte de estado (0 si no es un mensaje corto válido). */
    int shortMessageLength (std::uint8_t status) noexcept;
}
