#pragma once

#include <juce_data_structures/juce_data_structures.h>

#include <vector>

namespace amt::app
{
    /** Las últimas canciones abiertas en el Estudio, y las que haya en la carpeta de proyectos. */
    struct RecentSong
    {
        juce::File folder;
        juce::Time used;             // cuándo se guardó por última vez
        juce::String name() const { return folder.getFileName(); }
    };

    /** Carpeta con un project.xml dentro. */
    bool isSongFolder (const juce::File& folder);
    /** La más nueva primero. No se leen los proyectos: solo se mira que estén. */
    std::vector<RecentSong> recentSongs (const juce::PropertiesFile& settings, const juce::Array<juce::File>& projectsFolders, size_t max = 60);
    /** La canción que se acaba de abrir, crear o guardar con otro nombre: es la última y la primera de la lista. */
    void rememberSong (juce::PropertiesFile& settings, const juce::File& folder);
    /** La quita de la lista (la canción no se toca). */
    void forgetSong (juce::PropertiesFile& settings, const juce::File& folder);
    /** La última, si sigue ahí; si no, juce::File(). */
    juce::File lastSong (const juce::PropertiesFile& settings);
}
