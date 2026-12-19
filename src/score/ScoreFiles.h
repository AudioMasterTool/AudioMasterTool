#pragma once

#include "score/Score.h"

#include <juce_core/juce_core.h>

namespace amt::score
{
    /**
        Archivos de partitura.

        - MusicXML 4.0 (partwise), sin comprimir (.musicxml, .xml) o comprimido (.mxl).
          Es también el formato propio: el instrumento, volumen y panorama de cada parte
          se guardan en campos 'miscellaneous' que otros programas ignoran.
        - MIDI (.mid, .midi): importar y exportar.
    */
    juce::String toMusicXml (const Score& score);
    bool fromMusicXml (const juce::String& xmlText, Score& out, juce::String& error);

    /** Abre .musicxml, .xml, .mxl, .mid o .midi. */
    bool loadScoreFile (const juce::File& file, Score& out, juce::String& error);

    /** Guarda en MusicXML o MIDI según la extensión (escritura segura: archivo temporal y renombrado). */
    bool saveScoreFile (const juce::File& file, const Score& score, juce::String& error);

    /** Extensiones admitidas para abrir, en formato de filtro ("*.musicxml;*.xml;..."). */
    juce::String openPatterns();
}
