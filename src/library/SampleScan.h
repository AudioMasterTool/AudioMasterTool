#pragma once

#include "library/LibraryIndex.h"

#include <juce_core/juce_core.h>

#include <functional>

namespace amt::library
{
    /** Busca SFZ y SoundFont en unas carpetas (con sus subcarpetas). 'keepGoing' recibe por dónde va y devuelve false para dejarlo. */
    struct SampleScan
    {
        std::vector<LibraryEntry> entries;
        int innerParts = 0;             // SFZ que solo son piezas de otro: no se listan (nunca se borran del disco)
        bool cancelled = false;
    };
    SampleScan scanSamples (const juce::Array<juce::File>& folders, const std::function<bool (const juce::String& where)>& keepGoing);
}
