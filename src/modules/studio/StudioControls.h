#pragma once

#include "i18n/I18n.h"
#include "studio/StudioEngine.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iterator>

namespace amt::modules
{
    // Piezas que comparten las pistas y el mezclador del Estudio

    inline const studio::AutomationId volumeId { studio::AutomationTarget::volume, 0, {} };
    inline const studio::AutomationId panId    { studio::AutomationTarget::pan, 0, {} };
    inline const studio::AutomationId muteId   { studio::AutomationTarget::mute, 0, {} };

    /** Color de un grupo de pistas o de tomas. */
    inline juce::Colour groupColour (int groupId)
    {
        const juce::uint32 palette[] = { 0xff55b7a8, 0xffe0a040, 0xff9a7ad0, 0xffd0605a, 0xff5a9ad8, 0xff93b850, 0xffd078a8, 0xffc8c060 };
        return juce::Colour (palette[static_cast<size_t> (std::abs (groupId)) % std::size (palette)]);
    }

    constexpr float silentLevel = 1.0e-3f;     // -60 dB: por debajo, el medidor está vacío

    inline void styleToggleButton (juce::TextButton& b, const juce::String& tooltip)
    {
        b.setClickingTogglesState (true);
        b.setWantsKeyboardFocus (false);
        b.setTooltip (tooltip);
    }

    inline void drawMeter (juce::Graphics& g, juce::Rectangle<float> area, float level)
    {
        ui::drawRecess (g, area, 2.0f);
        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        const float norm = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        auto fill = area.reduced (1.5f);
        fill = fill.removeFromBottom (fill.getHeight() * norm);
        const auto colour = level >= 0.99f ? ui::Colours::bad : (db > -6.0f ? ui::Colours::warning : ui::Colours::good);
        g.setColour (colour);
        g.fillRect (fill);
    }

    /** Mando de la mesa: el botón derecho abre su menú (automatización) en vez de moverlo. */
    class MixSlider final : public juce::Slider
    {
    public:
        using juce::Slider::Slider;
        std::function<void()> onMenu;

        void mouseDown (const juce::MouseEvent& e) override
        {
            menu = e.mods.isPopupMenu() && onMenu != nullptr;
            if (menu)
                onMenu();
            else
                juce::Slider::mouseDown (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override { if (! menu) juce::Slider::mouseDrag (e); }
        void mouseUp (const juce::MouseEvent& e) override   { if (! menu) juce::Slider::mouseUp (e); }

    private:
        bool menu = false;
    };

    /** Une un mando con el motor: gestos, deshacer y automatización. */
    inline void connectSlider (juce::Slider& slider, studio::StudioEngine& studio, std::function<int()> track, const studio::AutomationId& id)
    {
        slider.onDragStart = [&studio, track, id] { studio.beginControlGesture (track(), id); };
        slider.onDragEnd = [&studio, track, id] { studio.endControlGesture (track(), id); };
        slider.onValueChange = [&studio, &slider, track, id] { studio.moveControl (track(), id, static_cast<float> (slider.getValue())); };
    }

    /** Lo pone donde está de verdad (lo mueven también la automatización y deshacer). Apagado si manda una curva. */
    inline void syncSlider (juce::Slider& slider, const studio::StudioEngine& studio, int track, const studio::AutomationId& id)
    {
        if (! slider.isMouseButtonDown())
            slider.setValue (studio.getControlValue (track, id), juce::dontSendNotification);
        const float alpha = studio.isAutomated (track, id) && ! studio.isAutomationWrite() ? 0.55f : 1.0f;
        if (std::abs (slider.getAlpha() - alpha) > 0.01f)
            slider.setAlpha (alpha);
    }

    inline void setUpVolume (juce::Slider& volume, juce::Component* popupParent)
    {
        volume.setRange (0.0, 1.5, 0.0);
        volume.setSkewFactorFromMidPoint (0.6);
        volume.setDoubleClickReturnValue (true, 0.8);
        volume.textFromValueFunction = [] (double v) { return juce::Decibels::toString (juce::Decibels::gainToDecibels (v), 1); };
        volume.setPopupDisplayEnabled (true, true, popupParent);
        volume.setTooltip (ui::utf8 ("Volumen (doble clic: valor inicial; botón derecho: automatizarlo)"));
    }

    inline void setUpPan (juce::Slider& pan, juce::Component* popupParent)
    {
        pan.setRange (-1.0, 1.0, 0.0);
        pan.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.textFromValueFunction = [] (double v)
        {
            if (std::abs (v) < 0.01) return ui::utf8 ("Centro");
            return (v < 0 ? ui::utf8 ("Izq. ") : ui::utf8 ("Der. ")) + juce::String (juce::roundToInt (std::abs (v) * 100.0)) + " %";
        };
        pan.setPopupDisplayEnabled (true, true, popupParent);
        pan.setTooltip (ui::utf8 ("Panorama (botón derecho: automatizarlo)"));
    }

    /** Tempo del transporte: se arrastra arriba y abajo (de uno en uno; con Mayús, décimas) o se escribe con doble clic. */
    class TempoBox final : public juce::Label
    {
    public:
        TempoBox()
        {
            setEditable (true, true, false);
            setJustificationType (juce::Justification::centred);
            setFont (ui::displayFont (21.0f));
            setColour (juce::Label::textColourId, ui::Colours::amber);
            setColour (juce::Label::backgroundColourId, ui::Colours::recess);
            setColour (juce::Label::outlineColourId, ui::Colours::outline);
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
            setValue (100.0);
            onTextChange = [this]
            {
                const double typed = getText().trim().replaceCharacter (',', '.').getDoubleValue();
                const bool good = typed >= studio::TempoMap::minBpm && typed <= studio::TempoMap::maxBpm;
                commit (good ? typed : value);
            };
        }
        std::function<void (double)> onChange;

        double getValue() const noexcept { return value; }
        void setValue (double bpm)
        {
            value = bpm;
            if (! dragging && ! isBeingEdited())
                show (bpm);
        }

        void mouseDown (const juce::MouseEvent&) override { from = value; }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! isEnabled() || e.mods.isPopupMenu() || std::abs (e.getDistanceFromDragStartY()) < 3)
                return;
            dragging = true;
            const double step = e.mods.isShiftDown() ? 0.1 : 1.0;
            const double moved = std::round (-e.getDistanceFromDragStartY() / 3.0) * step;
            shown = std::clamp (e.mods.isShiftDown() ? from + moved : std::round (from + moved), studio::TempoMap::minBpm, studio::TempoMap::maxBpm);
            show (shown);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            // Una vez, al soltar: cambiar el tempo mueve las notas y estira el audio
            if (std::exchange (dragging, false))
                commit (shown);
            else
                juce::Label::mouseUp (e);
        }

    private:
        void show (double bpm)
        {
            setText (juce::String (bpm, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".").replaceCharacter ('.', ','), juce::dontSendNotification);
        }
        void commit (double bpm)
        {
            show (bpm);
            if (std::abs (bpm - value) > 0.001 && onChange != nullptr)
                onChange (bpm);
        }

        double value = 100.0, from = 100.0, shown = 100.0;
        bool dragging = false;
    };

    /** Borde que se arrastra para repartir el sitio. */
    class Splitter final : public juce::Component
    {
    public:
        Splitter (bool isVertical, std::function<int()> size, std::function<void (int)> resize)
            : vertical (isVertical), getSize (std::move (size)), setSize_ (std::move (resize))
        {
            setMouseCursor (vertical ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::LeftRightResizeCursor);
        }
        std::function<bool()> mirrored;      // lo que cambia de tamaño está a la izquierda
        void mouseDown (const juce::MouseEvent&) override { from = getSize(); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            // Desde la pantalla: el borde se mueve con el arrastre
            const auto moved = e.getScreenPosition() - e.getMouseDownScreenPosition();
            const int growth = vertical ? moved.y : moved.x;
            setSize_ (mirrored && mirrored() ? from + growth : from - growth);
        }
        void paint (juce::Graphics& g) override
        {
            g.setColour (ui::Colours::brassDark.withAlpha (isMouseOverOrDragging() ? 0.9f : 0.35f));
            const auto area = getLocalBounds().toFloat();
            if (vertical)
                g.fillRoundedRectangle (area.withSizeKeepingCentre (46.0f, 3.0f), 1.5f);
            else
                g.fillRoundedRectangle (area.withSizeKeepingCentre (3.0f, 46.0f), 1.5f);
        }
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override  { repaint(); }

    private:
        const bool vertical;
        std::function<int()> getSize;
        std::function<void (int)> setSize_;
        int from = 0;
    };
}
