#include "media/WavRepair.h"

#include <array>
#include <cstring>
#include <fstream>

namespace amt::media
{
    namespace
    {
        /** Acceso a los bytes del archivo (en memoria o en disco). */
        struct Bytes
        {
            virtual ~Bytes() = default;
            virtual std::uint64_t size() const = 0;
            virtual bool read (std::uint64_t pos, unsigned char* dest, std::size_t n) = 0;
            virtual bool write (std::uint64_t pos, const unsigned char* src, std::size_t n) = 0;
        };

        struct MemoryBytes final : Bytes
        {
            explicit MemoryBytes (std::string& d) : data (d) {}
            std::uint64_t size() const override { return data.size(); }
            bool read (std::uint64_t pos, unsigned char* dest, std::size_t n) override
            {
                if (pos + n > data.size())
                    return false;
                std::memcpy (dest, data.data() + pos, n);
                return true;
            }
            bool write (std::uint64_t pos, const unsigned char* src, std::size_t n) override
            {
                if (pos + n > data.size())
                    return false;
                std::memcpy (data.data() + pos, src, n);
                return true;
            }
            std::string& data;
        };

        struct FileBytes final : Bytes
        {
            FileBytes (std::fstream& s, std::uint64_t total) : stream (s), length (total) {}
            std::uint64_t size() const override { return length; }
            bool read (std::uint64_t pos, unsigned char* dest, std::size_t n) override
            {
                if (pos + n > length)
                    return false;
                stream.clear();
                stream.seekg (static_cast<std::streamoff> (pos));
                stream.read (reinterpret_cast<char*> (dest), static_cast<std::streamsize> (n));
                return static_cast<std::size_t> (stream.gcount()) == n;
            }
            bool write (std::uint64_t pos, const unsigned char* src, std::size_t n) override
            {
                stream.clear();
                stream.seekp (static_cast<std::streamoff> (pos));
                stream.write (reinterpret_cast<const char*> (src), static_cast<std::streamsize> (n));
                return static_cast<bool> (stream);
            }
            std::fstream& stream;
            std::uint64_t length;
        };

        std::uint32_t le32 (const unsigned char* p)
        {
            return static_cast<std::uint32_t> (p[0]) | (static_cast<std::uint32_t> (p[1]) << 8)
                 | (static_cast<std::uint32_t> (p[2]) << 16) | (static_cast<std::uint32_t> (p[3]) << 24);
        }

        std::uint64_t le64 (const unsigned char* p)
        {
            return static_cast<std::uint64_t> (le32 (p)) | (static_cast<std::uint64_t> (le32 (p + 4)) << 32);
        }

        void put32 (unsigned char* p, std::uint32_t v)
        {
            for (int i = 0; i < 4; ++i)
                p[i] = static_cast<unsigned char> ((v >> (8 * i)) & 0xff);
        }

        void put64 (unsigned char* p, std::uint64_t v)
        {
            for (int i = 0; i < 8; ++i)
                p[i] = static_cast<unsigned char> ((v >> (8 * i)) & 0xff);
        }

        bool is (const unsigned char* p, const char* id) { return std::memcmp (p, id, 4) == 0; }

        WavRepair repair (Bytes& b)
        {
            const auto total = b.size();
            std::array<unsigned char, 12> head {};
            if (total < 12 || ! b.read (0, head.data(), head.size()))
                return WavRepair::notWav;
            const bool rf64 = is (head.data(), "RF64");
            if (! (is (head.data(), "RIFF") || rf64) || ! is (head.data() + 8, "WAVE"))
                return WavRepair::notWav;

            std::uint64_t pos = 12;
            std::uint64_t ds64 = 0;          // posición del contenido del bloque ds64 (0 = no hay)
            std::uint32_t blockAlign = 0;
            std::uint64_t dataStart = 0;
            std::uint32_t declared = 0;

            while (pos + 8 <= total)
            {
                std::array<unsigned char, 8> chunk {};
                if (! b.read (pos, chunk.data(), chunk.size()))
                    return WavRepair::failed;
                const auto size = le32 (chunk.data() + 4);
                if (is (chunk.data(), "data"))
                {
                    dataStart = pos + 8;
                    declared = size;
                    break;
                }
                if (is (chunk.data(), "fmt ") && size >= 16)
                {
                    std::array<unsigned char, 2> align {};
                    if (! b.read (pos + 8 + 12, align.data(), align.size()))
                        return WavRepair::failed;
                    blockAlign = static_cast<std::uint32_t> (align[0]) | (static_cast<std::uint32_t> (align[1]) << 8);
                }
                else if (is (chunk.data(), "ds64") && size >= 24)
                {
                    ds64 = pos + 8;
                }
                pos += 8 + static_cast<std::uint64_t> (size) + (size & 1u);
            }

            if (dataStart == 0 || blockAlign == 0)
                return WavRepair::notWav;

            std::uint64_t actual = total - dataStart;
            actual -= actual % blockAlign;
            const auto riffSize = dataStart + actual - 8;

            if (rf64)
            {
                if (ds64 == 0)
                    return WavRepair::notWav;
                std::array<unsigned char, 24> d {};
                if (! b.read (ds64, d.data(), d.size()))
                    return WavRepair::failed;
                if (le64 (d.data()) == riffSize && le64 (d.data() + 8) == actual)
                    return WavRepair::alreadyOk;
                put64 (d.data(), riffSize);
                put64 (d.data() + 8, actual);
                put64 (d.data() + 16, actual / blockAlign);
                return b.write (ds64, d.data(), d.size()) ? WavRepair::repaired : WavRepair::failed;
            }

            if (riffSize > 0xffffffffull)
                return WavRepair::failed;       // más de 4 GB en un RIFF: no se puede expresar
            if (declared == actual && le32 (head.data() + 4) == riffSize)
                return WavRepair::alreadyOk;

            std::array<unsigned char, 4> value {};
            put32 (value.data(), static_cast<std::uint32_t> (riffSize));
            if (! b.write (4, value.data(), value.size()))
                return WavRepair::failed;
            put32 (value.data(), static_cast<std::uint32_t> (actual));
            if (! b.write (dataStart - 4, value.data(), value.size()))
                return WavRepair::failed;
            return WavRepair::repaired;
        }
    }

    WavRepair repairWavLength (std::string& bytes)
    {
        MemoryBytes b (bytes);
        return repair (b);
    }

    WavRepair repairWavLength (const std::filesystem::path& file)
    {
        std::error_code ec;
        const auto total = std::filesystem::file_size (file, ec);
        if (ec)
            return WavRepair::failed;
        std::fstream stream (file, std::ios::in | std::ios::out | std::ios::binary);
        if (! stream.is_open())
            return WavRepair::failed;
        FileBytes b (stream, static_cast<std::uint64_t> (total));
        const auto result = repair (b);
        stream.flush();
        if (result == WavRepair::repaired && ! stream)
            return WavRepair::failed;
        return result;
    }
}
