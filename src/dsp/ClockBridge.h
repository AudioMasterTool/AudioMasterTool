#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace amt::dsp
{
    /**
        Pasa audio estéreo de un hilo que lo captura a otro que lo toca, cada uno con su reloj.

        Guarda un poco por delante ('target') y, si los relojes no van a la vez y el depósito se va llenando o
        vaciando, lee una pizca más deprisa o más despacio hasta que vuelve a su sitio. Mientras todo va a la par,
        lo que sale es idéntico a lo que entra, muestra a muestra. Si falta audio (nadie está sonando), da silencio.

        Hilos: push() de uno solo; pull() de otro solo (sin reservas ni bloqueos). reset() desde cualquiera.
    */
    class ClockBridge
    {
    public:
        ClockBridge();

        /** Muestras que se guardan por delante: lo que tarda en salir lo que entra. */
        void setTarget (int samples) noexcept;
        int getTarget() const noexcept { return target.load(); }
        /** Vacía el depósito (se hace en el siguiente pull). */
        void reset() noexcept { resetRequested.store (true); }

        void push (const float* left, const float* right, int n) noexcept;
        void pull (float* left, float* right, int n) noexcept;

        static constexpr std::size_t capacity = std::size_t { 1 } << 17;

    private:
        static constexpr std::size_t mask = capacity - 1;
        std::vector<float> data[2];
        std::atomic<std::uint64_t> written { 0 }, consumed { 0 };
        std::atomic<int> target { 2048 };
        std::atomic<bool> resetRequested { false };

        // Solo de quien lee
        bool primed = false, correcting = false;
        double fraction = 0.0, level = 0.0;
    };
}
