#include "i18n/I18n.h"
#include "ui/Widgets.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Scaling.h"

namespace amt::ui
{
    IconTextButton::IconTextButton (const juce::String& buttonText, Icon newIcon)
        // Los textos fijos de los botones se escriben en español: aquí se traducen
        : juce::TextButton (juce::String::fromUTF8 (amt::i18n::tr (buttonText.toRawUTF8()))), icon (newIcon)
    {
        setTooltip (getButtonText());
    }

    void IconTextButton::setIcon (Icon newIcon)
    {
        if (icon == newIcon)
            return;                 // las páginas lo ponen en cada refresco: solo se redibuja si cambia
        icon = newIcon;
        repaint();
    }

    void IconTextButton::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
    {
        auto& lf = getLookAndFeel();
        lf.drawButtonBackground (g, *this, findColour (buttonColourId), isMouseOverButton, isButtonDown);

        const bool brassStyle = isPrimary (*this) || getToggleState();
        auto colour = brassStyle ? Colours::textOnBrass : Colours::text;
        if (! isEnabled())
            colour = colour.withMultipliedAlpha (brassStyle ? 0.7f : 0.5f);

        auto area = getLocalBounds().reduced (10, 4).toFloat();
        if (isButtonDown)
            area.translate (0.0f, 1.0f);

        const float iconSize = juce::jmin (22.0f, area.getHeight() * 0.62f);
        auto font = lf.getTextButtonFont (*this, getHeight());
        const auto label = getButtonText();

        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (font, label, 0.0f, 0.0f);
        float textWidth = glyphs.getBoundingBox (0, -1, true).getWidth();
        const float gap = icon != Icon::none ? 8.0f : 0.0f;
        const float iconWidth = icon != Icon::none ? iconSize : 0.0f;

        // Con la letra grande, el botón no pierde un texto que con la normal cabe: lo encoge lo justo
        if (const float space = area.getWidth() - iconWidth - gap; textWidth > space && scaling::textFactor() > 1.0f)
        {
            const float shrink = std::max (0.99f * space / textWidth, 1.0f / scaling::textFactor());
            font = font.withHeight (font.getHeight() * shrink);
            textWidth *= shrink;
        }

        // Sin texto, o si no cabe entero, se muestra solo el icono (el texto queda en el tooltip).
        if (label.isEmpty() || (icon != Icon::none && iconWidth + gap + textWidth > area.getWidth()))
        {
            drawIcon (g, icon, area.withSizeKeepingCentre (iconSize, iconSize), colour);
            return;
        }
        const float total = juce::jmin (area.getWidth(), iconWidth + gap + textWidth);

        auto content = area.withSizeKeepingCentre (total, area.getHeight());
        if (icon != Icon::none)
            drawIcon (g, icon, content.removeFromLeft (iconSize).withSizeKeepingCentre (iconSize, iconSize), colour);
        content.removeFromLeft (gap);

        g.setColour (colour);
        g.setFont (font);
        g.drawFittedText (label, content.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
    }
}
