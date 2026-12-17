#pragma once

#include "dsp/MetronomeEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>

namespace amt::modules
{
    /**
        Fila de círculos, uno por tiempo del compás.
        Clic en un tiempo: Acento → Normal → Silencio → Acento.
    */
    class BeatStrip final : public juce::Component,
                            public juce::SettableTooltipClient
    {
    public:
        BeatStrip();

        void setNumBeats (int beats);
        void setAccent (int beat, dsp::BeatAccent accent);
        dsp::BeatAccent getAccent (int beat) const;

        /** Tiempo activo (-1 = ninguno). 'flash' indica un golpe nuevo. */
        void setCurrentBeat (int beat, bool flash);

        /** Llamado cuando el usuario cambia el acento de un tiempo. */
        std::function<void (int beat, dsp::BeatAccent accent)> onAccentChanged;

        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        juce::Rectangle<float> getBeatBounds (int beat) const;
        int beatAt (juce::Point<float> position) const;

        int numBeats = 4;
        int currentBeat = -1;
        float flashLevel = 0.0f;
        std::array<dsp::BeatAccent, dsp::MetronomeEngine::maxBeatsPerBar> accents {};

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatStrip)
    };
}
