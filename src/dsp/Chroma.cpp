#include "dsp/Chroma.h"

#include "dsp/Fft.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace amt::dsp
{
    namespace
    {
        constexpr double pi = 3.14159265358979323846;

        constexpr int trebleLow = 48, trebleHigh = 90;    // Do3 .. Fa#6
        constexpr int bassLow = 33, bassHigh = 52;        // La1 .. Mi3
        constexpr double compression = 1000.0;            // log(1 + γ·amplitud)
        constexpr int whiteningRadius = 6;                // semitonos a cada lado

        int closestPowerOfTwo (double n)
        {
            const double exponent = std::round (std::log2 (std::max (2.0, n)));
            return 1 << static_cast<int> (exponent);
        }

        std::vector<double> hann (int size)
        {
            std::vector<double> w (static_cast<size_t> (size));
            for (int i = 0; i < size; ++i)
                w[static_cast<size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * pi * i / size);
            return w;
        }

        /** Reparto de los bins de la FFT en semitonos (ventana cos² de un semitono de radio). */
        struct SemitoneMap
        {
            struct Entry { int bin; double weight; };
            int lowPitch = 0;
            std::vector<std::vector<Entry>> pitches;

            SemitoneMap (int fftSize, double rate, double tuningCents, int low, int high) : lowPitch (low)
            {
                pitches.resize (static_cast<size_t> (high - low + 1));
                const double reference = 440.0 * std::pow (2.0, tuningCents / 1200.0);
                for (int k = 1; k <= fftSize / 2; ++k)
                {
                    const double frequency = k * rate / fftSize;
                    const double q = 69.0 + 12.0 * std::log2 (frequency / reference);
                    if (q < low - 1.0 || q > high + 1.0)
                        continue;
                    for (int p = low; p <= high; ++p)
                    {
                        const double d = q - p;
                        if (std::abs (d) >= 1.0)
                            continue;
                        const double c = std::cos (0.5 * pi * d);
                        pitches[static_cast<size_t> (p - low)].push_back ({ k, c * c });
                    }
                }
            }
        };

        /** Trama centrada en 'centre' con ventana; devuelve el RMS sin ventana. */
        double fillFrame (const std::vector<float>& signal, std::int64_t centre, const std::vector<double>& window,
                          std::vector<double>& frame)
        {
            const int size = static_cast<int> (window.size());
            const auto length = static_cast<std::int64_t> (signal.size());
            double energy = 0.0;
            for (int i = 0; i < size; ++i)
            {
                const std::int64_t s = centre - size / 2 + i;
                const double x = (s >= 0 && s < length) ? static_cast<double> (signal[static_cast<size_t> (s)]) : 0.0;
                energy += x * x;
                frame[static_cast<size_t> (i)] = x * window[static_cast<size_t> (i)];
            }
            return std::sqrt (energy / size);
        }

        /** Magnitudes -> clases de altura (comprimidas y sin la media local). */
        PitchClasses foldSemitones (const std::vector<double>& magnitude, double scale, const SemitoneMap& map,
                                    std::vector<double>& semis)
        {
            const size_t count = map.pitches.size();
            semis.assign (count, 0.0);
            for (size_t p = 0; p < count; ++p)
            {
                double s = 0.0;
                for (const auto& e : map.pitches[p])
                    s += e.weight * magnitude[static_cast<size_t> (e.bin)];
                semis[p] = std::log1p (compression * s * scale);
            }
            PitchClasses chroma {};
            for (size_t p = 0; p < count; ++p)
            {
                const size_t from = p >= static_cast<size_t> (whiteningRadius) ? p - static_cast<size_t> (whiteningRadius) : 0;
                const size_t to = std::min (count, p + static_cast<size_t> (whiteningRadius) + 1);
                double mean = 0.0;
                for (size_t i = from; i < to; ++i)
                    mean += semis[i];
                mean /= static_cast<double> (to - from);
                const double v = semis[p] - mean;
                if (v > 0.0)
                {
                    const auto pc = static_cast<size_t> ((map.lowPitch + static_cast<int> (p)) % 12);
                    chroma[pc] += static_cast<float> (v);
                }
            }
            return chroma;
        }
    }

    std::vector<float> decimateForAnalysis (const float* mono, std::size_t length, double sampleRate, double& outRate)
    {
        outRate = 0.0;
        std::vector<float> out;
        if (mono == nullptr || length == 0 || sampleRate < 4000.0)
            return out;

        const int factor = std::max (1, static_cast<int> (std::floor (sampleRate / 11025.0 + 1e-9)));
        outRate = sampleRate / factor;
        if (factor == 1)
            return std::vector<float> (mono, mono + length);

        // FIR de fase lineal (sinc con ventana de Blackman), corte al 90 % de la nueva Nyquist
        const int half = 8 * factor;
        const double cutoff = 0.45 / factor;           // ciclos por muestra
        std::vector<double> taps (static_cast<size_t> (2 * half + 1));
        double sum = 0.0;
        for (int i = -half; i <= half; ++i)
        {
            const double x = 2.0 * cutoff * i;
            const double sinc = i == 0 ? 1.0 : std::sin (pi * x) / (pi * x);
            const double n = static_cast<double> (i + half) / (2 * half);
            const double blackman = 0.42 - 0.5 * std::cos (2.0 * pi * n) + 0.08 * std::cos (4.0 * pi * n);
            sum += taps[static_cast<size_t> (i + half)] = 2.0 * cutoff * sinc * blackman;
        }
        for (auto& t : taps)
            t /= sum;

        const std::size_t outLength = (length + static_cast<std::size_t> (factor) - 1) / static_cast<std::size_t> (factor);
        out.resize (outLength);
        const auto len = static_cast<std::int64_t> (length);
        for (std::size_t o = 0; o < outLength; ++o)
        {
            const auto centre = static_cast<std::int64_t> (o) * factor;
            double acc = 0.0;
            if (centre - half >= 0 && centre + half < len)
            {
                const float* x = mono + (centre - half);
                for (size_t i = 0; i < taps.size(); ++i)
                    acc += taps[i] * x[i];
            }
            else
            {
                for (int i = -half; i <= half; ++i)
                {
                    const std::int64_t s = centre + i;
                    if (s >= 0 && s < len)
                        acc += taps[static_cast<size_t> (i + half)] * mono[s];
                }
            }
            out[o] = static_cast<float> (acc);
        }
        return out;
    }

    double estimateTuning (const std::vector<float>& signal, double rate)
    {
        if (signal.empty() || rate < 4000.0)
            return 0.0;
        const int size = closestPowerOfTwo (rate * 0.37);
        const Fft fft (size);
        const auto window = hann (size);
        double windowSum = 0.0;
        for (double w : window)
            windowSum += w;
        const double scale = 2.0 / windowSum;

        const int kLow = std::max (2, static_cast<int> (std::ceil (100.0 * size / rate)));
        const int kHigh = std::min (size / 2 - 2, static_cast<int> (std::floor (2000.0 * size / rate)));
        std::vector<double> frame (static_cast<size_t> (size)), magnitude;
        double sumCos = 0.0, sumSin = 0.0;

        for (std::int64_t centre = size / 2; centre < static_cast<std::int64_t> (signal.size()); centre += size / 2)
        {
            fillFrame (signal, centre, window, frame);
            fft.magnitudes (frame, magnitude);
            double frameMax = 0.0;
            for (int k = kLow; k <= kHigh; ++k)
                frameMax = std::max (frameMax, magnitude[static_cast<size_t> (k)]);
            if (frameMax * scale < 1.0e-4)
                continue;
            for (int k = kLow; k <= kHigh; ++k)
            {
                const double m = magnitude[static_cast<size_t> (k)];
                if (m < 0.05 * frameMax || m <= magnitude[static_cast<size_t> (k - 1)] || m < magnitude[static_cast<size_t> (k + 1)])
                    continue;
                const double a = std::log (std::max (1e-20, magnitude[static_cast<size_t> (k - 1)]));
                const double b = std::log (m);
                const double c = std::log (std::max (1e-20, magnitude[static_cast<size_t> (k + 1)]));
                const double denom = a - 2.0 * b + c;
                const double delta = denom < 0.0 ? std::clamp (0.5 * (a - c) / denom, -0.5, 0.5) : 0.0;
                const double frequency = (k + delta) * rate / size;
                const double q = 69.0 + 12.0 * std::log2 (frequency / 440.0);
                const double deviation = q - std::round (q);           // -0.5..0.5 semitonos
                sumCos += m * std::cos (2.0 * pi * deviation);
                sumSin += m * std::sin (2.0 * pi * deviation);
            }
        }
        if (sumCos == 0.0 && sumSin == 0.0)
            return 0.0;
        return std::atan2 (sumSin, sumCos) / (2.0 * pi) * 100.0;
    }

    Chromagram computeChroma (const std::vector<float>& signal, double rate, double tuningCents,
                              const std::function<bool (double)>& progress)
    {
        Chromagram result;
        if (signal.empty() || rate < 4000.0)
            return result;

        const int hop = std::max (1, static_cast<int> (std::lround (rate * 0.0464)));
        const int trebleSize = closestPowerOfTwo (rate * 0.37);
        const int bassSize = trebleSize * 2;
        const Fft trebleFft (trebleSize), bassFft (bassSize);
        const auto trebleWindow = hann (trebleSize), bassWindow = hann (bassSize);
        double trebleSum = 0.0, bassSum = 0.0;
        for (double w : trebleWindow) trebleSum += w;
        for (double w : bassWindow) bassSum += w;

        const SemitoneMap trebleMap (trebleSize, rate, tuningCents, trebleLow, trebleHigh);
        const SemitoneMap bassMap (bassSize, rate, tuningCents, bassLow, bassHigh);

        const std::size_t frames = signal.size() / static_cast<std::size_t> (hop) + 1;
        result.framesPerSecond = rate / hop;
        result.tuningCents = tuningCents;
        result.treble.reserve (frames);
        result.bass.reserve (frames);
        result.levelDb.reserve (frames);

        std::vector<double> trebleFrame (static_cast<size_t> (trebleSize)), bassFrame (static_cast<size_t> (bassSize));
        std::vector<double> magnitude, semis;
        for (std::size_t t = 0; t < frames; ++t)
        {
            if (progress && (t % 64) == 0 && ! progress (static_cast<double> (t) / static_cast<double> (frames)))
                return {};

            const auto centre = static_cast<std::int64_t> (t) * hop;
            const double rms = fillFrame (signal, centre, trebleWindow, trebleFrame);
            trebleFft.magnitudes (trebleFrame, magnitude);
            result.treble.push_back (foldSemitones (magnitude, 2.0 / trebleSum, trebleMap, semis));

            fillFrame (signal, centre, bassWindow, bassFrame);
            bassFft.magnitudes (bassFrame, magnitude);
            result.bass.push_back (foldSemitones (magnitude, 2.0 / bassSum, bassMap, semis));

            result.levelDb.push_back (static_cast<float> (20.0 * std::log10 (std::max (rms, 1.0e-7))));
        }
        if (progress)
            progress (1.0);
        return result;
    }

    PitchClasses averageChroma (const std::vector<PitchClasses>& frames, double fps, double fromSeconds, double toSeconds)
    {
        PitchClasses out {};
        if (frames.empty() || fps <= 0.0)
            return out;
        const auto last = static_cast<std::int64_t> (frames.size()) - 1;
        auto from = static_cast<std::int64_t> (std::ceil (fromSeconds * fps));
        auto to = static_cast<std::int64_t> (std::ceil (toSeconds * fps));
        from = std::clamp<std::int64_t> (from, 0, last);
        to = std::clamp<std::int64_t> (to, 0, last + 1);
        if (to <= from)
        {
            const auto nearest = std::clamp<std::int64_t> (std::llround (0.5 * (fromSeconds + toSeconds) * fps), 0, last);
            return frames[static_cast<size_t> (nearest)];
        }
        for (auto f = from; f < to; ++f)
            for (size_t pc = 0; pc < 12; ++pc)
                out[pc] += frames[static_cast<size_t> (f)][pc];
        const auto n = static_cast<float> (to - from);
        for (auto& v : out)
            v /= n;
        return out;
    }
}
