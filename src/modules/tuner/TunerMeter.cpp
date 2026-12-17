#include "modules/tuner/TunerMeter.h"
#include "ui/AmtLookAndFeel.h"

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

        auto area = getLocalBounds().toFloat().reduced (10.0f);
        g.setColour (Colours::panel);
        g.fillRoundedRectangle (area, 12.0f);
        area.reduce (20.0f, 16.0f);

        // Geometría del arco: centro por debajo para que el arco ocupe la parte alta.
        const float radius = juce::jmin (area.getWidth() * 0.48f, area.getHeight() * 0.82f);
        const juce::Point<float> centre { area.getCentreX(), area.getY() + radius + 10.0f };

        // Zonas de color del arco
        auto drawBand = [&] (double fromCents, double toCents, juce::Colour colour)
        {
            juce::Path p;
            p.addCentredArc (centre.x, centre.y, radius, radius, 0.0f,
                             angleForCents (fromCents), angleForCents (toCents), true);
            g.setColour (colour);
            g.strokePath (p, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        };
        drawBand (-50.0, -15.0, Colours::bad.withAlpha (0.45f));
        drawBand (-15.0, -inTuneCents, Colours::warning.withAlpha (0.45f));
        drawBand (-inTuneCents, inTuneCents, Colours::good.withAlpha (0.8f));
        drawBand (inTuneCents, 15.0, Colours::warning.withAlpha (0.45f));
        drawBand (15.0, 50.0, Colours::bad.withAlpha (0.45f));

        // Marcas cada 10 cents
        g.setFont (makeFont (12.0f));
        for (int c = -50; c <= 50; c += 10)
        {
            const float angle = angleForCents (c);
            const auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
            const auto inner = centre + dir * (radius - 16.0f);
            const auto outer = centre + dir * (radius - 6.0f);
            g.setColour (Colours::textDim);
            g.drawLine ({ inner, outer }, c == 0 ? 2.5f : 1.2f);

            const auto labelPos = centre + dir * (radius - 30.0f);
            g.drawText (c > 0 ? "+" + juce::String (c) : juce::String (c),
                        juce::Rectangle<float> (34.0f, 16.0f).withCentre (labelPos),
                        juce::Justification::centred);
        }

        // Aguja
        const auto needleColour = state.hasPitch ? colourForCents (state.cents) : Colours::outline;
        const float angle = angleForCents (state.hasPitch ? state.cents : 0.0);
        const auto dir = juce::Point<float> (std::sin (angle), -std::cos (angle));
        g.setColour (needleColour);
        g.drawLine ({ centre + dir * (radius * 0.45f), centre + dir * (radius - 4.0f) }, 4.0f);

        // Nota central
        auto noteArea = juce::Rectangle<float> (radius * 1.2f, radius * 0.55f)
                            .withCentre ({ centre.x, centre.y - radius * 0.22f });

        const juce::String noteText = state.hasPitch ? state.note : juce::String();
        const float noteHeight = noteArea.getHeight() * 0.9f;
        g.setColour (state.hasPitch ? needleColour : Colours::textDim);
        g.setFont (makeFont (noteHeight, true));

        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (g.getCurrentFont(), noteText, 0.0f, 0.0f);
        const float noteWidth = glyphs.getBoundingBox (0, -1, true).getWidth();
        const auto noteBox = noteArea.withSizeKeepingCentre (noteWidth + 4.0f, noteArea.getHeight());
        g.drawText (noteText, noteBox, juce::Justification::centred);

        if (state.hasPitch)
        {
            g.setFont (makeFont (noteHeight * 0.35f));
            g.drawText (state.octave,
                        juce::Rectangle<float> (noteHeight * 0.5f, noteHeight * 0.4f)
                            .withPosition (noteBox.getRight() + 2.0f, noteBox.getBottom() - noteHeight * 0.45f),
                        juce::Justification::centredLeft);
        }

        // Detalle
        g.setColour (Colours::textDim);
        g.setFont (makeFont (16.0f));
        g.drawText (state.hasPitch ? state.detail : juce::String ("Toca una nota"),
                    juce::Rectangle<float> (area.getWidth(), 24.0f).withCentre ({ centre.x, centre.y + 4.0f }),
                    juce::Justification::centred);
    }
}
