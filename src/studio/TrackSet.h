#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace amt::studio
{
    /** Conjunto de pistas (por posición), sin memoria dinámica: sirve en el hilo de audio. */
    class TrackSet
    {
    public:
        static constexpr int capacity = 256;

        bool has (std::size_t i) const noexcept   { return (words[i / 64] >> (i % 64) & 1u) != 0; }
        void add (std::size_t i) noexcept         { words[i / 64] |= std::uint64_t { 1 } << (i % 64); }
        void remove (std::size_t i) noexcept      { words[i / 64] &= ~(std::uint64_t { 1 } << (i % 64)); }
        /** Todas las que van antes de 'count'. */
        static TrackSet first (std::size_t count) noexcept
        {
            TrackSet s;
            for (std::size_t w = 0; w < s.words.size(); ++w)
                s.words[w] = count >= (w + 1) * 64 ? ~std::uint64_t { 0 } : count > w * 64 ? (std::uint64_t { 1 } << (count % 64)) - 1 : 0;
            return s;
        }

        bool empty() const noexcept
        {
            std::uint64_t any = 0;
            for (const auto w : words)
                any |= w;
            return any == 0;
        }
        int size() const noexcept
        {
            int n = 0;
            for (const auto w : words)
                n += std::popcount (w);
            return n;
        }
        /** La primera desde 'from' (incluida); 'capacity' si no hay más. */
        std::size_t next (std::size_t from) const noexcept
        {
            for (auto w = from / 64; w < words.size(); ++w)
            {
                const auto bits = w == from / 64 ? words[w] & (~std::uint64_t { 0 } << (from % 64)) : words[w];
                if (bits != 0)
                    return w * 64 + static_cast<std::size_t> (std::countr_zero (bits));
            }
            return capacity;
        }

        TrackSet& operator|= (const TrackSet& o) noexcept { for (std::size_t w = 0; w < words.size(); ++w) words[w] |= o.words[w]; return *this; }
        friend TrackSet operator| (TrackSet a, const TrackSet& b) noexcept { return a |= b; }
        /** Las de 'a' que no están en 'b'. */
        friend TrackSet operator- (TrackSet a, const TrackSet& b) noexcept { for (std::size_t w = 0; w < a.words.size(); ++w) a.words[w] &= ~b.words[w]; return a; }
        bool operator== (const TrackSet&) const = default;

    private:
        std::array<std::uint64_t, capacity / 64> words {};
    };
}
