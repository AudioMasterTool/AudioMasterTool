#include "modules/dj/DjModule.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    using namespace djui;

    DjComponent::MixerView::MixerView (DjComponent& o) : owner (o)
    {
        const auto sides = owner.settings.getValue (Keys::sides, "0202");
        for (int d = 0; d < numDecks; ++d)
        {
            auto& c = channels[static_cast<size_t> (d)];
            styleKnob (c.trim, -24.0, 12.0, 0.0, 0.0, " dB");
            styleKnob (c.high, -60.0, 6.0, 0.0, 0.0, " dB");
            styleKnob (c.mid, -60.0, 6.0, 0.0, 0.0, " dB");
            styleKnob (c.low, -60.0, 6.0, 0.0, 0.0, " dB");
            styleKnob (c.filter, -1.0, 1.0, 0.0, 0.0, {});
            styleCaption (c.trimL, u ("GANANCIA"));
            styleCaption (c.highL, u ("AGUDOS"));
            styleCaption (c.midL, u ("MEDIOS"));
            styleCaption (c.lowL, u ("GRAVES"));
            styleCaption (c.filterL, u ("COLOR"));
            c.fader.setRange (0.0, 1.0, 0.0);
            c.fader.setValue (1.0, juce::dontSendNotification);
            c.fader.setWantsKeyboardFocus (false);
            c.cue.setButtonText (u ("CUE"));
            c.cue.setIcon (ui::Icon::headphones);
            c.cue.setFontHeight (10.5f);
            c.cue.setTooltip (u ("Escuchar este plato por los auriculares"));
            c.cue.onClick = [this, d]
            {
                auto& ch = channels[static_cast<size_t> (d)];
                ch.cue.setLit (! ch.cue.isLit(), ui::Colours::warning);
                applyChannel (d);
            };
            for (auto* s : { &c.trim, &c.high, &c.mid, &c.low, &c.filter, &c.fader })
                s->onValueChange = [this, d] { applyChannel (d); };
            c.sideLeft.setButtonText ("A");
            c.sideThru.setButtonText (juce::String::charToString (0x2022));
            c.sideRight.setButtonText ("B");
            c.sideLeft.setTooltip (u ("Este canal suena con el crossfader a la izquierda (A)"));
            c.sideThru.setTooltip (u ("Directo: el crossfader no afecta a este canal"));
            c.sideRight.setTooltip (u ("Este canal suena con el crossfader a la derecha (B)"));
            c.sideLeft.onClick = [this, d] { setSide (d, dj::DjEngine::Side::left); };
            c.sideThru.onClick = [this, d] { setSide (d, dj::DjEngine::Side::thru); };
            c.sideRight.onClick = [this, d] { setSide (d, dj::DjEngine::Side::right); };
            for (int unit = 0; unit < dj::DjEngine::numFxUnits; ++unit)
            {
                auto& b = unit == 0 ? c.fx1 : c.fx2;
                b.setFontHeight (10.0f);
                b.setTooltip (u ("Manda este canal a la unidad de efectos ") + juce::String (unit + 1));
                b.onClick = [this, d, unit]
                {
                    auto s = owner.getFxUnit (unit);
                    s.assigned[static_cast<size_t> (d)] = ! s.assigned[static_cast<size_t> (d)];
                    owner.setFxUnit (unit, s);
                };
            }
            for (auto* b : { &c.sideLeft, &c.sideThru, &c.sideRight })
                b->setFontHeight (10.0f);
            ui::setHelp (c.filter, u ("Mando de color\nEn el centro no hace nada. Con «Filtro», a la izquierda quita agudos (suena apagado) y a la derecha quita graves (suena fino). "
                                      "Con el botón COLOR de abajo eliges otro efecto para todos los canales: eco dub, espacio, lo-fi o ruido."));
            ui::setHelp (c.low, u ("Graves\nDel todo a la izquierda se quitan por completo (para cambiar el bombo de un tema por el del otro)."));
            for (auto* comp : std::initializer_list<juce::Component*> { &c.trim, &c.high, &c.mid, &c.low, &c.filter, &c.fader, &c.cue, &c.fx1, &c.fx2,
                                                                         &c.sideLeft, &c.sideThru, &c.sideRight, &c.trimL, &c.highL, &c.midL, &c.lowL, &c.filterL })
                addAndMakeVisible (comp);
            applyChannel (d);
            const int side = d < sides.length() ? juce::jlimit (0, 2, sides.substring (d, d + 1).getIntValue()) : (d % 2) * 2;
            setSide (d, static_cast<dj::DjEngine::Side> (side), false);
        }
        crossfader.setSliderStyle (juce::Slider::LinearHorizontal);
        crossfader.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        crossfader.setRange (-1.0, 1.0, 0.0);
        crossfader.setDoubleClickReturnValue (true, 0.0);
        crossfader.setWantsKeyboardFocus (false);
        crossfader.onValueChange = [this] { owner.dj.setCrossfader (crossfader.getValue()); };
        owner.dj.setCrossfader (0.0);
        ui::setHelp (crossfader, u ("Crossfader\nA la izquierda suenan los canales puestos en A; a la derecha, los de B. Los que están en el punto del medio van directos. Doble clic: al centro."));

        styleKnob (masterKnob, -40.0, 6.0, 0.0, 0.0, " dB");
        masterKnob.onValueChange = [this] { owner.dj.setMasterDb (masterKnob.getValue()); };
        styleCaption (masterL, u ("MÁSTER"));
        styleKnob (cueMix, 0.0, 1.0, 0.5, 0.3, {});
        cueMix.onValueChange = [this] { owner.dj.setCueMix (cueMix.getValue()); };
        owner.dj.setCueMix (cueMix.getValue());
        styleCaption (cueMixL, u ("CUE / MÁSTER"));
        ui::setHelp (cueMix, u ("Auriculares: a la izquierda solo lo que tiene CUE; a la derecha, lo mismo que suena en la sala."));
        styleKnob (cueVol, -40.0, 6.0, 0.0, 0.0, " dB");
        cueVol.onValueChange = [this] { owner.dj.setCueDb (cueVol.getValue()); };
        styleCaption (cueVolL, u ("AURICULARES"));
        styleKnob (boothKnob, -40.0, 6.0, 0.0, owner.settings.getDoubleValue (Keys::boothDb, 0.0), " dB");
        boothKnob.onValueChange = [this]
        {
            owner.settings.setValue (Keys::boothDb, boothKnob.getValue());
            owner.updateHardware();
        };
        styleCaption (boothL, u ("CABINA"));
        ui::setHelp (boothKnob, u ("Cabina\nVolumen de la salida de cabina (salidas 5-6). Se activa en «Opciones»."));
        styleKnob (samplerKnob, -40.0, 6.0, 0.0, 0.0, " dB");
        samplerKnob.onValueChange = [this] { owner.dj.setSamplerDb (samplerKnob.getValue()); };
        styleCaption (samplerL, u ("MUESTRAS"));
        colorButton.setFontHeight (10.5f);
        colorButton.setTooltip (u ("Efecto del mando de color de todos los canales"));
        colorButton.onClick = [this]
        {
            juce::PopupMenu m;
            const int now = owner.settings.getIntValue (Keys::colorFx, 0);
            for (int t = 0; t < dsp::DjColorFx::numTypes; ++t)
                m.addItem (t + 1, u (dsp::DjColorFx::name (static_cast<dsp::DjColorFx::Type> (t))), true, t == now);
            juce::Component::SafePointer<MixerView> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&colorButton), [safe] (int r)
            {
                if (safe != nullptr && r > 0)
                    safe->setColorFx (r - 1);
            });
        };
        setColorFx (owner.settings.getIntValue (Keys::colorFx, 0));
        for (auto* comp : std::initializer_list<juce::Component*> { &crossfader, &masterKnob, &masterL, &cueMix, &cueMixL, &cueVol, &cueVolL,
                                                                     &boothKnob, &boothL, &samplerKnob, &samplerL, &colorButton })
            addAndMakeVisible (comp);
    }

    void DjComponent::MixerView::setColorFx (int type)
    {
        type = juce::jlimit (0, dsp::DjColorFx::numTypes - 1, type);
        owner.settings.setValue (Keys::colorFx, type);
        owner.dj.setColorType (static_cast<dj::DjEngine::ColorType> (type));
        colorButton.setButtonText (u (dsp::DjColorFx::name (static_cast<dsp::DjColorFx::Type> (type))));
    }

    void DjComponent::MixerView::setSide (int deck, dj::DjEngine::Side side, bool save)
    {
        auto& c = channels[static_cast<size_t> (deck)];
        owner.dj.setSide (deck, side);
        c.sideLeft.setLit (side == dj::DjEngine::Side::left, deckColours[0]);
        c.sideThru.setLit (side == dj::DjEngine::Side::thru, ui::Colours::textDim);
        c.sideRight.setLit (side == dj::DjEngine::Side::right, deckColours[1]);
        if (save)
        {
            juce::String all;
            for (int d = 0; d < numDecks; ++d)
                all << static_cast<int> (owner.dj.getSide (d));
            owner.settings.setValue (Keys::sides, all);
        }
    }

    void DjComponent::MixerView::refreshAssigns()
    {
        for (int d = 0; d < numDecks; ++d)
        {
            auto& c = channels[static_cast<size_t> (d)];
            for (int unit = 0; unit < dj::DjEngine::numFxUnits; ++unit)
            {
                const auto& s = owner.getFxUnit (unit);
                (unit == 0 ? c.fx1 : c.fx2).setLit (s.assigned[static_cast<size_t> (d)], s.on ? ui::Colours::warning : ui::Colours::brass);
            }
        }
    }

    void DjComponent::MixerView::applyChannel (int d)
    {
        auto& ch = channels[static_cast<size_t> (d)];
        owner.dj.setTrim (d, ch.trim.getValue());
        owner.dj.setEq (d, ch.low.getValue(), ch.mid.getValue(), ch.high.getValue());
        owner.dj.setFilter (d, ch.filter.getValue());
        owner.dj.setFader (d, std::pow (ch.fader.getValue(), 1.5));     // curva suave al subir
        owner.dj.setCue (d, ch.cue.isLit());
    }

    std::vector<int> DjComponent::MixerView::order() const
    {
        // Con cuatro, como están los platos en la mesa: C y A a la izquierda, B y D a la derecha
        return owner.visibleDecks > 2 ? std::vector<int> { 2, 0, 1, 3 } : std::vector<int> { 0, 1 };
    }

    int DjComponent::MixerView::idealWidth() const { return 12 + owner.visibleDecks * 82 + 66; }

    void DjComponent::MixerView::resized()
    {
        auto r = getLocalBounds().reduced (6, 5);
        const auto decks = order();
        for (int d = 0; d < numDecks; ++d)
        {
            auto& c = channels[static_cast<size_t> (d)];
            const bool on = std::find (decks.begin(), decks.end(), d) != decks.end();
            for (auto* comp : std::initializer_list<juce::Component*> { &c.trim, &c.high, &c.mid, &c.low, &c.filter, &c.fader, &c.cue, &c.fx1, &c.fx2,
                                                                         &c.sideLeft, &c.sideThru, &c.sideRight, &c.trimL, &c.highL, &c.midL, &c.lowL, &c.filterL })
                comp->setVisible (on);
        }
        auto bottom = r.removeFromBottom (26);
        colorButton.setBounds (bottom.removeFromRight (62).reduced (0, 3));
        crossfader.setBounds (bottom.reduced (18, 0));
        r.removeFromBottom (3);

        // En el centro, el máster y los auriculares
        const int centreW = 60;
        const int columnW = (r.getWidth() - centreW) / static_cast<int> (decks.size());
        const auto place = [] (juce::Rectangle<int> area, juce::Slider& k, juce::Label& l)
        {
            const int caption = area.getHeight() >= 40 ? 12 : 10;
            l.setBounds (area.removeFromTop (caption));
            const int size = std::min (area.getHeight(), 40);
            k.setBounds (area.withSizeKeepingCentre (std::min (area.getWidth(), size + 4), size));
        };
        size_t index = 0;
        for (const int d : decks)
        {
            if (index++ == decks.size() / 2)
            {
                auto centre = r.removeFromLeft (centreW).reduced (4, 0);
                const std::array<std::pair<juce::Slider*, juce::Label*>, 5> knobs { std::pair { &masterKnob, &masterL }, std::pair { &cueMix, &cueMixL },
                                                                                    std::pair { &cueVol, &cueVolL }, std::pair { &samplerKnob, &samplerL }, std::pair { &boothKnob, &boothL } };
                auto meters = centre.removeFromTop (centre.getHeight() - 5 * std::min (52, centre.getHeight() / 6));
                masterMeters[0] = meters.withSizeKeepingCentre (18, meters.getHeight() - 4).removeFromLeft (8);
                masterMeters[1] = masterMeters[0].translated (10, 0);
                const int h = centre.getHeight() / 5;
                for (const auto& [k, l] : knobs)
                    place (centre.removeFromTop (h), *k, *l);
            }
            auto& c = channels[static_cast<size_t> (d)];
            auto column = r.removeFromLeft (columnW);
            c.area = column;
            column = column.reduced (3, 0);
            auto sides = column.removeFromBottom (16);
            const int sw = (sides.getWidth() - 4) / 3;
            c.sideLeft.setBounds (sides.removeFromLeft (sw));
            sides.removeFromLeft (2);
            c.sideThru.setBounds (sides.removeFromLeft (sw));
            sides.removeFromLeft (2);
            c.sideRight.setBounds (sides);
            column.removeFromBottom (3);
            c.cue.setBounds (column.removeFromBottom (19));
            column.removeFromBottom (3);
            auto fx = column.removeFromTop (16);
            c.fx1.setBounds (fx.removeFromLeft (fx.getWidth() / 2 - 1));
            fx.removeFromLeft (2);
            c.fx2.setBounds (fx);
            column.removeFromTop (2);
            auto faderSide = column.removeFromRight (column.getWidth() * 42 / 100);
            c.meterArea = faderSide.removeFromRight (6).reduced (0, 6);
            c.fader.setBounds (faderSide);
            const int h = column.getHeight() / 5;
            place (column.removeFromTop (h), c.trim, c.trimL);
            place (column.removeFromTop (h), c.high, c.highL);
            place (column.removeFromTop (h), c.mid, c.midL);
            place (column.removeFromTop (h), c.low, c.lowL);
            place (column.removeFromTop (h), c.filter, c.filterL);
        }
    }

    namespace
    {
        /** Medidor por tramos: verde, naranja desde -9 dB y rojo en los últimos 3, con el pico sostenido. */
        void drawMeter (juce::Graphics& g, juce::Rectangle<int> r, float level, float hold)
        {
            if (r.isEmpty())
                return;
            const auto fraction = [] (float v) { return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (v, -48.0f) + 48.0f) / 51.0f); };
            const int steps = std::max (6, r.getHeight() / 5);
            const float f = fraction (level), top = fraction (hold);
            const float h = static_cast<float> (r.getHeight()) / static_cast<float> (steps);
            for (int i = 0; i < steps; ++i)
            {
                const float at = static_cast<float> (i + 1) / static_cast<float> (steps);
                const float db = at * 51.0f - 48.0f;
                const auto colour = db > 0.0f ? ui::Colours::bad : db > -9.0f ? ui::Colours::warning : ui::Colours::good;
                const bool held = top > 0.0f && std::abs (at - top) <= 0.5f / static_cast<float> (steps);
                g.setColour (at <= f || held ? colour : ui::Colours::recess.brighter (0.08f));
                g.fillRect (static_cast<float> (r.getX()), static_cast<float> (r.getBottom()) - static_cast<float> (i + 1) * h + 1.0f, static_cast<float> (r.getWidth()), h - 1.0f);
            }
        }
    }

    void DjComponent::MixerView::paint (juce::Graphics& g)
    {
        g.setColour (ui::Colours::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
        g.setColour (ui::Colours::outline);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 5.0f, 1.0f);
        for (const int d : order())
        {
            const auto& c = channels[static_cast<size_t> (d)];
            g.setColour (deckColours[static_cast<size_t> (d)]);
            g.fillRect (c.area.withHeight (2).reduced (3, 0).translated (0, -2));
            drawMeter (g, c.meterArea, c.meter, c.hold);
        }
        drawMeter (g, masterMeters[0], masterLevel[0], masterHold[0]);
        drawMeter (g, masterMeters[1], masterLevel[1], masterHold[1]);
        g.setFont (ui::makeFont (13.0f, true));
        g.setColour (deckColours[0]);
        g.drawText ("A", crossfader.getBounds().translated (-17, 0).withWidth (16), juce::Justification::centred);
        g.setColour (deckColours[1]);
        g.drawText ("B", crossfader.getBounds().withX (crossfader.getRight() + 1).withWidth (16), juce::Justification::centred);
    }

    void DjComponent::MixerView::update()
    {
        const auto follow = [] (float peak, float& level, float& hold)
        {
            level = std::max (peak, level * 0.82f);
            hold = std::max (level, hold * 0.985f);
        };
        for (int d = 0; d < numDecks; ++d)
        {
            auto& c = channels[static_cast<size_t> (d)];
            follow (owner.dj.consumeDeckPeak (d), c.meter, c.hold);
        }
        for (size_t ch = 0; ch < 2; ++ch)
            follow (owner.dj.consumeMasterPeak (static_cast<int> (ch)), masterLevel[ch], masterHold[ch]);
        for (const int d : order())
            repaint (channels[static_cast<size_t> (d)].meterArea);
        repaint (masterMeters[0].getUnion (masterMeters[1]));
    }
}
