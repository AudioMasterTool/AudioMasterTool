#include "modules/tuner/TunerMeter.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <cmath>
#include <numbers>

namespace amt::modules
{
    namespace
    {
        constexpr float halfSweep = 0.80f * std::numbers::pi_v<float> / 2.0f; // ±72°

        float angleForCents (double cents)
        {
            return static_cast<float> (juce::jlimit (-50.0, 50.0, cents) / 50.0) * halfSweep;
        }
    }

    juce::Colour TunerMeter::colourForCents (double cents)
    {
        const double a = std::abs (cents);
        if (a <= inTuneCents) return ui::Colours::good;
        if (a <= 15.0)        return ui::Colours::warning;
        return ui::Colours::bad;
    }

    void TunerMeter::setState (const State& newState)
    {
        state = newState;
        repaint();
    }

    void TunerMeter::paint (juce::Graphics& g)
    {
        using namespace ui;

        const auto face = getLocalBounds().toFloat().reduced (6.0f);
        drawDisplayWindow (g, face, 18.0f);

        auto area = face.reduced (34.0f, 26.0f);

        // Geometría del arco: centro por debajo para que el arco ocupe la parte alta.
        const float radius = juce::jmin (area.getWidth() * 0.48f, area.getHeight() * 0.86f);
        const juce::Point<float> centre { area.getCentreX(), area.getY() + radius + 8.0f };

        auto arcPath = [&] (double fromCents, double toCents, float r)
        {
            juce::Path p;
            p.addCentredArc (centre.x, centre.y, r, r, 0.0f, angleForCents (fromCents), angleForCents (toCents), true);
            return p;
        };

        // Zonas de color
        auto drawBand = [&] (double fromCents, double toCents, juce::Colour colour)
        {
            g.setColour (colour);
            g.strokePath (arcPath (fromCents, toCents, radius - 3.0f),
                          juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        };
        drawBand (-50.0, -15.0, Colours::bad.withAlpha (0.55f));
        drawBand (-15.0, -inTuneCents, Colours::warning.withAlpha (0.55f));
        drawBand (inTuneCents, 15.0, Colours::warning.withAlpha (0.55f));
        drawBand (15.0, 50.0, Colours::bad.withAlpha (0.55f));
        {
            auto good = arcPath (-inTuneCents, inTuneCents, radius - 3.0f);
            juce::DropShadow (Colours::good.withAlpha (0.6f), 8, {}).drawForPath (g, good);
            g.setColour (Colours::good);
            g.strokePath (good, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        }

        // Escala: marcas cada 5 cents, números cada 10
        g.setFont (displayFont (14.0f));
        for (int c = -50; c <= 50; c += 5)
        {
            const bool major = c % 10 == 0;
            const float angle = angleForCents (c);
            const auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
            const auto inner = centre + dir * (radius - (major ? 22.0f : 15.0f));
            const auto outer = centre + dir * (radius - 8.0f);
            g.setColour (Colours::brassLight.withAlpha (major ? 0.85f : 0.45f));
            g.drawLine ({ inner, outer }, c == 0 ? 2.6f : (major ? 1.6f : 1.0f));

            if (major)
            {
                const auto labelPos = centre + dir * (radius - 36.0f);
                g.setColour (Colours::brass.withAlpha (0.9f));
                g.drawText (c > 0 ? "+" + juce::String (c) : juce::String (c),
                            juce::Rectangle<float> (36.0f, 16.0f).withCentre (labelPos),
                            juce::Justification::centred);
            }
        }

        // Aguja
        const auto stateColour = state.hasPitch ? colourForCents (state.cents) : Colours::textDim;
        const float angle = angleForCents (state.hasPitch ? state.cents : 0.0);
        const auto dir  = juce::Point<float> (std::sin (angle), -std::cos (angle));
        const auto perp = juce::Point<float> (dir.y * -1.0f, dir.x);
        const auto tip  = centre + dir * (radius - 10.0f);
        const auto base = centre - dir * 14.0f;

        juce::Path needle;
        needle.startNewSubPath (base + perp * 4.5f);
        needle.lineTo (tip + perp * 0.8f);
        needle.lineTo (tip - perp * 0.8f);
        needle.lineTo (base - perp * 4.5f);
        needle.closeSubPath();

        juce::DropShadow (juce::Colours::black.withAlpha (0.7f), 5, { 2, 3 }).drawForPath (g, needle);
        if (state.hasPitch)
            juce::DropShadow (stateColour.withAlpha (0.6f), 10, {}).drawForPath (g, needle);
        g.setColour (state.hasPitch ? Colours::copper.brighter (0.25f) : Colours::copper.darker (0.3f));
        g.fillPath (needle);

        // Ventana de lectura (tapa la parte baja de la aguja, como en un instrumento real)
        const auto window = juce::Rectangle<float> (juce::jmax (180.0f, radius * 0.92f), juce::jmax (90.0f, radius * 0.5f))
                                .withCentre ({ centre.x, centre.y - radius * 0.37f });
        drawRecess (g, window, 10.0f);
        g.setColour (Colours::brassDark);
        g.drawRoundedRectangle (window, 10.0f, 1.5f);

        auto readout = window.reduced (12.0f, 6.0f);
        auto detailArea = readout.removeFromBottom (juce::jmax (22.0f, readout.getHeight() * 0.26f));
        const float noteHeight = readout.getHeight();

        if (state.hasPitch)
        {
            const auto noteFont = displayFont (noteHeight * 1.08f);
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText (noteFont, state.note, 0.0f, 0.0f);
            const float noteWidth = glyphs.getBoundingBox (0, -1, true).getWidth();
            const auto noteBox = readout.withSizeKeepingCentre (noteWidth + 6.0f, readout.getHeight());

            drawGlowText (g, state.note, noteBox, noteFont, stateColour, juce::Justification::centred, 16.0f, 0.7f);
            drawGlowText (g, state.octave,
                          juce::Rectangle<float> (noteHeight * 0.6f, noteHeight * 0.45f)
                              .withPosition (noteBox.getRight() + 2.0f, noteBox.getBottom() - noteHeight * 0.48f),
                          displayFont (noteHeight * 0.42f), stateColour.withAlpha (0.85f),
                          juce::Justification::centredLeft, 8.0f, 0.5f);

            g.setColour (Colours::amber.withAlpha (0.85f));
            g.setFont (displayFont (juce::jmin (19.0f, detailArea.getHeight() * 0.85f)));
            g.drawText (state.detail, detailArea, juce::Justification::centred);
        }
        else
        {
            g.setColour (Colours::textDim);
            g.setFont (makeFont (17.0f));
            g.drawText (ui::utf8 ("Toca una nota"), window, juce::Justification::centred);
        }

        // Eje
        g.setColour (Colours::recess);
        g.fillEllipse (juce::Rectangle<float> (30.0f, 30.0f).withCentre (centre));
        drawBrassRing (g, juce::Rectangle<float> (26.0f, 26.0f).withCentre (centre), 5.0f);
        drawRivet (g, centre, 6.0f);
    }
}
