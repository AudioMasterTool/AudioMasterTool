#include "practice/PracticePlayer.h"
#include "i18n/I18n.h"

#include <signalsmith-stretch/signalsmith-stretch.h>

#include <algorithm>
#include <cmath>

namespace amt::practice
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        using Stretch = signalsmith::stretch::SignalsmithStretch<float>;

        // Lo más rápido que se puede leer la canción: tempo x2, velocidad x2 y archivo a 192 kHz con salida a 44,1 kHz
        constexpr double maxRate = PracticePlayer::maxTempo * PracticePlayer::maxSpeed * 192000.0 / 44100.0;

        /** Interpolación cúbica de Hermite (exacta en posiciones enteras; ceros fuera del audio). */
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

        /** Copia [from, from + count) de la canción (con ceros fuera de ella). */
        void copyRange (const Track& t, std::int64_t from, int count, float* const* dest) noexcept
        {
            const auto& audio = t.data();
            const auto length = static_cast<std::int64_t> (audio.getNumSamples());
            for (int c = 0; c < 2; ++c)
            {
                float* d = dest[c];
                if (audio.getNumChannels() == 0)
                {
                    std::fill (d, d + count, 0.0f);
                    continue;
                }
                const float* src = audio.getReadPointer (std::min (c, audio.getNumChannels() - 1));
                int i = 0;
                for (; i < count && from + i < 0; ++i)
                    d[i] = 0.0f;
                const auto avail = std::clamp<std::int64_t> (length - (from + i), 0, count - i);
                if (avail > 0)
                {
                    juce::FloatVectorOperations::copy (d + i, src + from + i, static_cast<int> (avail));
                    i += static_cast<int> (avail);
                }
                for (; i < count; ++i)
                    d[i] = 0.0f;
            }
        }
    }

    void Track::computePeaks()
    {
        const int n = audio.getNumSamples();
        peaks.assign (static_cast<size_t> ((n + peakBin - 1) / peakBin), 0.0f);
        for (int ch = 0; ch < audio.getNumChannels(); ++ch)
        {
            const float* d = audio.getReadPointer (ch);
            for (size_t b = 0; b < peaks.size(); ++b)
            {
                const int start = static_cast<int> (b) * peakBin;
                const auto range = juce::FloatVectorOperations::findMinAndMax (d + start, std::min (peakBin, n - start));
                peaks[b] = std::max (peaks[b], std::min (1.0f, std::max (std::abs (range.getStart()), std::abs (range.getEnd()))));
            }
        }
    }

    // =====================================================================================
    struct PracticePlayer::Impl
    {
        Stretch stretch;
        std::vector<float> inL, inR, seekL, seekR;
        double inputPos = 0.0;          // muestra de la canción por la que va la entrada
        double fraction = 0.0;
        const Track* current = nullptr;
        double lastTranspose = -1.0;
        bool needsAlignedStart = true;
        bool wasLooping = false;
        bool wasDirect = false;
        double lastLatency = 0.0;       // retardo del estirador en el último bloque (muestras de la canción)
        bool wasVinyl = false;
        double vinylRate = 0.0;         // velocidad suavizada del modo vinilo
        int rampSerialSeen = -1;
        double rampElapsed = 0.0;
        double rampStart = 0.0;
        double heard = 0.0;             // segundo que se oía al acabar el último bloque
        const StemSet* stems = nullptr; // solo durante process()
        std::array<float, StemSet::maxStems> stemFrom { 0.0f, 0.0f, 0.0f, 0.0f }, stemTo { 0.0f, 0.0f, 0.0f, 0.0f };   // lo que se quita de cada una
        bool removing = false;
        float stemRamp = 0.0f;          // 0..1 dentro del bloque (lectura muestra a muestra)
    };

    PracticePlayer::PracticePlayer() : impl (std::make_unique<Impl>()) {}
    PracticePlayer::~PracticePlayer() = default;

    void PracticePlayer::prepare (double sr, int maxBlockSize)
    {
        juce::ignoreUnused (maxBlockSize);
        sampleRate.store (sr > 0.0 ? sr : 44100.0);
        auto& s = *impl;
        s.stretch.presetDefault (2, static_cast<float> (sampleRate.load()));
        const auto inputCapacity = static_cast<size_t> (std::ceil (maxChunk * maxRate)) + 16;
        const auto seekCapacity = static_cast<size_t> (s.stretch.inputLatency()
                                                       + std::ceil (maxRate * s.stretch.outputLatency())
                                                       + s.stretch.seekLength()) + 16;
        s.inL.assign (inputCapacity, 0.0f);
        s.inR.assign (inputCapacity, 0.0f);
        s.seekL.assign (seekCapacity, 0.0f);
        s.seekR.assign (seekCapacity, 0.0f);
        s.lastTranspose = -1.0;
        s.needsAlignedStart = true;
        prepared.store (true);
    }

    void PracticePlayer::deviceStopped()
    {
        playing.store (false);
    }

    std::unique_ptr<Track> PracticePlayer::setTrack (std::unique_ptr<Track> t)
    {
        playing.store (false);
        position.store (0.0);
        seekTarget.store (0.0);
        seekRequested.store (true);
        loopEnabled.store (false);
        slipCancel();
        stemPublisher.publish (nullptr);
        for (auto& g : stemGain)
            g.store (1.0f);
        return trackPublisher.publish (std::move (t));
    }

    void PracticePlayer::setStems (std::unique_ptr<StemSet> stems)
    {
        stemPublisher.publish (std::move (stems));
    }

    void PracticePlayer::updateStemGains (int) noexcept
    {
        auto& s = *impl;
        s.removing = false;
        for (size_t k = 0; k < s.stemTo.size(); ++k)
        {
            s.stemFrom[k] = s.stemTo[k];
            s.stemTo[k] = s.stems != nullptr && ! s.stems->samples[k].empty() ? 1.0f - stemGain[k].load() : 0.0f;
            s.removing = s.removing || s.stemFrom[k] > 0.0f || s.stemTo[k] > 0.0f;
        }
        if (s.stems == nullptr)
            s.removing = false;
    }

    /** Resta de lo leído [from, from + count) las pistas quitadas, con rampa de un bloque a otro. */
    void PracticePlayer::removeStems (const Track& track, std::int64_t from, int count, float* const* dest) noexcept
    {
        auto& s = *impl;
        if (! s.removing || count <= 0)
            return;
        const auto length = static_cast<std::int64_t> (track.data().getNumSamples());
        for (size_t k = 0; k < s.stemTo.size(); ++k)
        {
            if (s.stemFrom[k] <= 0.0f && s.stemTo[k] <= 0.0f)
                continue;
            const auto& data = s.stems->samples[k];
            const auto frames = std::min (length, static_cast<std::int64_t> (data.size() / 2));
            constexpr float scale = 1.0f / 32768.0f;
            const float step = (s.stemTo[k] - s.stemFrom[k]) / static_cast<float> (count);
            float g = s.stemFrom[k];
            for (int i = 0; i < count; ++i, g += step)
            {
                const auto at = from + i;
                if (at < 0 || at >= frames)
                    continue;
                dest[0][i] -= g * scale * static_cast<float> (data[static_cast<size_t> (2 * at)]);
                dest[1][i] -= g * scale * static_cast<float> (data[static_cast<size_t> (2 * at + 1)]);
            }
        }
    }

    /** Lo mismo para una muestra leída entre dos (lectura directa y vinilo). */
    void PracticePlayer::removeStemsAt (const Track& track, double at, float& left, float& right) noexcept
    {
        const auto& s = *impl;
        const auto length = static_cast<std::int64_t> (track.data().getNumSamples());
        const auto i = static_cast<std::int64_t> (std::floor (at));
        const auto t = static_cast<float> (at - static_cast<double> (i));
        // La misma curva que la lectura de la canción: si no, al quitar una pista quedaría un resto agudo
        const float w0 = ((-0.5f * t + 1.0f) * t - 0.5f) * t;
        const float w1 = (1.5f * t - 2.5f) * t * t + 1.0f;
        const float w2 = ((-1.5f * t + 2.0f) * t + 0.5f) * t;
        const float w3 = (0.5f * t - 0.5f) * t * t;
        const float w[4] = { w0, w1, w2, w3 };
        for (size_t k = 0; k < s.stemTo.size(); ++k)
        {
            const float g = s.stemFrom[k] + (s.stemTo[k] - s.stemFrom[k]) * s.stemRamp;
            if (g <= 0.0f)
                continue;
            const auto& data = s.stems->samples[k];
            const auto frames = std::min (length, static_cast<std::int64_t> (data.size() / 2));
            float l = 0.0f, r = 0.0f;
            for (int m = 0; m < 4; ++m)
                if (const auto j = i - 1 + m; j >= 0 && j < frames)
                {
                    l += w[m] * static_cast<float> (data[static_cast<size_t> (2 * j)]);
                    r += w[m] * static_cast<float> (data[static_cast<size_t> (2 * j + 1)]);
                }
            left -= g * l / 32768.0f;
            right -= g * r / 32768.0f;
        }
    }

    std::unique_ptr<Track> PracticePlayer::replaceTrack (std::unique_ptr<Track> t)
    {
        const double length = t != nullptr ? t->lengthSeconds() : 0.0;
        if (t == nullptr)
            playing.store (false);
        const double keep = juce::jlimit (0.0, length, position.load());
        auto previous = trackPublisher.publish (std::move (t));
        seekTarget.store (keep);
        position.store (keep);
        seekRequested.store (true);
        return previous;
    }

    void PracticePlayer::play()
    {
        const auto* t = getTrack();
        if (t == nullptr)
            return;
        // Si estaba al final, se empieza de nuevo
        if (position.load() >= t->lengthSeconds() - 0.05)
        {
            seekTarget.store (loopEnabled.load() ? loopA.load() : 0.0);
            seekRequested.store (true);
        }
        playing.store (true);
    }

    void PracticePlayer::pause()
    {
        playing.store (false);
    }

    void PracticePlayer::seek (double seconds)
    {
        const auto* t = getTrack();
        const double length = t != nullptr ? t->lengthSeconds() : 0.0;
        seekTarget.store (juce::jlimit (0.0, length, seconds));
        position.store (seekTarget.load());
        seekRequested.store (true);
    }

    void PracticePlayer::vinylFollow (double targetSeconds) noexcept
    {
        vinylTarget.store (std::isfinite (targetSeconds) ? targetSeconds : 0.0);
        vinylMode.store (1);
    }

    void PracticePlayer::vinylRamp (double fromRate, double toRate, double seconds) noexcept
    {
        auto safe = [] (double v) { return std::isfinite (v) ? juce::jlimit (-maxVinylRate, maxVinylRate, v) : 0.0; };
        rampFrom.store (safe (fromRate));
        rampTo.store (safe (toRate));
        rampSeconds.store (std::isfinite (seconds) ? juce::jlimit (0.0, 30.0, seconds) : 0.0);
        vinylRampDone.store (false);
        rampSerial.fetch_add (1);
        vinylMode.store (2);
    }

    void PracticePlayer::setLoop (double a, double b, bool enabled)
    {
        if (b < a)
            std::swap (a, b);
        loopA.store (std::max (0.0, a));
        loopB.store (std::max (0.0, b));
        const bool valid = enabled && b - a >= 0.05;
        if (valid && ! loopEnabled.load())
            loopCount.store (0);
        loopEnabled.store (valid);
    }

    // =====================================================================================
    void PracticePlayer::process (float* left, float* right, int n) noexcept
    {
        juce::FloatVectorOperations::clear (left, n);
        juce::FloatVectorOperations::clear (right, n);
        if (! prepared.load() || n <= 0 || n > maxChunk)
            return;

        const RtPublisher<Track>::Reader t (trackPublisher);
        auto& s = *impl;
        if (t.get() != s.current)
        {
            s.current = t.get();
            s.needsAlignedStart = true;
        }
        if (! t)
            return;

        const double devRate = sampleRate.load();
        const double fileRate = t->sampleRate;
        const auto& audio = t->data();
        const auto length = static_cast<double> (audio.getNumSamples());
        const double spd = speed.load();
        const double rate = tempo.load() * spd * fileRate / devRate;
        const double transpose = std::pow (2.0, pitch.load() / 12.0) * spd * fileRate / devRate;
        if (std::abs (transpose - s.lastTranspose) > 1e-9)
        {
            s.stretch.setTransposeFactor (static_cast<float> (transpose));
            s.lastTranspose = transpose;
        }
        // Latencia en muestras de la canción entre lo que entra en el estirador y lo que se oye
        const double latencyIn = s.stretch.inputLatency() + rate * s.stretch.outputLatency();
        const bool direct = directWhenNeutral.load() && std::abs (tempo.load() - 1.0) < 1e-9 && std::abs (pitch.load()) < 1e-9;

        const RtPublisher<StemSet>::Reader stemReader (stemPublisher);
        s.stems = stemReader.get();
        updateStemGains (n);

        // Deslizamiento: la canción sigue por detrás a su velocidad
        const int slip = slipRequest.exchange (0);
        if (slip == 1 && ! slipActive.load())
        {
            slipPosition.store (s.heard);
            slipActive.store (true);
        }
        if (slip == 3)
            slipActive.store (false);
        if (slip == 2 && slipActive.exchange (false))
        {
            loopEnabled.store (false);
            vinylMode.store (0);
            seekTarget.store (juce::jlimit (0.0, length / fileRate, slipPosition.load()));
            seekRequested.store (true);
        }
        if (slipActive.load())
            slipPosition.store (std::min (length / fileRate, slipPosition.load() + n * tempo.load() * spd / devRate));

        if (seekRequested.exchange (false))
        {
            s.heard = seekTarget.load();
            s.inputPos = juce::jlimit (0.0, length, seekTarget.load() * fileRate);
            s.needsAlignedStart = true;
        }

        const int vinyl = vinylMode.load();
        if (vinyl != 0)
        {
            processVinyl (*t, vinyl, left, right, n);
            s.heard = position.load();
            return;
        }
        if (s.wasVinyl)
        {
            // Sale del modo vinilo: se sigue justo donde está el disco
            s.wasVinyl = false;
            s.wasDirect = false;
            s.needsAlignedStart = true;
            vinylRateNow.store (0.0);
        }
        if (! playing.load())
            return;

        if (direct)
        {
            // Lectura directa: lo que entra es lo que se oye (sin retardo)
            if (! s.wasDirect && ! s.needsAlignedStart)
                s.inputPos = std::max (0.0, s.inputPos - s.lastLatency);
            s.wasDirect = true;
            s.needsAlignedStart = true;          // si vuelve al estirador, arranca alineado aquí
            s.fraction = 0.0;
            const double increment = spd * fileRate / devRate;
            const int samples = audio.getNumSamples();
            const float* l = audio.getNumChannels() > 0 ? audio.getReadPointer (0) : nullptr;
            const float* r = audio.getNumChannels() > 1 ? audio.getReadPointer (1) : l;
            const bool loop = loopEnabled.load();
            const double loopStart = loopA.load() * fileRate;
            const double loopEnd = std::min (length, loopB.load() * fileRate);
            bool finished = l == nullptr;
            for (int i = 0; i < n && ! finished; ++i)
            {
                if (loop && s.inputPos >= loopEnd)
                {
                    s.inputPos = loopStart + std::fmod (s.inputPos - loopEnd, std::max (1.0, loopEnd - loopStart));
                    loopCount.fetch_add (1);
                }
                if (s.inputPos >= length)
                {
                    finished = true;
                    break;
                }
                left[i] = hermite (l, samples, s.inputPos);
                right[i] = r == l ? left[i] : hermite (r, samples, s.inputPos);
                if (s.removing)
                {
                    s.stemRamp = static_cast<float> (i + 1) / static_cast<float> (n);
                    removeStemsAt (*t, s.inputPos, left[i], right[i]);
                }
                s.inputPos += increment;
            }
            if (! loop && s.wasLooping)
                loopCount.store (0);
            s.wasLooping = loop;
            const float vol = volume.load();
            if (std::abs (vol - 1.0f) > 1e-6f)
            {
                juce::FloatVectorOperations::multiply (left, vol, n);
                juce::FloatVectorOperations::multiply (right, vol, n);
            }
            position.store (juce::jlimit (0.0, length / fileRate, s.inputPos / fileRate));
            s.heard = position.load();
            if (finished || (! loop && s.inputPos >= length))
            {
                playing.store (false);
                position.store (length / fileRate);
                s.inputPos = length;
            }
            return;
        }
        s.wasDirect = false;

        float* seekPtrs[2] = { s.seekL.data(), s.seekR.data() };
        auto alignedStart = [&]
        {
            // Arranque alineado: lo que suene a continuación empieza justo en inputPos
            const int len = std::min (static_cast<int> (s.seekL.size()), s.stretch.outputSeekLength (static_cast<float> (rate)));
            copyRange (*t, static_cast<std::int64_t> (s.inputPos), len, seekPtrs);
            removeStems (*t, static_cast<std::int64_t> (s.inputPos), len, seekPtrs);
            s.stretch.outputSeek (seekPtrs, len);
            s.inputPos += len;
            s.fraction = 0.0;
        };
        if (s.needsAlignedStart)
        {
            alignedStart();
            s.needsAlignedStart = false;
        }

        float* outPtrs[2] = { left, right };
        float* inPtrs[2] = { s.inL.data(), s.inR.data() };
        const bool loop = loopEnabled.load();
        const double loopStart = loopA.load() * fileRate;
        const double loopEnd = std::min (length, loopB.load() * fileRate);
        int done = 0;
        int guard = 0;
        while (done < n && guard++ < 4)
        {
            int outCount = n - done;
            if (loop && s.inputPos - latencyIn >= loopEnd)
            {
                // Se activó el bucle con la reproducción ya pasado B: vuelve a A
                s.inputPos = loopStart;
                alignedStart();
            }
            // ¿Llega al final del bucle en este bloque? (se mide con lo que se oye, no con lo que entra)
            const double heard = s.inputPos - latencyIn;
            bool wrap = false;
            if (loop && heard < loopEnd && heard + outCount * rate >= loopEnd)
            {
                outCount = std::clamp (static_cast<int> ((loopEnd - heard) / rate), 1, n - done);
                wrap = true;
            }
            const double needed = outCount * rate + s.fraction;
            const int inCount = std::min (static_cast<int> (s.inL.size()), static_cast<int> (needed));
            s.fraction = needed - inCount;
            copyRange (*t, static_cast<std::int64_t> (s.inputPos), inCount, inPtrs);
            removeStems (*t, static_cast<std::int64_t> (s.inputPos), inCount, inPtrs);
            float* outOffset[2] = { outPtrs[0] + done, outPtrs[1] + done };
            s.stretch.process (inPtrs, inCount, outOffset, outCount);
            s.inputPos += inCount;
            done += outCount;

            if (wrap)
            {
                // Vuelta suave al punto A: se da al estiramiento lo que hay justo antes de A
                const int pre = std::min (static_cast<int> (s.seekL.size()), s.stretch.seekLength());
                const double target = loopStart + latencyIn;
                copyRange (*t, static_cast<std::int64_t> (target) - pre, pre, seekPtrs);
                removeStems (*t, static_cast<std::int64_t> (target) - pre, pre, seekPtrs);
                s.stretch.seek (seekPtrs, pre, rate);
                s.inputPos = target;
                loopCount.fetch_add (1);
            }
        }
        if (! loop && s.wasLooping)
            loopCount.store (0);
        s.wasLooping = loop;

        const float vol = volume.load();
        if (std::abs (vol - 1.0f) > 1e-6f)
        {
            juce::FloatVectorOperations::multiply (left, vol, n);
            juce::FloatVectorOperations::multiply (right, vol, n);
        }

        s.lastLatency = latencyIn;
        const double heardSeconds = std::max (0.0, (s.inputPos - latencyIn) / fileRate);
        position.store (std::min (heardSeconds, length / fileRate));
        s.heard = position.load();
        if (! loop && s.inputPos - latencyIn >= length)
        {
            playing.store (false);
            position.store (length / fileRate);
            s.inputPos = length;
        }
    }

    void PracticePlayer::processVinyl (const Track& t, int mode, float* left, float* right, int n) noexcept
    {
        auto& s = *impl;
        const double devRate = sampleRate.load();
        const double fileRate = t.sampleRate;
        const auto& audio = t.data();
        const int samples = audio.getNumSamples();
        const auto length = static_cast<double> (samples);
        const float* l = audio.getNumChannels() > 0 ? audio.getReadPointer (0) : nullptr;
        const float* r = audio.getNumChannels() > 1 ? audio.getReadPointer (1) : l;
        if (l == nullptr || samples < 4 || devRate <= 0.0)
            return;

        if (! s.wasVinyl)
        {
            // Entra lo que se está oyendo (el estirador lee por delante) y a la velocidad que sonaba
            s.wasVinyl = true;
            s.inputPos = juce::jlimit (0.0, length - 1.0, position.load() * fileRate);
            s.vinylRate = playing.load() ? tempo.load() * speed.load() : 0.0;
        }
        const int serial = rampSerial.load();
        if (mode == 2 && serial != s.rampSerialSeen)
        {
            s.rampSerialSeen = serial;
            s.rampElapsed = 0.0;
            s.rampStart = rampFrom.load();
        }
        const double rampEnd = rampTo.load();
        const double rampLength = rampSeconds.load();
        const double targetPos = vinylTarget.load() * fileRate;
        const double step = fileRate / devRate;               // muestras de la canción por muestra de salida a velocidad 1
        const double dt = 1.0 / devRate;
        // Suavizado de la velocidad (8 ms): sin chasquidos al tocar o soltar el disco
        const double smooth = 1.0 - std::exp (-dt / 0.008);
        constexpr double followTime = 0.03;                    // lo que tarda en alcanzar la mano

        for (int i = 0; i < n; ++i)
        {
            double wanted = 0.0;
            if (mode == 1)
            {
                wanted = (targetPos - s.inputPos) / fileRate / followTime;
            }
            else
            {
                const double f = rampLength > 0.0 ? std::min (1.0, s.rampElapsed / rampLength) : 1.0;
                wanted = s.rampStart + (rampEnd - s.rampStart) * f;
                s.rampElapsed += dt;
            }
            wanted = juce::jlimit (-maxVinylRate, maxVinylRate, wanted);
            s.vinylRate += (wanted - s.vinylRate) * smooth;
            // Muy despacio la aguja casi no da señal; parado, nada (si no, quedaría la muestra fija: continua)
            const auto gain = static_cast<float> (std::min (1.0, std::abs (s.vinylRate) / 0.1));
            left[i] = gain * hermite (l, samples, s.inputPos);
            right[i] = r == l ? left[i] : gain * hermite (r, samples, s.inputPos);
            if (s.removing)
            {
                float rl = 0.0f, rr = 0.0f;
                s.stemRamp = static_cast<float> (i + 1) / static_cast<float> (n);
                removeStemsAt (t, s.inputPos, rl, rr);
                left[i] += gain * rl;
                right[i] += gain * rr;
            }
            s.inputPos += s.vinylRate * step;
            if (s.inputPos < 0.0)
            {
                s.inputPos = 0.0;
                s.vinylRate = 0.0;
            }
            else if (s.inputPos > length - 1.0)
            {
                s.inputPos = length - 1.0;
                s.vinylRate = 0.0;
            }
        }
        if (mode == 2 && s.rampElapsed >= rampLength && std::abs (s.vinylRate - rampEnd) < 0.02)
            vinylRampDone.store (true);

        const float vol = volume.load();
        if (std::abs (vol - 1.0f) > 1e-6f)
        {
            juce::FloatVectorOperations::multiply (left, vol, n);
            juce::FloatVectorOperations::multiply (right, vol, n);
        }
        vinylRateNow.store (s.vinylRate);
        position.store (s.inputPos / fileRate);
    }

    // =====================================================================================
    juce::String PracticePlayer::render (const Track& t, double outputRate, double tempoRatio, double semitones,
                                         double from, double to, juce::AudioBuffer<float>& out,
                                         const std::function<bool (double)>& keepGoing)
    {
        const double fileRate = t.sampleRate;
        const auto length = static_cast<double> (t.data().getNumSamples());
        double start = juce::jlimit (0.0, length, from * fileRate);
        double end = to > 0.0 ? juce::jlimit (0.0, length, to * fileRate) : length;
        if (end - start < fileRate * 0.05)
            return u ("El tramo es demasiado corto.");
        tempoRatio = juce::jlimit (minTempo * minSpeed, maxTempo * maxSpeed, tempoRatio);
        const double rate = tempoRatio * fileRate / outputRate;
        const auto outLength = static_cast<std::int64_t> (std::ceil ((end - start) / rate));
        if (outLength > static_cast<std::int64_t> (outputRate * 60.0 * 40.0))
            return u ("El resultado dura más de 40 minutos.");

        Stretch stretch;
        stretch.presetDefault (2, static_cast<float> (outputRate));
        stretch.setTransposeFactor (static_cast<float> (std::pow (2.0, semitones / 12.0) * fileRate / outputRate));

        out.setSize (2, static_cast<int> (outLength));
        out.clear();

        constexpr int chunk = 4096;
        std::vector<float> l (static_cast<size_t> (std::ceil (chunk * rate)) + 16), r (l.size());
        float* in[2] = { l.data(), r.data() };

        const int seekLen = stretch.outputSeekLength (static_cast<float> (rate));
        std::vector<float> sl (static_cast<size_t> (seekLen)), sr (static_cast<size_t> (seekLen));
        float* seekPtrs[2] = { sl.data(), sr.data() };
        copyRange (t, static_cast<std::int64_t> (start), seekLen, seekPtrs);
        stretch.outputSeek (seekPtrs, seekLen);
        double pos = start + seekLen;
        double fraction = 0.0;

        std::int64_t written = 0;
        while (written < outLength)
        {
            const int n = static_cast<int> (std::min<std::int64_t> (chunk, outLength - written));
            const double needed = n * rate + fraction;
            const int inCount = std::min (static_cast<int> (l.size()), static_cast<int> (needed));
            fraction = needed - inCount;
            // Pasado el final del tramo entra silencio
            const auto from64 = static_cast<std::int64_t> (pos);
            const int real = static_cast<int> (std::clamp<double> (end - pos, 0.0, inCount));
            copyRange (t, from64, real, in);
            for (int c = 0; c < 2; ++c)
                std::fill (in[c] + real, in[c] + inCount, 0.0f);
            float* outPtrs[2] = { out.getWritePointer (0, static_cast<int> (written)), out.getWritePointer (1, static_cast<int> (written)) };
            stretch.process (in, inCount, outPtrs, n);
            pos += inCount;
            written += n;
            if (keepGoing && ! keepGoing (static_cast<double> (written) / static_cast<double> (outLength)))
                return u ("Cancelado.");
        }

        // Suavizado del principio y del final (5 ms) para que no chasquee
        const int fade = std::min (static_cast<int> (outputRate * 0.005), out.getNumSamples() / 2);
        for (int c = 0; c < 2; ++c)
        {
            out.applyGainRamp (c, 0, fade, 0.0f, 1.0f);
            out.applyGainRamp (c, out.getNumSamples() - fade, fade, 1.0f, 0.0f);
        }
        return {};
    }

    juce::AudioBuffer<float> warpAudio (const juce::AudioBuffer<float>& input, double sampleRate, std::int64_t outLength,
                                        const std::function<double (std::int64_t)>& sourceAt, double semitones)
    {
        const int channels = input.getNumChannels();
        const auto length = static_cast<std::int64_t> (input.getNumSamples());
        juce::AudioBuffer<float> out (channels, static_cast<int> (outLength));
        out.clear();
        if (channels == 0 || outLength <= 0)
            return out;

        Stretch stretch;
        stretch.presetDefault (channels, static_cast<float> (sampleRate));
        stretch.setTransposeFactor (static_cast<float> (std::pow (2.0, semitones / 12.0)));

        std::vector<std::vector<float>> block (static_cast<size_t> (channels));
        std::vector<float*> in (static_cast<size_t> (channels)), dest (static_cast<size_t> (channels));
        const auto readInput = [&] (std::int64_t from, int count)
        {
            for (int c = 0; c < channels; ++c)
            {
                auto& b = block[static_cast<size_t> (c)];
                b.assign (static_cast<size_t> (count), 0.0f);
                const auto first = std::clamp<std::int64_t> (from, 0, length), last = std::clamp<std::int64_t> (from + count, 0, length);
                if (last > first)
                    std::copy_n (input.getReadPointer (c) + first, last - first, b.begin() + (first - from));
                in[static_cast<size_t> (c)] = b.data();
            }
        };

        constexpr int chunk = 1024;
        const double start = sourceAt (0);
        const double firstRate = std::max (0.01, (sourceAt (std::min<std::int64_t> (chunk, outLength)) - start) / static_cast<double> (std::min<std::int64_t> (chunk, outLength)));
        const int ahead = stretch.outputSeekLength (static_cast<float> (firstRate));
        auto pos = static_cast<std::int64_t> (std::llround (start));
        readInput (pos, ahead);
        stretch.outputSeek (in, ahead);
        pos += ahead;
        for (std::int64_t written = 0; written < outLength;)
        {
            const int n = static_cast<int> (std::min<std::int64_t> (chunk, outLength - written));
            const auto target = static_cast<std::int64_t> (std::llround (sourceAt (written + n))) + ahead;
            const int count = static_cast<int> (std::max<std::int64_t> (0, target - pos));
            readInput (pos, count);
            for (int c = 0; c < channels; ++c)
                dest[static_cast<size_t> (c)] = out.getWritePointer (c, static_cast<int> (written));
            stretch.process (in, count, dest, n);
            pos += count;
            written += n;
        }
        return out;
    }
}
