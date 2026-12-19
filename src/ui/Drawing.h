#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt::ui
{
    /** Fondo de página: degradado radial cálido con viñeta. */
    void drawPageBackground (juce::Graphics&, juce::Rectangle<float> area);

    /** Placa metálica elevada (panel) con borde de latón y, opcionalmente, remaches en las esquinas. */
    void drawPlate (juce::Graphics&, juce::Rectangle<float> area, bool rivets = true, float corner = 10.0f);

    /** Zona hundida (ranuras, listas, pantallas) con sombra interior. */
    void drawRecess (juce::Graphics&, juce::Rectangle<float> area, float corner = 6.0f);

    /** Pantalla de cristal oscuro con bisel de latón (para lecturas tipo nixie). */
    void drawDisplayWindow (juce::Graphics&, juce::Rectangle<float> area, float corner = 10.0f);

    /** Remache de latón. */
    void drawRivet (juce::Graphics&, juce::Point<float> centre, float radius);

    /** Aro de latón (bisel) alrededor de un círculo. */
    void drawBrassRing (juce::Graphics&, juce::Rectangle<float> circle, float thickness);

    /** Degradado de latón vertical para rellenar formas. */
    juce::ColourGradient brassGradient (juce::Rectangle<float> area, bool pressed = false);

    /**
        Texto luminoso (ámbar por defecto) con halo, al estilo de los tubos nixie.
        La fuente se ajusta para que el texto quepa en el área.
    */
    void drawGlowText (juce::Graphics&, const juce::String& text, juce::Rectangle<float> area,
                       const juce::Font& font, juce::Colour colour, juce::Justification justification,
                       float glowRadius = 14.0f, float glowAlpha = 0.65f);

    /** Texto con relleno de latón y sombra (títulos). */
    void drawBrassText (juce::Graphics&, const juce::String& text, juce::Rectangle<float> area,
                        const juce::Font& font, juce::Justification justification, bool glow = false);

    /** Piloto luminoso redondo con bisel de latón. level 0..1 = brillo. */
    void drawLamp (juce::Graphics&, juce::Rectangle<float> circle, juce::Colour colour, float level);

    /** Engranaje decorativo (para fondos). */
    juce::Path makeGearPath (juce::Point<float> centre, float outerRadius, int teeth,
                             float toothDepth = 0.14f, float holeRadius = 0.32f);
}
