#include "dsp/DrumSampler.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp
{
    namespace
    {
        constexpr int chokeFade = 96;   // ≈ 2 ms
    }

    DrumSampler::DrumSampler()
    {
        for (auto& v : volumes) v.store (0.8f);
        for (auto& p : pans) p.store (0.0f);
    }

    void DrumSampler::reset() noexcept
    {
        for (auto& v : voices)
            v.lane = -1;
    }

    void DrumSampler::setLaneVolume (int lane, float v) noexcept
    {
        if (lane >= 0 && lane < maxLanes)
            volumes[static_cast<size_t> (lane)].store (std::clamp (v, 0.0f, 1.5f));
    }

    void DrumSampler::setLanePan (int lane, float p) noexcept
    {
        if (lane >= 0 && lane < maxLanes)
            pans[static_cast<size_t> (lane)].store (std::clamp (p, -1.0f, 1.0f));
    }

    int DrumSampler::activeVoices() const noexcept
    {
        int n = 0;
        for (const auto& v : voices)
            n += v.lane >= 0 ? 1 : 0;
        return n;
    }

    void DrumSampler::trigger (int lane, int velocity, int offset) noexcept
    {
        if (samples == nullptr || lane < 0 || lane >= static_cast<int> (samples->samples.size())
            || samples->samples[static_cast<size_t> (lane)].empty() || velocity <= 0)
            return;

        // Grupo de corte: el charles cerrado corta al abierto que esté sonando.
        const int group = lane < static_cast<int> (samples->chokeGroups.size()) ? samples->chokeGroups[static_cast<size_t> (lane)] : 0;
        if (group != 0)
            for (auto& v : voices)
                if (v.lane >= 0 && v.lane != lane && v.fadeOut == 0
                    && samples->chokeGroups[static_cast<size_t> (v.lane)] == group)
                    v.fadeOut = chokeFade;

        // Voz libre o la más antigua
        Voice* target = nullptr;
        for (auto& v : voices)
            if (v.lane < 0) { target = &v; break; }
        if (target == nullptr)
        {
            target = &voices[static_cast<size_t> (nextSteal)];
            nextSteal = (nextSteal + 1) % maxVoices;
        }

        const float v = static_cast<float> (std::clamp (velocity, 1, 127)) / 127.0f;
        target->lane = lane;
        target->position = 0;
        target->delay = std::max (0, offset);
        target->gain = v * v * 0.9f + 0.1f * v;   // curva de velocidad suave
        target->fadeOut = 0;
    }

    void DrumSampler::render (float* left, float* right, int numSamples) noexcept
    {
        if (samples == nullptr)
            return;

        for (auto& v : voices)
        {
            if (v.lane < 0)
                continue;

            const auto lane = static_cast<size_t> (v.lane);
            const auto& data = samples->samples[lane];
            const float* other = lane < samples->right.size() && samples->right[lane].size() == data.size() ? samples->right[lane].data() : data.data();
            const float vol = volumes[static_cast<size_t> (v.lane)].load() * v.gain;
            const float pan = pans[static_cast<size_t> (v.lane)].load();
            const float gl = vol * (pan <= 0.0f ? 1.0f : 1.0f - pan);
            const float gr = vol * (pan >= 0.0f ? 1.0f : 1.0f + pan);

            int i = std::min (v.delay, numSamples);
            v.delay -= i;
            for (; i < numSamples; ++i)
            {
                if (v.position >= static_cast<int> (data.size()))
                {
                    v.lane = -1;
                    break;
                }

                float s = data[static_cast<size_t> (v.position)], sr = other[v.position];
                ++v.position;
                if (v.fadeOut > 0)
                {
                    const float fade = static_cast<float> (v.fadeOut) / static_cast<float> (chokeFade);
                    s *= fade;
                    sr *= fade;
                    if (--v.fadeOut == 0)
                    {
                        v.lane = -1;
                        break;
                    }
                }
                left[i] += s * gl;
                right[i] += sr * gr;
            }
        }
    }
}
