#include "studio/ClipStretch.h"

#include "practice/PracticePlayer.h"

#include <algorithm>
#include <cmath>

namespace amt::studio
{
    juce::AudioBuffer<float> soundingAudio (const ClipData& data, const PlacedClip& placement)
    {
        const auto total = data.isMidi() ? 0 : data.length();
        const auto from = std::clamp<std::int64_t> (placement.offset, 0, total);
        const auto length = std::clamp<std::int64_t> (placement.length, 0, total - from);
        juce::AudioBuffer<float> audio;
        if (! data.read (audio, from, static_cast<int> (length)))
            audio.setSize (data.numChannels(), 0);
        return audio;
    }

    StretchedClip stretchClip (const juce::AudioBuffer<float>& audio, double sampleRate, const PlacedClip& placement, double ratio, double semitones)
    {
        ratio = std::clamp (ratio, minStretchRatio, maxStretchRatio);
        semitones = std::clamp (semitones, -maxStretchSemitones, maxStretchSemitones);
        StretchedClip result;
        result.placement = placement;
        const auto length = std::max<std::int64_t> (minClipLength, std::llround (static_cast<double> (audio.getNumSamples()) * ratio));
        result.audio = practice::warpAudio (audio, sampleRate, length, [ratio] (std::int64_t n) { return static_cast<double> (n) / ratio; }, semitones);
        result.placement.offset = 0;
        result.placement.length = length;
        result.placement.fadeIn = static_cast<std::int64_t> (static_cast<double> (placement.fadeIn) * ratio);
        result.placement.fadeOut = static_cast<std::int64_t> (static_cast<double> (placement.fadeOut) * ratio);
        return result;
    }
}
