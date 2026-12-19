#pragma once

#include "dsp/Harmony.h"
#include "score/Score.h"

#include <string>
#include <vector>

namespace amt::score
{
    struct LeadSheetOptions
    {
        std::string title = "Acordes";
        double bpm = 100.0;
        int beatsPerBar = 4;
        int downbeat = 0;                  // índice del primer "1" en los pulsos (los anteriores: anacrusa)
        dsp::Key key;
        int transpose = 0;                 // semitonos
        dsp::NoteNaming naming = dsp::NoteNaming::English;
        bool withBass = true;
    };

    /**
        Partitura de acordes a partir del análisis de una canción (C++ puro, con tests):
        cifrado encima de cada cambio y, para poder oírla y tocarla, los acordes en el piano
        (posición fundamental alrededor de Do4, notas ligadas si cruzan figuras) y la
        fundamental (o el bajo de la inversión) en el bajo eléctrico. Un compás por cada
        'beatsPerBar' pulsos; la anacrusa, si la hay, va al final del primer compás.
    */
    Score makeLeadSheet (const std::vector<dsp::ChordSpan>& chords, const std::vector<double>& beats,
                         const LeadSheetOptions& options);
}
