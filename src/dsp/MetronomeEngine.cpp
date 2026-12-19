#include "dsp/MetronomeEngine.h"

#include <algorithm>
#include <cmath>

namespace amt::dsp
{
    MetronomeEngine::MetronomeEngine()
    {
        for (auto& a : accents)
            a.store (static_cast<std::uint8_t> (BeatAccent::Normal));
        accents[0].store (static_cast<std::uint8_t> (BeatAccent::Accent));

        prepare (sampleRate);
    }

    void MetronomeEngine::prepare (double newSampleRate)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;

        for (size_t s = 0; s < waves.size(); ++s)
            for (size_t t = 0; t < waves[s].size(); ++t)
                waves[s][t] = synthesiseClick (static_cast<ClickSound> (s), static_cast<ClickType> (t), sampleRate);

        for (auto& v : voices)
            v = {};

        wasRunning = false;
        samplesUntilTick = 0.0;
        subIndex = 0;
        beatIndex = 0;
    }

    // -------------------------------------------------------------------------
    void MetronomeEngine::setTempo (double newBpm) noexcept
    {
        bpm.store (std::clamp (newBpm, minBpm, maxBpm));
    }

    void MetronomeEngine::setBeatsPerBar (int beats) noexcept
    {
        beatsPerBar.store (std::clamp (beats, 1, maxBeatsPerBar));
    }

    void MetronomeEngine::setSubdivision (int ticksPerBeat) noexcept
    {
        subdivision.store (std::clamp (ticksPerBeat, 1, maxSubdivision));
    }

    void MetronomeEngine::setAccent (int beat, BeatAccent accent) noexcept
    {
        if (beat >= 0 && beat < maxBeatsPerBar)
            accents[static_cast<size_t> (beat)].store (static_cast<std::uint8_t> (accent));
    }

    BeatAccent MetronomeEngine::getAccent (int beat) const noexcept
    {
        if (beat < 0 || beat >= maxBeatsPerBar)
            return BeatAccent::Normal;
        return static_cast<BeatAccent> (accents[static_cast<size_t> (beat)].load());
    }

    void MetronomeEngine::setSound (ClickSound s) noexcept
    {
        const int index = static_cast<int> (s);
        if (index >= 0 && index < static_cast<int> (ClickSound::count))
            sound.store (index);
    }

    void MetronomeEngine::setVolume (float linearGain) noexcept
    {
        volume.store (std::clamp (linearGain, 0.0f, 1.0f));
    }

    // -------------------------------------------------------------------------
    double MetronomeEngine::samplesPerTick() const noexcept
    {
        return 60.0 / bpm.load() * sampleRate / subdivision.load();
    }

    void MetronomeEngine::process (float* const* outputs, int numChannels, int numSamples) noexcept
    {
        const bool run = running.load (std::memory_order_acquire);

        if (run && ! wasRunning)
        {
            samplesUntilTick = 0.0;
            subIndex = 0;
            beatIndex = 0;
        }

        int position = 0;

        if (run)
        {
            constexpr double epsilon = 1.0e-7;

            for (;;)
            {
                int tickSample = static_cast<int> (std::ceil (samplesUntilTick - epsilon));
                if (tickSample >= numSamples)
                    break;

                tickSample = std::max (tickSample, position);
                renderVoices (outputs, numChannels, position, tickSample);
                position = tickSample;

                fireTick();
                samplesUntilTick += samplesPerTick();
            }

            samplesUntilTick -= numSamples;
        }
        else if (wasRunning)
        {
            currentBeat.store (-1, std::memory_order_release);
        }

        renderVoices (outputs, numChannels, position, numSamples);
        wasRunning = run;
    }

    void MetronomeEngine::fireTick() noexcept
    {
        const int beats = std::clamp (beatsPerBar.load(), 1, maxBeatsPerBar);
        const int subs  = std::clamp (subdivision.load(), 1, maxSubdivision);

        // El usuario puede haber reducido el compás o la subdivisión en marcha.
        if (subIndex >= subs)
        {
            subIndex = 0;
            beatIndex = (beatIndex + 1) % beats;
        }
        if (beatIndex >= beats)
            beatIndex = 0;

        const auto accent = getAccent (beatIndex);
        const auto& soundWaves = waves[static_cast<size_t> (sound.load())];
        const float gain = volume.load();

        if (subIndex == 0)
        {
            currentBeat.store (beatIndex, std::memory_order_release);
            beatCounter.fetch_add (1, std::memory_order_acq_rel);

            if (accent == BeatAccent::Accent)
                trigger (soundWaves[static_cast<size_t> (ClickType::Accent)], gain);
            else if (accent == BeatAccent::Normal)
                trigger (soundWaves[static_cast<size_t> (ClickType::Beat)], gain);
        }
        else if (accent != BeatAccent::Mute)
        {
            trigger (soundWaves[static_cast<size_t> (ClickType::Subdivision)], gain);
        }

        if (++subIndex >= subs)
        {
            subIndex = 0;
            beatIndex = (beatIndex + 1) % beats;
        }
    }

    void MetronomeEngine::trigger (const std::vector<float>& wave, float gain) noexcept
    {
        if (gain <= 0.0f || wave.empty())
            return;

        // Voz libre o, si no hay, la que más tiempo lleva sonando.
        Voice* target = &voices[0];
        for (auto& v : voices)
        {
            if (v.wave == nullptr)
            {
                target = &v;
                break;
            }
            if (v.position > target->position)
                target = &v;
        }

        target->wave = &wave;
        target->position = 0;
        target->gain = gain;
    }

    void MetronomeEngine::renderVoices (float* const* outputs, int numChannels, int from, int to) noexcept
    {
        if (to <= from || outputs == nullptr)
            return;

        for (auto& v : voices)
        {
            if (v.wave == nullptr)
                continue;

            const auto& w = *v.wave;
            const auto available = w.size() - v.position;
            const auto count = std::min (available, static_cast<size_t> (to - from));

            for (int ch = 0; ch < numChannels; ++ch)
            {
                float* out = outputs[ch];
                if (out == nullptr)
                    continue;

                for (size_t i = 0; i < count; ++i)
                    out[static_cast<size_t> (from) + i] += w[v.position + i] * v.gain;
            }

            v.position += count;
            if (v.position >= w.size())
                v = {};
        }
    }
}
