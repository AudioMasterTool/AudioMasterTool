#include "modules/metronome/BeatStrip.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    BeatStrip::BeatStrip()
    {
        accents.fill (dsp::BeatAccent::Normal);
        accents[0] = dsp::BeatAccent::Accent;
        setRepaintsOnMouseActivity (true);
        setTooltip (ui::utf8 ("Haz clic en un tiempo para cambiar entre acento, normal y silencio"));
    }

    void BeatStrip::setNumBeats (int beats)
    {
        numBeats = juce::jlimit (1, dsp::MetronomeEngine::maxBeatsPerBar, beats);
        repaint();
    }

    void BeatStrip::setAccent (int beat, dsp::BeatAccent accent)
    {
        if (beat >= 0 && beat < dsp::MetronomeEngine::maxBeatsPerBar)
        {
            accents[static_cast<size_t> (beat)] = accent;
            repaint();
        }
    }

    dsp::BeatAccent BeatStrip::getAccent (int beat) const
    {
        return (beat >= 0 && beat < dsp::MetronomeEngine::maxBeatsPerBar) ? accents[static_cast<size_t> (beat)]
                                                                          : dsp::BeatAccent::Normal;
    }

    void BeatStrip::setCurrentBeat (int beat, bool flash)
    {
        const float newFlash = flash ? 1.0f : flashLevel * 0.86f;
        if (beat != currentBeat || std::abs (newFlash - flashLevel) > 0.01f)
        {
            currentBeat = beat;
            flashLevel = newFlash;
            repaint();
        }
    }

    juce::Rectangle<float> BeatStrip::getBeatBounds (int beat) const
    {
        const auto area = getLocalBounds().toFloat();
        const float slot = area.getWidth() / static_cast<float> (numBeats);
        const float diameter = juce::jmin (slot * 0.74f, area.getHeight() * 0.84f, 76.0f);
        const float cx = area.getX() + slot * (static_cast<float> (beat) + 0.5f);
        return juce::Rectangle<float> (diameter, diameter).withCentre ({ cx, area.getCentreY() });
    }

    int BeatStrip::beatAt (juce::Point<float> position) const
    {
        for (int i = 0; i < numBeats; ++i)
            if (getBeatBounds (i).expanded (4.0f).contains (position))
                return i;
        return -1;
    }

    void BeatStrip::paint (juce::Graphics& g)
    {
        using namespace ui;

        for (int i = 0; i < numBeats; ++i)
        {
            const auto r = getBeatBounds (i);
            const auto accent = accents[static_cast<size_t> (i)];
            const bool active = (i == currentBeat);

            const juce::Colour colour = accent == dsp::BeatAccent::Accent ? Colours::amberDeep
                                      : accent == dsp::BeatAccent::Normal ? Colours::verdigris
                                                                          : Colours::textDim;

            // Apagado se ve un leve tinte del color para distinguir acento / normal / silencio.
            const float level = accent == dsp::BeatAccent::Mute ? (active ? 0.25f : 0.0f)
                              : active ? 0.45f + 0.55f * flashLevel
                                       : 0.14f;
            drawLamp (g, r, colour, level);

            const bool lit = level > 0.4f;
            g.setColour (lit ? Colours::textOnBrass.withAlpha (0.85f) : Colours::text.withAlpha (0.7f));
            g.setFont (displayFont (r.getHeight() * 0.40f));
            const juce::String label = accent == dsp::BeatAccent::Mute ? ui::utf8 ("–") : juce::String (i + 1);
            g.drawText (label, r, juce::Justification::centred);

            if (isMouseOver() && beatAt (getMouseXYRelative().toFloat()) == i)
            {
                g.setColour (Colours::brassLight.withAlpha (0.6f));
                g.drawEllipse (r.expanded (3.0f), 1.2f);
            }
        }
    }

    void BeatStrip::mouseUp (const juce::MouseEvent& e)
    {
        const int beat = beatAt (e.position);
        if (beat < 0)
            return;

        auto& a = accents[static_cast<size_t> (beat)];
        a = a == dsp::BeatAccent::Accent ? dsp::BeatAccent::Normal
          : a == dsp::BeatAccent::Normal ? dsp::BeatAccent::Mute
                                         : dsp::BeatAccent::Accent;
        repaint();

        if (onAccentChanged)
            onAccentChanged (beat, a);
    }
}
