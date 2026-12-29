#include "studio/StripSilence.h"

#include <algorithm>
#include <cmath>

namespace amt::studio
{
    std::vector<SampleRange> soundRanges (const float* const* channels, int numChannels, std::int64_t length, double sampleRate,
                                          const StripSettings& settings, float gainDb)
    {
        std::vector<SampleRange> found;
        if (length <= 0 || numChannels <= 0 || sampleRate <= 0.0)
            return found;
        const auto samples = [sampleRate] (double seconds) { return static_cast<std::int64_t> (std::llround (std::max (0.0, seconds) * sampleRate)); };
        const auto threshold = static_cast<float> (std::pow (10.0, (settings.thresholdDb - static_cast<double> (gainDb)) / 20.0));
        // Una onda grave pasa por cero sin callarse: por debajo de 20 ms nunca es una pausa
        const auto minGap = std::max (samples (0.02), samples (settings.minSilence));

        for (std::int64_t i = 0; i < length; ++i)
        {
            bool loud = false;
            for (int c = 0; c < numChannels && ! loud; ++c)
                loud = std::abs (channels[c][i]) >= threshold;
            if (! loud)
                continue;
            if (! found.empty() && i - found.back().second < minGap)
                found.back().second = i + 1;
            else
                found.emplace_back (i, i + 1);
        }

        const auto minSound = samples (settings.minSound), before = samples (settings.before), after = samples (settings.after);
        std::vector<SampleRange> result;
        for (const auto& [from, to] : found)
        {
            if (to - from < minSound)
                continue;
            const SampleRange wide { std::max<std::int64_t> (0, from - before), std::min (length, to + after) };
            // Un hueco en el que no cabe una toma no se corta
            if (! result.empty() && wide.first - result.back().second < minClipLength)
                result.back().second = std::max (result.back().second, wide.second);
            else
                result.push_back (wide);
        }
        if (! result.empty())
        {
            if (result.front().first < minClipLength)
                result.front().first = 0;
            if (length - result.back().second < minClipLength)
                result.back().second = length;
        }
        return result;
    }

    std::vector<SampleRange> gapsBetween (const std::vector<SampleRange>& sounds, std::int64_t length)
    {
        std::vector<SampleRange> gaps;
        std::int64_t from = 0;
        for (const auto& [start, end] : sounds)
        {
            if (start > from)
                gaps.emplace_back (from, start);
            from = std::max (from, end);
        }
        if (from < length)
            gaps.emplace_back (from, length);
        return gaps;
    }

    void cutGaps (std::vector<PlacedClip>& clips, int index, const std::vector<SampleRange>& gaps, std::int64_t edgeFade)
    {
        if (index < 0 || index >= static_cast<int> (clips.size()))
            return;
        const auto above = clips.begin() + index + 1;
        const auto start = clips[static_cast<std::size_t> (index)].start;
        std::vector<PlacedClip> result (clips.begin(), above);
        for (const auto& [from, to] : gaps)
            eraseRange (result, start + from, start + to, edgeFade);
        result.insert (result.end(), above, clips.end());
        clips = std::move (result);
    }
}
