#pragma once

#include "studio/StudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace amt::modules
{
    /** Cuánto dura y qué tono tiene una toma de audio: por porcentaje, por compases o por tempo, y en semitonos. */
    class StretchPanel final : public juce::Component
    {
    public:
        StretchPanel (const studio::StudioEngine& studio, const studio::TrackClip& clip);

        void paint (juce::Graphics&) override;
        void resized() override;

        std::function<void (double ratio, double semitones)> onApply;
        std::function<void()> onClose;

        double getRatio() const;
        double getSemitones() const { return semitones.getValue() + cents.getValue() / 100.0; }

    private:
        enum Mode { percent = 1, bars, tempo };
        /** Cuántos compases ocuparía con esa duración (en segundos), desde donde empieza. */
        double barsFor (double seconds) const;
        double secondsForBars (double count) const;
        void modeChanged();
        void update();

        const studio::StudioEngine& studio;
        const double start, seconds;             // de la canción y lo que dura ahora
        const double songBpm;
        juce::Label modeCaption, valueCaption, semitonesCaption, centsCaption, result, note;
        juce::ComboBox mode;
        juce::Slider value { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::Slider semitones { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::Slider cents { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::TextButton apply, cancel;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StretchPanel)
    };
}
