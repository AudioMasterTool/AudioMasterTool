#include "practice/ABPlayer.h"

#include <algorithm>
#include <cmath>

namespace amt::practice
{
    namespace
    {
        /** Interpolación cúbica de Hermite en la posición (con bordes). */
        float hermite (const float* data, int length, double pos) noexcept
        {
            const auto i = static_cast<int> (std::floor (pos));
            const auto t = static_cast<float> (pos - i);
            auto at = [data, length] (int k) { return k >= 0 && k < length ? data[k] : 0.0f; };
            const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * t + c2) * t + c1) * t + y1;
        }
    }

    void ABPlayer::prepare (double sr, int)
    {
        deviceRate.store (sr);
    }

    void ABPlayer::deviceStopped()
    {
        playing.store (false);
    }

    std::unique_ptr<ABPlayer::Material> ABPlayer::setMaterial (std::unique_ptr<Material> material)
    {
        const double keep = material != nullptr ? std::min (position.load(), material->lengthSeconds()) : 0.0;
        if (material == nullptr)
            playing.store (false);
        auto previous = publisher.publish (std::move (material));
        seek (keep);
        return previous;
    }

    void ABPlayer::seek (double seconds) noexcept
    {
        seekTarget.store (std::max (0.0, seconds));
        seekRequested.store (true);
        position.store (std::max (0.0, seconds));
    }

    void ABPlayer::process (float* left, float* right, int n) noexcept
    {
        juce::FloatVectorOperations::clear (left, n);
        juce::FloatVectorOperations::clear (right, n);
        const RtPublisher<Material>::Reader m (publisher);
        const double device = deviceRate.load();
        if (! m || device <= 0.0 || n <= 0)
            return;
        const auto& mat = *m;
        if (mat.original == nullptr || mat.original->getNumChannels() == 0)
            return;
        if (seekRequested.exchange (false))
            readPosition = seekTarget.load() * mat.sampleRate;
        if (! playing.load())
            return;

        const auto& original = *mat.original;
        const int length = original.getNumSamples();
        const bool hasProcessed = mat.processed != nullptr && mat.processed->getNumSamples() == length
                                  && mat.processed->getNumChannels() > 0;
        const float target = hasProcessed && listenProcessed.load() ? 1.0f : 0.0f;
        const float step = static_cast<float> (1.0 / (0.02 * device));
        const bool match = matchLoudness.load();
        const float originalGain = match ? mat.originalGain : 1.0f;
        const float processedGain = match ? mat.processedGain : 1.0f;
        const double increment = mat.sampleRate / device;
        const int chO = original.getNumChannels();
        const int chP = hasProcessed ? mat.processed->getNumChannels() : 0;

        for (int i = 0; i < n; ++i)
        {
            if (readPosition >= length)
            {
                playing.store (false);
                readPosition = 0.0;
                break;
            }
            mix = mix < target ? std::min (target, mix + step) : std::max (target, mix - step);
            float l = 0.0f, r = 0.0f;
            if (mix < 1.0f)
            {
                const float a = hermite (original.getReadPointer (0), length, readPosition);
                const float b = chO > 1 ? hermite (original.getReadPointer (1), length, readPosition) : a;
                l += (1.0f - mix) * originalGain * a;
                r += (1.0f - mix) * originalGain * b;
            }
            if (mix > 0.0f && hasProcessed)
            {
                const auto& processed = *mat.processed;
                const float a = hermite (processed.getReadPointer (0), length, readPosition);
                const float b = chP > 1 ? hermite (processed.getReadPointer (1), length, readPosition) : a;
                l += mix * processedGain * a;
                r += mix * processedGain * b;
            }
            left[i] = l;
            right[i] = r;
            readPosition += increment;
        }
        position.store (readPosition / mat.sampleRate);
    }
}
