#pragma once

#include "studio/StripSilence.h"
#include "studio/StudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace amt::modules
{
    /** Quitar los silencios de una toma: qué se queda se ve sobre la onda antes de aplicarlo. */
    class StripPanel final : public juce::Component
    {
    public:
        StripPanel (std::shared_ptr<const studio::ClipData> data, const studio::TrackClip& clip, const studio::StripSettings& initial);

        void paint (juce::Graphics&) override;
        void resized() override;

        std::function<void (const studio::StripSettings&)> onApply;
        std::function<void()> onClose;

        studio::StripSettings getSettings() const;

    private:
        void update();
        void drawWave (juce::Graphics&) const;

        const std::shared_ptr<const studio::ClipData> data;
        const studio::TrackClip clip;
        std::vector<studio::SampleRange> sounds;
        juce::Rectangle<int> waveArea;
        struct Row { juce::Label caption; juce::Slider slider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }; };
        Row threshold, minSilence, minSound, before, after;
        juce::Label result, note;
        juce::TextButton apply, cancel;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StripPanel)
    };
}
