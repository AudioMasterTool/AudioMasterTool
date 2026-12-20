#include "modules/editor/EditorProcessing.h"
#include "i18n/I18n.h"

#include "practice/PracticePlayer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace amt::modules::editorfx
{
    namespace edit = dsp::edit;

    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        juce::String number (double v, int decimals)
        {
            if (decimals <= 0)
                return juce::String (juce::roundToInt (v));
            return juce::String (v, decimals).replaceCharacter ('.', ',');
        }

        double finiteOr (double v, double fallback) noexcept { return std::isfinite (v) ? v : fallback; }
    }

    // =====================================================================================
    bool Settings::timePitchIsNeutral() const noexcept
    {
        return std::abs (tempo - 1.0) < 1e-9 && std::abs (semitones) < 1e-9 && std::abs (speed - 1.0) < 1e-9;
    }

    bool Settings::levelIsNeutral() const noexcept
    {
        return std::abs (gainDb) < 1e-9 && std::abs (pan) < 1e-9;
    }

    Settings Settings::clamped() const noexcept
    {
        Settings c;
        c.gainDb = juce::jlimit (-maxGainDb, maxGainDb, finiteOr (gainDb, 0.0));
        c.pan = juce::jlimit (-1.0, 1.0, finiteOr (pan, 0.0));
        c.tempo = juce::jlimit (minTempo, maxTempo, finiteOr (tempo, 1.0));
        c.semitones = juce::jlimit (-maxSemitones, maxSemitones, finiteOr (semitones, 0.0));
        c.speed = juce::jlimit (minSpeed, maxSpeed, finiteOr (speed, 1.0));
        return c;
    }

    // =====================================================================================
    namespace
    {
        /** Ventana de Kaiser (beta 9: unos -90 dB fuera de banda) en tabla, de 0 (centro) a 1 (borde). */
        class KaiserTable
        {
        public:
            KaiserTable()
            {
                constexpr double beta = 9.0;
                const double norm = besselI0 (beta);
                for (size_t i = 0; i < values.size(); ++i)
                {
                    const double x = static_cast<double> (i) / static_cast<double> (values.size() - 2);
                    values[i] = x >= 1.0 ? 0.0 : besselI0 (beta * std::sqrt (1.0 - x * x)) / norm;
                }
            }
            double operator() (double x) const noexcept
            {
                x = std::abs (x) * static_cast<double> (values.size() - 2);
                const auto i = static_cast<size_t> (x);
                if (i + 1 >= values.size())
                    return 0.0;
                const double f = x - static_cast<double> (i);
                return values[i] + (values[i + 1] - values[i]) * f;
            }

        private:
            static double besselI0 (double x)
            {
                double sum = 1.0, term = 1.0;
                for (int k = 1; k < 64; ++k)
                {
                    term *= (x / (2.0 * k)) * (x / (2.0 * k));
                    sum += term;
                    if (term < sum * 1e-17)
                        break;
                }
                return sum;
            }
            std::array<double, 8194> values {};
        };
    }

    edit::Channels resample (const edit::Channels& in, double ratio)
    {
        if (in.empty() || ! (ratio > 0.0) || std::abs (ratio - 1.0) < 1e-12)
            return in;
        static const KaiserTable window;
        const auto inLength = static_cast<std::int64_t> (edit::length (in));
        const auto outLength = static_cast<std::int64_t> (std::ceil (static_cast<double> (inLength) / ratio));
        // Sinc con ventana evaluado en cada muestra (sin tabla de fases): al reducir, el filtro se
        // estrecha para no plegar lo que pasa de la nueva mitad de la frecuencia de muestreo.
        const double scale = std::max (1.0, ratio);
        const double cutoff = 0.95 / scale;                 // fracción de la mitad de la frecuencia de muestreo
        const double halfWidth = 48.0 * scale;              // en muestras de entrada
        const double step = juce::MathConstants<double>::pi * cutoff;
        const double cosStep = std::cos (step), sinStep = std::sin (step);
        edit::Channels out;
        for (const auto& c : in)
        {
            std::vector<float> o (static_cast<size_t> (std::max<std::int64_t> (0, outLength)));
            for (std::int64_t k = 0; k < outLength; ++k)
            {
                const double pos = static_cast<double> (k) * ratio;
                const auto first = std::max<std::int64_t> (0, static_cast<std::int64_t> (std::floor (pos - halfWidth)) + 1);
                const auto last = std::min<std::int64_t> (inLength - 1, static_cast<std::int64_t> (std::floor (pos + halfWidth)));
                double sum = 0.0;
                if (first <= last)
                {
                    // sin (pi * cutoff * (pos - i)) por rotación: cada muestra resta 'step' al ángulo
                    double t = pos - static_cast<double> (first);
                    const double angle = step * t;
                    double sn = std::sin (angle), cs = std::cos (angle);
                    for (auto i = first; i <= last; ++i, t -= 1.0)
                    {
                        const double h = std::abs (t) < 1e-9 ? cutoff : sn / (juce::MathConstants<double>::pi * t);
                        sum += static_cast<double> (c[static_cast<size_t> (i)]) * h * window (t / halfWidth);
                        const double nextSn = sn * cosStep - cs * sinStep;
                        cs = cs * cosStep + sn * sinStep;
                        sn = nextSn;
                    }
                }
                o[static_cast<size_t> (k)] = static_cast<float> (sum);
            }
            out.push_back (std::move (o));
        }
        return out;
    }

    juce::String timePitch (const edit::Channels& in, double sampleRate, const Settings& settings,
                            edit::Channels& out, const KeepGoing& keepGoing)
    {
        const auto s = settings.clamped();
        if (in.empty() || edit::length (in) == 0)
            return u ("No hay audio.");
        if (s.timePitchIsNeutral())
        {
            out = in;
            return {};
        }
        if (std::abs (s.tempo - 1.0) < 1e-9 && std::abs (s.semitones) < 1e-9)
        {
            if (keepGoing && ! keepGoing (0.0))
                return u ("Cancelado.");
            out = resample (in, s.speed);
            return {};
        }

        const auto length = edit::length (in);
        const auto outEstimate = static_cast<double> (length) / (s.tempo * s.speed);
        if (outEstimate > sampleRate * 60.0 * 40.0 || outEstimate > static_cast<double> (std::numeric_limits<int>::max() - 1))
            return u ("El resultado duraría más de 40 minutos.");

        auto buffer = std::make_shared<juce::AudioBuffer<float>> (static_cast<int> (in.size()), static_cast<int> (length));
        for (size_t c = 0; c < in.size(); ++c)
            buffer->copyFrom (static_cast<int> (c), 0, in[c].data(), static_cast<int> (length));
        practice::Track track;
        track.shared = buffer;
        track.sampleRate = sampleRate;
        juce::AudioBuffer<float> rendered;
        const auto error = practice::PracticePlayer::render (track, sampleRate, s.tempo * s.speed, s.semitones + 12.0 * std::log2 (s.speed),
                                                             0.0, 0.0, rendered, keepGoing);
        if (error.isNotEmpty())
            return error;
        out.clear();
        for (size_t c = 0; c < in.size(); ++c)
        {
            const float* d = rendered.getReadPointer (std::min (static_cast<int> (c), rendered.getNumChannels() - 1));
            out.emplace_back (d, d + rendered.getNumSamples());
        }
        return {};
    }

    // =====================================================================================
    bool chainIsActive (const fx::EffectChain& chain)
    {
        for (int i = 0; i < chain.size(); ++i)
            if (auto* slot = chain.getSlot (i); slot != nullptr && ! slot->isBypassed())
                return true;
        return false;
    }

    juce::String applyChain (fx::EffectChain& chain, edit::Channels& audio, double sampleRate, bool withTail, const KeepGoing& keepGoing)
    {
        if (audio.empty() || sampleRate <= 0.0)
            return u ("No hay audio.");
        constexpr int block = 512;
        chain.prepare (sampleRate, block);
        chain.reset();
        const auto latency = static_cast<size_t> (std::max (0, chain.latencySamples()));
        const auto length = edit::length (audio);
        const bool mono = audio.size() == 1;
        const auto maxTail = withTail ? static_cast<size_t> (sampleRate * 30.0) : 0;
        const auto quietNeeded = static_cast<size_t> (sampleRate * 0.25);
        constexpr float quiet = 3.1623e-5f;                    // -90 dBFS

        std::vector<float> l (block), r (block);
        edit::Channels result (audio.size());
        for (auto& c : result)
            c.reserve (length + (withTail ? static_cast<size_t> (sampleRate * 2.0) : 0));

        size_t fed = 0, produced = 0, tail = 0, quietRun = 0, lastLoud = 0;
        const float* srcL = audio[0].data();
        const float* srcR = mono ? audio[0].data() : audio[1].data();
        while (true)
        {
            const size_t written = result[0].size();
            if (written >= length && (! withTail || quietRun >= quietNeeded || tail >= maxTail))
                break;
            for (int i = 0; i < block; ++i)
            {
                const size_t k = fed + static_cast<size_t> (i);
                l[static_cast<size_t> (i)] = k < length ? srcL[k] : 0.0f;
                r[static_cast<size_t> (i)] = k < length ? srcR[k] : 0.0f;
            }
            fed += block;
            chain.process (l.data(), r.data(), block);
            for (int i = 0; i < block; ++i, ++produced)
            {
                if (produced < latency)
                    continue;
                const size_t index = result[0].size();
                if (index >= length)
                {
                    if (! withTail || quietRun >= quietNeeded || tail >= maxTail)
                        break;
                    ++tail;
                }
                const float a = l[static_cast<size_t> (i)], b = r[static_cast<size_t> (i)];
                if (mono)
                    result[0].push_back (0.5f * (a + b));
                else
                {
                    result[0].push_back (a);
                    result[1].push_back (b);
                }
                if (index >= length)
                {
                    const float level = std::max (std::abs (a), std::abs (b));
                    if (level < quiet)
                        ++quietRun;
                    else
                    {
                        quietRun = 0;
                        lastLoud = index + 1;
                    }
                }
            }
            if (keepGoing && (fed / block) % 64 == 0
                && ! keepGoing (std::min (1.0, static_cast<double> (result[0].size()) / static_cast<double> (std::max<size_t> (1, length)))))
                return u ("Cancelado.");
        }
        // La cola se corta donde deja de oírse (con 10 ms de margen)
        if (withTail)
        {
            const auto keep = std::max (length, std::min (result[0].size(), lastLoud + static_cast<size_t> (sampleRate * 0.01)));
            for (auto& c : result)
                c.resize (keep);
        }
        // Algún pedal pudo devolver valores no finitos: se dejan en silencio
        for (auto& c : result)
            for (auto& x : c)
                if (! std::isfinite (x))
                    x = 0.0f;
        audio = std::move (result);
        return {};
    }

    void applyGainPan (edit::Channels& audio, double gainDb, double pan)
    {
        const auto g = static_cast<float> (juce::Decibels::decibelsToGain (gainDb, -200.0));
        pan = audio.size() == 2 ? juce::jlimit (-1.0, 1.0, pan) : 0.0;
        for (size_t c = 0; c < audio.size(); ++c)
        {
            float side = 1.0f;
            if (c == 0 && pan > 0.0) side = static_cast<float> (1.0 - pan);
            if (c == 1 && pan < 0.0) side = static_cast<float> (1.0 + pan);
            const float k = g * side;
            if (std::abs (k - 1.0f) < 1e-9f)
                continue;
            for (auto& x : audio[c])
                x *= k;
        }
    }

    juce::String describe (const Settings& settings, const fx::EffectChain* chain)
    {
        const auto s = settings.clamped();
        juce::StringArray parts;
        if (std::abs (s.gainDb) > 1e-9)
            parts.add (u ("volumen ") + (s.gainDb > 0.0 ? "+" : "") + number (s.gainDb, 1) + " dB");
        if (std::abs (s.pan) > 1e-9)
            parts.add (u ("panorama ") + (s.pan < 0.0 ? u ("izq. ") : u ("der. ")) + juce::String (juce::roundToInt (std::abs (s.pan) * 100.0)) + " %");
        if (std::abs (s.tempo - 1.0) > 1e-9)
            parts.add (u ("tempo ") + juce::String (juce::roundToInt (s.tempo * 100.0)) + " %");
        if (std::abs (s.semitones) > 1e-9)
            parts.add (u ("tono ") + (s.semitones > 0.0 ? "+" : "") + number (s.semitones, std::abs (s.semitones - std::round (s.semitones)) > 1e-9 ? 2 : 0) + " st");
        if (std::abs (s.speed - 1.0) > 1e-9)
            parts.add (u ("velocidad ") + juce::String (juce::roundToInt (s.speed * 100.0)) + " %");
        if (chain != nullptr)
            for (int i = 0; i < chain->size(); ++i)
                if (auto* slot = chain->getSlot (i); slot != nullptr && ! slot->isBypassed())
                    parts.add (slot->getName());
        return u ("Procesar: ") + (parts.isEmpty() ? u ("nada") : parts.joinIntoString (", "));
    }
}
