#include "dsp/DjFx.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amt::dsp
{
    namespace
    {
        void set (fx::Effect& e, const char* id, float v) noexcept
        {
            if (const int i = e.paramIndex (id); i >= 0)
                e.setParam (i, v);
        }

        float nextNoise (unsigned int& seed) noexcept
        {
            seed ^= seed << 13;
            seed ^= seed >> 17;
            seed ^= seed << 5;
            return static_cast<float> (seed) / 2147483648.0f - 1.0f;
        }

        /** Coeficiente de un filtro de un polo. */
        float onePole (double hz, double sampleRate) noexcept
        {
            return static_cast<float> (1.0 - std::exp (-2.0 * std::numbers::pi * std::min (hz, sampleRate * 0.45) / sampleRate));
        }

        float softClip (float x) noexcept { return x / (1.0f + std::abs (x) * 0.25f); }
        double fract (double x) noexcept { return x - std::floor (x); }
    }

    // =====================================================================================
    const char* DjBeatFx::name (Type t) noexcept
    {
        switch (t)
        {
            case Type::echo:       return "Eco";
            case Type::lowCutEcho: return "Eco sin graves";
            case Type::pingPong:   return "Eco ping-pong";
            case Type::delay:      return "Retardo";
            case Type::spiral:     return "Espiral";
            case Type::reverb:     return "Reverb";
            case Type::trans:      return "Cortes (trans)";
            case Type::roll:       return "Redoble";
            case Type::filter:     return "Filtro";
            case Type::flanger:    return "Flanger";
            case Type::phaser:     return "Phaser";
            case Type::crush:      return "Lo-fi";
            case Type::noise:      return "Ruido";
            case Type::none: case Type::count: break;
        }
        return "Sin efecto";
    }

    bool DjBeatFx::hasTail (Type t) noexcept
    {
        return t == Type::echo || t == Type::lowCutEcho || t == Type::pingPong || t == Type::delay || t == Type::spiral || t == Type::reverb;
    }

    bool DjBeatFx::usesBeats (Type t) noexcept
    {
        return t != Type::none && t != Type::reverb && t != Type::crush && t != Type::noise && t != Type::count;
    }

    DjBeatFx::DjBeatFx()
        : reverb (fx::createEffect ("reverb")), flanger (fx::createEffect ("flanger")), phaser (fx::createEffect ("phaser")), crush (fx::createEffect ("lofi"))
    {
        set (*reverb, "size", 0.85f);
        set (*reverb, "damping", 0.45f);
        set (*reverb, "lowCut", 180.0f);
        set (*reverb, "mix", 1.0f);
        set (*reverb, "wetOnly", 1.0f);
        set (*flanger, "feedback", 0.6f);
        set (*crush, "bits", 6.0f);
        set (*crush, "rate", 6000.0f);
    }

    void DjBeatFx::prepare (double sr, int maxBlock)
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
        const auto size = static_cast<size_t> (maxDelaySeconds * sampleRate) + 8;
        lineL.assign (size, 0.0f);
        lineR.assign (size, 0.0f);
        wetL.assign (static_cast<size_t> (maxBlock), 0.0f);
        wetR.assign (static_cast<size_t> (maxBlock), 0.0f);
        for (auto* e : { reverb.get(), flanger.get(), phaser.get(), crush.get() })
            e->prepare (sampleRate, maxBlock);
        reset();
    }

    void DjBeatFx::reset() noexcept
    {
        std::fill (lineL.begin(), lineL.end(), 0.0f);
        std::fill (lineR.begin(), lineR.end(), 0.0f);
        write = 0;
        delayNow = 0.0;
        level = 0.0f;
        tone = {};
        svf = {};
        spiralPhase = phase = 0.0;
        rolling = false;
        rollFilled = rollPos = 0;
        gate = 1.0f;
        for (auto* e : { reverb.get(), flanger.get(), phaser.get(), crush.get() })
            e->reset();
    }

    float DjBeatFx::readLine (const std::vector<float>& line, double delay) const noexcept
    {
        const auto size = static_cast<int> (line.size());
        double at = write - delay;
        while (at < 0.0)
            at += size;
        const int i = static_cast<int> (at) % size;
        const auto f = static_cast<float> (at - std::floor (at));
        const int j = i + 1 == size ? 0 : i + 1;
        return line[static_cast<size_t> (i)] * (1.0f - f) + line[static_cast<size_t> (j)] * f;
    }

    void DjBeatFx::process (float* l, float* r, int n, const Settings& s) noexcept
    {
        if (lineL.empty() || n <= 0 || n > static_cast<int> (wetL.size()))
            return;
        if (s.type != active)
        {
            // Otro efecto: empieza limpio
            active = s.type;
            reset();
        }
        switch (active)
        {
            case Type::echo: case Type::lowCutEcho: case Type::pingPong: case Type::delay: case Type::spiral:
                processEcho (l, r, n, s); break;
            case Type::reverb:  processReverb (l, r, n, s); break;
            case Type::trans:   processTrans (l, r, n, s); break;
            case Type::roll:    processRoll (l, r, n, s); break;
            case Type::filter:  processFilter (l, r, n, s); break;
            case Type::noise:   processNoise (l, r, n, s); break;
            case Type::flanger: set (*flanger, "rate", static_cast<float> (std::clamp (1000.0 / (s.beatMs * std::max (0.25, s.beats) * 4.0), 0.02, 8.0))); processPedal (*flanger, l, r, n, s); break;
            case Type::phaser:  set (*phaser, "rate", static_cast<float> (std::clamp (1000.0 / (s.beatMs * std::max (0.25, s.beats)), 0.02, 8.0))); processPedal (*phaser, l, r, n, s); break;
            case Type::crush:
                set (*crush, "rate", 12000.0f - 9500.0f * std::clamp (s.amount, 0.0f, 1.0f));
                processPedal (*crush, l, r, n, s);
                break;
            case Type::none: case Type::count: break;
        }
    }

    void DjBeatFx::processEcho (float* l, float* r, int n, const Settings& s) noexcept
    {
        const auto size = static_cast<int> (lineL.size());
        const double wanted = std::clamp (s.beatMs * s.beats * 0.001 * sampleRate, 32.0, static_cast<double> (size - 4));
        if (delayNow <= 0.0)
            delayNow = wanted;
        const float target = s.on ? std::clamp (s.amount, 0.0f, 1.0f) : 0.0f;
        const float glide = onePole (40.0, sampleRate);
        const double delayGlide = 1.0 - std::exp (-1.0 / (0.06 * sampleRate));
        const bool single = active == Type::delay, ping = active == Type::pingPong, spiral = active == Type::spiral;
        // Con más cantidad entra más señal y dura más
        const float feedback = single ? 0.0f : spiral ? 0.72f : 0.42f + 0.34f * std::clamp (s.amount, 0.0f, 1.0f);
        const float dark = onePole (active == Type::echo ? 5200.0 : 8000.0, sampleRate);
        const float thin = onePole (active == Type::lowCutEcho ? 700.0 : 90.0, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            level += (target - level) * glide;
            delayNow += (wanted - delayNow) * delayGlide;
            double read = delayNow;
            float wl = 0.0f, wr = 0.0f;
            if (spiral)
            {
                // Dos cabezas que se acercan y se cruzan: cada repetición sube un poco de tono
                const double span = 0.06 * sampleRate;
                spiralPhase = fract (spiralPhase + 0.045 / 0.06 / sampleRate);
                const double p2 = fract (spiralPhase + 0.5);
                const auto g1 = static_cast<float> (std::sin (std::numbers::pi * spiralPhase)), g2 = static_cast<float> (std::sin (std::numbers::pi * p2));
                const double a = std::min (read + span * (1.0 - spiralPhase), static_cast<double> (size - 4)), b = std::min (read + span * (1.0 - p2), static_cast<double> (size - 4));
                wl = g1 * g1 * readLine (lineL, a) + g2 * g2 * readLine (lineL, b);
                wr = g1 * g1 * readLine (lineR, a) + g2 * g2 * readLine (lineR, b);
            }
            else
            {
                wl = readLine (lineL, read);
                wr = readLine (lineR, read);
            }
            // El camino de vuelta pierde agudos y graves en cada vuelta: no se embarra
            tone[0] += (wl - tone[0]) * dark;
            tone[1] += (wr - tone[1]) * dark;
            tone[2] += (tone[0] - tone[2]) * thin;
            tone[3] += (tone[1] - tone[3]) * thin;
            const float bl = tone[0] - tone[2], br = tone[1] - tone[3];
            const float inL = l[i] * level, inR = r[i] * level;
            auto& toL = lineL[static_cast<size_t> (write)];
            auto& toR = lineR[static_cast<size_t> (write)];
            if (ping)
            {
                toL = softClip (0.5f * (inL + inR) + br * feedback);
                toR = softClip (bl * std::min (0.95f, feedback * 1.15f));
            }
            else
            {
                toL = softClip (inL + bl * feedback);
                toR = softClip (inR + br * feedback);
            }
            if (++write == size)
                write = 0;
            l[i] += bl;
            r[i] += br;
        }
    }

    void DjBeatFx::processReverb (float* l, float* r, int n, const Settings& s) noexcept
    {
        const float target = s.on ? std::clamp (s.amount, 0.0f, 1.0f) : 0.0f;
        const float glide = onePole (30.0, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            level += (target - level) * glide;
            wetL[static_cast<size_t> (i)] = l[i] * level;
            wetR[static_cast<size_t> (i)] = r[i] * level;
        }
        reverb->process (wetL.data(), wetR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            l[i] += 1.4f * wetL[static_cast<size_t> (i)];
            r[i] += 1.4f * wetR[static_cast<size_t> (i)];
        }
    }

    void DjBeatFx::processPedal (fx::Effect& e, float* l, float* r, int n, const Settings& s) noexcept
    {
        const float target = s.on ? std::clamp (s.amount, 0.0f, 1.0f) : 0.0f;
        if (target <= 0.0f && level <= 0.0005f)
        {
            level = 0.0f;
            return;
        }
        set (e, "mix", &e == crush.get() ? 1.0f : 0.5f);
        std::copy (l, l + n, wetL.begin());
        std::copy (r, r + n, wetR.begin());
        e.process (wetL.data(), wetR.data(), n);
        const float glide = onePole (30.0, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            level += (target - level) * glide;
            l[i] += (wetL[static_cast<size_t> (i)] - l[i]) * level;
            r[i] += (wetR[static_cast<size_t> (i)] - r[i]) * level;
        }
    }

    void DjBeatFx::processTrans (float* l, float* r, int n, const Settings& s) noexcept
    {
        const float target = s.on ? std::clamp (s.amount, 0.0f, 1.0f) : 0.0f;
        const float glide = onePole (60.0, sampleRate), edge = onePole (220.0, sampleRate);
        const double length = std::max (0.0625, s.beats);
        const double step = 1.0 / (s.beatMs * 0.001 * sampleRate * length);
        // Con rejilla, los cortes caen en su sitio de la canción
        if (s.beat >= 0.0)
            phase = fract (s.beat / length);
        for (int i = 0; i < n; ++i)
        {
            level += (target - level) * glide;
            gate += ((phase < 0.5 ? 1.0f : 0.0f) - gate) * edge;
            const float g = 1.0f - level * (1.0f - gate);
            l[i] *= g;
            r[i] *= g;
            phase = fract (phase + step);
        }
    }

    void DjBeatFx::processRoll (float* l, float* r, int n, const Settings& s) noexcept
    {
        const auto size = static_cast<int> (lineL.size());
        const float target = s.on ? std::clamp (s.amount, 0.0f, 1.0f) : 0.0f;
        const float glide = onePole (60.0, sampleRate);
        const int wanted = std::clamp (static_cast<int> (s.beatMs * std::max (0.0625, s.beats) * 0.001 * sampleRate), 64, size - 4);
        if (s.on && ! rolling)
        {
            rolling = true;
            rollPos = rollFilled = 0;
            rollLength = wanted;
        }
        if (! s.on && level < 0.001f)
            rolling = false;
        if (rolling && s.on && rollFilled >= rollLength)
            rollLength = std::min (wanted, rollFilled);        // acortarlo mientras suena; alargarlo, hasta lo grabado
        for (int i = 0; i < n; ++i)
        {
            level += (target - level) * glide;
            if (! rolling)
                continue;
            const auto at = static_cast<size_t> (rollPos);
            if (rollFilled < rollLength)
            {
                // Primera vuelta: suena la canción mientras se guarda
                lineL[at] = l[i];
                lineR[at] = r[i];
                ++rollFilled;
            }
            else
            {
                // Bordes de 2 ms para que la repetición no chasquee
                const float fade = std::min (1.0f, static_cast<float> (std::min (rollPos, rollLength - 1 - rollPos)) / static_cast<float> (0.002 * sampleRate));
                l[i] += (lineL[at] * fade - l[i]) * level;
                r[i] += (lineR[at] * fade - r[i]) * level;
            }
            if (++rollPos >= rollLength)
                rollPos = 0;
        }
    }

    void DjBeatFx::processFilter (float* l, float* r, int n, const Settings& s) noexcept
    {
        const float target = s.on ? std::clamp (s.amount, 0.0f, 1.0f) : 0.0f;
        const float glide = onePole (30.0, sampleRate);
        const double length = std::max (0.25, s.beats) * 2.0;
        const double step = 1.0 / (s.beatMs * 0.001 * sampleRate * length);
        if (s.beat >= 0.0)
            phase = fract (s.beat / length);
        float f = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            if ((i & 15) == 0)
            {
                // Arriba en el pulso y abajo a mitad de camino, en octavas
                const double sweep = 0.5 + 0.5 * std::cos (2.0 * std::numbers::pi * phase);
                const double hz = 180.0 * std::pow (2.0, sweep * 6.0);
                f = static_cast<float> (2.0 * std::sin (std::numbers::pi * std::min (hz / sampleRate, 0.16)));
            }
            level += (target - level) * glide;
            constexpr float damp = 0.55f;
            for (int c = 0; c < 2; ++c)
            {
                float& x = c == 0 ? l[i] : r[i];
                float& low = svf[static_cast<size_t> (2 * c)];
                float& band = svf[static_cast<size_t> (2 * c + 1)];
                low += f * band;
                const float high = x - low - damp * band;
                band += f * high;
                x += (low - x) * level;
            }
            phase = fract (phase + step);
        }
    }

    void DjBeatFx::processNoise (float* l, float* r, int n, const Settings& s) noexcept
    {
        const float target = s.on ? std::clamp (s.amount, 0.0f, 1.0f) : 0.0f;
        const float glide = onePole (6.0, sampleRate);
        const float high = onePole (400.0 + 5000.0 * target, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            level += (target - level) * glide;
            for (int c = 0; c < 2; ++c)
            {
                const float x = nextNoise (seed);
                float& low = svf[static_cast<size_t> (c)];
                low += (x - low) * high;
                (c == 0 ? l[i] : r[i]) += 0.22f * level * level * (x - low);
            }
        }
    }

    // =====================================================================================
    const char* DjColorFx::name (Type t) noexcept
    {
        switch (t)
        {
            case Type::filter:  return "Filtro";
            case Type::dubEcho: return "Eco dub";
            case Type::space:   return "Espacio";
            case Type::crush:   return "Lo-fi";
            case Type::noise:   return "Ruido";
            case Type::count: break;
        }
        return "";
    }

    DjColorFx::DjColorFx() : reverb (fx::createEffect ("reverb")), crush (fx::createEffect ("lofi"))
    {
        set (*reverb, "size", 0.8f);
        set (*reverb, "mix", 1.0f);
        set (*reverb, "wetOnly", 1.0f);
        set (*crush, "mix", 1.0f);
    }

    void DjColorFx::prepare (double sr, int maxBlock)
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
        const auto size = static_cast<size_t> (1.6 * sampleRate) + 8;
        lineL.assign (size, 0.0f);
        lineR.assign (size, 0.0f);
        wetL.assign (static_cast<size_t> (maxBlock), 0.0f);
        wetR.assign (static_cast<size_t> (maxBlock), 0.0f);
        reverb->prepare (sampleRate, maxBlock);
        crush->prepare (sampleRate, maxBlock);
        reset();
    }

    void DjColorFx::reset() noexcept
    {
        std::fill (lineL.begin(), lineL.end(), 0.0f);
        std::fill (lineR.begin(), lineR.end(), 0.0f);
        write = 0;
        lp = {};
        amountNow = 0.0f;
        reverb->reset();
        crush->reset();
    }

    void DjColorFx::process (float* l, float* r, int n, Type type, float amount, double beatMs) noexcept
    {
        if (lineL.empty() || n <= 0 || n > static_cast<int> (wetL.size()))
            return;
        if (type != active)
        {
            active = type;
            reset();
        }
        if (type == Type::filter || type == Type::count)
            return;
        // Zona muerta en el centro: el mando en reposo no toca el sonido
        amount = std::clamp (amount, -1.0f, 1.0f);
        const float target = std::abs (amount) < 0.03f ? 0.0f : (std::abs (amount) - 0.03f) / 0.97f;
        const bool toLow = amount < 0.0f;
        const float glide = onePole (20.0, sampleRate);
        // Izquierda: el efecto se queda con los graves; derecha: con los agudos
        const float split = onePole (toLow ? 2600.0 - 1900.0 * target : 250.0 + 1700.0 * target, sampleRate);
        const auto colour = [&] (float x, size_t c)
        {
            lp[c] += (x - lp[c]) * split;
            lp[c + 2] += (lp[c] - lp[c + 2]) * split;
            return toLow ? lp[c + 2] : x - lp[c + 2];
        };

        if (type == Type::dubEcho)
        {
            const auto size = static_cast<int> (lineL.size());
            const int delay = std::clamp (static_cast<int> (beatMs * 0.75 * 0.001 * sampleRate), 32, size - 2);
            const float feedback = 0.35f + 0.45f * target;
            for (int i = 0; i < n; ++i)
            {
                amountNow += (target - amountNow) * glide;
                int at = write - delay;
                if (at < 0) at += size;
                const float wl = lineL[static_cast<size_t> (at)], wr = lineR[static_cast<size_t> (at)];
                lineL[static_cast<size_t> (write)] = softClip (colour (l[i] * amountNow * 0.8f + wl * feedback, 0));
                lineR[static_cast<size_t> (write)] = softClip (colour (r[i] * amountNow * 0.8f + wr * feedback, 1));
                if (++write == size) write = 0;
                l[i] += wl;
                r[i] += wr;
            }
            return;
        }
        if (type == Type::noise)
        {
            const float gainNoise = toLow ? 0.8f : 0.3f;          // los graves del ruido llevan mucha menos energía
            for (int i = 0; i < n; ++i)
            {
                amountNow += (target - amountNow) * glide;
                l[i] += gainNoise * amountNow * amountNow * colour (nextNoise (seed), 0);
                r[i] += gainNoise * amountNow * amountNow * colour (nextNoise (seed), 1);
            }
            return;
        }
        if (type == Type::crush)
        {
            if (target <= 0.0f && amountNow < 0.0005f)
            {
                amountNow = 0.0f;
                return;
            }
            set (*crush, "bits", 12.0f - 8.0f * target);
            set (*crush, "rate", 16000.0f - 13000.0f * target);
            std::copy (l, l + n, wetL.begin());
            std::copy (r, r + n, wetR.begin());
            crush->process (wetL.data(), wetR.data(), n);
            for (int i = 0; i < n; ++i)
            {
                amountNow += (target - amountNow) * glide;
                const float mix = std::min (1.0f, amountNow * 4.0f);
                l[i] += (colour (wetL[static_cast<size_t> (i)], 0) - l[i]) * mix;
                r[i] += (colour (wetR[static_cast<size_t> (i)], 1) - r[i]) * mix;
            }
            return;
        }
        // Espacio
        for (int i = 0; i < n; ++i)
        {
            amountNow += (target - amountNow) * glide;
            wetL[static_cast<size_t> (i)] = colour (l[i] * amountNow, 0);
            wetR[static_cast<size_t> (i)] = colour (r[i] * amountNow, 1);
        }
        reverb->process (wetL.data(), wetR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            l[i] += 1.5f * wetL[static_cast<size_t> (i)];
            r[i] += 1.5f * wetR[static_cast<size_t> (i)];
        }
    }
}
