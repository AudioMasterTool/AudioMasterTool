#pragma once

#include "exchange/Song.h"

/**
    AAF (Advanced Authoring Format): el formato con el que se pasa el montaje de audio a Pro Tools, Premiere, DaVinci Resolve,
    Media Composer o Logic. Solo lleva audio: tomas, fundidos, ganancia, volumen y panorama; ni notas, ni efectos, ni tempo.
*/
namespace amt::exchange
{
    /** Escribe las pistas de audio, con su audio dentro (WAV de 24 bits, un canal por pista: una pista estéreo son dos). */
    juce::String writeAaf (const Song& song, const juce::File& file, const KeepGoing& keepGoing, Report& report);

    /** Lee el montaje y deja su audio en 'audioFolder'. El que no va dentro se busca donde dice el archivo y en su carpeta. */
    juce::String readAaf (const juce::File& file, const juce::File& audioFolder, Song& song, const KeepGoing& keepGoing, Report& report);
}
