#pragma once

#include "ui/Icons.h"

#include <juce_data_structures/juce_data_structures.h>

#include <vector>

/**
    Las herramientas del programa: qué hay, cómo se agrupa y qué ha elegido cada uno.

    Es la única lista: de aquí salen la barra lateral, la página Inicio, la pantalla de arranque y los manuales. Cada
    herramienta es una pieza suelta (una página que se crea sola cuando se abre), así que un instalador que ponga solo
    algunas no tiene que tocar nada más que este catálogo.
*/
namespace amt::app
{
    enum class ToolGroup { produce, audio, perform, program };
    /** En español: se traduce al enseñarlo. */
    const char* groupName (ToolGroup group) noexcept;

    struct Tool
    {
        const char* id;
        const char* title;
        const char* subtitle;
        const char* description;
        ui::Icon icon;
        ToolGroup group;
        std::vector<const char*> needs;      // las que tienen que estar cargadas para que esta funcione entera

        /** Ajustes, ayuda y demás: están siempre, no se eligen. */
        bool alwaysShown() const noexcept { return group == ToolGroup::program; }
    };
    const std::vector<Tool>& tools();
    const Tool* findTool (const juce::String& id);

    /** Lo que se viene a hacer: un punto de partida para elegir herramientas. */
    struct Profile
    {
        const char* id;
        const char* name;
        const char* description;
        ui::Icon icon;
        std::vector<const char*> tools;
    };
    const std::vector<Profile>& profiles();

    // --- Las elegidas (en los ajustes; sin elegir, todas) ------------------------------------------
    juce::StringArray chosenTools (const juce::PropertiesFile& settings);
    void setChosenTools (juce::PropertiesFile& settings, const juce::StringArray& ids);
    juce::StringArray allChoosableTools();
    /** Las de esos perfiles juntas, en el orden del catálogo. */
    juce::StringArray toolsOfProfiles (const juce::StringArray& profileIds);
    /** Los perfiles cuyas herramientas están todas entre esas. */
    juce::StringArray profilesIn (const juce::StringArray& toolIds);
}
