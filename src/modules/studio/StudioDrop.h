#pragma once

#include "modules/studio/BrowserPanel.h"
#include "ui/AmtLookAndFeel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace amt::modules
{
    /** Qué pasará si se suelta aquí lo que se está arrastrando. Se enseña antes de soltar. */
    struct DropPlan
    {
        enum class Where
        {
            nowhere,
            track,          // se aplica a la pista
            clip,           // solo a la toma que hay debajo ('clip')
            newTrack,
            before, after,  // pistas: a un lado de esta
            inside          // pistas: en la carpeta o el bus, o a las órdenes del VCA
        };
        Where where = Where::nowhere;
        juce::String text;
        std::int64_t position = -1;     // dónde empieza en la canción (-1: no depende del sitio)
        int clip = -1;

        bool valid() const noexcept { return where != Where::nowhere; }
    };

    /** Pistas que se arrastran, por Track::id. */
    struct TrackDrag
    {
        std::vector<int> ids;

        juce::var toVar() const
        {
            juce::DynamicObject::Ptr o = new juce::DynamicObject();
            juce::Array<juce::var> list;
            for (const int id : ids)
                list.add (id);
            o->setProperty ("amtTracks", list);
            return o.get();
        }
        static std::optional<TrackDrag> fromVar (const juce::var& v)
        {
            const auto* list = v.getProperty ("amtTracks", {}).getArray();
            if (list == nullptr || list->isEmpty())
                return std::nullopt;
            TrackDrag drag;
            for (const auto& id : *list)
                drag.ids.push_back (id);
            return drag;
        }
    };

    /** Un pedal que se arrastra: de qué pista (Track::id, o 0 el máster) y cuál. */
    struct PedalDrag
    {
        int trackId = 0, uid = 0;
        juce::String name;

        juce::var toVar() const
        {
            juce::DynamicObject::Ptr o = new juce::DynamicObject();
            o->setProperty ("amtPedal", uid);
            o->setProperty ("track", trackId);
            o->setProperty ("name", name);
            return o.get();
        }
        static std::optional<PedalDrag> fromVar (const juce::var& v)
        {
            if (! v.hasProperty ("amtPedal"))
                return std::nullopt;
            return PedalDrag { v.getProperty ("track", 0), v.getProperty ("amtPedal", 0), v.getProperty ("name", {}).toString() };
        }
    };

    /** Lo que se ve bajo el ratón al arrastrar: un nombre sobre un fondo opaco. */
    inline juce::ScaledImage dragImage (const juce::String& text)
    {
        const auto font = ui::makeFont (14.0f, true);
        const int width = std::min (320, juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, text)) + 24);
        juce::Image image (juce::Image::ARGB, width, 28, true);
        juce::Graphics g (image);
        g.setColour (ui::Colours::panelRaised);
        g.fillRoundedRectangle (image.getBounds().toFloat().reduced (1.0f), 5.0f);
        g.setColour (ui::Colours::brass);
        g.drawRoundedRectangle (image.getBounds().toFloat().reduced (1.0f), 5.0f, 1.2f);
        g.setColour (ui::Colours::text);
        g.setFont (font);
        g.drawText (text, image.getBounds().reduced (10, 0), juce::Justification::centredLeft, true);
        return juce::ScaledImage (image);
    }

    /** El cartel que dice qué va a pasar, dentro de 'area'. */
    inline void drawDropText (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& text)
    {
        if (text.isEmpty())
            return;
        const auto font = ui::makeFont (13.0f, true);
        const int width = std::min (area.getWidth(), juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, text)) + 20);
        const auto box = area.withSizeKeepingCentre (width, std::min (22, area.getHeight()));
        g.setColour (ui::Colours::verdigris.darker (0.55f).withAlpha (0.95f));
        g.fillRoundedRectangle (box.toFloat(), 4.0f);
        g.setColour (juce::Colours::white);
        g.setFont (font);
        g.drawFittedText (text, box.reduced (6, 0), juce::Justification::centred, 1, 0.7f);
    }
}
