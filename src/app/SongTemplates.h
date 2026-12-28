#pragma once

#include "app/LaunchRequest.h"
#include "ui/Icons.h"

#include <juce_core/juce_core.h>

#include <memory>
#include <vector>

namespace amt::app
{
    /** Canciones de partida incluidas en el programa (las del usuario se guardan en Documentos/AudioMasterTool/Plantillas). */
    struct SongTemplate
    {
        const char* id;
        const char* name;                // en español: se traduce al enseñarlo
        const char* description;
        ui::Icon icon;
    };
    const std::vector<SongTemplate>& songTemplates();

    /** El proyecto de una canción nueva, listo para StudioEngine::newProject. nullptr si no se puede leer la plantilla. */
    std::unique_ptr<juce::XmlElement> projectFor (const NewSong& song);
    /** Documentos/AudioMasterTool/Plantillas: las guardadas desde el Estudio. */
    juce::File userTemplatesFolder();
    /** Ordenadas por nombre. */
    juce::Array<juce::File> userTemplates();
    /** «Canción 28-12-2026 19.30» */
    juce::String suggestedSongName();
}
