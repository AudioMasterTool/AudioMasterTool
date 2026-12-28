#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace amt::app
{
    /** Lo que cualquier página puede pedir a la aplicación. Lo rellena la aplicación al arrancar. */
    struct Shell
    {
        std::function<void()> showStart = [] {};                                     // la pantalla de arranque
        std::function<void()> runSetup = [] {};                                      // la configuración inicial
        std::function<void (juce::Component* parent)> chooseTools = [] (juce::Component*) {};
    };
    inline Shell& shell()
    {
        static Shell instance;
        return instance;
    }
}
