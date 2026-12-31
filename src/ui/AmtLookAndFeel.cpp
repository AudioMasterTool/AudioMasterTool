#include "ui/AmtLookAndFeel.h"

#include "ui/Scaling.h"
#include "ui/Drawing.h"
#include "support/AppLog.h"

#include "AmtBinaryData.h"

namespace amt::ui
{
    namespace
    {
        /** Tipografías incluidas en el ejecutable (licencia SIL OFL 1.1, ver resources/fonts). */
        struct Typefaces
        {
            juce::Typeface::Ptr regular, semibold, bold, title, mono;

            static const Typefaces& get()
            {
                static const Typefaces instance;
                return instance;
            }

        private:
            Typefaces()
                : regular  (load (AmtBinary::ChakraPetchRegular_ttf,   AmtBinary::ChakraPetchRegular_ttfSize)),
                  semibold (load (AmtBinary::ChakraPetchSemiBold_ttf,  AmtBinary::ChakraPetchSemiBold_ttfSize)),
                  bold     (load (AmtBinary::ChakraPetchBold_ttf,      AmtBinary::ChakraPetchBold_ttfSize)),
                  title    (load (AmtBinary::CinzelDecorativeBold_ttf, AmtBinary::CinzelDecorativeBold_ttfSize)),
                  mono     (load (AmtBinary::ShareTechMonoRegular_ttf, AmtBinary::ShareTechMonoRegular_ttfSize))
            {
            }

            static juce::Typeface::Ptr load (const char* data, int size)
            {
                return juce::Typeface::createSystemTypefaceFor (data, static_cast<size_t> (size));
            }
        };

        juce::Font fontFrom (const juce::Typeface::Ptr& typeface, float height, int fallbackStyle)
        {
            if (typeface != nullptr)
                return juce::Font (juce::FontOptions (typeface).withHeight (height));
            return juce::Font (juce::FontOptions (height, fallbackStyle));
        }

        constexpr const char* primaryProperty = "amt.primary";
    }

    juce::Font makeFont (float height, bool bold)
    {
        return fixedFont (height * scaling::textFactor(), bold);
    }

    juce::Font fixedFont (float height, bool bold)
    {
        const auto& t = Typefaces::get();
        return fontFrom (bold ? t.semibold : t.regular, height, bold ? juce::Font::bold : juce::Font::plain);
    }

    juce::Font titleFont (float height)
    {
        return fontFrom (Typefaces::get().title, height * scaling::textFactor(), juce::Font::bold);
    }

    juce::Font displayFont (float height)
    {
        return fontFrom (Typefaces::get().mono, height * scaling::textFactor(), juce::Font::plain);
    }

    void setPrimary (juce::Button& button, bool primary)
    {
        if (isPrimary (button) == primary)
            return;         // se llama desde temporizadores: sin cambio no se redibuja
        button.getProperties().set (primaryProperty, primary);
        button.repaint();
    }

    bool isPrimary (const juce::Button& button)
    {
        return static_cast<bool> (button.getProperties().getWithDefault (primaryProperty, false));
    }

    void styleCaption (juce::Label& label, const juce::String& text)
    {
        label.setText (text, juce::dontSendNotification);
        label.setFont (makeFont (12.5f, true).withExtraKerningFactor (0.06f));
        label.setColour (juce::Label::textColourId, Colours::brass.withAlpha (0.85f));
        label.setJustificationType (juce::Justification::centredLeft);
        label.setMinimumHorizontalScale (0.8f);
    }

    juce::String toUpperSpanish (const juce::String& text)
    {
        // towupper depende de la configuración regional (en algunas no pasa á a Á): las letras del
        // español se convierten a mano
        juce::String out;
        out.preallocateBytes (text.getNumBytesAsUTF8() + 8);
        for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
        {
            auto c = *p;
            switch (c)
            {
                case 0xe1: c = 0xc1; break;   // á
                case 0xe9: c = 0xc9; break;   // é
                case 0xed: c = 0xcd; break;   // í
                case 0xf3: c = 0xd3; break;   // ó
                case 0xfa: c = 0xda; break;   // ú
                case 0xfc: c = 0xdc; break;   // ü
                case 0xf1: c = 0xd1; break;   // ñ
                case 0xe7: c = 0xc7; break;   // ç
                default:   c = c < 128 ? juce::CharacterFunctions::toUpperCase (c) : c; break;
            }
            out << juce::String::charToString (c);
        }
        return out;
    }

    void styleSectionHeader (juce::Label& label, const juce::String& text)
    {
        label.setText (toUpperSpanish (text), juce::dontSendNotification);
        label.setFont (makeFont (14.0f, true).withExtraKerningFactor (0.14f));
        label.setColour (juce::Label::textColourId, Colours::brassLight);
        label.setJustificationType (juce::Justification::bottomLeft);
        label.setMinimumHorizontalScale (0.7f);
    }

    // =========================================================================
    AmtLookAndFeel::AmtLookAndFeel()
    {
        using namespace Colours;

        setDefaultSansSerifTypeface (Typefaces::get().regular);

        setColourScheme ({ background,  // windowBackground
                           panel,       // widgetBackground
                           panel,       // menuBackground
                           outline,     // outline
                           text,        // defaultText
                           panelRaised, // defaultFill
                           textOnBrass, // highlightedText
                           brass,       // highlightedFill
                           text });     // menuText

        setColour (juce::ResizableWindow::backgroundColourId, background);
        setColour (juce::DocumentWindow::backgroundColourId, background);

        setColour (juce::TextButton::buttonColourId, panelRaised);
        setColour (juce::TextButton::buttonOnColourId, brass);
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::TextButton::textColourOnId, textOnBrass);

        setColour (juce::ComboBox::backgroundColourId, recess);
        setColour (juce::ComboBox::outlineColourId, outline);
        setColour (juce::ComboBox::arrowColourId, brass);
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::focusedOutlineColourId, brass);

        setColour (juce::PopupMenu::backgroundColourId, panel);
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, brass);
        setColour (juce::PopupMenu::highlightedTextColourId, textOnBrass);

        setColour (juce::Slider::thumbColourId, brassLight);
        setColour (juce::Slider::trackColourId, amber);
        setColour (juce::Slider::backgroundColourId, recess);
        setColour (juce::Slider::textBoxTextColourId, amber);
        setColour (juce::Slider::textBoxBackgroundColourId, recess);
        setColour (juce::Slider::textBoxOutlineColourId, outline);
        setColour (juce::Slider::textBoxHighlightColourId, brass.withAlpha (0.4f));

        setColour (juce::Label::textColourId, text);
        setColour (juce::Label::textWhenEditingColourId, text);
        setColour (juce::TextEditor::backgroundColourId, recess);
        setColour (juce::TextEditor::textColourId, text);
        setColour (juce::TextEditor::outlineColourId, outline);
        setColour (juce::TextEditor::focusedOutlineColourId, brass);
        setColour (juce::TextEditor::highlightColourId, brass.withAlpha (0.4f));
        setColour (juce::TextEditor::highlightedTextColourId, text);     // sobre el latón translúcido, el texto oscuro no se lee
        setColour (juce::CaretComponent::caretColourId, amber);

        setColour (juce::ToggleButton::textColourId, text);
        setColour (juce::ToggleButton::tickColourId, amber);
        setColour (juce::ToggleButton::tickDisabledColourId, textDim);

        setColour (juce::ScrollBar::thumbColourId, brassDark);
        setColour (juce::ListBox::backgroundColourId, recess);
        setColour (juce::ListBox::outlineColourId, outline);
        setColour (juce::TooltipWindow::backgroundColourId, panel);
        setColour (juce::TooltipWindow::textColourId, text);
        setColour (juce::TooltipWindow::outlineColourId, brassDark);

        setColour (juce::AlertWindow::backgroundColourId, panel);
        setColour (juce::AlertWindow::textColourId, text);
        setColour (juce::AlertWindow::outlineColourId, brassDark);

        setColour (juce::GroupComponent::outlineColourId, outline);
        setColour (juce::GroupComponent::textColourId, brass);
    }

    juce::AlertWindow* AmtLookAndFeel::createAlertWindow (const juce::String& title, const juce::String& message,
                                                          const juce::String& button1, const juce::String& button2,
                                                          const juce::String& button3, juce::MessageBoxIconType iconType,
                                                          int numButtons, juce::Component* associatedComponent)
    {
        if (iconType == juce::MessageBoxIconType::WarningIcon)
            support::AppLog::write ("Aviso: " + title + juce::String::fromUTF8 (" · ") + message);
        return LookAndFeel_V4::createAlertWindow (title, message, button1, button2, button3, iconType, numButtons, associatedComponent);
    }

    juce::Typeface::Ptr AmtLookAndFeel::getTypefaceForFont (const juce::Font& font)
    {
        if (font.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        {
            const auto& t = Typefaces::get();
            if (auto chosen = font.isBold() ? t.semibold : t.regular)
                return chosen;
        }
        return LookAndFeel_V4::getTypefaceForFont (font);
    }

    // -------------------------------------------------------------------------
    // Botones
    // -------------------------------------------------------------------------
    void AmtLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                               const juce::Colour&, bool isMouseOverButton, bool isButtonDown)
    {
        auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
        const float corner = juce::jmin (7.0f, bounds.getHeight() * 0.3f);
        const bool brassStyle = isPrimary (button) || button.getToggleState();
        const bool enabled = button.isEnabled();

        juce::Path shape;
        shape.addRoundedRectangle (bounds, corner);

        if (brassStyle)
        {
            if (enabled && (isMouseOverButton || button.getToggleState()))
                juce::DropShadow (Colours::amber.withAlpha (isMouseOverButton ? 0.45f : 0.25f), 12, {}).drawForPath (g, shape);

            g.setGradientFill (brassGradient (bounds, isButtonDown));
            g.fillPath (shape);

            if (isMouseOverButton && ! isButtonDown)
            {
                g.setColour (juce::Colours::white.withAlpha (0.10f));
                g.fillPath (shape);
            }

            g.setColour (Colours::brassDark.darker (0.5f));
            g.strokePath (shape, juce::PathStrokeType (1.0f));
            g.setColour (juce::Colours::white.withAlpha (0.35f));
            g.drawLine (bounds.getX() + corner, bounds.getY() + 1.2f, bounds.getRight() - corner, bounds.getY() + 1.2f, 1.0f);
        }
        else if (button.isColourSpecified (juce::TextButton::buttonColourId))
        {
            // Botón «encendido» con un color propio (puntos de memoria y bucles de la mesa de DJ, grabar...)
            const auto c = button.findColour (juce::TextButton::buttonColourId).withAlpha (1.0f);
            const auto top = isButtonDown ? c.darker (0.35f) : c.brighter (0.12f);
            const auto bottom = isButtonDown ? c.darker (0.15f) : c.darker (0.35f);
            if (enabled)
                juce::DropShadow (c.withAlpha (0.35f), 10, {}).drawForPath (g, shape);
            g.setGradientFill (juce::ColourGradient (top, bounds.getX(), bounds.getY(), bottom, bounds.getX(), bounds.getBottom(), false));
            g.fillPath (shape);
            g.setColour (isMouseOverButton && enabled ? Colours::brassLight : c.darker (0.6f));
            g.strokePath (shape, juce::PathStrokeType (1.0f));
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.drawLine (bounds.getX() + corner, bounds.getY() + 1.2f, bounds.getRight() - corner, bounds.getY() + 1.2f, 1.0f);
        }
        else
        {
            const auto top    = isButtonDown ? juce::Colour (0xff1d1813) : juce::Colour (0xff3a3027);
            const auto bottom = isButtonDown ? juce::Colour (0xff2a221b) : juce::Colour (0xff221c16);
            g.setGradientFill (juce::ColourGradient (top, bounds.getX(), bounds.getY(), bottom, bounds.getX(), bounds.getBottom(), false));
            g.fillPath (shape);

            g.setColour (isMouseOverButton && enabled ? Colours::brass : Colours::brassDark.withAlpha (0.8f));
            g.strokePath (shape, juce::PathStrokeType (isMouseOverButton && enabled ? 1.3f : 1.0f));

            if (! isButtonDown)
            {
                g.setColour (Colours::brassLight.withAlpha (0.12f));
                g.drawLine (bounds.getX() + corner, bounds.getY() + 1.2f, bounds.getRight() - corner, bounds.getY() + 1.2f, 1.0f);
            }
        }

        if (! enabled)
        {
            g.setColour (Colours::background.withAlpha (0.55f));
            g.fillPath (shape);
        }
    }

    void AmtLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button, bool, bool isButtonDown)
    {
        const bool brassStyle = isPrimary (button) || button.getToggleState();
        // Un botón con su propio color de letra manda (los acordes de Composición)
        const bool ownText = ! brassStyle && button.isColourSpecified (juce::TextButton::textColourOffId);
        auto colour = ownText ? button.findColour (juce::TextButton::textColourOffId)
                    : brassStyle || button.isColourSpecified (juce::TextButton::buttonColourId) ? Colours::textOnBrass : Colours::text;
        if (! button.isEnabled())
            colour = colour.withMultipliedAlpha (brassStyle ? 0.7f : 0.5f);

        auto area = button.getLocalBounds().reduced (8, 2);
        auto font = getTextButtonFont (button, button.getHeight());
        // Con la letra grande no se recorta un texto que con la normal cabe
        if (scaling::textFactor() > 1.0f && 0.75f * juce::GlyphArrangement::getStringWidth (font, button.getButtonText()) > static_cast<float> (area.getWidth()))
            font = font.withHeight (font.getHeight() / scaling::textFactor());
        g.setFont (font);
        g.setColour (colour);

        if (isButtonDown)
            area.translate (0, 1);
        g.drawFittedText (button.getButtonText(), area, juce::Justification::centred, 1, 0.75f);
    }

    juce::Font AmtLookAndFeel::getTextButtonFont (juce::TextButton& button, int buttonHeight)
    {
        return makeFont (juce::jlimit (13.0f, 19.0f, static_cast<float> (buttonHeight) * 0.42f), isPrimary (button));
    }

    void AmtLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button, bool isMouseOverButton, bool)
    {
        const float size = juce::jmin (20.0f, static_cast<float> (button.getHeight()) - 6.0f);
        const auto box = juce::Rectangle<float> (4.0f, (static_cast<float> (button.getHeight()) - size) * 0.5f, size, size);

        drawRecess (g, box, 4.0f);
        if (isMouseOverButton)
        {
            g.setColour (Colours::brass);
            g.drawRoundedRectangle (box, 4.0f, 1.0f);
        }

        if (button.getToggleState())
        {
            juce::Path tick;
            tick.startNewSubPath (box.getX() + size * 0.22f, box.getCentreY());
            tick.lineTo (box.getX() + size * 0.42f, box.getBottom() - size * 0.25f);
            tick.lineTo (box.getRight() - size * 0.2f, box.getY() + size * 0.25f);
            juce::DropShadow (Colours::amber.withAlpha (0.6f), 6, {}).drawForPath (g, tick);
            g.setColour (Colours::amber);
            g.strokePath (tick, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        g.setColour (button.isEnabled() ? Colours::text : Colours::textDim);
        g.setFont (makeFont (15.0f));
        g.drawFittedText (button.getButtonText(),
                          button.getLocalBounds().withTrimmedLeft (juce::roundToInt (size) + 12),
                          juce::Justification::centredLeft, 2);
    }

    // -------------------------------------------------------------------------
    // Listas desplegables
    // -------------------------------------------------------------------------
    void AmtLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool isButtonDown,
                                       int, int, int, int, juce::ComboBox& box)
    {
        const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height)).reduced (0.5f);
        drawRecess (g, bounds, 6.0f);

        if (box.isEnabled() && (box.isMouseOver (true) || isButtonDown || box.hasKeyboardFocus (true)))
        {
            g.setColour (Colours::brass.withAlpha (0.9f));
            g.drawRoundedRectangle (bounds, 6.0f, 1.2f);
        }

        // Flecha
        const float arrowSize = juce::jmin (10.0f, static_cast<float> (height) * 0.3f);
        const auto arrowCentre = juce::Point<float> (static_cast<float> (width) - 16.0f, static_cast<float> (height) * 0.5f);
        juce::Path arrow;
        arrow.startNewSubPath (arrowCentre.x - arrowSize * 0.5f, arrowCentre.y - arrowSize * 0.22f);
        arrow.lineTo (arrowCentre.x, arrowCentre.y + arrowSize * 0.28f);
        arrow.lineTo (arrowCentre.x + arrowSize * 0.5f, arrowCentre.y - arrowSize * 0.22f);
        g.setColour (box.isEnabled() ? Colours::brass : Colours::textDim.withAlpha (0.5f));
        g.strokePath (arrow, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    juce::Font AmtLookAndFeel::getComboBoxFont (juce::ComboBox&)
    {
        return makeFont (15.0f);
    }

    void AmtLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
    {
        label.setBounds (8, 1, box.getWidth() - 34, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
        label.setColour (juce::Label::textColourId, box.isEnabled() ? Colours::text : Colours::textDim);
    }

    void AmtLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
    {
        const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height));
        g.setGradientFill (juce::ColourGradient (Colours::panelRaised, 0.0f, 0.0f, Colours::panel, 0.0f, bounds.getBottom(), false));
        g.fillRect (bounds);
        g.setColour (Colours::brassDark);
        g.drawRect (bounds, 1.0f);
    }

    void AmtLookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                                            bool isSeparator, bool isActive, bool isHighlighted, bool isTicked,
                                            bool hasSubMenu, const juce::String& text, const juce::String& shortcutKeyText,
                                            const juce::Drawable* icon, const juce::Colour* textColour)
    {
        if (isSeparator)
        {
            g.setColour (Colours::brassDark.withAlpha (0.6f));
            g.fillRect (area.reduced (10, 0).withHeight (1).withY (area.getCentreY()));
            return;
        }

        auto r = area.reduced (3, 1);

        if (isHighlighted && isActive)
        {
            g.setGradientFill (brassGradient (r.toFloat()));
            g.fillRoundedRectangle (r.toFloat(), 4.0f);
        }

        auto colour = isHighlighted && isActive ? Colours::textOnBrass
                    : textColour != nullptr     ? *textColour
                                                : Colours::text;
        if (! isActive)
            colour = colour.withAlpha (0.4f);

        auto content = r.reduced (8, 0);
        auto tickArea = content.removeFromLeft (16).toFloat();
        if (isTicked)
        {
            const auto dot = juce::Rectangle<float> (7.0f, 7.0f).withCentre (tickArea.getCentre());
            g.setColour (isHighlighted ? Colours::textOnBrass : Colours::amber);
            g.fillEllipse (dot);
        }
        else if (icon != nullptr)
        {
            icon->drawWithin (g, tickArea.reduced (1.0f), juce::RectanglePlacement::centred, 1.0f);
        }
        content.removeFromLeft (4);

        g.setColour (colour);
        g.setFont (getPopupMenuFont());
        g.drawFittedText (text, content, juce::Justification::centredLeft, 1);

        if (shortcutKeyText.isNotEmpty())
        {
            g.setFont (makeFont (13.0f));
            g.drawText (shortcutKeyText, content, juce::Justification::centredRight);
        }

        if (hasSubMenu)
        {
            juce::Path arrow;
            const float x = static_cast<float> (content.getRight()) - 6.0f;
            const float y = static_cast<float> (content.getCentreY());
            arrow.startNewSubPath (x - 3.0f, y - 4.0f);
            arrow.lineTo (x + 1.0f, y);
            arrow.lineTo (x - 3.0f, y + 4.0f);
            g.strokePath (arrow, juce::PathStrokeType (1.5f));
        }
    }

    juce::Font AmtLookAndFeel::getPopupMenuFont()
    {
        return makeFont (15.0f);
    }

    // -------------------------------------------------------------------------
    // Deslizadores
    // -------------------------------------------------------------------------
    int AmtLookAndFeel::getSliderThumbRadius (juce::Slider& slider)
    {
        return slider.isHorizontal() || slider.isVertical() ? 10 : LookAndFeel_V4::getSliderThumbRadius (slider);
    }

    void AmtLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                                           float sliderPos, float minSliderPos, float maxSliderPos,
                                           juce::Slider::SliderStyle style, juce::Slider& slider)
    {
        if (style != juce::Slider::LinearHorizontal && style != juce::Slider::LinearVertical)
        {
            LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, sliderPos, minSliderPos, maxSliderPos, style, slider);
            return;
        }

        const bool horizontal = slider.isHorizontal();
        const float trackThickness = 7.0f;
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat();

        const auto track = horizontal
            ? juce::Rectangle<float> (bounds.getX(), bounds.getCentreY() - trackThickness * 0.5f, bounds.getWidth(), trackThickness)
            : juce::Rectangle<float> (bounds.getCentreX() - trackThickness * 0.5f, bounds.getY(), trackThickness, bounds.getHeight());

        drawRecess (g, track, trackThickness * 0.5f);

        // Relleno luminoso hasta la posición actual.
        const auto filled = horizontal ? track.withRight (sliderPos) : track.withTop (sliderPos);
        if (! filled.isEmpty())
        {
            juce::Path fill;
            fill.addRoundedRectangle (filled.reduced (1.0f), trackThickness * 0.4f);
            const auto colour = slider.isEnabled() ? Colours::amber : Colours::textDim;
            if (slider.isEnabled())
                juce::DropShadow (colour.withAlpha (0.5f), 8, {}).drawForPath (g, fill);
            g.setGradientFill (juce::ColourGradient (Colours::amberDeep.withMultipliedAlpha (slider.isEnabled() ? 1.0f : 0.4f),
                                                     filled.getX(), filled.getY(),
                                                     colour, filled.getRight(), filled.getY(), false));
            g.fillPath (fill);
        }

        // Pomo de latón.
        const float radius = static_cast<float> (getSliderThumbRadius (slider));
        const auto centre = horizontal ? juce::Point<float> (sliderPos, bounds.getCentreY())
                                       : juce::Point<float> (bounds.getCentreX(), sliderPos);
        const auto knob = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre);

        juce::Path knobPath;
        knobPath.addEllipse (knob);
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 6, { 0, 2 }).drawForPath (g, knobPath);

        juce::ColourGradient grad (Colours::brassLight, knob.getX() + radius * 0.6f, knob.getY() + radius * 0.4f,
                                   Colours::brassDark, knob.getRight(), knob.getBottom(), true);
        g.setGradientFill (grad);
        g.fillEllipse (knob);
        g.setColour (Colours::brassDark.darker (0.6f));
        g.drawEllipse (knob, 1.0f);

        // Marca central (estriado)
        g.setColour (Colours::textOnBrass.withAlpha (0.7f));
        if (horizontal)
            g.drawLine (centre.x, knob.getY() + radius * 0.5f, centre.x, knob.getBottom() - radius * 0.5f, 1.6f);
        else
            g.drawLine (knob.getX() + radius * 0.5f, centre.y, knob.getRight() - radius * 0.5f, centre.y, 1.6f);

        if (slider.isMouseOverOrDragging() && slider.isEnabled())
        {
            g.setColour (Colours::amber.withAlpha (0.5f));
            g.drawEllipse (knob.expanded (2.5f), 1.2f);
        }
    }

    void AmtLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                           float startAngle, float endAngle, juce::Slider& slider)
    {
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
        const auto centre = bounds.getCentre();
        const float radius = size * 0.5f;
        const float angle = startAngle + pos * (endAngle - startAngle);
        const bool enabled = slider.isEnabled();

        // Escala luminosa alrededor del pomo
        const float arcRadius = radius - 2.0f;
        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
        g.setColour (Colours::recess);
        g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        if (pos > 0.0f)
        {
            juce::Path value;
            value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, angle, true);
            const auto colour = enabled ? Colours::amber : Colours::textDim;
            if (enabled)
                juce::DropShadow (colour.withAlpha (0.45f), 6, {}).drawForPath (g, value);
            g.setColour (colour);
            g.strokePath (value, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Pomo de latón moleteado
        const float knobRadius = radius * 0.72f;
        const auto knob = juce::Rectangle<float> (knobRadius * 2.0f, knobRadius * 2.0f).withCentre (centre);
        juce::Path knobPath;
        knobPath.addEllipse (knob);
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 7, { 0, 2 }).drawForPath (g, knobPath);

        g.setGradientFill (juce::ColourGradient (enabled ? Colours::brassLight : Colours::textDim,
                                                 knob.getX() + knobRadius * 0.5f, knob.getY() + knobRadius * 0.3f,
                                                 Colours::brassDark, knob.getRight(), knob.getBottom(), true));
        g.fillEllipse (knob);

        g.setColour (Colours::brassDark.darker (0.5f).withAlpha (0.55f));
        for (int i = 0; i < 24; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * static_cast<float> (i) / 24.0f;
            const auto p1 = centre.getPointOnCircumference (knobRadius - 2.5f, a);
            const auto p2 = centre.getPointOnCircumference (knobRadius - 0.5f, a);
            g.drawLine (p1.x, p1.y, p2.x, p2.y, 1.0f);
        }
        g.setColour (Colours::brassDark.darker (0.6f));
        g.drawEllipse (knob, 1.0f);

        // Indicador
        const auto tipInner = centre.getPointOnCircumference (knobRadius * 0.25f, angle);
        const auto tipOuter = centre.getPointOnCircumference (knobRadius * 0.85f, angle);
        g.setColour (Colours::textOnBrass);
        g.drawLine (tipInner.x, tipInner.y, tipOuter.x, tipOuter.y, 2.2f);

        if (slider.isMouseOverOrDragging() && enabled)
        {
            g.setColour (Colours::amber.withAlpha (0.5f));
            g.drawEllipse (knob.expanded (2.0f), 1.2f);
        }
    }

    juce::Label* AmtLookAndFeel::createSliderTextBox (juce::Slider& slider)
    {
        auto* label = LookAndFeel_V4::createSliderTextBox (slider);
        label->setFont (displayFont (17.0f));
        label->setColour (juce::Label::textColourId, Colours::amber);
        label->setColour (juce::Label::backgroundColourId, Colours::recess);
        label->setColour (juce::Label::outlineColourId, Colours::outline);
        label->setColour (juce::TextEditor::textColourId, Colours::amber);
        label->setColour (juce::TextEditor::backgroundColourId, Colours::recess);
        label->setColour (juce::TextEditor::highlightColourId, Colours::brass.withAlpha (0.4f));
        return label;
    }

    // -------------------------------------------------------------------------
    // Otros
    // -------------------------------------------------------------------------
    juce::Font AmtLookAndFeel::getLabelFont (juce::Label& label)
    {
        return label.getFont();
    }

    void AmtLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height,
                                        bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                                        bool isMouseOver, bool isMouseDown)
    {
        juce::Rectangle<float> thumb;
        if (isScrollbarVertical)
            thumb = juce::Rectangle<int> (x, thumbStartPosition, width, thumbSize).toFloat().reduced (2.5f, 1.0f);
        else
            thumb = juce::Rectangle<int> (thumbStartPosition, y, thumbSize, height).toFloat().reduced (1.0f, 2.5f);

        if (thumb.isEmpty())
            return;

        g.setColour (isMouseDown ? Colours::brassLight : isMouseOver ? Colours::brass : Colours::brassDark);
        g.fillRoundedRectangle (thumb, juce::jmin (thumb.getWidth(), thumb.getHeight()) * 0.5f);
    }

    void AmtLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
    {
        const auto bounds = juce::Rectangle<float> (0.0f, 0.0f, static_cast<float> (width), static_cast<float> (height));
        g.setColour (Colours::panel);
        g.fillRoundedRectangle (bounds, 5.0f);
        g.setColour (Colours::brassDark);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 5.0f, 1.0f);

        juce::AttributedString s;
        s.setJustification (juce::Justification::centredLeft);
        s.append (text, makeFont (14.0f), Colours::text);
        juce::TextLayout layout;
        layout.createLayoutWithBalancedLineLengths (s, static_cast<float> (width) - 20.0f);
        layout.draw (g, bounds.reduced (10.0f, 6.0f));
    }

    juce::Rectangle<int> AmtLookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                           juce::Rectangle<int> parentArea)
    {
        juce::AttributedString s;
        s.append (tipText, makeFont (14.0f), Colours::text);
        juce::TextLayout layout;
        layout.createLayoutWithBalancedLineLengths (s, 380.0f);

        const int w = juce::roundToInt (layout.getWidth()) + 22;
        const int h = juce::roundToInt (layout.getHeight()) + 14;

        return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                     screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6,
                                     w, h)
            .constrainedWithin (parentArea);
    }

    void AmtLookAndFeel::drawAlertBox (juce::Graphics& g, juce::AlertWindow& alert, const juce::Rectangle<int>& textArea,
                                       juce::TextLayout& textLayout)
    {
        const auto bounds = alert.getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (Colours::panelRaised, 0.0f, 0.0f, Colours::panel, 0.0f, bounds.getBottom(), false));
        g.fillRect (bounds);
        g.setColour (Colours::brass);
        g.drawRect (bounds, 1.5f);

        const float inset = 9.0f;
        drawRivet (g, { inset, inset }, 2.6f);
        drawRivet (g, { bounds.getRight() - inset, inset }, 2.6f);
        drawRivet (g, { inset, bounds.getBottom() - inset }, 2.6f);
        drawRivet (g, { bounds.getRight() - inset, bounds.getBottom() - inset }, 2.6f);

        textLayout.draw (g, textArea.toFloat().withTrimmedLeft (4.0f));
    }

    juce::Font AmtLookAndFeel::getAlertWindowTitleFont()   { return makeFont (18.0f, true); }
    juce::Font AmtLookAndFeel::getAlertWindowMessageFont() { return makeFont (15.0f); }
    juce::Font AmtLookAndFeel::getAlertWindowFont()        { return makeFont (14.0f); }
}
