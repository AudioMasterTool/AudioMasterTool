#include "modules/home/HomeComponent.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Scaling.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    namespace
    {
        constexpr int heroHeight = 150;
        /** Con la letra más grande, la descripción necesita más sitio. */
        int cardHeightNow() { return juce::roundToInt (168.0f * std::max (1.0f, 1.0f + 1.5f * (ui::scaling::textFactor() - 1.0f))); }
        constexpr int cardMinWidth = 280;
        constexpr int gap = 20;
    }

    HomeComponent::Card::Card (const Entry& e)
        : juce::Button (e.title), entry (e)
    {
        setTooltip (e.description);
        setWantsKeyboardFocus (false);
    }

    void HomeComponent::Card::paintButton (juce::Graphics& g, bool isMouseOverButton, bool isButtonDown)
    {
        auto bounds = getLocalBounds().toFloat().reduced (6.0f);
        if (isMouseOverButton && ! isButtonDown)
            bounds.translate (0.0f, -2.0f);

        if (isMouseOverButton)
        {
            juce::Path glow;
            glow.addRoundedRectangle (bounds, 12.0f);
            juce::DropShadow (ui::Colours::amber.withAlpha (0.28f), 18, {}).drawForPath (g, glow);
        }

        ui::drawPlate (g, bounds, true, 12.0f);

        if (isMouseOverButton)
        {
            g.setColour (ui::Colours::brass);
            g.drawRoundedRectangle (bounds, 12.0f, 1.4f);
        }

        auto content = bounds.reduced (22.0f, 20.0f);

        // Medallón con el icono.
        const float medal = 64.0f;
        auto medalArea = content.removeFromLeft (medal).removeFromTop (medal);
        ui::drawBrassRing (g, medalArea, 4.0f);
        g.setColour (ui::Colours::recess);
        g.fillEllipse (medalArea.reduced (4.0f));

        const auto iconArea = medalArea.withSizeKeepingCentre (32.0f, 32.0f);
        {
            auto path = ui::iconPath (entry.icon);
            path.applyTransform (juce::AffineTransform::scale (32.0f / 24.0f).translated (iconArea.getX(), iconArea.getY()));
            juce::DropShadow (ui::Colours::amber.withAlpha (isMouseOverButton ? 0.85f : 0.55f), 10, {}).drawForPath (g, path);
        }
        ui::drawIcon (g, entry.icon, iconArea, ui::Colours::amber, 1.8f);

        content.removeFromLeft (18.0f);

        g.setColour (ui::Colours::text);
        g.setFont (ui::makeFont (21.0f, true));
        g.drawFittedText (entry.title, content.removeFromTop (30.0f).toNearestInt(), juce::Justification::centredLeft, 1);

        auto footer = content.removeFromBottom (22.0f);
        // Descripción: la letra más grande que quepa entera (en tarjetas estrechas, más pequeña en vez de cortarla)
        const auto descArea = content.reduced (0.0f, 4.0f);
        for (float size : { 14.5f, 13.5f, 12.5f, 11.5f })
        {
            juce::AttributedString desc;
            desc.append (entry.description, ui::makeFont (size), ui::Colours::textDim);
            desc.setJustification (juce::Justification::topLeft);
            juce::TextLayout layout;
            layout.createLayout (desc, descArea.getWidth());
            if (layout.getHeight() <= descArea.getHeight() || size < 12.0f)
            {
                layout.draw (g, descArea);
                break;
            }
        }

        g.setColour (isMouseOverButton ? ui::Colours::amber : ui::Colours::brass);
        g.setFont (ui::makeFont (13.0f, true).withExtraKerningFactor (0.12f));
        g.drawText (ui::utf8 ("ABRIR  ›"), footer, juce::Justification::centredRight);
    }

    // =========================================================================
    HomeComponent::HomeComponent()
    {
        startButton.setButtonText (ui::utf8 ("Canciones y plantillas"));
        startButton.setIcon (ui::Icon::studio);
        startButton.setTooltip (ui::utf8 ("La pantalla de arranque: canción nueva y recientes"));
        startButton.onClick = [this] { if (onStartScreen) onStartScreen(); };
        ui::setPrimary (startButton);
        chooseButton.setButtonText (ui::utf8 ("Elegir herramientas..."));
        chooseButton.setIcon (ui::Icon::sliders);
        chooseButton.setTooltip (ui::utf8 ("Qué herramientas se ven en el programa"));
        chooseButton.onClick = [this] { if (onChooseTools) onChooseTools(); };
        for (auto* b : { &startButton, &chooseButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }
        viewport.setViewedComponent (&cardHolder, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
    }

    void HomeComponent::setEntries (std::vector<Entry> entries)
    {
        cards.clear();
        titles.clear();
        juce::String group;
        for (const auto& e : entries)
        {
            if (titles.empty() || e.group != group)
            {
                group = e.group;
                auto title = std::make_unique<juce::Label>();
                ui::styleSectionHeader (*title, group);
                cardHolder.addAndMakeVisible (*title);
                titles.push_back (std::move (title));
            }
            auto card = std::make_unique<Card> (e);
            card->onClick = [this, id = e.id]
            {
                if (onOpen)
                    onOpen (id);
            };
            cardHolder.addAndMakeVisible (*card);
            cards.push_back (std::move (card));
        }
        resized();
    }

    juce::Rectangle<int> HomeComponent::heroArea() const
    {
        return getLocalBounds().reduced (36, 0).removeFromTop (heroHeight).withTrimmedTop (28);
    }

    void HomeComponent::paint (juce::Graphics& g)
    {
        const auto bounds = getLocalBounds().toFloat();

        // Engranajes decorativos, muy tenues.
        g.setColour (ui::Colours::brass.withAlpha (0.045f));
        g.fillPath (ui::makeGearPath ({ bounds.getRight() - 90.0f, 70.0f }, 150.0f, 18, 0.1f, 0.55f));
        g.fillPath (ui::makeGearPath ({ bounds.getRight() - 300.0f, -10.0f }, 80.0f, 12, 0.14f, 0.45f));
        g.setColour (ui::Colours::brass.withAlpha (0.03f));
        g.fillPath (ui::makeGearPath ({ 40.0f, bounds.getBottom() + 20.0f }, 170.0f, 20, 0.09f, 0.6f));

        auto hero = heroArea().toFloat();
        ui::drawBrassText (g, "AudioMasterTool", hero.removeFromTop (64.0f), ui::titleFont (50.0f),
                           juce::Justification::centredLeft, true);

        g.setColour (ui::Colours::textDim);
        g.setFont (ui::makeFont (17.0f));
        g.drawText (ui::utf8 ("Taller de audio. Elige una herramienta para empezar."), hero.removeFromTop (28.0f),
                    juce::Justification::centredLeft);

        // Filete de latón con remaches.
        const float y = hero.getY() + 16.0f;
        g.setGradientFill (juce::ColourGradient (ui::Colours::brass.withAlpha (0.8f), hero.getX(), y,
                                                 ui::Colours::brass.withAlpha (0.0f), hero.getRight(), y, false));
        g.fillRect (hero.getX(), y, hero.getWidth(), 1.5f);
        ui::drawRivet (g, { hero.getX(), y + 0.75f }, 3.0f);
    }

    void HomeComponent::resized()
    {
        auto area = getLocalBounds().reduced (30, 0);
        area.removeFromTop (heroHeight + 12);
        area.removeFromBottom (20);
        viewport.setBounds (area);

        const int width = area.getWidth() - viewport.getScrollBarThickness();
        const int cardHeight = cardHeightNow();
        const int columns = juce::jlimit (1, 3, (width + gap) / (cardMinWidth + gap));
        const int cardWidth = (width - gap * (columns - 1)) / columns;
        int y = 0, column = 0;
        size_t title = 0;
        for (size_t i = 0; i < cards.size(); ++i)
        {
            if (i == 0 || cards[i]->entry.group != cards[i - 1]->entry.group)
            {
                if (i > 0)
                    y += cardHeight + gap;
                titles[title++]->setBounds (4, y, width, 26);
                y += 32;
                column = 0;
            }
            else if (++column == columns)
            {
                column = 0;
                y += cardHeight + gap;
            }
            cards[i]->setBounds (column * (cardWidth + gap), y, cardWidth, cardHeight);
        }
        cardHolder.setSize (width, juce::jmax (area.getHeight(), y + (cards.empty() ? 0 : cardHeight + gap)));

        // A la derecha del título; con la ventana estrecha, los botones van uno sobre otro
        auto hero = heroArea();
        auto buttons = hero.removeFromTop (92).removeFromRight (230);
        startButton.setBounds (buttons.removeFromTop (38));
        buttons.removeFromTop (8);
        chooseButton.setBounds (buttons.removeFromTop (34));
    }
}
