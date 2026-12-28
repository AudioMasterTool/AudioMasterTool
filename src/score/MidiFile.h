#pragma once

#include "score/Score.h"

#include <cstdint>
#include <string>
#include <vector>

namespace amt::score
{
    /**
        Archivos MIDI estándar (SMF tipo 0 y 1) para partituras. C++ puro.

        Exportar: tipo 1, 480 PPQ; pista 0 con tempo, compás y armadura; una pista por
        parte (la percusión por el canal 10).
        Importar: notas, tempo, compases y armaduras; una parte por pista y canal.
    */
    std::vector<std::uint8_t> writeMidiFile (const Score& score);

    struct MidiImport
    {
        struct TrackNotes
        {
            std::string name;
            int channel = 0;           // 0..15
            int program = 0;
            std::vector<RawNote> notes;  // en ticks del archivo (se convierten a 480 al montar la partitura)
        };
        int ppq = 480;
        std::vector<TrackNotes> tracks;
        struct Tempo { int tick; double bpm; };
        struct TimeSig { int tick; int beats; int beatType; };
        struct KeySig { int tick; int fifths; };
        std::vector<Tempo> tempos;
        std::vector<TimeSig> timeSigs;
        std::vector<KeySig> keySigs;
        std::string title;
    };

    /** Lee un archivo MIDI. Devuelve false y el motivo si no es válido. */
    bool readMidiFile (const std::uint8_t* data, std::size_t size, MidiImport& out, std::string& error, bool allowEmpty = false);

    /** Monta una partitura a partir del MIDI leído (cuantizado, con tresillos si encajan mejor). */
    Score scoreFromMidi (const MidiImport& midi);
}
