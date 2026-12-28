#pragma once

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace amt::dsp
{
    /** Las últimas muestras de una señal estéreo, para dibujarlas: escribe el audio y lee la interfaz, sin bloqueos. */
    class StereoTap
    {
    public:
        static constexpr int capacity = 1 << 14;

        StereoTap() : samples (std::make_unique<std::atomic<std::uint64_t>[]> (static_cast<std::size_t> (capacity))) {}

        /** Hilo de audio. */
        void push (const float* left, const float* right, int count) noexcept
        {
            auto w = write.load (std::memory_order_relaxed);
            for (int i = 0; i < count; ++i, ++w)
                samples[static_cast<std::size_t> (w) & mask].store (pack (left[i], right[i]), std::memory_order_relaxed);
            write.store (w, std::memory_order_release);
        }

        /** Las 'count' últimas (como mucho la mitad de la capacidad, para que el audio no las pise mientras se copian). */
        int read (float* left, float* right, int count) const noexcept
        {
            count = std::clamp (count, 0, capacity / 2);
            const auto end = write.load (std::memory_order_acquire);
            for (int i = 0; i < count; ++i)
                unpack (samples[static_cast<std::size_t> (end - static_cast<std::uint32_t> (count - i)) & mask]
                            .load (std::memory_order_relaxed), left[i], right[i]);
            return count;
        }

        /** Cuántas se han escrito (da la vuelta): si no cambia, no hay audio nuevo. */
        std::uint32_t position() const noexcept { return write.load (std::memory_order_acquire); }

    private:
        // Las dos juntas: la interfaz nunca ve la izquierda de una muestra con la derecha de otra
        static constexpr std::size_t mask = static_cast<std::size_t> (capacity) - 1;
        struct Pair { float left, right; };
        static std::uint64_t pack (float l, float r) noexcept { return std::bit_cast<std::uint64_t> (Pair { l, r }); }
        static void unpack (std::uint64_t bits, float& l, float& r) noexcept
        {
            const auto p = std::bit_cast<Pair> (bits);
            l = p.left;
            r = p.right;
        }

        std::unique_ptr<std::atomic<std::uint64_t>[]> samples;
        std::atomic<std::uint32_t> write { 0 };
    };
}
