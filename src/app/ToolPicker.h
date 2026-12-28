#pragma once

#include "app/ToolCatalog.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace amt::app
{
    /** Una casilla por herramienta, por grupos. */
    class ToolPicker final : public juce::Component
    {
    public:
        explicit ToolPicker (const juce::StringArray& chosen);

        juce::StringArray getChosen() const;
        void setChosen (const juce::StringArray& ids);
        std::function<void()> onChange;

        void paint (juce::Graphics&) override;
        void resized() override;
        static constexpr int preferredWidth = 640, preferredHeight = 380;

        /** Ventana con las casillas. Llama a onDone si se acepta. */
        static void show (const juce::StringArray& chosen, juce::Component* parent, std::function<void (const juce::StringArray&)> onDone);

    private:
        struct Item { juce::String id; ToolGroup group; std::unique_ptr<juce::ToggleButton> box; };
        std::vector<Item> items;
        std::vector<std::pair<ToolGroup, juce::Rectangle<int>>> titles;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToolPicker)
    };
}
