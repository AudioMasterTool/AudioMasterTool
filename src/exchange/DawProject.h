#pragma once

#include "exchange/Song.h"

/**
    DAWproject (https://github.com/bitwig/dawproject): el formato abierto para pasar una canción entre Bitwig, Studio One,
    Cubase y otros. Un zip con project.xml, el audio y los ajustes de los plugins.
*/
namespace amt::exchange
{
    /** Escribe la canción. Los plugins VST3 van con sus ajustes; los pedales que tienen equivalente, como dispositivos genéricos. */
    juce::String writeDawProject (const Song& song, const juce::File& file, const KeepGoing& keepGoing, Report& report);

    /** Lee la canción y deja su audio en 'audioFolder'. Solo usa lo que va dentro del zip o junto a él. */
    juce::String readDawProject (const juce::File& file, const juce::File& audioFolder, Song& song, const KeepGoing& keepGoing, Report& report);

    /** El project.xml que va dentro (para las pruebas: se valida con el esquema oficial). 'files': ruta dentro del zip -> archivo o contenido. */
    struct DawProjectContents
    {
        std::unique_ptr<juce::XmlElement> project, metadata;
        std::map<juce::String, juce::File> audio;
        std::map<juce::String, juce::MemoryBlock> states;
    };
    DawProjectContents makeDawProject (const Song& song, Report& report);
}
