#pragma once

#include "ui/Icons.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /** Pantalla de inicio: una tarjeta por herramienta elegida, por grupos. */
    class HomeComponent final : public juce::Component
    {
    public:
        struct Entry
        {
            juce::String id;
            juce::String title;
            juce::String description;
            ui::Icon icon = ui::Icon::none;
            juce::String group;          // las del mismo grupo van juntas, con su título
        };

        HomeComponent();
        void setEntries (std::vector<Entry> entries);

        /** Se llama al pulsar una tarjeta. */
        std::function<void (const juce::String& id)> onOpen;
        std::function<void()> onStartScreen, onChooseTools;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        class Card final : public juce::Button
        {
        public:
            explicit Card (const Entry& entry);
            void paintButton (juce::Graphics&, bool isMouseOverButton, bool isButtonDown) override;

            const Entry entry;
        };

        juce::Rectangle<int> heroArea() const;

        std::vector<std::unique_ptr<Card>> cards;
        std::vector<std::unique_ptr<juce::Label>> titles;      // uno por grupo
        ui::IconTextButton startButton, chooseButton;
        juce::Viewport viewport;
        juce::Component cardHolder;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HomeComponent)
    };
}
