#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt::modules
{
    /** Indicador de aguja del afinador (-50..+50 cents) con la nota en el centro. */
    class TunerMeter final : public juce::Component
    {
    public:
        static constexpr double inTuneCents = 5.0;

        TunerMeter() = default;

        struct State
        {
            bool         hasPitch = false;
            double       cents = 0.0;        ///< ya suavizado para la aguja
            juce::String note;               ///< p. ej. "A" o "La"
            juce::String octave;             ///< p. ej. "4"
            juce::String detail;             ///< línea inferior (Hz y cents)
        };

        void setState (const State& newState);

        void paint (juce::Graphics&) override;

        static juce::Colour colourForCents (double cents);

    private:
        State state;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunerMeter)
    };
}
