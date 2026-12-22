#include "modules/studio/AutomationEditor.h"

#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr float margin = 9.0f;             // arriba y abajo, para que los puntos no se corten
        constexpr float grabRadius = 8.0f;
    }

    AutomationEditor::AutomationEditor (studio::StudioEngine& s, View v) : studio (s), view (std::move (v))
    {
        setWantsKeyboardFocus (false);
    }

    void AutomationEditor::setTarget (int trackIndex, const studio::AutomationId& newId)
    {
        if (track != trackIndex || ! (id == newId))
        {
            editing.clear();
            dragged = hovered = -1;
        }
        track = trackIndex;
        id = newId;
        repaint();
    }

    std::vector<studio::AutomationPoint> AutomationEditor::shownPoints() const
    {
        if (dragged >= 0)
            return editing;
        const auto* lane = studio.findAutomation (track, id);
        return lane != nullptr ? lane->points : std::vector<studio::AutomationPoint> {};
    }

    float AutomationEditor::xOf (std::int64_t position) const
    {
        return static_cast<float> (view.secondsToX (static_cast<double> (position) / view.sampleRate()));
    }

    float AutomationEditor::yOf (const studio::StudioEngine::AutomationInfo& info, float value) const
    {
        const float height = static_cast<float> (getHeight()) - 2.0f * margin;
        return margin + height * static_cast<float> (1.0 - studio::automationToUnit (info.shape, info.min, info.max, value));
    }

    float AutomationEditor::valueAt (const studio::StudioEngine::AutomationInfo& info, float y) const
    {
        const float height = std::max (1.0f, static_cast<float> (getHeight()) - 2.0f * margin);
        return studio::automationFromUnit (info.shape, info.min, info.max, 1.0 - static_cast<double> ((y - margin) / height));
    }

    std::int64_t AutomationEditor::positionAt (float x, bool free) const
    {
        return view.snap (std::max (0.0, view.xToSeconds (x)), free);
    }

    int AutomationEditor::pointAt (juce::Point<float> p) const
    {
        const auto info = studio.describeAutomation (track, id);
        if (! info)
            return -1;
        const auto points = shownPoints();
        int best = -1;
        float distance = grabRadius;
        for (size_t i = 0; i < points.size(); ++i)
        {
            const float d = p.getDistanceFrom ({ xOf (points[i].position), yOf (*info, points[i].value) });
            if (d <= distance)
            {
                distance = d;
                best = static_cast<int> (i);
            }
        }
        return best;
    }

    void AutomationEditor::paint (juce::Graphics& g)
    {
        const auto info = studio.describeAutomation (track, id);
        if (! info)
            return;
        const auto* lane = studio.findAutomation (track, id);
        const auto points = shownPoints();
        const bool on = lane == nullptr || lane->enabled;
        const float width = static_cast<float> (getWidth()), height = static_cast<float> (getHeight());

        // Lo que hay debajo se ve, pero apagado: aquí se trabaja con la curva
        g.fillAll (ui::Colours::recess.withAlpha (0.55f));

        const auto colour = on ? ui::Colours::amber : ui::Colours::textDim;
        if (points.empty())
        {
            // Sin curva: dónde está el mando ahora
            const float y = yOf (*info, studio.getControlValue (track, id));
            const float dashes[] = { 5.0f, 5.0f };
            g.setColour (ui::Colours::textDim);
            g.drawDashedLine ({ 0.0f, y, width, y }, dashes, 2, 1.2f);
        }
        else
        {
            juce::Path curve;
            const float firstY = yOf (*info, points.front().value);
            curve.startNewSubPath (std::min (0.0f, xOf (points.front().position)), firstY);
            for (size_t i = 0; i < points.size(); ++i)
            {
                const float x = xOf (points[i].position), y = yOf (*info, points[i].value);
                if (info->shape == studio::AutomationShape::stepped && i > 0)
                    curve.lineTo (x, yOf (*info, points[i - 1].value));
                curve.lineTo (x, y);
            }
            const float lastY = yOf (*info, points.back().value);
            curve.lineTo (std::max (width, xOf (points.back().position)), lastY);

            auto fill = curve;
            fill.lineTo (std::max (width, xOf (points.back().position)), height);
            fill.lineTo (std::min (0.0f, xOf (points.front().position)), height);
            fill.closeSubPath();
            g.setColour (colour.withAlpha (0.10f));
            g.fillPath (fill);
            g.setColour (colour.withAlpha (on ? 0.95f : 0.6f));
            g.strokePath (curve, juce::PathStrokeType (1.8f));

            for (size_t i = 0; i < points.size(); ++i)
            {
                const float x = xOf (points[i].position);
                if (x < -10.0f || x > width + 10.0f)
                    continue;
                const bool hot = static_cast<int> (i) == dragged || static_cast<int> (i) == hovered;
                const auto dot = juce::Rectangle<float> (hot ? 11.0f : 8.0f, hot ? 11.0f : 8.0f).withCentre ({ x, yOf (*info, points[i].value) });
                g.setColour (ui::Colours::recess);
                g.fillEllipse (dot);
                g.setColour (hot ? ui::Colours::text : colour);
                g.drawEllipse (dot, 1.8f);
            }
        }

        // Qué mando es (y si está apagada)
        g.setFont (ui::makeFont (12.0f, true));
        auto title = info->name + (on ? juce::String() : u ("  (apagada)"));
        if (points.empty())
            title << u ("  ·  haz clic para poner un punto");
        const auto tag = juce::Rectangle<float> (6.0f, 3.0f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), title) + 14.0f, 17.0f);
        g.setColour (ui::Colours::panel.withAlpha (0.92f));
        g.fillRoundedRectangle (tag, 4.0f);
        g.setColour (colour);
        g.drawText (title, tag, juce::Justification::centred, false);

        // Valor del punto que se toca
        const int active = dragged >= 0 ? dragged : hovered;
        if (juce::isPositiveAndBelow (active, static_cast<int> (points.size())))
        {
            const auto& p = points[static_cast<size_t> (active)];
            const auto text = studio::StudioEngine::formatAutomation (*info, p.value);
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 12.0f;
            const float x = juce::jlimit (0.0f, std::max (0.0f, width - w), xOf (p.position) + 10.0f);
            const float y = juce::jlimit (0.0f, height - 18.0f, yOf (*info, p.value) - 20.0f);
            g.setColour (ui::Colours::panel.withAlpha (0.95f));
            g.fillRoundedRectangle (x, y, w, 18.0f, 4.0f);
            g.setColour (ui::Colours::text);
            g.drawText (text, juce::Rectangle<float> (x, y, w, 18.0f), juce::Justification::centred, false);
        }
    }

    void AutomationEditor::mouseMove (const juce::MouseEvent& e)
    {
        const int now = pointAt (e.position);
        if (now != hovered)
        {
            hovered = now;
            setMouseCursor (now >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::CrosshairCursor);
            repaint();
        }
    }

    void AutomationEditor::mouseExit (const juce::MouseEvent&)
    {
        if (std::exchange (hovered, -1) >= 0)
            repaint();
    }

    void AutomationEditor::mouseDown (const juce::MouseEvent& e)
    {
        if (onSelect)
            onSelect();
        const auto info = studio.describeAutomation (track, id);
        if (! info || locked())
            return;
        const int point = pointAt (e.position);
        if (e.mods.isPopupMenu())
        {
            showMenu (point);
            return;
        }
        editing = shownPoints();
        added = point < 0;
        moved = false;
        dragged = point >= 0 ? point : studio::setAutomationPoint (editing, positionAt (e.position.x, e.mods.isShiftDown()), valueAt (*info, e.position.y));
        repaint();
    }

    void AutomationEditor::mouseDrag (const juce::MouseEvent& e)
    {
        const auto info = studio.describeAutomation (track, id);
        if (dragged < 0 || ! info || (! moved && e.getDistanceFromDragStart() < 3))
            return;
        moved = true;
        studio::moveAutomationPoint (editing, dragged, positionAt (e.position.x, e.mods.isShiftDown()), valueAt (*info, e.position.y));
        repaint();
    }

    void AutomationEditor::mouseUp (const juce::MouseEvent&)
    {
        if (dragged < 0)
            return;
        dragged = -1;
        if (added || moved)
            commit (std::move (editing), added ? u ("Poner un punto de automatización") : u ("Mover un punto de automatización"));
        editing.clear();
        repaint();
    }

    void AutomationEditor::mouseDoubleClick (const juce::MouseEvent& e)
    {
        // El primer clic en un hueco ya puso el punto: el doble clic solo quita uno que estaba antes
        if (added || locked())
            return;
        auto points = shownPoints();
        if (const int point = pointAt (e.position); point >= 0)
        {
            points.erase (points.begin() + point);
            hovered = -1;
            commit (std::move (points), u ("Quitar un punto de automatización"));
        }
    }

    void AutomationEditor::commit (std::vector<studio::AutomationPoint> points, const juce::String& description)
    {
        studio.setAutomationPoints (track, id, std::move (points), description);
        repaint();
    }

    void AutomationEditor::askValue (int point)
    {
        const auto info = studio.describeAutomation (track, id);
        const auto points = shownPoints();
        if (! info || ! juce::isPositiveAndBelow (point, static_cast<int> (points.size())))
            return;
        // Volumen y envíos se escriben en dB; los porcentajes, de 0 a 100; lo demás, en su unidad
        const bool gain = info->unit == "gain", percent = info->unit == "%" || info->unit == "pan";
        const double now = points[static_cast<size_t> (point)].value;
        const double shown = gain ? juce::Decibels::gainToDecibels (now, -60.0) : percent ? now * 100.0 : now;
        auto* window = new juce::AlertWindow (info->name, gain ? u ("Valor en dB:") : percent ? u ("Valor en %:") : u ("Valor") + (info->unit.isNotEmpty() ? " (" + info->unit + "):" : juce::String (":")),
                                              juce::MessageBoxIconType::NoIcon, this);
        window->addTextEditor ("value", juce::String (shown, 2).replaceCharacter ('.', ','));
        window->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<AutomationEditor> safe (this);
        const auto position = points[static_cast<size_t> (point)].position;
        const auto target = id;
        const int targetTrack = track;
        window->enterModalState (true, juce::ModalCallbackFunction::create ([=] (int ok)
        {
            const auto text = window->getTextEditorContents ("value").trim().replaceCharacter (',', '.');
            if (ok == 0 || safe == nullptr || ! text.containsAnyOf ("0123456789") || safe->track != targetTrack || ! (safe->id == target))
                return;
            const double typed = text.getDoubleValue();
            auto edited = safe->shownPoints();
            for (auto& p : edited)
                if (p.position == position)
                    p.value = static_cast<float> (gain ? juce::Decibels::decibelsToGain (typed, -60.0) : percent ? typed / 100.0 : typed);
            safe->commit (std::move (edited), u ("Mover un punto de automatización"));
        }), true);
        if (auto* editor = window->getTextEditor ("value"))
        {
            editor->selectAll();
            editor->grabKeyboardFocus();
        }
    }

    void AutomationEditor::showMenu (int point)
    {
        const auto* lane = studio.findAutomation (track, id);
        const auto info = studio.describeAutomation (track, id);
        if (! info)
            return;
        juce::PopupMenu m;
        m.addSectionHeader (info->name);
        if (point >= 0)
        {
            if (info->choices.isEmpty())
                m.addItem (1, u ("Escribir el valor del punto..."));
            m.addItem (2, u ("Quitar el punto (doble clic)"));
            m.addSeparator();
        }
        const auto sel = std::pair (studio.getLoopStart(), studio.getLoopEnd());
        m.addItem (3, u ("Quitar los puntos del tramo del bucle"), lane != nullptr && sel.second > sel.first);
        m.addItem (4, lane != nullptr && ! lane->enabled ? u ("Encender la curva") : u ("Apagar la curva (el mando vuelve a ser manual)"), lane != nullptr);
        m.addItem (5, u ("Borrar la curva entera"), lane != nullptr);
        m.addSeparator();
        m.addItem (6, u ("Volver a ver las tomas"));
        juce::Component::SafePointer<AutomationEditor> safe (this);
        const auto position = point >= 0 ? shownPoints()[static_cast<size_t> (point)].position : std::int64_t { -1 };
        m.showMenuAsync (juce::PopupMenu::Options(), [safe, position, sel] (int r)
        {
            if (safe == nullptr || r == 0)
                return;
            auto& e = *safe;
            auto points = e.shownPoints();
            const auto* now = e.studio.findAutomation (e.track, e.id);
            if (r == 1 || r == 2)
            {
                const auto it = std::find_if (points.begin(), points.end(), [position] (const auto& p) { return p.position == position; });
                if (it == points.end())
                    return;
                if (r == 1)
                    e.askValue (static_cast<int> (it - points.begin()));
                else
                {
                    points.erase (it);
                    e.commit (std::move (points), u ("Quitar un punto de automatización"));
                }
            }
            else if (r == 3)
            {
                const auto before = points.size();
                std::erase_if (points, [sel] (const auto& p) { return p.position >= sel.first && p.position < sel.second; });
                if (points.size() != before)
                    e.commit (std::move (points), u ("Quitar puntos de automatización"));
            }
            else if (r == 4 && now != nullptr)
                e.studio.setAutomationEnabled (e.track, e.id, ! now->enabled);
            else if (r == 5)
                e.commit ({}, u ("Borrar la curva de automatización"));
            else if (r == 6 && e.onHide)
                e.onHide();
        });
    }
}
