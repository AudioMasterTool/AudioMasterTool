#include "ui/Drawing.h"
#include "ui/AmtLookAndFeel.h"

#include <cmath>
#include <numbers>

namespace amt::ui
{
    void drawPageBackground (juce::Graphics& g, juce::Rectangle<float> area)
    {
        g.setColour (Colours::background);
        g.fillRect (area);

        // Luz cálida desde arriba a la izquierda.
        juce::ColourGradient glow (Colours::backgroundHi, area.getX() + area.getWidth() * 0.3f, area.getY() + area.getHeight() * 0.2f,
                                   Colours::background, area.getRight(), area.getBottom(), true);
        g.setGradientFill (glow);
        g.fillRect (area);

        // Viñeta.
        juce::ColourGradient vignette (juce::Colours::transparentBlack, area.getCentreX(), area.getCentreY(),
                                       juce::Colours::black.withAlpha (0.35f), area.getX(), area.getY(), true);
        g.setGradientFill (vignette);
        g.fillRect (area);
    }

    juce::ColourGradient brassGradient (juce::Rectangle<float> area, bool pressed)
    {
        juce::ColourGradient grad (pressed ? Colours::brass : Colours::brassLight, area.getX(), area.getY(),
                                   pressed ? Colours::brassLight.darker (0.2f) : Colours::brassDark, area.getX(), area.getBottom(), false);
        grad.addColour (0.45, pressed ? Colours::brass.darker (0.15f) : Colours::brass);
        return grad;
    }

    void drawRivet (juce::Graphics& g, juce::Point<float> centre, float radius)
    {
        const auto r = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre);

        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (r.translated (0.0f, 0.8f).expanded (0.6f));

        juce::ColourGradient grad (Colours::brassLight, centre.x - radius * 0.4f, centre.y - radius * 0.5f,
                                   Colours::brassDark.darker (0.3f), centre.x + radius, centre.y + radius, true);
        g.setGradientFill (grad);
        g.fillEllipse (r);

        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillEllipse (juce::Rectangle<float> (radius * 0.6f, radius * 0.5f)
                           .withCentre ({ centre.x - radius * 0.3f, centre.y - radius * 0.35f }));
    }

    void drawPlate (juce::Graphics& g, juce::Rectangle<float> area, bool rivets, float corner)
    {
        juce::Path shape;
        shape.addRoundedRectangle (area, corner);

        juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 12, { 0, 4 }).drawForPath (g, shape);

        juce::ColourGradient fill (Colours::panelRaised, area.getX(), area.getY(),
                                   Colours::panel, area.getX(), area.getBottom(), false);
        g.setGradientFill (fill);
        g.fillPath (shape);

        // Brillo del canto superior.
        g.setColour (Colours::brassLight.withAlpha (0.09f));
        g.drawLine (area.getX() + corner, area.getY() + 1.0f, area.getRight() - corner, area.getY() + 1.0f, 1.0f);

        g.setColour (Colours::brassDark.withAlpha (0.75f));
        g.strokePath (shape, juce::PathStrokeType (1.0f));

        if (rivets && area.getWidth() > 60.0f && area.getHeight() > 40.0f)
        {
            const float inset = juce::jmax (8.0f, corner * 0.9f);
            const float radius = 2.6f;
            drawRivet (g, { area.getX() + inset, area.getY() + inset }, radius);
            drawRivet (g, { area.getRight() - inset, area.getY() + inset }, radius);
            drawRivet (g, { area.getX() + inset, area.getBottom() - inset }, radius);
            drawRivet (g, { area.getRight() - inset, area.getBottom() - inset }, radius);
        }
    }

    void drawRecess (juce::Graphics& g, juce::Rectangle<float> area, float corner)
    {
        juce::Path shape;
        shape.addRoundedRectangle (area, corner);

        g.setColour (Colours::recess);
        g.fillPath (shape);

        // Sombra interior en la parte de arriba.
        {
            const juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (shape);
            juce::ColourGradient shade (juce::Colours::black.withAlpha (0.55f), area.getX(), area.getY(),
                                        juce::Colours::transparentBlack, area.getX(), area.getY() + 10.0f, false);
            g.setGradientFill (shade);
            g.fillRect (area.withHeight (10.0f));
        }

        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.strokePath (shape, juce::PathStrokeType (1.0f));

        // Canto inferior iluminado.
        g.setColour (Colours::brassLight.withAlpha (0.10f));
        g.drawLine (area.getX() + corner, area.getBottom() + 0.5f, area.getRight() - corner, area.getBottom() + 0.5f, 1.0f);
    }

    void drawDisplayWindow (juce::Graphics& g, juce::Rectangle<float> area, float corner)
    {
        juce::Path bezel;
        bezel.addRoundedRectangle (area, corner);
        juce::DropShadow (juce::Colours::black.withAlpha (0.6f), 14, { 0, 5 }).drawForPath (g, bezel);

        g.setGradientFill (brassGradient (area));
        g.fillPath (bezel);
        g.setColour (Colours::brassDark.darker (0.4f));
        g.strokePath (bezel, juce::PathStrokeType (1.0f));

        const auto glass = area.reduced (5.0f);
        juce::Path glassPath;
        glassPath.addRoundedRectangle (glass, juce::jmax (2.0f, corner - 4.0f));

        juce::ColourGradient glassFill (juce::Colour (0xff22140a), glass.getCentreX(), glass.getCentreY(),
                                        juce::Colour (0xff070504), glass.getX(), glass.getY(), true);
        g.setGradientFill (glassFill);
        g.fillPath (glassPath);

        // Reflejo del cristal.
        {
            const juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (glassPath);
            juce::ColourGradient shine (juce::Colours::white.withAlpha (0.07f), glass.getX(), glass.getY(),
                                        juce::Colours::transparentWhite, glass.getX(), glass.getCentreY(), false);
            g.setGradientFill (shine);
            g.fillRect (glass.withHeight (glass.getHeight() * 0.5f));
        }

        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.strokePath (glassPath, juce::PathStrokeType (1.5f));
    }

    void drawBrassRing (juce::Graphics& g, juce::Rectangle<float> circle, float thickness)
    {
        juce::Path ring;
        ring.addEllipse (circle);
        ring.addEllipse (circle.reduced (thickness));
        ring.setUsingNonZeroWinding (false);

        g.setGradientFill (brassGradient (circle));
        g.fillPath (ring);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawEllipse (circle.reduced (thickness), 1.0f);
    }

    void drawGlowText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                       const juce::Font& font, juce::Colour colour, juce::Justification justification,
                       float glowRadius, float glowAlpha)
    {
        if (text.isEmpty() || area.isEmpty())
            return;

        juce::GlyphArrangement glyphs;
        glyphs.addFittedText (font, text, area.getX(), area.getY(), area.getWidth(), area.getHeight(),
                              justification, 1, 0.6f);
        juce::Path path;
        glyphs.createPath (path);

        if (glowRadius > 0.0f && glowAlpha > 0.0f)
        {
            juce::DropShadow (colour.withAlpha (glowAlpha), juce::roundToInt (glowRadius), {}).drawForPath (g, path);
            juce::DropShadow (colour.brighter (0.4f).withAlpha (glowAlpha * 0.6f),
                              juce::jmax (2, juce::roundToInt (glowRadius * 0.3f)), {}).drawForPath (g, path);
        }

        const auto bounds = path.getBounds();
        juce::ColourGradient core (colour.brighter (0.55f), bounds.getCentreX(), bounds.getY(),
                                   colour, bounds.getCentreX(), bounds.getBottom(), false);
        g.setGradientFill (core);
        g.fillPath (path);
    }

    void drawBrassText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> area,
                        const juce::Font& font, juce::Justification justification, bool glow)
    {
        if (text.isEmpty() || area.isEmpty())
            return;

        juce::GlyphArrangement glyphs;
        glyphs.addFittedText (font, text, area.getX(), area.getY(), area.getWidth(), area.getHeight(),
                              justification, 1, 0.7f);
        juce::Path path;
        glyphs.createPath (path);

        if (glow)
            juce::DropShadow (Colours::amber.withAlpha (0.35f), 18, {}).drawForPath (g, path);
        juce::DropShadow (juce::Colours::black.withAlpha (0.8f), 3, { 0, 2 }).drawForPath (g, path);

        const auto b = path.getBounds();
        juce::ColourGradient grad (Colours::brassLight.brighter (0.15f), b.getX(), b.getY(),
                                   Colours::brassDark, b.getX(), b.getBottom(), false);
        grad.addColour (0.5, Colours::brass);
        grad.addColour (0.62, Colours::brassLight);
        g.setGradientFill (grad);
        g.fillPath (path);
    }

    void drawLamp (juce::Graphics& g, juce::Rectangle<float> circle, juce::Colour colour, float level)
    {
        level = juce::jlimit (0.0f, 1.0f, level);
        const float bezel = juce::jmax (2.5f, circle.getWidth() * 0.09f);
        const auto glass = circle.reduced (bezel);

        if (level > 0.01f)
        {
            juce::Path halo;
            halo.addEllipse (glass);
            juce::DropShadow (colour.withAlpha (0.75f * level), juce::roundToInt (circle.getWidth() * 0.35f), {})
                .drawForPath (g, halo);
        }

        drawBrassRing (g, circle, bezel);

        const auto off = juce::Colour (0xff1f1812);
        const auto centreColour = off.interpolatedWith (colour.brighter (0.6f), level);
        const auto edgeColour = juce::Colour (0xff0a0806).interpolatedWith (colour.darker (0.5f), level);

        juce::ColourGradient fill (centreColour, glass.getCentreX(), glass.getCentreY() - glass.getHeight() * 0.1f,
                                   edgeColour, glass.getX(), glass.getY(), true);
        g.setGradientFill (fill);
        g.fillEllipse (glass);

        // Brillo especular.
        g.setColour (juce::Colours::white.withAlpha (0.18f + 0.12f * level));
        g.fillEllipse (glass.withSizeKeepingCentre (glass.getWidth() * 0.45f, glass.getHeight() * 0.25f)
                            .translated (-glass.getWidth() * 0.12f, -glass.getHeight() * 0.24f));
    }

    juce::Path makeGearPath (juce::Point<float> centre, float outerRadius, int teeth, float toothDepth, float holeRadius)
    {
        juce::Path gear;
        teeth = juce::jmax (4, teeth);

        const float rootRadius = outerRadius * (1.0f - toothDepth);
        const float step = juce::MathConstants<float>::twoPi / static_cast<float> (teeth);

        for (int i = 0; i < teeth; ++i)
        {
            const float a0 = static_cast<float> (i) * step;
            // Diente trapezoidal: base ancha en el radio interior, cara más estrecha fuera.
            const float points[4][2] = {
                { rootRadius,  a0 },
                { outerRadius, a0 + step * 0.12f },
                { outerRadius, a0 + step * 0.40f },
                { rootRadius,  a0 + step * 0.52f },
            };

            for (int p = 0; p < 4; ++p)
            {
                const float r = points[p][0];
                const float a = points[p][1];
                const juce::Point<float> pt (centre.x + r * std::sin (a), centre.y - r * std::cos (a));
                if (i == 0 && p == 0)
                    gear.startNewSubPath (pt);
                else
                    gear.lineTo (pt);
            }
        }
        gear.closeSubPath();

        if (holeRadius > 0.0f)
        {
            const float hole = outerRadius * holeRadius;
            gear.addEllipse (centre.x - hole, centre.y - hole, hole * 2.0f, hole * 2.0f);
            gear.setUsingNonZeroWinding (false);
        }

        return gear;
    }
}
