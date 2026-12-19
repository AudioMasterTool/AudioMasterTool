#pragma once

#include "score/Score.h"

#include <juce_graphics/juce_graphics.h>

#include <optional>
#include <vector>

namespace amt::score
{
    /**
        Maquetación y dibujo de partituras con la tipografía musical Bravura (SMuFL).

        Todo se dibuja como trazados vectoriales (también el texto), de modo que la misma
        función sirve para la pantalla y para el PDF.
    */
    struct RenderStyle
    {
        float sp = 8.0f;                       // espacio entre líneas del pentagrama, en píxeles/puntos
        juce::Colour ink { 0xff1e1a16 };
        juce::Colour paper { 0xfff3ebdc };
        juce::Colour selection { 0xffc0392b };
        juce::Colour cursor { 0x553a7bd5 };
        juce::Colour playhead { 0xcc2e86de };
        juce::Colour voice2 { 0xff2a5d9f };
        bool colourVoices = true;
        bool title = true;
    };

    struct StaffLayout
    {
        int part = 0;
        float top = 0.0f;          // línea superior
        float lineGap = 8.0f;
        int lines = 5;
        float bottom() const noexcept { return top + lineGap * static_cast<float> (lines - 1); }
    };

    struct MeasureLayout
    {
        int measure = 0;
        float x0 = 0.0f, x1 = 0.0f;            // barras
        std::vector<int> ticks;                // inicios (y el final del compás)
        std::vector<float> xs;                 // x de cada inicio
        bool showKey = false, showTime = false;
        float keyX = 0.0f, timeX = 0.0f;
        int previousKey = 0;
    };

    struct SystemLayout
    {
        float top = 0.0f, bottom = 0.0f;
        float x0 = 0.0f, x1 = 0.0f;
        float headerX = 0.0f;                  // donde va la clave
        std::vector<StaffLayout> staves;
        std::vector<MeasureLayout> measures;
        bool first = false;
    };

    struct Layout
    {
        float width = 0.0f, height = 0.0f, sp = 8.0f;
        std::vector<SystemLayout> systems;

        const SystemLayout* systemOf (int measure) const noexcept;
        const MeasureLayout* measureLayout (int measure) const noexcept;
        float xForTick (int measure, int tick) const noexcept;
    };

    Layout computeLayout (const Score& score, float width, const RenderStyle& style);

    struct Overlay
    {
        std::optional<Position> cursor;
        std::optional<Position> selected;
        int playTick = -1;                     // tick absoluto de reproducción (-1 = nada)
    };

    /** Dibuja los sistemas que se cruzan con 'visible' (coordenadas del layout). */
    void paintScore (juce::Graphics& g, const Score& score, const Layout& layout, const RenderStyle& style,
                     const Overlay& overlay, juce::Rectangle<float> visible);

    struct Hit
    {
        bool valid = false;
        Position position;
        int staffPosition = 0;                 // pentagrama / percusión: 0 = 1.ª línea
        int string = -1;                       // tablatura
    };
    Hit hitTest (const Score& score, const Layout& layout, juce::Point<float> point, int voice);

    juce::Rectangle<float> cursorBounds (const Score& score, const Layout& layout, const Position& position);

    /** Reparte los sistemas en páginas: índices [primero, último) de cada página. */
    std::vector<std::pair<int, int>> paginate (const Layout& layout, float pageHeight);

    /** Exporta la partitura a PDF (A4 vertical). */
    bool exportScorePdf (const Score& score, const juce::File& file, juce::String& error);
}
