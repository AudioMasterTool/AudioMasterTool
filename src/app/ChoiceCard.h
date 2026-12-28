#pragma once

#include "ui/Icons.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt::app
{
    /** Tarjeta para elegir: icono, título y una o dos líneas. Elegida, se enciende. */
    class ChoiceCard final : public juce::Button
    {
    public:
        ChoiceCard (ui::Icon icon, const juce::String& title, const juce::String& description);

        void setDescription (const juce::String& about);
        void paintButton (juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

    private:
        ui::Icon icon;
        juce::String description;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChoiceCard)
    };

    /** Reparte componentes en una cuadrícula; devuelve la altura usada. */
    template <typename Items>
    int layOutGrid (const Items& items, juce::Rectangle<int> area, int columns, int height, int gap)
    {
        const int width = (area.getWidth() - gap * (columns - 1)) / columns;
        int i = 0;
        for (const auto& item : items)
        {
            item->setBounds (area.getX() + (i % columns) * (width + gap), area.getY() + (i / columns) * (height + gap), width, height);
            ++i;
        }
        const int rows = (i + columns - 1) / columns;
        return std::max (0, rows * (height + gap) - gap);
    }
}
