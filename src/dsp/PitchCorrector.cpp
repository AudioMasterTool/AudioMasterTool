#include "dsp/PitchCorrector.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amt::dsp
{
    // =====================================================================================
    // Escalas
    // =====================================================================================
    const char* scaleTypeName (ScaleType scale) noexcept
    {
        switch (scale)
        {
            case ScaleType::chromatic:       return "Cromática (todas)";
            case ScaleType::major:           return "Mayor";
            case ScaleType::naturalMinor:    return "Menor";
            case ScaleType::harmonicMinor:   return "Menor armónica";
            case ScaleType::majorPentatonic: return "Pentatónica mayor";
            case ScaleType::minorPentatonic: return "Pentatónica menor";
            case ScaleType::blues:           return "Blues";
        }
        return "?";
    }

    PitchClassSet scalePitchClasses (int key, ScaleType scale) noexcept
    {
        static constexpr int major[] { 0, 2, 4, 5, 7, 9, 11 };
        static constexpr int naturalMinor[] { 0, 2, 3, 5, 7, 8, 10 };
        static constexpr int harmonicMinor[] { 0, 2, 3, 5, 7, 8, 11 };
        static constexpr int majorPentatonic[] { 0, 2, 4, 7, 9 };
        static constexpr int minorPentatonic[] { 0, 3, 5, 7, 10 };
        static constexpr int blues[] { 0, 3, 5, 6, 7, 10 };

        PitchClassSet set {};
        auto fill = [&set, key] (const auto& degrees)
        {
            for (int d : degrees)
                set[static_cast<size_t> (((key + d) % 12 + 12) % 12)] = true;
        };
        switch (scale)
        {
            case ScaleType::chromatic:       set.fill (true); break;
            case ScaleType::major:           fill (major); break;
            case ScaleType::naturalMinor:    fill (naturalMinor); break;
            case ScaleType::harmonicMinor:   fill (harmonicMinor); break;
            case ScaleType::majorPentatonic: fill (majorPentatonic); break;
            case ScaleType::minorPentatonic: fill (minorPentatonic); break;
            case ScaleType::blues:           fill (blues); break;
        }
        return set;
    }

    namespace
    {
        bool inSet (const PitchClassSet& set, int note) noexcept
        {
            return set[static_cast<size_t> ((note % 12 + 12) % 12)];
        }
    }

    int nearestScaleNote (double midi, const PitchClassSet& allowed, int previous, double hysteresis) noexcept
    {
        const int centre = static_cast<int> (std::lround (midi));
        int best = -1;
        double bestDistance = 1.0e9;
        for (int c = centre - 6; c <= centre + 6; ++c)
        {
            if (! inSet (allowed, c))
                continue;
            const double d = std::abs (midi - c);
            if (d < bestDistance)
            {
                bestDistance = d;
                best = c;
            }
        }
        if (best < 0)
            return centre;   // escala vacía: no corrige
        if (previous >= 0 && previous != best && inSet (allowed, previous) && std::abs (midi - previous) <= bestDistance + hysteresis)
            return previous;
        return best;
    }

    int moveInScale (int note, int steps, const PitchClassSet& allowed) noexcept
    {
        const int direction = steps > 0 ? 1 : -1;
        int remaining = std::abs (steps);
        int c = note;
        for (int guard = 0; remaining > 0 && guard < 48; ++guard)
        {
            c += direction;
            if (inSet (allowed, c))
                --remaining;
        }
        return std::clamp (c, 0, 127);
    }

    double voiceMinHz (VoiceType voice) noexcept
    {
        switch (voice)
        {
            case VoiceType::low:    return 60.0;
            case VoiceType::medium: return 80.0;
            case VoiceType::high:   return 120.0;
        }
        return 80.0;
    }

    double voiceMaxHz (VoiceType voice) noexcept
    {
        switch (voice)
        {
            case VoiceType::low:    return 500.0;
            case VoiceType::medium: return 900.0;
            case VoiceType::high:   return 1400.0;
        }
        return 900.0;
    }

    // =====================================================================================
    // Corrector
    // =====================================================================================
    int PitchCorrector::latencyFor (double sr, VoiceType voice) noexcept
    {
        // El grano más ancho más lo que necesita leer por delante: 3 periodos de la nota más grave
        return static_cast<int> (std::ceil (3.0 * sr / voiceMinHz (voice))) + 16;
    }

    void PitchCorrector::prepare (double sr, int)
    {
        sampleRate = sr;
        decimation = std::max (1, static_cast<int> (std::floor (sr / 11025.0)));
        const double decimatedRate = sr / decimation;
        antiAlias1.set (fx::Biquad::Kind::lowPass, sr, decimatedRate * 0.4, 0.5412);
        antiAlias2.set (fx::Biquad::Kind::lowPass, sr, decimatedRate * 0.4, 1.3066);
        int largestWindow = 0;
        for (int v = 0; v < 3; ++v)
        {
            const auto voice = static_cast<VoiceType> (v);
            auto& d = detectors[static_cast<size_t> (v)];
            // Un poco por debajo de lo más grave, para no perder notas en el límite
            d.prepare (decimatedRate, voiceMinHz (voice) * 0.9, std::min (voiceMaxHz (voice) * 1.1, decimatedRate * 0.45));
            d.setThreshold (0.15);
            d.setSilenceThresholdDb (-50.0);
            largestWindow = std::max (largestWindow, d.getWindowSize());
        }

        int decimatedSize = 1;
        while (decimatedSize < largestWindow * 2)
            decimatedSize <<= 1;
        decimated.assign (static_cast<size_t> (decimatedSize), 0.0f);
        window.assign (static_cast<size_t> (largestWindow), 0.0f);

        hop = std::max (32, static_cast<int> (std::lround (sr * 0.0027)));
        maxPeriod = sr / voiceMinHz (VoiceType::low);
        std::int64_t size = 1;
        while (size < 8 * static_cast<std::int64_t> (latencyFor (sr, VoiceType::low)))
            size <<= 1;
        input.assign (static_cast<size_t> (size), 0.0f);
        output.assign (static_cast<size_t> (size), 0.0f);
        weights.assign (static_cast<size_t> (size), 0.0f);
        mask = size - 1;

        latency = latencyFor (sr, settings.voice);
        allowed = scalePitchClasses (settings.key, settings.scale);
        reset();
    }

    void PitchCorrector::reset() noexcept
    {
        std::fill (input.begin(), input.end(), 0.0f);
        std::fill (output.begin(), output.end(), 0.0f);
        std::fill (weights.begin(), weights.end(), 0.0f);
        std::fill (decimated.begin(), decimated.end(), 0.0f);
        antiAlias1.reset();
        antiAlias2.reset();
        written = 0;
        decimatedWritten = 0;
        sinceAnalysis = 0;
        phase = 0;
        estimateCount = 0;
        estimateHead = 0;
        previousNote = -1;
        correction = 0.0;
        wasVoiced = false;
        nextSynthesis = 0.0;
        analysisMark = 0.0;
        markPeriod = 0.0;
        marksStarted = false;
        lastDetected = lastOutput = 0.0;
    }

    void PitchCorrector::setSettings (const Settings& s) noexcept
    {
        Settings clean = s;
        clean.key = ((s.key % 12) + 12) % 12;
        clean.speedMs = std::clamp (s.speedMs, 0.0, 2000.0);
        clean.amount = std::clamp (s.amount, 0.0, 1.0);
        clean.transpose = std::clamp (s.transpose, -24.0, 24.0);
        clean.formant = std::clamp (s.formant, -6.0, 6.0);
        clean.harmonySteps = std::clamp (s.harmonySteps, -14, 14);
        clean.harmonySemitones = std::clamp (s.harmonySemitones, -24, 24);

        const bool voiceChanged = clean.voice != settings.voice;
        if (clean.key != settings.key || clean.scale != settings.scale)
            allowed = scalePitchClasses (clean.key, clean.scale);
        settings = clean;

        if (voiceChanged && sampleRate > 0.0)
        {
            // Cambia el retardo: la síntesis empieza de nuevo desde la muestra actual
            latency = latencyFor (sampleRate, settings.voice);
            std::fill (output.begin(), output.end(), 0.0f);
            std::fill (weights.begin(), weights.end(), 0.0f);
            nextSynthesis = static_cast<double> (written);
            marksStarted = false;
        }
    }

    void PitchCorrector::process (const float* in, float* out, int numSamples, float* dryDelayed) noexcept
    {
        if (input.empty())
        {
            for (int i = 0; i < numSamples; ++i)
            {
                if (dryDelayed != nullptr)
                    dryDelayed[i] = in[i];
                out[i] = in[i];
            }
            return;
        }

        for (int i = 0; i < numSamples; ++i)
        {
            const float x = in[i];
            input[static_cast<size_t> (written & mask)] = x;

            const float filtered = antiAlias2.process (antiAlias1.process (x));
            if (++phase >= decimation)
            {
                phase = 0;
                decimated[static_cast<size_t> (decimatedWritten & static_cast<std::int64_t> (decimated.size() - 1))] = filtered;
                ++decimatedWritten;
            }
            ++written;

            if (++sinceAnalysis >= hop)
            {
                sinceAnalysis = 0;
                analyse();
            }
            placeGrains();

            const std::int64_t n = written - 1;
            const auto index = static_cast<size_t> (n & mask);
            const float w = weights[index];
            const float y = w > 0.0f ? output[index] / std::max (w, 0.5f) : 0.0f;
            output[index] = 0.0f;
            weights[index] = 0.0f;
            if (dryDelayed != nullptr)
                dryDelayed[i] = n >= latency ? input[static_cast<size_t> ((n - latency) & mask)] : 0.0f;
            out[i] = y;
        }
    }

    void PitchCorrector::analyse() noexcept
    {
        auto& detector = currentDetector();
        const int size = detector.getWindowSize();
        if (decimatedWritten < size)
            return;
        const auto ringMask = static_cast<std::int64_t> (decimated.size() - 1);
        for (int k = 0; k < size; ++k)
            window[static_cast<size_t> (k)] = decimated[static_cast<size_t> ((decimatedWritten - size + k) & ringMask)];
        const auto result = detector.process (window.data());

        // YIN compara la primera parte de la ventana (tauMax muestras) con ella misma desplazada un
        // periodo: lo que mide está centrado en tauMax/2 + periodo/2 desde el principio de la ventana
        const int tauMax = (size - 1) / 2;
        const double periodDecimated = result.valid && result.frequency > 0.0 ? sampleRate / decimation / result.frequency : 0.0;
        Estimate e;
        e.time = written - static_cast<std::int64_t> (size) * decimation
                 + static_cast<std::int64_t> (std::lround ((tauMax * 0.5 + periodDecimated * 0.5) * decimation));
        const bool voiced = result.valid && result.frequency >= voiceMinHz (settings.voice)
                            && result.frequency <= voiceMaxHz (settings.voice);
        if (voiced)
        {
            const double f = result.frequency;
            const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
            const int note = nearestScaleNote (midi, allowed, previousNote, 0.15);
            previousNote = note;
            const double raw = note - midi;
            if (settings.speedMs <= 0.0)
                correction = raw;
            else if (! wasVoiced)
                correction = 0.0;   // empieza desde lo cantado y llega a la nota a su velocidad
            else
            {
                const double a = std::exp (-(hop / sampleRate) / (settings.speedMs / 1000.0));
                correction = raw + a * (correction - raw);
            }
            int interval = settings.harmonySemitones;
            if (settings.harmonySteps != 0)
                interval = moveInScale (note, settings.harmonySteps, allowed) - note;
            const double shift = correction * settings.amount + settings.transpose + interval;
            e.voiced = true;
            e.period = sampleRate / f;
            e.ratio = std::pow (2.0, shift / 12.0);
            lastDetected = f;
            lastOutput = f * e.ratio;
        }
        else
        {
            e.voiced = false;
            e.period = sampleRate / 150.0;
            e.ratio = 1.0;
            lastDetected = lastOutput = 0.0;
        }
        wasVoiced = voiced;

        estimateHead = (estimateHead + 1) % static_cast<int> (estimates.size());
        estimates[static_cast<size_t> (estimateHead)] = e;
        estimateCount = std::min (estimateCount + 1, static_cast<int> (estimates.size()));
    }

    PitchCorrector::Estimate PitchCorrector::estimateAt (double time) const noexcept
    {
        if (estimateCount == 0)
            return { 0, 0.0, 1.0, false };
        const int size = static_cast<int> (estimates.size());
        int index = estimateHead;
        const Estimate* later = nullptr;
        for (int k = 0; k < estimateCount; ++k)
        {
            const auto& e = estimates[static_cast<size_t> (index)];
            if (static_cast<double> (e.time) <= time)
            {
                // Entre dos estimaciones con tono: se interpola (sigue mejor el vibrato y los glissandos)
                if (later == nullptr || ! e.voiced || ! later->voiced || later->time == e.time)
                    return e;
                const double f = (time - static_cast<double> (e.time)) / static_cast<double> (later->time - e.time);
                Estimate mixed = e;
                mixed.period = e.period + (later->period - e.period) * f;
                mixed.ratio = e.ratio + (later->ratio - e.ratio) * f;
                return mixed;
            }
            later = &e;
            index = (index - 1 + size) % size;
        }
        return estimates[static_cast<size_t> ((estimateHead - estimateCount + 1 + size) % size)];   // la más antigua
    }

    float PitchCorrector::inputAt (double position) const noexcept
    {
        const auto i0 = static_cast<std::int64_t> (std::floor (position));
        if (i0 < 0 || i0 + 1 > written - 1 || i0 < written - mask)
            return 0.0f;
        const auto frac = static_cast<float> (position - static_cast<double> (i0));
        const float a = input[static_cast<size_t> (i0 & mask)];
        const float b = input[static_cast<size_t> ((i0 + 1) & mask)];
        return a + (b - a) * frac;
    }

    double PitchCorrector::measurePeriod (double mark, double estimate) const noexcept
    {
        // Compara un periodo de la entrada que empieza en la marca con el que empieza L muestras
        // después, para L cerca de la estimación (±20 %: sin riesgo de saltar de octava)
        const int length = static_cast<int> (std::lround (estimate));
        const int minLag = static_cast<int> (std::floor (estimate * 0.8));
        const int maxLag = static_cast<int> (std::ceil (estimate * 1.2));
        const auto start = static_cast<std::int64_t> (std::floor (mark));
        if (length < 8 || start < written - mask + 1 || start + maxLag + length + 1 > written - 1)
            return 0.0;

        auto at = [this] (std::int64_t i) { return input[static_cast<size_t> (i & mask)]; };
        double energyA = 0.0;
        for (int i = 0; i < length; ++i)
            energyA += static_cast<double> (at (start + i)) * at (start + i);
        if (energyA <= 1.0e-9)
            return 0.0;

        // Energía del segmento desplazado, actualizada al mover L
        double energyB = 0.0;
        for (int i = 0; i < length; ++i)
            energyB += static_cast<double> (at (start + minLag - 1 + i)) * at (start + minLag - 1 + i);

        double best = -2.0, before = 0.0, after = 0.0, previous = -2.0;
        int bestLag = 0;
        for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
        {
            if (lag > minLag - 1)
            {
                const double out = at (start + lag - 1);
                const double in = at (start + lag + length - 1);
                energyB += in * in - out * out;
            }
            double cross = 0.0;
            for (int i = 0; i < length; ++i)
                cross += static_cast<double> (at (start + i)) * at (start + lag + i);
            const double r = cross / std::sqrt (energyA * std::max (energyB, 1.0e-12));
            if (lag >= minLag && lag <= maxLag && r > best)
            {
                best = r;
                bestLag = lag;
                before = previous;
                after = -2.0;
            }
            else if (lag == bestLag + 1)
            {
                after = r;
            }
            previous = r;
        }
        if (best < 0.7 || bestLag <= 0)
            return 0.0;   // sin periodicidad clara: se usa la estimación
        double refined = bestLag;
        if (before > -2.0 && after > -2.0)
        {
            const double d = before - 2.0 * best + after;
            if (d < 0.0)
                refined += std::clamp (0.5 * (before - after) / d, -0.5, 0.5);
        }
        return refined;
    }

    void PitchCorrector::placeGrains() noexcept
    {
        const std::int64_t n = written - 1;
        const double formantFactor = std::pow (2.0, settings.formant / 12.0);
        const double nominal = sampleRate / 150.0;

        for (int guard = 0; guard < 64; ++guard)
        {
            const double s = nextSynthesis;
            const double t = s - latency;
            const auto est = estimateAt (t);
            const double period = est.voiced ? est.period : nominal;

            // Grano: al menos dos periodos de salida y solape del 50 % como mínimo; acotado
            // para que quepa en el retardo (grano + lo que lee por delante <= retardo)
            const double estimatedSpacing = std::max (4.0, period / (est.voiced ? est.ratio : 1.0));
            double half = std::max (period / formantFactor, estimatedSpacing);
            half = std::min (half, (latency - 16) / (1.0 + formantFactor));
            const double reach = half * formantFactor;
            // Se espera, si cabe en el retardo, a tener dos periodos por delante para medir el periodo real
            const double lookAhead = std::max (reach, std::min (2.2 * period, latency - half - 2.0));
            if (s > static_cast<double> (n + latency) - lookAhead - 1.0)
                break;

            // Marcas de análisis sincronizadas con el periodo real de la entrada: si avanzan con la
            // estimación (que llega con retraso y promediada), su error pasa a la salida
            if (! marksStarted || analysisMark < t - 4.0 * period || analysisMark > t + 4.0 * period)
            {
                analysisMark = t;
                markPeriod = 0.0;
                marksStarted = true;
            }
            auto nextPeriod = [this, &est, period]
            {
                if (! est.voiced)
                    return period;
                const double measured = measurePeriod (analysisMark, period);
                return measured > 0.0 ? measured : period;
            };
            if (markPeriod <= 0.0 || markPeriod < 0.5 * period || markPeriod > 2.0 * period)
                markPeriod = nextPeriod();
            while (analysisMark + markPeriod <= t)
            {
                analysisMark += markPeriod;
                markPeriod = nextPeriod();
            }
            double mark = (t - analysisMark <= analysisMark + markPeriod - t) ? analysisMark : analysisMark + markPeriod;
            if (mark + reach > static_cast<double> (n))
                mark = analysisMark;

            // Tono de salida a partir del periodo medido. Con corrección rápida, el error de la
            // estimación (retraso, promedio) se compensa del todo: la nota sale exacta y plana
            double spacing = estimatedSpacing;
            if (est.voiced)
            {
                const double shiftEstimated = 12.0 * std::log2 (est.ratio);
                const double lock = settings.amount * std::clamp (1.0 - settings.speedMs / 50.0, 0.0, 1.0);
                const double error = 12.0 * std::log2 (markPeriod / period);   // > 0: la entrada es más grave de lo estimado
                const double shift = shiftEstimated + lock * error;
                spacing = std::max (4.0, markPeriod / std::pow (2.0, shift / 12.0));
            }

            const float gain = (! est.voiced && (settings.harmonySteps != 0 || settings.harmonySemitones != 0)) ? 0.0f : 1.0f;
            const auto first = static_cast<std::int64_t> (std::ceil (s - half));
            const auto last = static_cast<std::int64_t> (std::floor (s + half));
            for (std::int64_t pos = std::max (first, n + 1); pos <= last; ++pos)
            {
                const double u = static_cast<double> (pos) - s;
                const auto w = static_cast<float> (0.5 + 0.5 * std::cos (std::numbers::pi * u / half));
                const float x = inputAt (mark + u * formantFactor);
                const auto index = static_cast<size_t> (pos & mask);
                output[index] += gain * w * x;
                weights[index] += w;
            }
            nextSynthesis = s + spacing;
        }
    }
}
