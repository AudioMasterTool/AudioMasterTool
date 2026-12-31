#include "modules/studio/RoutePanel.h"

#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Help.h"

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
    }

    struct RoutePanel::SendRow
    {
        SendRow (RoutePanel& p, int bus) : panel (p), busId (bus), id { studio::AutomationTarget::send, bus, {} }
        {
            auto& st = panel.studio;
            const int index = st.trackIndexForId (busId);
            name.setText (index >= 0 ? st.getTrack (index).name : juce::String(), juce::dontSendNotification);
            name.setFont (ui::makeFont (13.0f, true));
            name.setColour (juce::Label::textColourId, ui::Colours::text);
            name.setMinimumHorizontalScale (0.7f);

            level.setRange (0.0, 1.5, 0.0);
            level.setSkewFactorFromMidPoint (0.5);
            level.setDoubleClickReturnValue (true, 0.5);
            level.setTooltip (u ("Cuánto se manda al bus (doble clic: valor inicial)"));
            level.textFromValueFunction = [] (double v) { return juce::Decibels::toString (juce::Decibels::gainToDecibels (v), 1); };
            level.setPopupDisplayEnabled (true, true, &panel);
            level.onDragStart = [this] { panel.studio.beginControlGesture (panel.track(), id); };
            level.onDragEnd = [this] { panel.studio.endControlGesture (panel.track(), id); };
            level.onValueChange = [this] { panel.studio.moveControl (panel.track(), id, static_cast<float> (level.getValue())); };

            pre.setButtonText ("PRE");
            pre.setClickingTogglesState (true);
            pre.setColour (juce::TextButton::buttonOnColourId, ui::Colours::amberDeep);
            pre.setTooltip (u ("Encendido: se manda antes del volumen y el panorama de la pista (lo que se manda no cambia al mover su volumen)"));
            pre.onClick = [this] { panel.studio.setSendPreFader (panel.track(), busId, pre.getToggleState()); };

            curve.setButtonText ("A");
            curve.setTooltip (u ("Ver y dibujar la automatización de este envío"));
            curve.onClick = [this]
            {
                if (panel.onShowAutomation)
                    panel.onShowAutomation (panel.track(), id);
            };
            remove.setTooltip (u ("Quitar el envío"));
            remove.onClick = [this]
            {
                // Al quitarlo se rehace la lista (y esta fila): cuando el botón haya terminado
                juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<RoutePanel> (&panel), bus = busId]
                {
                    if (safe != nullptr)
                        safe->studio.removeSend (safe->track(), bus);
                });
            };
            for (auto* b : std::initializer_list<juce::Button*> { &pre, &curve, &remove })
                b->setWantsKeyboardFocus (false);
            for (auto* c : components())
                panel.addAndMakeVisible (*c);
            sync();
        }

        std::array<juce::Component*, 5> components() { return { &name, &level, &pre, &curve, &remove }; }

        void sync()
        {
            const auto* send = panel.studio.findSend (panel.track(), busId);
            if (send == nullptr)
                return;
            if (! level.isMouseButtonDown())
                level.setValue (send->controls->level.load(), juce::dontSendNotification);
            pre.setToggleState (send->controls->preFader.load(), juce::dontSendNotification);
            const bool automated = panel.studio.isAutomated (panel.track(), id);
            level.setAlpha (automated && ! panel.studio.isAutomationWrite() ? 0.55f : 1.0f);
            curve.setToggleState (automated, juce::dontSendNotification);
        }

        void layout (juce::Rectangle<int> r)
        {
            remove.setBounds (r.removeFromRight (28).reduced (1, 3));
            curve.setBounds (r.removeFromRight (30).reduced (1, 3));
            pre.setBounds (r.removeFromRight (44).reduced (1, 3));
            name.setBounds (r.removeFromLeft (110));
            level.setBounds (r.reduced (4, 2));
        }

        RoutePanel& panel;
        const int busId;
        const studio::AutomationId id;
        juce::Label name;
        juce::Slider level { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
        juce::TextButton pre, curve;
        ui::IconTextButton remove { {}, ui::Icon::remove };
    };

    RoutePanel::RoutePanel (studio::StudioEngine& s, int trackIndex) : studio (s), trackId (s.getTrack (trackIndex).id)
    {
        ui::styleSectionHeader (title, u ("SALIDA Y ENVÍOS"));
        outputLabel.setText (u ("Sale por"), juce::dontSendNotification);
        hint.setFont (ui::makeFont (12.0f));
        hint.setColour (juce::Label::textColourId, ui::Colours::textDim);
        hint.setJustificationType (juce::Justification::topLeft);
        hint.setText (u ("Un envío manda una copia de la pista a un bus: pon ahí una reverb y compártela entre varias pistas."), juce::dontSendNotification);
        for (auto* l : { &title, &outputLabel, &hint })
            addAndMakeVisible (*l);
        output.setTooltip (u ("Por dónde sale la pista entera: directa a la mezcla o dentro de un grupo (un bus)"));
        output.onChange = [this]
        {
            const int chosen = output.getSelectedId();
            if (chosen == newBusItem)
                createBus (true);
            else if (chosen >= firstBusItem)
                studio.setTrackOutput (track(), chosen - firstBusItem);
            else if (chosen == directItem)
                studio.setTrackOutput (track(), 0);
        };
        addBox.setTooltip (u ("Mandar una copia de la pista a un bus"));
        addBox.setTextWhenNothingSelected (u ("Añadir envío..."));
        addBox.onChange = [this]
        {
            const int chosen = addBox.getSelectedId();
            addBox.setSelectedId (0, juce::dontSendNotification);
            if (chosen == newBusItem)
                createBus (false);
            else if (chosen >= firstBusItem)
                studio.addSend (track(), chosen - firstBusItem);
        };
        addAndMakeVisible (output);
        addAndMakeVisible (addBox);
        studio.addChangeListener (this);
        rebuild();
        startTimerHz (20);
    }

    RoutePanel::~RoutePanel() { studio.removeChangeListener (this); }

    void RoutePanel::createBus (bool asOutput)
    {
        // Un número que no se repita, aunque se hayan borrado otros
        int number = 1;
        for (int i = 0; i < studio.getNumTracks(); ++i)
            if (studio.getTrack (i).isBus())
                ++number;
        const int bus = studio.addBus (u ("Bus ") + juce::String (number));
        if (bus < 0)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Bus"), u ("El proyecto ya tiene el máximo de pistas."));
            rebuild();
            return;
        }
        const int busId = studio.getTrack (bus).id;
        if (asOutput)
            studio.setTrackOutput (track(), busId);
        else
            studio.addSend (track(), busId);
    }

    void RoutePanel::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        if (track() < 0)
        {
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
            return;
        }
        rebuild();
    }

    void RoutePanel::timerCallback()
    {
        for (auto& r : rows)
            r->sync();
    }

    void RoutePanel::rebuild()
    {
        const int index = track();
        if (index < 0)
            return;
        const auto& t = studio.getTrack (index);
        juce::String now = juce::String (t.outputBus) + ":";
        for (const auto& send : t.sends)
            if (send.output == 0)           // las salidas del instrumento no son envíos
                now << send.busId << ",";
        for (int i = 0; i < studio.getNumTracks(); ++i)
            if (studio.getTrack (i).isBus())
                now << "|" << studio.getTrack (i).id << studio.getTrack (i).name << (studio.routeWouldLoop (index, studio.getTrack (i).id) ? "x" : "");
        if (now == structure)
        {
            timerCallback();
            return;
        }
        structure = now;

        output.clear (juce::dontSendNotification);
        addBox.clear (juce::dontSendNotification);
        output.addItem (u ("Máster (directa)"), directItem);
        for (int i = 0; i < studio.getNumTracks(); ++i)
        {
            const auto& bus = studio.getTrack (i);
            if (! bus.isBus() || bus.id == trackId)
                continue;
            const bool possible = ! studio.routeWouldLoop (index, bus.id);
            output.addItem (bus.name, firstBusItem + bus.id);
            output.setItemEnabled (firstBusItem + bus.id, possible);
            if (studio.findSend (index, bus.id) == nullptr)
            {
                addBox.addItem (bus.name, firstBusItem + bus.id);
                addBox.setItemEnabled (firstBusItem + bus.id, possible);
            }
        }
        output.addSeparator();
        output.addItem (u ("Bus nuevo..."), newBusItem);
        if (addBox.getNumItems() > 0)
            addBox.addSeparator();
        addBox.addItem (u ("Bus nuevo..."), newBusItem);
        output.setSelectedId (t.outputBus != 0 ? firstBusItem + t.outputBus : directItem, juce::dontSendNotification);
        addBox.setEnabled (std::count_if (t.sends.begin(), t.sends.end(), [] (const auto& s) { return s.output == 0; }) < studio::StudioEngine::maxSends);

        rows.clear();
        for (const auto& send : t.sends)
            if (send.output == 0)
                rows.push_back (std::make_unique<SendRow> (*this, send.busId));
        setSize (width, 12 + 26 + 34 + rowHeight * static_cast<int> (rows.size()) + 34 + (rows.empty() ? 38 : 0) + 10);
        resized();
    }

    void RoutePanel::paint (juce::Graphics& g) { g.fillAll (ui::Colours::panel); }

    void RoutePanel::resized()
    {
        auto area = getLocalBounds().reduced (12, 8);
        title.setBounds (area.removeFromTop (26));
        auto line = area.removeFromTop (34);
        outputLabel.setBounds (line.removeFromLeft (80));
        output.setBounds (line.reduced (0, 4));
        for (auto& r : rows)
            r->layout (area.removeFromTop (rowHeight));
        addBox.setBounds (area.removeFromTop (34).reduced (0, 4));
        hint.setVisible (rows.empty());
        hint.setBounds (area);
    }
}
