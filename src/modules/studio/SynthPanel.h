#pragma once

#include "studio/StudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Mandos del sintetizador de una pista MIDI. Cada mando va por StudioEngine::moveControl(), como los de los pedales:
        se deshace, se automatiza y se puede escribir moviéndolo.
    */
    class SynthPanel final : public juce::Component,
                             private juce::Timer
    {
    public:
        SynthPanel (studio::StudioEngine& studio, int trackIndex);
        ~SynthPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct Control;
        void timerCallback() override;
        int track() const { return studio.trackIndexForId (trackId); }

        studio::StudioEngine& studio;
        const int trackId;
        juce::Label presetLabel;
        juce::ComboBox preset;
        std::vector<std::unique_ptr<Control>> controls;
        struct Group { juce::String title; int first = 0, count = 0; juce::Rectangle<int> area; };
        std::vector<Group> groups;
        static constexpr int cellWidth = 76, cellHeight = 88, titleHeight = 22, topHeight = 44, margin = 10;
    };
}
