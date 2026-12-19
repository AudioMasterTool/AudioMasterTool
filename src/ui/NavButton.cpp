#include "ui/NavButton.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::ui
{
    NavButton::NavButton (const juce::String& label, Icon newIcon)
        : juce::Button (label), icon (newIcon)
    {
        setClickingTogglesState (false);
        setWantsKeyboardFocus (false);
        setTooltip (label);
    }

    void NavButton::setCollapsed (bool shouldBeCollapsed)
    {
        collapsed = shouldBeCollapsed;
        repaint();
    }

    void NavButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
    {
        const auto bounds = getLocalBounds().toFloat().reduced (6.0f, 2.0f);
        const bool active = getToggleState();

        if (active)
        {
            g.setGradientFill (juce::ColourGradient (Colours::brass.withAlpha (0.22f), bounds.getX(), bounds.getY(),
                                                     Colours::brass.withAlpha (0.02f), bounds.getRight(), bounds.getY(), false));
            g.fillRoundedRectangle (bounds, 7.0f);
            g.setColour (Colours::brass.withAlpha (0.45f));
            g.drawRoundedRectangle (bounds, 7.0f, 1.0f);

            // Barra luminosa a la izquierda.
            const auto bar = juce::Rectangle<float> (3.0f, bounds.getHeight() * 0.55f)
                                 .withCentre ({ bounds.getX() + 1.5f, bounds.getCentreY() });
            juce::Path barPath;
            barPath.addRoundedRectangle (bar, 1.5f);
            juce::DropShadow (Colours::amber.withAlpha (0.8f), 8, {}).drawForPath (g, barPath);
            g.setColour (Colours::amber);
            g.fillPath (barPath);
        }
        else if (isMouseOverButton)
        {
            g.setColour (Colours::panelRaised.withAlpha (isButtonDown ? 0.9f : 0.6f));
            g.fillRoundedRectangle (bounds, 7.0f);
        }

        const float iconSize = juce::jlimit (14.0f, 22.0f, bounds.getHeight());
        auto content = bounds.reduced (collapsed ? 0.0f : 14.0f, 0.0f);
        const auto iconArea = collapsed ? bounds.withSizeKeepingCentre (iconSize, iconSize)
                                        : content.removeFromLeft (iconSize).withSizeKeepingCentre (iconSize, iconSize);

        const auto iconColour = active ? Colours::amber : isMouseOverButton ? Colours::brassLight : Colours::brass;
        if (active)
        {
            auto path = iconPath (icon);
            const float scale = iconSize / 24.0f;
            path.applyTransform (juce::AffineTransform::scale (scale).translated (iconArea.getX(), iconArea.getY()));
            juce::DropShadow (Colours::amber.withAlpha (0.6f), 7, {}).drawForPath (g, path);
        }
        drawIcon (g, icon, iconArea, iconColour, 1.8f);

        if (! collapsed)
        {
            content.removeFromLeft (12.0f);
            g.setColour (active ? Colours::text : Colours::text.withAlpha (isMouseOverButton ? 0.95f : 0.75f));
            g.setFont (makeFont (juce::jlimit (12.5f, 15.5f, bounds.getHeight() * 0.62f), active));
            g.drawFittedText (getButtonText(), content.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        }
    }
}
