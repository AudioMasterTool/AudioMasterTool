#include "ui/Help.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::ui
{
    namespace
    {
        const juce::Identifier helpProperty ("amtHelp");
        constexpr int maxWidth = 380;
        constexpr int padding = 12;
    }

    void setHelp (juce::Component& component, const juce::String& text)
    {
        component.getProperties().set (helpProperty, text);
    }

    juce::String getHelp (const juce::Component& component)
    {
        return component.getProperties()[helpProperty].toString();
    }

    juce::String helpFor (juce::Component* component)
    {
        for (auto* c = component; c != nullptr; c = c->getParentComponent())
        {
            if (const auto own = getHelp (*c); own.isNotEmpty())
                return own;
            if (auto* client = dynamic_cast<juce::TooltipClient*> (c))
                if (const auto tip = client->getTooltip(); tip.isNotEmpty())
                    return tip;
        }
        return {};
    }

    // =====================================================================================
    HelpBubble::HelpBubble()
    {
        setOpaque (false);
        setInterceptsMouseClicks (false, false);
        setAlwaysOnTop (true);
        setWantsKeyboardFocus (false);
        startTimerHz (15);
    }

    HelpBubble::~HelpBubble()
    {
        stopTimer();
        if (isOnDesktop())
            removeFromDesktop();
    }

    void HelpBubble::setSticky (bool shouldStick)
    {
        if (sticky == shouldStick)
            return;
        sticky = shouldStick;
        if (! sticky)
            hideBubble();
        if (onStickyChanged)
            onStickyChanged (sticky);
    }

    void HelpBubble::hideBubble()
    {
        lastTarget = nullptr;
        text.clear();
        setVisible (false);
    }

    juce::TextLayout HelpBubble::makeLayout (float width) const
    {
        juce::AttributedString s;
        s.setWordWrap (juce::AttributedString::byWord);
        s.setLineSpacing (2.0f);
        const auto newline = text.indexOfChar ('\n');
        if (newline > 0)
        {
            s.append (text.substring (0, newline) + "\n", makeFont (14.5f, true), Colours::brassLight);
            s.append (text.substring (newline + 1), makeFont (13.5f), Colours::text);
        }
        else
        {
            s.append (text, makeFont (13.5f), Colours::text);
        }
        if (sticky)
            s.append (juce::String::fromUTF8 (amt::i18n::tr ("\n\nAyuda fija: F1 o Esc para quitarla")), makeFont (11.5f), Colours::textDim);
        juce::TextLayout layout;
        layout.createLayout (s, width);
        return layout;
    }

    juce::String HelpBubble::showFor (juce::Component* target, juce::Point<int> screenPosition)
    {
        const auto newText = helpFor (target);
        if (newText.isEmpty())
        {
            hideBubble();
            return {};
        }
        if (newText != text || target != lastTarget.getComponent())
        {
            text = newText;
            lastTarget = target;
            const auto layout = makeLayout (static_cast<float> (maxWidth - 2 * padding));
            float widest = 0.0f;
            for (int i = 0; i < layout.getNumLines(); ++i)
                widest = std::max (widest, layout.getLine (i).getLineBoundsX().getEnd());
            setSize (static_cast<int> (std::ceil (widest)) + 2 * padding + 2,
                     static_cast<int> (std::ceil (layout.getHeight())) + 2 * padding);
            repaint();
        }

        // Junto al ratón, sin salirse de la pantalla
        auto& desktop = juce::Desktop::getInstance();
        const auto* display = desktop.getDisplays().getDisplayForPoint (screenPosition.toFloat());
        const auto area = display != nullptr ? display->userBounds.getSmallestIntegerContainer() : juce::Rectangle<int> (0, 0, 1920, 1080);
        auto bounds = getLocalBounds().withPosition (screenPosition + juce::Point<int> (18, 22));
        if (bounds.getRight() > area.getRight())
            bounds.setX (screenPosition.x - bounds.getWidth() - 12);
        if (bounds.getBottom() > area.getBottom())
            bounds.setY (screenPosition.y - bounds.getHeight() - 12);
        bounds = bounds.constrainedWithin (area);

        if (! isOnDesktop())
            addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses
                          | juce::ComponentPeer::windowIgnoresMouseClicks);
        setBounds (bounds);
        if (! isVisible())
            setVisible (true);
        toFront (false);
        return text;
    }

    void HelpBubble::timerCallback()
    {
        const bool foreground = juce::Process::isForegroundProcess();

        // F1 activa / desactiva la ayuda fija; Esc la quita
        const bool f1 = foreground && juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::F1Key);
        if (f1 && ! f1WasDown)
            setSticky (! sticky);
        f1WasDown = f1;
        const bool esc = foreground && juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::escapeKey);
        if (esc && ! escWasDown && sticky)
            setSticky (false);
        escWasDown = esc;

        const bool alt = foreground && juce::ModifierKeys::getCurrentModifiersRealtime().isAltDown();
        if (! foreground || ! (sticky || alt))
        {
            if (isVisible())
                hideBubble();
            return;
        }

        auto source = juce::Desktop::getInstance().getMainMouseSource();
        auto* under = source.getComponentUnderMouse();
        if (under == this)
            return;
        // Mientras se arrastra o se pulsa algo no molesta
        if (source.isDragging())
        {
            hideBubble();
            return;
        }
        showFor (under, source.getScreenPosition().roundToInt());
    }

    void HelpBubble::paint (juce::Graphics& g)
    {
        const auto bounds = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour (Colours::panel.withAlpha (0.97f));
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (Colours::brass);
        g.drawRoundedRectangle (bounds, 8.0f, 1.3f);
        makeLayout (static_cast<float> (getWidth() - 2 * padding)).draw (g, getLocalBounds().reduced (padding).toFloat());
    }
}
