#pragma once

#include <atomic>
#include <memory>
#include <thread>

namespace amt
{
    /**
        Publica un objeto para un único hilo lector de tiempo real sin que ese
        hilo tenga que bloquear ni reservar memoria.

        - El hilo de interfaz llama a publish(): se cambia el puntero y se espera
          (como mucho lo que dura un bloque de audio) a que el lector termine con
          el anterior, que se devuelve para destruirlo fuera del hilo de audio.
        - El lector usa Reader (RAII) mientras usa el objeto.

        Solo puede haber un lector a la vez (el hilo de audio, o el de exportación
        cuando el de audio está en pausa).
    */
    template <typename T>
    class RtPublisher
    {
    public:
        RtPublisher() = default;
        ~RtPublisher() { publish (nullptr); }

        RtPublisher (const RtPublisher&) = delete;
        RtPublisher& operator= (const RtPublisher&) = delete;

        /** Hilo de interfaz. Devuelve el objeto anterior, que ya no está en uso. */
        std::unique_ptr<T> publish (std::unique_ptr<T> next)
        {
            auto previous = std::move (owned);
            owned = std::move (next);
            current.store (owned.get(), std::memory_order_seq_cst);
            waitUntilIdle();
            return previous;
        }

        /** Objeto publicado (hilo de interfaz; no usar en el de audio). */
        T* get() const noexcept { return owned.get(); }

        /** Espera a que el lector termine el bloque que esté procesando. */
        void waitUntilIdle() const noexcept
        {
            while (busy.load (std::memory_order_seq_cst))
                std::this_thread::yield();
        }

        /** Acceso desde el hilo lector. */
        class Reader
        {
        public:
            explicit Reader (const RtPublisher& p) noexcept : publisher (p)
            {
                publisher.busy.store (true, std::memory_order_seq_cst);
                object = publisher.current.load (std::memory_order_seq_cst);
            }
            ~Reader() { publisher.busy.store (false, std::memory_order_seq_cst); }

            Reader (const Reader&) = delete;
            Reader& operator= (const Reader&) = delete;

            T* get() const noexcept        { return object; }
            T* operator->() const noexcept { return object; }
            T& operator* () const noexcept { return *object; }
            explicit operator bool() const noexcept { return object != nullptr; }

        private:
            const RtPublisher& publisher;
            T* object = nullptr;
        };

    private:
        std::unique_ptr<T> owned;
        std::atomic<T*> current { nullptr };
        mutable std::atomic<bool> busy { false };
    };
}
