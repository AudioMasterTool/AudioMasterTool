#include "app/ToolPicker.h"

#include "ui/AmtLookAndFeel.h"

namespace amt::app
{
    namespace
    {
        juce::String u (const char* text) { return ui::utf8 (text); }

        class PickerDialog final : public juce::Component
        {
        public:
            PickerDialog (const juce::StringArray& chosen, std::function<void (const juce::StringArray&)> done)
                : picker (chosen), onDone (std::move (done))
            {
                note.setText (u ("Lo que quites deja de verse, pero no se borra nada: puedes volver a ponerlo cuando quieras."), juce::dontSendNotification);
                note.setFont (ui::makeFont (14.0f));
                note.setColour (juce::Label::textColourId, ui::Colours::textDim);
                all.setButtonText (u ("Todas"));
                all.onClick = [this] { picker.setChosen (allChoosableTools()); refresh(); };
                accept.setButtonText (u ("Aceptar"));
                ui::setPrimary (accept);
                accept.onClick = [this]
                {
                    const auto chosenNow = picker.getChosen();
                    const auto callback = onDone;
                    if (auto* window = findParentComponentOfClass<juce::DialogWindow>())
                        window->exitModalState (1);
                    if (callback)
                        callback (chosenNow);
                };
                cancel.setButtonText (u ("Cancelar"));
                cancel.onClick = [this]
                {
                    if (auto* window = findParentComponentOfClass<juce::DialogWindow>())
                        window->exitModalState (0);
                };
                picker.onChange = [this] { refresh(); };
                for (auto* c : std::initializer_list<juce::Component*> { &note, &picker, &all, &accept, &cancel })
                    addAndMakeVisible (*c);
                refresh();
                setSize (ToolPicker::preferredWidth + 40, ToolPicker::preferredHeight + 130);
            }

            void paint (juce::Graphics& g) override { g.fillAll (ui::Colours::panel); }
            void resized() override
            {
                auto area = getLocalBounds().reduced (20, 14);
                note.setBounds (area.removeFromTop (26));
                area.removeFromTop (8);
                auto buttons = area.removeFromBottom (36);
                all.setBounds (buttons.removeFromLeft (110));
                accept.setBounds (buttons.removeFromRight (130));
                buttons.removeFromRight (8);
                cancel.setBounds (buttons.removeFromRight (120));
                area.removeFromBottom (12);
                picker.setBounds (area);
            }

        private:
            void refresh() { accept.setEnabled (! picker.getChosen().isEmpty()); }

            juce::Label note;
            ToolPicker picker;
            juce::TextButton all, accept, cancel;
            std::function<void (const juce::StringArray&)> onDone;
        };
    }

    ToolPicker::ToolPicker (const juce::StringArray& chosen)
    {
        for (const auto& t : tools())
        {
            if (t.alwaysShown())
                continue;
            auto box = std::make_unique<juce::ToggleButton> (u (t.title));
            box->setTooltip (u (t.subtitle));
            box->onClick = [this] { if (onChange) onChange(); };
            addAndMakeVisible (*box);
            items.push_back ({ t.id, t.group, std::move (box) });
        }
        setChosen (chosen);
    }

    juce::StringArray ToolPicker::getChosen() const
    {
        juce::StringArray ids;
        for (const auto& i : items)
            if (i.box->getToggleState())
                ids.add (i.id);
        return ids;
    }

    void ToolPicker::setChosen (const juce::StringArray& ids)
    {
        for (auto& i : items)
            i.box->setToggleState (ids.contains (i.id), juce::dontSendNotification);
    }

    void ToolPicker::paint (juce::Graphics& g)
    {
        g.setFont (ui::makeFont (13.0f, true).withExtraKerningFactor (0.08f));
        for (const auto& [group, area] : titles)
        {
            g.setColour (ui::Colours::brass);
            g.drawText (ui::toUpperSpanish (u (groupName (group))), area, juce::Justification::centredLeft);
        }
    }

    void ToolPicker::resized()
    {
        titles.clear();
        auto area = getLocalBounds();
        const int columnWidth = area.getWidth() / 3;
        for (const auto group : { ToolGroup::produce, ToolGroup::audio, ToolGroup::perform })
        {
            auto column = area.removeFromLeft (columnWidth).withTrimmedRight (10);
            titles.push_back ({ group, column.removeFromTop (28) });
            for (auto& i : items)
                if (i.group == group)
                    i.box->setBounds (column.removeFromTop (std::min (38, (getHeight() - 28) / 7)));
        }
        repaint();
    }

    void ToolPicker::show (const juce::StringArray& chosen, juce::Component* parent, std::function<void (const juce::StringArray&)> onDone)
    {
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (new PickerDialog (chosen, std::move (onDone)));
        options.dialogTitle = u ("Elegir herramientas");
        options.dialogBackgroundColour = ui::Colours::panel;
        options.componentToCentreAround = parent;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.launchAsync();
    }
}
