#include "dj/DjSampler.h"

#include <cmath>

namespace amt::dj
{
    std::unique_ptr<practice::Track> DjSampler::setSample (int slot, std::unique_ptr<practice::Track> sample)
    {
        auto& s = at (slot);
        s.request.store (0);
        s.playing.store (false);
        s.progress.store (0.0);
        return s.sample.publish (std::move (sample));
    }

    void DjSampler::process (float* left, float* right, int n) noexcept
    {
        const double rate = deviceRate.load();
        if (rate <= 0.0)
            return;
        const auto fade = static_cast<float> (1.0 / (0.004 * rate));      // 4 ms: sin chasquidos al cortar
        for (auto& s : slots)
        {
            const RtPublisher<practice::Track>::Reader reader (s.sample);
            const auto* t = reader.get();
            if (t != s.current)
            {
                s.current = t;
                s.env = 0.0f;
                s.pos = 0.0;
                s.releasing = s.restart = false;
                s.playing.store (false);
            }
            const int request = s.request.exchange (0);
            if (t == nullptr || t->data().getNumSamples() < 2)
                continue;
            if (request == 1)
            {
                if (s.playing.load() && s.env > 0.0f)
                    s.restart = true;             // se apaga en 4 ms y vuelve a empezar
                else
                {
                    s.pos = 0.0;
                    s.env = 1.0f;
                }
                s.releasing = false;
                s.playing.store (true);
            }
            else if (request == 2 && s.playing.load())
                s.releasing = true;
            if (! s.playing.load())
                continue;

            const auto& data = t->data();
            const int length = data.getNumSamples();
            const float* l = data.getReadPointer (0);
            const float* r = data.getReadPointer (data.getNumChannels() > 1 ? 1 : 0);
            const double step = s.speed.load() * t->sampleRate / rate;
            const float gain = s.gain.load();
            const bool loop = s.mode.load() == static_cast<int> (Mode::loop);
            for (int i = 0; i < n; ++i)
            {
                if (s.releasing || s.restart)
                {
                    s.env -= fade;
                    if (s.env <= 0.0f)
                    {
                        s.env = 0.0f;
                        if (s.restart)
                        {
                            s.restart = false;
                            s.pos = 0.0;
                            s.env = 1.0f;
                        }
                        else
                        {
                            s.releasing = false;
                            s.playing.store (false);
                            break;
                        }
                    }
                }
                const int k = static_cast<int> (s.pos);
                const auto f = static_cast<float> (s.pos - k);
                const int k2 = k + 1 < length ? k + 1 : (loop ? 0 : k);
                left[i] += gain * s.env * (l[k] + (l[k2] - l[k]) * f);
                right[i] += gain * s.env * (r[k] + (r[k2] - r[k]) * f);
                s.pos += step;
                if (s.pos >= length)
                {
                    if (loop)
                        s.pos = std::fmod (s.pos, static_cast<double> (length));
                    else
                    {
                        s.pos = 0.0;
                        s.env = 0.0f;
                        s.playing.store (false);
                        break;
                    }
                }
            }
            s.progress.store (s.playing.load() ? s.pos / length : 0.0);
        }
    }
}
