#include "modules/dj/DjModule.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    using namespace djui;

    DjComponent::WaveStack::WaveStack (DjComponent& o) : owner (o)
    {
        span = juce::jlimit (1.0, 16.0, owner.settings.getDoubleValue (Keys::zoom, 4.0));
        setOpaque (true);
        for (auto* b : { &zoomIn, &zoomOut })
            addAndMakeVisible (*b);
        zoomIn.setTooltip (u ("Acercar las ondas (también con la rueda del ratón)"));
        zoomOut.setTooltip (u ("Alejar las ondas (también con la rueda del ratón)"));
        zoomIn.onClick = [this] { setZoom (span / 1.5); };
        zoomOut.onClick = [this] { setZoom (span * 1.5); };
        ui::setHelp (*this, u ("Ondas de los platos\nTodas a la vez y con el mismo punto de reproducción: si las rayas de los pulsos coinciden, los temas van cuadrados. "
                               "Graves en azul, medios en naranja y agudos en claro. Arrastra una onda para moverla con la mano, rueda del ratón para el zoom, "
                               "clic derecho para corregir el tempo o la rejilla."));
        vblank = std::make_unique<juce::VBlankAttachment> (this, [this]
        {
            // Solo se repinta en cada fotograma si algo se mueve; parado basta con el refresco de la mesa
            for (int d = 0; d < owner.visibleDecks; ++d)
                if (owner.dj.player (d).isPlaying() || owner.dj.player (d).isVinyl())
                {
                    repaint();
                    return;
                }
        });
    }

    void DjComponent::WaveStack::setZoom (double seconds)
    {
        span = juce::jlimit (1.0, 16.0, seconds);
        owner.settings.setValue (Keys::zoom, span);
        repaint();
    }

    juce::Rectangle<int> DjComponent::WaveStack::rowArea (int row) const
    {
        const int n = std::max (1, owner.visibleDecks);
        const int h = getHeight() / n;
        return { 0, row * h, getWidth(), row == n - 1 ? getHeight() - row * h : h };
    }

    void DjComponent::WaveStack::resized()
    {
        auto r = getLocalBounds().removeFromRight (22).withSizeKeepingCentre (20, 44);
        zoomIn.setBounds (r.removeFromTop (21));
        r.removeFromTop (2);
        zoomOut.setBounds (r);
    }

    void DjComponent::WaveStack::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::recess);
        for (int d = 0; d < owner.visibleDecks; ++d)
            paintRow (g, d, rowArea (d).withTrimmedBottom (1));
        // El punto de reproducción, a la misma altura en todas
        const float x = 24.0f + static_cast<float> (getWidth() - 48) * 0.5f;
        g.setColour (ui::Colours::bad);
        g.fillRect (x - 1.0f, 0.0f, 2.0f, static_cast<float> (getHeight()));
    }

    void DjComponent::WaveStack::paintRow (juce::Graphics& g, int deck, juce::Rectangle<int> area)
    {
        auto& st = owner.deckState (deck);
        auto& p = owner.dj.player (deck);
        const auto colour = deckColours[static_cast<size_t> (deck)];
        auto badge = area.removeFromLeft (24);
        area.removeFromRight (24);
        g.setColour (colour.withAlpha (p.isPlaying() ? 1.0f : 0.45f));
        g.fillRect (badge.removeFromLeft (3));
        g.setFont (ui::makeFont (14.0f, true));
        g.drawText (deckLetter (deck), badge, juce::Justification::centred);

        const auto* t = st.info.get();
        if (t == nullptr || t->wave.columns.empty())
        {
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (13.0f));
            g.drawText (st.loading ? u ("Cargando...") : u ("Sin canción"), area, juce::Justification::centred);
            return;
        }
        // La escala de tiempo va con el tempo: dos temas sincronizados tienen los pulsos a la misma distancia
        const double tempo = std::max (0.25, owner.dj.getEffectiveTempo (deck));
        const double reach = span * tempo;
        const double pos = st.visualPosition (p, tempo);
        const double from = pos - reach, to = pos + reach;

        const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        const int iw = std::max (1, juce::roundToInt (static_cast<float> (area.getWidth()) * scale)), ih = std::max (1, juce::roundToInt (static_cast<float> (area.getHeight()) * scale));
        auto& image = images[static_cast<size_t> (deck)];
        if (image.getWidth() != iw || image.getHeight() != ih)
            image = juce::Image (juce::Image::ARGB, iw, ih, false, juce::SoftwareImageType());
        drawBandWave (image, t->wave, from, to, owner.settings.getIntValue (Keys::waveStyle, 0), -1.0);
        const juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (area);
        g.drawImage (image, area.toFloat());

        const auto r = area.toFloat();
        const auto xOf = [&] (double seconds) { return r.getX() + static_cast<float> ((seconds - from) / (to - from)) * r.getWidth(); };
        if (st.loopOn)
        {
            g.setColour (ui::Colours::good.withAlpha (0.22f));
            const auto region = juce::Rectangle<float>::leftTopRightBottom (xOf (st.loopA), r.getY(), xOf (st.loopB), r.getBottom());
            g.fillRect (region);
            g.setColour (ui::Colours::good);
            g.fillRect (region.withWidth (2.0f));
            g.fillRect (region.withLeft (region.getRight() - 2.0f));
        }
        if (st.loopInMark >= 0.0)
        {
            g.setColour (ui::Colours::good);
            g.fillRect (xOf (st.loopInMark), r.getY(), 2.0f, r.getHeight());
        }
        // Rejilla: rayas cortas en los pulsos y enteras en el primero de cada compás
        const auto& b = t->beats;
        if (! b.empty())
            for (int i = std::max (0, beatIndexAt (b, from)); i < static_cast<int> (b.size()) && b[static_cast<size_t> (i)] <= to; ++i)
            {
                const float x = xOf (b[static_cast<size_t> (i)]);
                if (i % 4 == 0)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.55f));
                    g.fillRect (x - 0.5f, r.getY(), 1.5f, r.getHeight());
                    g.setColour (ui::Colours::bad);
                    g.fillRect (x - 1.0f, r.getY(), 2.5f, 4.0f);
                    g.fillRect (x - 1.0f, r.getBottom() - 4.0f, 2.5f, 4.0f);
                }
                else if (span <= 10.0)
                {
                    g.setColour (juce::Colours::white.withAlpha (0.6f));
                    g.fillRect (x - 0.5f, r.getY(), 1.0f, 5.0f);
                    g.fillRect (x - 0.5f, r.getBottom() - 5.0f, 1.0f, 5.0f);
                }
            }
        // Marcas: CUE y memorias con su número
        const auto flag = [&] (double at, juce::Colour c, const juce::String& text)
        {
            const float x = xOf (at);
            if (x < r.getX() - 60.0f || x > r.getRight() + 2.0f)
                return;
            g.setColour (c);
            g.fillRect (x - 0.5f, r.getY(), 1.5f, r.getHeight());
            g.setFont (ui::makeFont (10.5f, true));
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 6.0f;
            const juce::Rectangle<float> box (x, r.getY(), std::min (w, 90.0f), 13.0f);
            g.fillRect (box);
            g.setColour (ui::Colours::textOnBrass);
            g.drawText (text, box.reduced (2.0f, 0.0f), juce::Justification::centredLeft, true);
        };
        flag (st.cuePoint, ui::Colours::brassLight, "CUE");
        for (int i = 0; i < dj::numHotCues; ++i)
            if (const auto& h = st.hot[static_cast<size_t> (i)]; h.isSet())
                flag (h.at, hotCueColour (h, i), juce::String (i + 1) + (h.name.isNotEmpty() ? " " + h.name : juce::String()));
    }

    void DjComponent::WaveStack::mouseDown (const juce::MouseEvent& e)
    {
        dragDeck = -1;
        const int deck = juce::jlimit (0, owner.visibleDecks - 1, e.y / std::max (1, getHeight() / std::max (1, owner.visibleDecks)));
        if (e.mods.isPopupMenu())
        {
            owner.showDeckMenu (deck);
            return;
        }
        if (owner.deckState (deck).info == nullptr || owner.deckState (deck).loading)
            return;
        dragDeck = deck;
        lastX = e.position.x;
        owner.platterTouch (deck, true);
    }

    void DjComponent::WaveStack::mouseDrag (const juce::MouseEvent& e)
    {
        if (dragDeck < 0)
            return;
        // La onda va pegada a la mano: arrastrar a la izquierda adelanta la canción
        const double tempo = std::max (0.25, owner.dj.getEffectiveTempo (dragDeck));
        const double seconds = -(e.position.x - lastX) / std::max (1, getWidth() - 48) * 2.0 * span * tempo;
        lastX = e.position.x;
        owner.platterScratch (dragDeck, seconds / secondsPerTurn);
        repaint();
    }

    void DjComponent::WaveStack::mouseUp (const juce::MouseEvent&)
    {
        if (const int d = std::exchange (dragDeck, -1); d >= 0)
            owner.platterTouch (d, false);
        repaint();
    }

    void DjComponent::WaveStack::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
    {
        if (std::abs (w.deltaY) > 0.0f)
            setZoom (span * std::pow (2.0, -static_cast<double> (w.deltaY)));
    }
}
