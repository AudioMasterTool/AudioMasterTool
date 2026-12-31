#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace amt::app
{
    /** Pregunta en qué carpeta guardar las cosas (core/DataFolder.h), lo confirma y la cambia. 'changed' solo se llama si ha cambiado. */
    void chooseDataFolder (juce::Component* parent, std::function<void()> changed);

    /** Vuelve a Documentos/AudioMasterTool, con la misma confirmación. */
    void restoreDataFolder (juce::Component* parent, std::function<void()> changed);

    /** Avisa si la carpeta elegida no está (un disco externo sin conectar). */
    void warnIfDataFolderMissing();
}
