#pragma once

#include "ui/Icons.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt::ui
{
    /** Entrada de la barra lateral: icono + texto (o solo icono si está plegada). */
    class NavButton final : public juce::Button
    {
    public:
        NavButton (const juce::String& label, Icon icon);

        void setCollapsed (bool shouldBeCollapsed);

        void paintButton (juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

    private:
        Icon icon;
        bool collapsed = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NavButton)
    };
}
