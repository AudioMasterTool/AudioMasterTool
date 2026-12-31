#include "modules/studio/MixerPanel.h"

#include "fx/EffectChain.h"
#include "modules/studio/StudioControls.h"

#include <algorithm>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr int stripWidth = 96, masterWidth = 112, lineHeight = 18;
    }

    class MixerPanel::Strip final : public juce::Component,
                                    public juce::DragAndDropTarget,
                                    public juce::SettableTooltipClient
    {
    public:
        Strip (MixerPanel& p, int trackIndex) : panel (p), index (trackIndex), isMaster (trackIndex == studio::StudioEngine::masterIndex)
        {
            setUpVolume (volume, &panel);
            if (isMaster)
                volume.setDoubleClickReturnValue (true, 1.0);
            connectSlider (volume, panel.studio, [this] { return index; }, volumeId);
            volume.onMenu = [this] { panel.calls.showKnobMenu (index, volumeId); };
            addAndMakeVisible (volume);
            reading.setFont (ui::displayFont (13.0f));
            reading.setColour (juce::Label::textColourId, ui::Colours::amber);
            reading.setJustificationType (juce::Justification::centred);
            reading.setBorderSize ({});
            reading.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (reading);
            masterButton.setWantsKeyboardFocus (false);
            masterButton.onClick = [this] { panel.calls.openMastering (index); };
            addAndMakeVisible (masterButton);
            if (isMaster)
            {
                masterButton.setButtonText (u ("Masterizar"));
                masterButton.setTooltip (u ("Masterizar la mezcla: calcula la canción y abre el panel de masterización"));
                return;
            }
            masterButton.setTooltip (u ("Masterizar esta pista: la calcula con sus pedales y abre el panel de masterización"));

            setUpPan (pan, &panel);
            connectSlider (pan, panel.studio, [this] { return index; }, panId);
            pan.onMenu = [this] { panel.calls.showKnobMenu (index, panId); };
            addAndMakeVisible (pan);
            styleToggleButton (mute, u ("Silenciar"));
            styleToggleButton (solo, u ("Solo: escuchar solo las pistas en solo"));
            styleToggleButton (arm, u ("Armar para grabar"));
            mute.setColour (juce::TextButton::buttonOnColourId, ui::Colours::bad.darker (0.2f));
            solo.setColour (juce::TextButton::buttonOnColourId, ui::Colours::amberDeep);
            mute.onClick = [this] { panel.studio.moveControl (index, muteId, mute.getToggleState() ? 1.0f : 0.0f); };
            solo.onClick = [this]
            {
                panel.studio.setSolo (index, solo.getToggleState());
            };
            arm.onClick = [this] { panel.studio.getControls (index).armed.store (arm.getToggleState()); panel.studio.sendChangeMessage(); };
            output.setWantsKeyboardFocus (false);
            output.setTooltip (u ("Por dónde sale la pista y qué manda a los buses (una reverb para varias pistas, grupos...)"));
            output.onClick = [this] { panel.calls.showRouting (index, output); };
            for (auto* b : std::initializer_list<juce::Component*> { &mute, &solo, &arm, &output })
                addAndMakeVisible (*b);
        }

        void sync()
        {
            auto& st = panel.studio;
            inserts.clear();
            const auto& chain = isMaster ? st.getMasterChain() : st.getChain (index);
            for (int i = 0; i < chain.size(); ++i)
                if (const auto* slot = chain.getSlot (i))
                    inserts.push_back ({ slot->getUid(), slot->getName(), slot->isBypassed() });
            sends.clear();
            if (! isMaster)
            {
                const auto& t = st.getTrack (index);
                for (const auto& s : t.sends)
                    if (const int bus = st.trackIndexForId (s.busId); bus >= 0 && s.output == 0)      // las salidas del instrumento no son envíos
                        sends.add (st.getTrack (bus).name + "  " + juce::Decibels::toString (juce::Decibels::gainToDecibels (s.controls->level.load()), 0));
                const int bus = t.outputBus != 0 ? st.trackIndexForId (t.outputBus) : -1;
                output.setButtonText (bus >= 0 ? st.getTrack (bus).name : u ("Máster"));
                control = t.isControl();
                pan.setVisible (! control);
                output.setVisible (! control);
                arm.setVisible (t.takesClips());
                masterButton.setVisible (t.takesClips());
                const auto* group = st.findGroup (t.group);
                setTooltip (group != nullptr ? u ("Grupo: ") + group->name : juce::String());
                masterButton.setEnabled (! t.clips.empty() && ! st.isRecording());
                arm.setEnabled (t.source != studio::TrackSource::none && ! t.isFrozen() && ! st.isRecording());
            }
            tick();
            repaint();
        }

        void tick()
        {
            auto& st = panel.studio;
            syncSlider (volume, st, index, volumeId);
            const auto db = juce::Decibels::gainToDecibels (volume.getValue(), -60.0);
            reading.setText (db <= -60.0 ? juce::String::fromUTF8 ("-∞") : juce::String (db, 1).replaceCharacter ('.', ','), juce::dontSendNotification);
            if (! isMaster)
            {
                syncSlider (pan, st, index, panId);
                const auto& c = st.getControls (index);
                mute.setToggleState (c.mute.load(), juce::dontSendNotification);
                solo.setToggleState (c.solo.load(), juce::dontSendNotification);
                arm.setToggleState (c.armed.load(), juce::dontSendNotification);
            }
            if (const auto now = panel.calls.levels (index); now != level)
            {
                level = now;
                repaint (meter.toNearestInt().expanded (1));
            }
        }

        void paint (juce::Graphics& g) override
        {
            const bool selected = ! isMaster && panel.calls.isSelected (index);
            const auto body = getLocalBounds().toFloat().reduced (2.0f);
            g.setColour (selected ? ui::Colours::panelRaised.brighter (0.08f) : isMaster ? ui::Colours::panelRaised.darker (0.15f) : ui::Colours::panelRaised);
            g.fillRoundedRectangle (body, 5.0f);
            if (selected)
            {
                g.setColour (ui::Colours::brass);
                g.drawRoundedRectangle (body.reduced (0.5f), 5.0f, 1.2f);
            }

            if (control)
            {
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (12.0f, true));
                g.drawText (panel.studio.getTrack (index).isFolder() ? u ("Carpeta") : juce::String ("VCA"), insertArea.withHeight (lineHeight), juce::Justification::centred);
            }
            // Efectos: una línea cada uno; las que sobran, vacías
            for (int i = 0; i < (control ? 0 : insertLines); ++i)
            {
                const auto line = insertArea.withHeight (lineHeight).translated (0, i * lineHeight).reduced (0, 1);
                const bool last = i == insertLines - 1 && static_cast<int> (inserts.size()) > insertLines;
                const bool used = i < static_cast<int> (inserts.size());
                g.setColour (ui::Colours::recess.withAlpha (used ? 1.0f : 0.55f));
                g.fillRoundedRectangle (line.toFloat(), 3.0f);
                g.setFont (ui::makeFont (11.5f));
                if (last)
                {
                    g.setColour (ui::Colours::textDim);
                    g.drawText ("+" + juce::String (static_cast<int> (inserts.size()) - insertLines + 1), line, juce::Justification::centred);
                }
                else if (used)
                {
                    const auto& slot = inserts[static_cast<size_t> (i)];
                    ui::drawLamp (g, line.toFloat().removeFromLeft (14.0f).withSizeKeepingCentre (8.0f, 8.0f), ui::Colours::good, slot.bypassed ? 0.1f : 1.0f);
                    g.setColour (slot.bypassed ? ui::Colours::textDim : ui::Colours::text);
                    g.drawText (slot.name, line.withTrimmedLeft (15).withTrimmedRight (2), juce::Justification::centredLeft, true);
                }
                else if (i == static_cast<int> (inserts.size()))
                {
                    g.setColour (ui::Colours::textDim);
                    g.drawText (i == 0 ? u ("+ efecto") : juce::String ("+"), line, juce::Justification::centred);
                }
            }
            for (int i = 0; i < (control ? 0 : sendLines); ++i)
            {
                const auto line = sendArea.withHeight (lineHeight).translated (0, i * lineHeight).reduced (0, 1);
                g.setColour (ui::Colours::recess.withAlpha (i < sends.size() ? 1.0f : 0.55f));
                g.fillRoundedRectangle (line.toFloat(), 3.0f);
                g.setFont (ui::makeFont (11.0f));
                g.setColour (i < sends.size() ? ui::Colours::verdigris.brighter (0.2f) : ui::Colours::textDim);
                g.drawText (i < sends.size() ? sends[i] : i == sends.size() ? (i == 0 ? u ("+ envío") : juce::String ("+")) : juce::String(), line.reduced (4, 0),
                            i < sends.size() ? juce::Justification::centredLeft : juce::Justification::centred, true);
            }

            auto bars = meter;
            const float half = bars.getWidth() * 0.5f;
            drawMeter (g, bars.removeFromLeft (half).withTrimmedRight (0.5f), level.first);
            drawMeter (g, bars.withTrimmedLeft (0.5f), level.second);

            // Nombre, con el color de la pista
            if (const int group = isMaster ? 0 : panel.studio.getTrack (index).group; group != 0)
            {
                g.setColour (groupColour (group).withAlpha (panel.studio.areGroupsActive() ? 1.0f : 0.35f));
                g.fillRect (nameArea.withHeight (3).translated (0, -4));
            }
            const auto colour = isMaster ? ui::Colours::brass : panel.studio.getTrack (index).colour;
            g.setColour (colour);
            g.fillRoundedRectangle (nameArea.toFloat(), 3.0f);
            g.setColour (colour.getPerceivedBrightness() > 0.5f ? ui::Colours::textOnBrass : juce::Colours::white);
            g.setFont (ui::makeFont (13.0f, true));
            g.drawText (isMaster ? u ("Máster") : panel.studio.getTrack (index).name, nameArea.reduced (4, 0), juce::Justification::centred, true);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (7, 6);
            nameArea = area.removeFromBottom (22);
            area.removeFromBottom (4);
            // Lo fijo, y el resto se reparte: primero sitio para el volumen, después efectos y envíos
            const int fixed = isMaster ? 20 + 28 : 20 + 24 + 28 + 26;
            const int lines = std::max (0, area.getHeight() - fixed - 92) / lineHeight;
            insertLines = isMaster ? juce::jlimit (1, 8, lines) : juce::jlimit (1, 8, lines - std::max (1, lines / 3));
            sendLines = isMaster ? 0 : juce::jlimit (0, 4, lines - insertLines);
            insertArea = area.removeFromTop (insertLines * lineHeight);
            area.removeFromTop (3);
            sendArea = area.removeFromTop (sendLines * lineHeight);
            if (sendLines > 0)
                area.removeFromTop (3);
            if (! isMaster)
            {
                auto out = area.removeFromTop (22);
                if (masterButton.isVisible())
                    masterButton.setBounds (out.removeFromRight (26).withTrimmedLeft (2));
                output.setBounds (out);
                area.removeFromTop (3);
                auto line = area.removeFromTop (26);
                pan.setBounds (line.withSizeKeepingCentre (30, 28));
                auto buttons = area.removeFromTop (24);
                const bool canArm = arm.isVisible();
                mute.setBounds (buttons.removeFromLeft (buttons.getWidth() / (canArm ? 3 : 2)).reduced (1, 1));
                solo.setBounds (buttons.removeFromLeft (buttons.getWidth() / (canArm ? 2 : 1)).reduced (1, 1));
                arm.setBounds (buttons.reduced (1, 1));
            }
            else
            {
                masterButton.setBounds (area.removeFromTop (24));
                area.removeFromTop (4);
            }
            reading.setBounds (area.removeFromBottom (18));
            area.removeFromTop (2);
            meter = area.removeFromRight (18).toFloat().reduced (0.0f, 3.0f);
            volume.setBounds (area);
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            if (! dropping || ! plan.valid())
                return;
            using Where = DropPlan::Where;
            g.setColour (ui::Colours::verdigris);
            if (plan.where == Where::before || plan.where == Where::after)
                g.fillRect (getLocalBounds().withWidth (4).withX (plan.where == Where::before ? 0 : getWidth() - 4));
            else
            {
                g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (2.5f), 5.0f, 2.5f);
                if (dropAt >= 0)
                    g.fillRect (insertArea.withHeight (3).translated (0, std::min (dropAt, insertLines) * lineHeight - 1));
            }
            // El cartel no cabe en una línea: arriba de la tira, en varias
            const auto box = getLocalBounds().reduced (6).withHeight (54).withY (nameArea.getY() - 60);
            g.setColour (ui::Colours::verdigris.darker (0.55f).withAlpha (0.95f));
            g.fillRoundedRectangle (box.toFloat(), 4.0f);
            g.setColour (juce::Colours::white);
            g.setFont (ui::makeFont (12.0f, true));
            g.drawFittedText (plan.text, box.reduced (3), juce::Justification::centred, 4, 0.7f);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            pressed = Pressed::nothing;
            selectOnUp = false;
            if (! isMaster && ! e.mods.isPopupMenu() && (e.mods.isCommandDown() || e.mods.isShiftDown()))
            {
                panel.calls.selectMore (index, e.mods);
                return;
            }
            if (isMaster || ! panel.calls.isSelected (index))
                panel.calls.select (index);
            else
                selectOnUp = ! e.mods.isPopupMenu();        // puede ser para arrastrar todas las elegidas
            if (e.mods.isPopupMenu())
            {
                if (! isMaster)
                    panel.calls.showTrackMenu (index);
                return;
            }
            if (nameArea.contains (e.getPosition()) && ! isMaster)
                pressed = Pressed::name;
            else if (insertArea.contains (e.getPosition()) && ! control)
                pressed = Pressed::insert;
            else if (sendArea.contains (e.getPosition()) && ! control)
                pressed = Pressed::send;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (e.getDistanceFromDragStart() < 7 || pressed == Pressed::nothing)
                return;
            const auto what = std::exchange (pressed, Pressed::nothing);
            selectOnUp = false;
            if (what == Pressed::name)
                panel.calls.dragTracks (index, *this);
            else if (const int line = insertAt (e.getMouseDownPosition()); what == Pressed::insert && line >= 0)
                if (auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this))
                {
                    const auto& slot = inserts[static_cast<size_t> (line)];
                    const PedalDrag drag { isMaster ? 0 : panel.studio.getTrack (index).id, slot.uid, slot.name };
                    container->startDragging (drag.toVar(), this, dragImage (slot.name), true);
                }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (std::exchange (selectOnUp, false))
                panel.calls.select (index);
            const auto what = std::exchange (pressed, Pressed::nothing);
            if (what == Pressed::insert)
            {
                // El piloto lo apaga o lo enciende; el nombre abre la pedalera
                if (const int line = insertAt (e.getMouseDownPosition()); line >= 0 && e.getMouseDownX() < insertArea.getX() + 15)
                    toggleInsert (inserts[static_cast<size_t> (line)].uid);
                else
                    panel.calls.showEffects (index);
            }
            else if (what == Pressed::send)
                panel.calls.showRouting (index, output);
        }

        /** El efecto que hay en ese punto, o -1 (hueco, o «+N»). */
        int insertAt (juce::Point<int> p) const
        {
            if (! insertArea.contains (p))
                return -1;
            const int line = (p.y - insertArea.getY()) / lineHeight;
            const bool more = line == insertLines - 1 && static_cast<int> (inserts.size()) > insertLines;
            return line < static_cast<int> (inserts.size()) && ! more ? line : -1;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (nameArea.contains (e.getPosition()) && ! control)
                panel.calls.showEffects (index);
        }

        bool isInterestedInDragSource (const SourceDetails& details) override { return panel.calls.knowsDrag (details.description); }
        void itemDragMove (const SourceDetails& details) override
        {
            const auto p = details.localPosition;
            const auto item = BrowserItem::fromVar (details.description);
            dropping = true;
            plan = panel.calls.planDrop (index, details.description, static_cast<double> (p.x) / std::max (1, getWidth()));
            // Aquí no hay canción donde ponerlo: los archivos y los ritmos, en las pistas
            if (item && (item->kind == BrowserItem::Kind::file || item->kind == BrowserItem::Kind::rhythm))
                plan = {};
            const bool pedal = PedalDrag::fromVar (details.description) || (item && item->isEffect());
            dropAt = pedal && insertArea.contains (p) ? std::min ((p.y - insertArea.getY() + lineHeight / 2) / lineHeight, static_cast<int> (inserts.size())) : -1;
            repaint();
        }
        void itemDragExit (const SourceDetails&) override  { dropping = false; repaint(); }
        void itemDropped (const SourceDetails& details) override
        {
            itemDragMove (details);
            dropping = false;
            repaint();
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<MixerPanel> (&panel), track = index, what = details.description, now = plan, at = dropAt]
            {
                if (safe != nullptr && now.valid())
                    safe->calls.drop (track, what, now, at);
            });
        }

    private:
        struct Insert
        {
            int uid = 0;
            juce::String name;
            bool bypassed = false;
        };

        void toggleInsert (int uid)
        {
            auto& st = panel.studio;
            if (! isMaster && st.getTrack (index).isFrozen())
                return;
            auto& chain = isMaster ? st.getMasterChain() : st.getChain (index);
            if (auto* slot = chain.findSlot (uid))
            {
                st.beginMixerChange ({}, u ("Encender o apagar un pedal"));
                slot->setBypassed (! slot->isBypassed());
                st.markDirty();
                st.sendChangeMessage();
            }
        }

        MixerPanel& panel;
        const int index;
        const bool isMaster;
        bool control = false;               // carpeta o VCA: por ella no pasa sonido
        std::vector<Insert> inserts;
        juce::StringArray sends;
        int insertLines = 0, sendLines = 0;
        juce::Rectangle<int> insertArea, sendArea, nameArea;
        juce::Rectangle<float> meter;
        std::pair<float, float> level { 0.0f, 0.0f };
        bool dropping = false;
        DropPlan plan;
        int dropAt = -1;                   // hueco de los efectos en el que caería (-1: al final)
        enum class Pressed { nothing, name, insert, send } pressed = Pressed::nothing;
        bool selectOnUp = false;
        MixSlider volume { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
        MixSlider pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::Label reading;
        juce::TextButton mute { "M" }, solo { "S" }, output;
        ui::IconTextButton arm { {}, ui::Icon::record }, masterButton { {}, ui::Icon::mastering };
    };

    MixerPanel::MixerPanel (studio::StudioEngine& s, Callbacks c) : studio (s), calls (std::move (c))
    {
        viewport.setViewedComponent (&row, false);
        viewport.setScrollBarsShown (false, true);
        viewport.setScrollBarThickness (10);
        addAndMakeVisible (viewport);
        master = std::make_unique<Strip> (*this, studio::StudioEngine::masterIndex);
        addAndMakeVisible (*master);
    }

    MixerPanel::~MixerPanel() { viewport.setViewedComponent (nullptr, false); }

    void MixerPanel::refresh()
    {
        const auto count = static_cast<size_t> (studio.getNumTracks());
        if (strips.size() != count)
        {
            strips.clear();
            for (size_t i = 0; i < count; ++i)
                row.addAndMakeVisible (*strips.emplace_back (std::make_unique<Strip> (*this, static_cast<int> (i))));
        }
        resized();
        for (auto& s : strips)
        {
            s->sync();
            s->resized();           // un bus no tiene botón de grabar
        }
        master->sync();
    }

    void MixerPanel::tick()
    {
        if (static_cast<int> (strips.size()) != studio.getNumTracks())
            return;                 // la canción acaba de cambiar: refresh está al llegar
        for (auto& s : strips)
            s->tick();
        master->tick();
    }

    void MixerPanel::reveal (int track)
    {
        if (! juce::isPositiveAndBelow (track, static_cast<int> (strips.size())))
            return;
        const auto b = strips[static_cast<size_t> (track)]->getBounds();
        const int x = viewport.getViewPositionX(), w = viewport.getMaximumVisibleWidth();
        if (b.getX() < x)
            viewport.setViewPosition (b.getX(), 0);
        else if (b.getRight() > x + w)
            viewport.setViewPosition (b.getRight() - w, 0);
        for (auto& s : strips)
            s->repaint();
    }

    void MixerPanel::scrollWhileDragging()
    {
        if (const auto p = viewport.getMouseXYRelative(); viewport.getLocalBounds().contains (p))
            viewport.autoScroll (p.x, p.y, 30, 14);
    }

    void MixerPanel::paint (juce::Graphics& g) { ui::drawPlate (g, getLocalBounds().toFloat(), false, 8.0f); }

    void MixerPanel::resized()
    {
        auto area = getLocalBounds().reduced (6);
        master->setBounds (area.removeFromRight (masterWidth));
        area.removeFromRight (6);
        viewport.setBounds (area);
        // Lo de una carpeta cerrada tampoco se ve aquí
        int width = 0;
        for (size_t i = 0; i < strips.size(); ++i)
        {
            strips[i]->setVisible (static_cast<int> (i) >= studio.getNumTracks() || ! studio.isInClosedFolder (static_cast<int> (i)));
            width += strips[i]->isVisible() ? stripWidth : 0;
        }
        row.setSize (std::max (1, width), std::max (1, area.getHeight() - (width > area.getWidth() ? viewport.getScrollBarThickness() : 0)));
        int x = 0;
        for (auto& s : strips)
        {
            s->setBounds (x, 0, stripWidth, row.getHeight());
            x += s->isVisible() ? stripWidth : 0;
        }
    }
}
