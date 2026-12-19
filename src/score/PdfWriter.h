#pragma once

#include <juce_graphics/juce_graphics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::score
{
    /**
        PDF vectorial mínimo: cada página se dibuja con juce::Graphics y se guarda como
        trazados rellenos (el texto también llega ya convertido en trazados). Admite
        rellenos de color, rectángulos, trazados y transformaciones; las imágenes y el
        texto sin convertir se ignoran.
    */
    class PdfDocument
    {
    public:
        using PaintFunction = std::function<void (juce::Graphics&)>;

        /** Añade una página (en puntos: A4 = 595.28 × 841.89). */
        void addPage (float width, float height, const PaintFunction& paint);

        /** Escribe el PDF (archivo temporal y renombrado). */
        bool write (const juce::File& file, const juce::String& title, juce::String& error) const;

        int numPages() const noexcept { return static_cast<int> (pages.size()); }

    private:
        struct Page
        {
            float width, height;
            juce::MemoryBlock content;   // operadores PDF sin comprimir
        };
        std::vector<Page> pages;
    };
}
