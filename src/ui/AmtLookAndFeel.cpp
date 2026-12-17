#include "ui/AmtLookAndFeel.h"

namespace amt::ui
{
    juce::Font makeFont (float height, bool bold)
    {
        return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
    }

    AmtLookAndFeel::AmtLookAndFeel()
    {
        using namespace Colours;

        setColourScheme ({ background,  // windowBackground
                           panel,       // widgetBackground
                           panel,       // menuBackground
                           outline,     // outline
                           text,        // defaultText
                           panelRaised, // defaultFill
                           juce::Colours::black, // highlightedText
                           accent,      // highlightedFill
                           text });     // menuText

        setColour (juce::ResizableWindow::backgroundColourId, background);
        setColour (juce::DocumentWindow::backgroundColourId, background);

        setColour (juce::TextButton::buttonColourId, panelRaised);
        setColour (juce::TextButton::buttonOnColourId, accent);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, juce::Colours::black);

        setColour (juce::ComboBox::backgroundColourId, panelRaised);
        setColour (juce::ComboBox::outlineColourId, outline);
        setColour (juce::ComboBox::arrowColourId, textDim);
        setColour (juce::ComboBox::textColourId, text);

        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, accent);
        setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::black);

        setColour (juce::Slider::thumbColourId, accentStrong);
        setColour (juce::Slider::trackColourId, accent);
        setColour (juce::Slider::backgroundColourId, panelRaised);
        setColour (juce::Slider::textBoxTextColourId, text);
        setColour (juce::Slider::textBoxBackgroundColourId, panelRaised);
        setColour (juce::Slider::textBoxOutlineColourId, outline);

        setColour (juce::Label::textColourId, text);
        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, accentStrong);
        setColour (juce::ScrollBar::thumbColourId, outline);
        setColour (juce::ListBox::backgroundColourId, panel);
    }

    void AmtLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                               const juce::Colour& backgroundColour,
                                               bool isMouseOverButton, bool isButtonDown)
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        const float corner = 6.0f;

        auto colour = button.getToggleState() ? button.findColour (juce::TextButton::buttonOnColourId)
                                              : backgroundColour;
        if (! button.isEnabled())
            colour = colour.withMultipliedAlpha (0.4f);
        else if (isButtonDown)
            colour = colour.brighter (0.25f);
        else if (isMouseOverButton)
            colour = colour.brighter (0.12f);

        g.setColour (colour);
        g.fillRoundedRectangle (bounds, corner);

        if (! button.getToggleState())
        {
            g.setColour (Colours::outline);
            g.drawRoundedRectangle (bounds, corner, 1.0f);
        }
    }

    juce::Font AmtLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
    {
        return makeFont (juce::jlimit (13.0f, 18.0f, static_cast<float> (buttonHeight) * 0.42f));
    }

    juce::Font AmtLookAndFeel::getLabelFont (juce::Label& label)
    {
        return label.getFont();
    }

    juce::Font AmtLookAndFeel::getComboBoxFont (juce::ComboBox&)
    {
        return makeFont (15.0f);
    }

    juce::Font AmtLookAndFeel::getPopupMenuFont()
    {
        return makeFont (15.0f);
    }
}
