#include "app/ChoiceCard.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::app
{
    ChoiceCard::ChoiceCard (ui::Icon i, const juce::String& title, const juce::String& about)
        : juce::Button (title), icon (i)
    {
        setDescription (about);
    }

    void ChoiceCard::setDescription (const juce::String& about)
    {
        description = about;
        setTooltip (about);
        repaint();
    }

    void ChoiceCard::paintButton (juce::Graphics& g, bool over, bool down)
    {
        const auto bounds = getLocalBounds().toFloat().reduced (2.0f);
        const bool on = getToggleState();
        ui::drawPlate (g, bounds, false, 9.0f);
        if (on)
        {
            g.setColour (ui::Colours::brass.withAlpha (0.14f));
            g.fillRoundedRectangle (bounds, 9.0f);
        }
        if (on || over || hasKeyboardFocus (false))
        {
            g.setColour (on ? ui::Colours::amber : ui::Colours::brass.withAlpha (down ? 1.0f : 0.7f));
            g.drawRoundedRectangle (bounds, 9.0f, on ? 1.8f : 1.2f);
        }
        auto area = bounds.reduced (12.0f, 8.0f);
        if (icon != ui::Icon::none)
        {
            ui::drawIcon (g, icon, area.removeFromLeft (26.0f).withSizeKeepingCentre (24.0f, 24.0f), on ? ui::Colours::amber : ui::Colours::brass, 1.8f);
            area.removeFromLeft (12.0f);
        }
        const auto font = ui::makeFont (15.5f, true);
        const bool hasText = description.isNotEmpty() && area.getHeight() > 34.0f;
        auto title = hasText ? area.removeFromTop (22.0f) : area;
        g.setColour (ui::Colours::text);
        g.setFont (font);
        g.drawFittedText (getButtonText(), title.toNearestInt(), juce::Justification::centredLeft, hasText ? 1 : 2, 0.75f);
        if (hasText)
        {
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (13.0f));
            g.drawFittedText (description, area.toNearestInt(), juce::Justification::topLeft, std::max (1, static_cast<int> (area.getHeight() / 15.0f)), area.getHeight() >= 30.0f ? 1.0f : 0.8f);
        }
    }
}
