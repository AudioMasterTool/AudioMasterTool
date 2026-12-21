#include "TestFramework.h"

#include "media/WavRepair.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

using amt::media::WavRepair;
using amt::media::repairWavLength;

namespace
{
    void put16 (std::string& s, std::uint16_t v) { s += static_cast<char> (v & 0xff); s += static_cast<char> (v >> 8); }
    void put32 (std::string& s, std::uint32_t v) { for (int i = 0; i < 4; ++i) s += static_cast<char> ((v >> (8 * i)) & 0xff); }
    void put64 (std::string& s, std::uint64_t v) { for (int i = 0; i < 8; ++i) s += static_cast<char> ((v >> (8 * i)) & 0xff); }

    std::uint32_t get32 (const std::string& s, std::size_t pos)
    {
        std::uint32_t v = 0;
        for (int i = 3; i >= 0; --i)
            v = (v << 8) | static_cast<unsigned char> (s[pos + static_cast<std::size_t> (i)]);
        return v;
    }

    std::uint64_t get64 (const std::string& s, std::size_t pos)
    {
        return static_cast<std::uint64_t> (get32 (s, pos)) | (static_cast<std::uint64_t> (get32 (s, pos + 4)) << 32);
    }

    /** WAV de 'channels' canales en coma flotante de 32 bits, con los tamaños de cabecera indicados. */
    std::string makeWav (int channels, std::uint32_t frames, std::uint32_t declaredData, std::uint32_t declaredRiff,
                         bool junk = false, std::size_t extraBytes = 0)
    {
        const auto align = static_cast<std::uint16_t> (channels * 4);
        std::string s = "RIFF";
        put32 (s, declaredRiff);
        s += "WAVE";
        if (junk)
        {
            s += "JUNK";
            put32 (s, 28);
            s.append (28, '\0');
        }
        s += "fmt ";
        put32 (s, 16);
        put16 (s, 3);                                    // IEEE float
        put16 (s, static_cast<std::uint16_t> (channels));
        put32 (s, 48000);
        put32 (s, 48000u * align);
        put16 (s, align);
        put16 (s, 32);
        s += "data";
        put32 (s, declaredData);
        s.append (static_cast<std::size_t> (frames) * align, '\x01');
        s.append (extraBytes, '\x02');
        return s;
    }
}

TEST_CASE ("WAV: cabecera de una toma cortada (tamaños a cero) se repara")
{
    auto wav = makeWav (2, 1000, 0, 0, true, 5);      // 5 bytes sueltos: media trama sin terminar
    const auto dataStart = wav.size() - 1000 * 8 - 5;
    CHECK (repairWavLength (wav) == WavRepair::repaired);
    CHECK (get32 (wav, dataStart - 4) == 1000u * 8u);
    CHECK (get32 (wav, 4) == static_cast<std::uint32_t> (dataStart + 8000 - 8));

    // Una segunda pasada no cambia nada
    CHECK (repairWavLength (wav) == WavRepair::alreadyOk);
}

TEST_CASE ("WAV: cabecera correcta no se toca; archivo truncado se acorta")
{
    auto ok = makeWav (1, 300, 1200, 0);
    // RIFF correcto: 4 ("WAVE") + 8 + 16 (fmt) + 8 + 1200
    const std::uint32_t riff = 4 + 8 + 16 + 8 + 1200;
    ok = makeWav (1, 300, 1200, riff);
    CHECK (repairWavLength (ok) == WavRepair::alreadyOk);

    // Dice tener 1000 tramas pero solo hay 200 (se cortó la copia)
    auto truncated = makeWav (1, 200, 4000, 4 + 8 + 16 + 8 + 4000);
    CHECK (repairWavLength (truncated) == WavRepair::repaired);
    CHECK (get32 (truncated, truncated.size() - 800 - 4) == 800u);
}

TEST_CASE ("WAV: RF64 actualiza el bloque ds64")
{
    std::string s = "RF64";
    put32 (s, 0xffffffffu);
    s += "WAVE";
    s += "ds64";
    put32 (s, 28);
    const auto ds64 = s.size();
    put64 (s, 0);
    put64 (s, 0);
    put64 (s, 0);
    put32 (s, 0);
    s += "fmt ";
    put32 (s, 16);
    put16 (s, 1);
    put16 (s, 2);
    put32 (s, 44100);
    put32 (s, 44100u * 6);
    put16 (s, 6);
    put16 (s, 24);
    s += "data";
    put32 (s, 0xffffffffu);
    const auto dataStart = s.size();
    s.append (600 * 6, '\x03');

    CHECK (repairWavLength (s) == WavRepair::repaired);
    CHECK (get64 (s, ds64 + 8) == 3600u);
    CHECK (get64 (s, ds64 + 16) == 600u);
    CHECK (get64 (s, ds64) == dataStart + 3600 - 8);
    CHECK (get32 (s, dataStart - 4) == 0xffffffffu);   // el tamaño de 32 bits sigue diciendo «mira el ds64»
}

TEST_CASE ("WAV: lo que no es WAV no se toca; se repara también en disco")
{
    std::string text = "esto no es un archivo de audio";
    const auto copy = text;
    CHECK (repairWavLength (text) == WavRepair::notWav);
    CHECK (text == copy);

    const auto file = std::filesystem::temp_directory_path() / "amt-prueba-reparar.wav";
    {
        std::ofstream out (file, std::ios::binary);
        const auto wav = makeWav (2, 480, 0, 0);
        out.write (wav.data(), static_cast<std::streamsize> (wav.size()));
    }
    CHECK (repairWavLength (file) == WavRepair::repaired);
    std::ifstream in (file, std::ios::binary);
    const std::string back ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    CHECK (get32 (back, back.size() - 480 * 8 - 4) == 480u * 8u);
    in.close();
    std::filesystem::remove (file);
    CHECK (repairWavLength (file) == WavRepair::failed);
}
