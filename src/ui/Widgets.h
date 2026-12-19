#pragma once

#include "ui/Icons.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt::ui
{
    /**
        Botón con icono y texto (o solo icono). Usa el fondo del LookAndFeel,
        así que admite el estilo principal (setPrimary) y el estado activo.
    */
    class IconTextButton : public juce::TextButton
    {
    public:
        IconTextButton() = default;
        IconTextButton (const juce::String& text, Icon icon);

        void setIcon (Icon newIcon);
        Icon getIcon() const noexcept { return icon; }

        void paintButton (juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

    private:
        Icon icon = Icon::none;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IconTextButton)
    };
}
