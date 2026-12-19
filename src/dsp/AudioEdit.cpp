#include "dsp/AudioEdit.h"

#include "dsp/Fft.h"
#include "dsp/Mastering.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace amt::dsp::edit
{
    namespace
    {
        constexpr double pi = 3.14159265358979323846;

        void clampRange (const Channels& a, std::size_t& from, std::size_t& to)
        {
            const auto n = length (a);
            from = std::min (from, n);
            to = std::clamp (to, from, n);
        }

        std::vector<double> hann (int n)
        {
            std::vector<double> w (static_cast<size_t> (n));
            for (int i = 0; i < n; ++i)
                w[static_cast<size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * pi * i / n);
            return w;
        }
    }

    std::size_t length (const Channels& a) noexcept
    {
        return a.empty() ? 0 : a[0].size();
    }

    Channels copyRange (const Channels& a, std::size_t from, std::size_t to)
    {
        clampRange (a, from, to);
        Channels out;
        for (const auto& c : a)
            out.emplace_back (c.begin() + static_cast<std::ptrdiff_t> (from), c.begin() + static_cast<std::ptrdiff_t> (to));
        return out;
    }

    void eraseRange (Channels& a, std::size_t from, std::size_t to)
    {
        clampRange (a, from, to);
        for (auto& c : a)
            c.erase (c.begin() + static_cast<std::ptrdiff_t> (from), c.begin() + static_cast<std::ptrdiff_t> (to));
    }

    void insert (Channels& a, std::size_t at, const Channels& clip)
    {
        if (clip.empty() || a.empty())
            return;
        at = std::min (at, length (a));
        const auto n = length (clip);
        for (size_t c = 0; c < a.size(); ++c)
        {
            std::vector<float> piece (n);
            if (c < clip.size())
                piece = clip[c];
            else
                piece = clip[0];                         // mono -> estéreo
            if (a.size() == 1 && clip.size() > 1)        // estéreo -> mono
                for (size_t i = 0; i < n; ++i)
                {
                    float s = 0.0f;
                    for (const auto& cc : clip)
                        s += cc[i];
                    piece[i] = s / static_cast<float> (clip.size());
                }
            a[c].insert (a[c].begin() + static_cast<std::ptrdiff_t> (at), piece.begin(), piece.end());
        }
    }

    void cropTo (Channels& a, std::size_t from, std::size_t to)
    {
        a = copyRange (a, from, to);
    }

    void silence (Channels& a, std::size_t from, std::size_t to)
    {
        clampRange (a, from, to);
        for (auto& c : a)
            std::fill (c.begin() + static_cast<std::ptrdiff_t> (from), c.begin() + static_cast<std::ptrdiff_t> (to), 0.0f);
    }

    void insertSilence (Channels& a, std::size_t at, std::size_t count)
    {
        at = std::min (at, length (a));
        for (auto& c : a)
            c.insert (c.begin() + static_cast<std::ptrdiff_t> (at), count, 0.0f);
    }

    void fade (Channels& a, std::size_t from, std::size_t to, bool fadeIn, FadeCurve curve)
    {
        clampRange (a, from, to);
        const auto n = to - from;
        if (n == 0)
            return;
        for (size_t i = 0; i < n; ++i)
        {
            double x = n > 1 ? static_cast<double> (i) / static_cast<double> (n - 1) : 1.0;
            if (! fadeIn)
                x = 1.0 - x;
            double g = x;
            if (curve == FadeCurve::equalPower)
                g = std::sin (0.5 * pi * x);
            else if (curve == FadeCurve::logarithmic)
                g = x <= 0.0 ? 0.0 : std::pow (10.0, (x - 1.0) * 60.0 / 20.0) * x;   // -60 dB a 0 dB
            for (auto& c : a)
                c[from + i] = static_cast<float> (c[from + i] * g);
        }
    }

    void gain (Channels& a, std::size_t from, std::size_t to, double db)
    {
        clampRange (a, from, to);
        const auto g = static_cast<float> (std::pow (10.0, db / 20.0));
        for (auto& c : a)
            for (size_t i = from; i < to; ++i)
                c[i] *= g;
    }

    double peakDb (const Channels& a, std::size_t from, std::size_t to)
    {
        clampRange (a, from, to);
        float p = 0.0f;
        for (const auto& c : a)
            for (size_t i = from; i < to; ++i)
                p = std::max (p, std::abs (c[i]));
        return p > 0.0f ? 20.0 * std::log10 (p) : -100.0;
    }

    double normalizePeak (Channels& a, std::size_t from, std::size_t to, double targetDb)
    {
        const double p = peakDb (a, from, to);
        if (p <= -99.0)
            return 0.0;
        const double g = targetDb - p;
        gain (a, from, to, g);
        return g;
    }

    void reverse (Channels& a, std::size_t from, std::size_t to)
    {
        clampRange (a, from, to);
        for (auto& c : a)
            std::reverse (c.begin() + static_cast<std::ptrdiff_t> (from), c.begin() + static_cast<std::ptrdiff_t> (to));
    }

    void removeDc (Channels& a, double sampleRate)
    {
        if (sampleRate <= 0.0)
            return;
        const double r = std::exp (-2.0 * pi * 5.0 / sampleRate);
        for (auto& c : a)
        {
            // Primero la media (si no, el salto desde cero en el arranque deja un transitorio)
            if (c.empty())
                continue;
            double mean = 0.0;
            for (const auto v : c)
                mean += v;
            mean /= static_cast<double> (c.size());
            for (auto& v : c)
                v = static_cast<float> (v - mean);
            // Después, lo que varíe despacio: hacia delante y hacia atrás (fase nula)
            for (int pass = 0; pass < 2; ++pass)
            {
                double xPrev = 0.0, yPrev = 0.0;
                auto step = [&] (float& v)
                {
                    const double y = v - xPrev + r * yPrev;
                    xPrev = v;
                    yPrev = y;
                    v = static_cast<float> (y);
                };
                if (pass == 0)
                    for (auto& v : c) step (v);
                else
                    for (auto it = c.rbegin(); it != c.rend(); ++it) step (*it);
            }
        }
    }

    void invert (Channels& a, std::size_t from, std::size_t to)
    {
        clampRange (a, from, to);
        for (auto& c : a)
            for (size_t i = from; i < to; ++i)
                c[i] = -c[i];
    }

    void setChannelCount (Channels& a, int channels)
    {
        if (a.empty() || channels < 1 || channels > 2 || static_cast<int> (a.size()) == channels)
            return;
        if (channels == 1)
        {
            std::vector<float> mono (length (a), 0.0f);
            for (const auto& c : a)
                for (size_t i = 0; i < mono.size(); ++i)
                    mono[i] += c[i] / static_cast<float> (a.size());
            a = { std::move (mono) };
        }
        else
            a.push_back (a[0]);
    }

    // =====================================================================================
    NoiseProfile learnNoise (const Channels& a, std::size_t from, std::size_t to, int fftSize)
    {
        NoiseProfile p;
        clampRange (a, from, to);
        if (! Fft::isPowerOfTwo (fftSize) || to - from < static_cast<std::size_t> (fftSize) || a.empty())
            return p;
        const Fft fft (fftSize);
        const auto w = hann (fftSize);
        std::vector<double> frame (static_cast<size_t> (fftSize)), mag;
        std::vector<double> sum (static_cast<size_t> (fftSize / 2 + 1), 0.0);
        int frames = 0;
        for (std::size_t start = from; start + static_cast<std::size_t> (fftSize) <= to; start += static_cast<std::size_t> (fftSize / 4))
            for (const auto& c : a)
            {
                for (int i = 0; i < fftSize; ++i)
                    frame[static_cast<size_t> (i)] = c[start + static_cast<size_t> (i)] * w[static_cast<size_t> (i)];
                fft.magnitudes (frame, mag);
                for (size_t k = 0; k < sum.size(); ++k)
                    sum[k] += mag[k];
                ++frames;
            }
        p.fftSize = fftSize;
        p.magnitude.resize (sum.size());
        for (size_t k = 0; k < sum.size(); ++k)
            p.magnitude[k] = static_cast<float> (sum[k] / frames);
        return p;
    }

    bool denoise (Channels& a, std::size_t from, std::size_t to, const NoiseProfile& profile,
                  const DenoiseSettings& s, const std::function<bool (double)>& progress)
    {
        clampRange (a, from, to);
        if (! profile.isValid() || to <= from)
            return false;
        const int n = profile.fftSize, hop = n / 4, bins = n / 2 + 1;
        const Fft fft (n);
        const auto w = hann (n);
        const double floorGain = std::pow (10.0, -std::clamp (s.reductionDb, 3.0, 40.0) / 20.0);
        const double sens = std::clamp (s.sensitivity, 1.0, 4.0);
        const double smooth = std::clamp (s.smoothing, 0.0, 0.95);
        // Hann² con solape del 75 %: la suma es 1,5
        constexpr double olaNorm = 1.0 / 1.5;

        // Se procesa un poco más que el tramo para que la ventana quede completa en los bordes
        const auto total = length (a);
        const std::size_t pad = static_cast<std::size_t> (n);
        const std::size_t a0 = from > pad ? from - pad : 0;
        const std::size_t a1 = std::min (total, to + pad);
        const std::size_t span = a1 - a0;

        for (size_t ch = 0; ch < a.size(); ++ch)
        {
            std::vector<double> out (span + static_cast<size_t> (n), 0.0);
            std::vector<std::complex<double>> spec (static_cast<size_t> (n));
            std::vector<double> gains (static_cast<size_t> (bins), 1.0), raw (static_cast<size_t> (bins));
            const auto& x = a[ch];
            const auto frames = static_cast<long long> (span + static_cast<size_t> (n)) / hop;
            for (long long f = -3; f < frames; ++f)
            {
                const long long start = f * hop;
                for (int i = 0; i < n; ++i)
                {
                    const long long idx = static_cast<long long> (a0) + start + i;
                    const double v = (idx >= static_cast<long long> (a0) && idx < static_cast<long long> (a1)) ? x[static_cast<size_t> (idx)] : 0.0;
                    spec[static_cast<size_t> (i)] = v * w[static_cast<size_t> (i)];
                }
                fft.forward (spec);
                for (int k = 0; k < bins; ++k)
                {
                    const double power = std::norm (spec[static_cast<size_t> (k)]);
                    const double noise = sens * profile.magnitude[static_cast<size_t> (k)];
                    raw[static_cast<size_t> (k)] = std::max (floorGain, 1.0 - noise * noise / (power + 1e-20));
                }
                for (int k = 0; k < bins; ++k)
                {
                    const double fsm = (raw[static_cast<size_t> (std::max (0, k - 1))] + 2.0 * raw[static_cast<size_t> (k)]
                                        + raw[static_cast<size_t> (std::min (bins - 1, k + 1))]) / 4.0;
                    auto& g = gains[static_cast<size_t> (k)];
                    // Sube más deprisa que baja (no se come los ataques), pero sin saltos sueltos ("agua")
                    const double coef = fsm > g ? 0.3 * smooth : smooth;
                    g = coef * g + (1.0 - coef) * fsm;
                }
                for (int k = 0; k < bins; ++k)
                {
                    spec[static_cast<size_t> (k)] *= gains[static_cast<size_t> (k)];
                    if (k > 0 && k < n / 2)
                        spec[static_cast<size_t> (n - k)] = std::conj (spec[static_cast<size_t> (k)]);
                }
                // Inversa: conj(FFT(conj(X))) / N
                for (auto& v : spec)
                    v = std::conj (v);
                fft.forward (spec);
                for (int i = 0; i < n; ++i)
                {
                    const long long pos = start + i;
                    if (pos >= 0 && pos < static_cast<long long> (out.size()))
                        out[static_cast<size_t> (pos)] += spec[static_cast<size_t> (i)].real() / n * w[static_cast<size_t> (i)] * olaNorm;
                }
                if (progress && (f & 255) == 0
                    && ! progress ((static_cast<double> (ch) + static_cast<double> (f) / static_cast<double> (frames)) / static_cast<double> (a.size())))
                    return false;
            }
            // Solo el tramo, con 20 ms de transición en cada borde
            const auto blend = std::min<std::size_t> ((to - from) / 2, 960);
            for (std::size_t i = from; i < to; ++i)
            {
                double wet = 1.0;
                if (i - from < blend)
                    wet = static_cast<double> (i - from) / static_cast<double> (blend);
                if (to - 1 - i < blend)
                    wet = std::min (wet, static_cast<double> (to - 1 - i) / static_cast<double> (blend));
                a[ch][i] = static_cast<float> ((1.0 - wet) * a[ch][i] + wet * out[i - a0]);
            }
        }
        if (progress)
            progress (1.0);
        return true;
    }

    // =====================================================================================
    void trimSilence (Channels& a, double thresholdDb, std::size_t keep)
    {
        const auto n = length (a);
        if (n == 0)
            return;
        const auto threshold = static_cast<float> (std::pow (10.0, thresholdDb / 20.0));
        auto loud = [&] (std::size_t i)
        {
            for (const auto& c : a)
                if (std::abs (c[i]) > threshold)
                    return true;
            return false;
        };
        std::size_t first = 0;
        while (first < n && ! loud (first))
            ++first;
        if (first == n)
        {
            cropTo (a, 0, std::min (n, keep));      // todo silencio: queda lo justo
            return;
        }
        std::size_t last = n;
        while (last > first && ! loud (last - 1))
            --last;
        const auto from = first > keep ? first - keep : 0;
        const auto to = std::min (n, last + keep);
        cropTo (a, from, to);
    }

    void measureLoudness (const Channels& a, std::size_t from, std::size_t to, double sampleRate,
                          double& lufs, double& truePeak)
    {
        clampRange (a, from, to);
        lufs = -100.0;
        truePeak = -100.0;
        if (a.empty() || to <= from)
            return;
        std::vector<const float*> ch;
        for (const auto& c : a)
            ch.push_back (c.data() + from);
        double range = 0.0;
        mastering::measure (ch.data(), static_cast<int> (ch.size()), to - from, sampleRate, lufs, truePeak, range);
    }

    bool normalizeLoudness (Channels& a, std::size_t from, std::size_t to, double sampleRate, double targetLufs,
                            double ceilingDbTp, const std::function<bool (double)>& progress)
    {
        clampRange (a, from, to);
        if (a.empty() || to <= from)
            return true;
        if (peakDb (a, from, to) <= -99.0)
            return true;
        mastering::Settings s;
        s.highPassHz = 0.0;
        s.normalize = true;
        s.targetLufs = targetLufs;
        s.ceilingDbTp = ceilingDbTp;
        std::vector<const float*> ch;
        for (const auto& c : a)
            ch.push_back (c.data() + from);
        Channels out;
        if (! mastering::process (ch.data(), static_cast<int> (ch.size()), to - from, sampleRate, s, nullptr, out, nullptr, progress))
            return false;
        for (size_t c = 0; c < a.size() && c < out.size(); ++c)
            std::copy (out[c].begin(), out[c].end(), a[c].begin() + static_cast<std::ptrdiff_t> (from));
        return true;
    }

    bool processBatch (Channels& a, double sampleRate, const BatchSettings& s, const std::function<bool (double)>& progress)
    {
        if (a.empty())
            return true;
        if (s.channels == 1 || s.channels == 2)
            setChannelCount (a, s.channels);
        if (s.removeDc)
            removeDc (a, sampleRate);
        if (s.trimSilence)
            trimSilence (a, s.trimThresholdDb, static_cast<std::size_t> (0.05 * sampleRate));
        if (progress && ! progress (0.1))
            return false;
        const auto n = length (a);
        if (s.normalize == BatchSettings::Normalize::peak)
            normalizePeak (a, 0, n, s.peakDb);
        else if (s.normalize == BatchSettings::Normalize::loudness)
        {
            if (! normalizeLoudness (a, 0, n, sampleRate, s.targetLufs, s.ceilingDbTp,
                                     [&progress] (double p) { return ! progress || progress (0.1 + 0.85 * p); }))
                return false;
        }
        const auto fadeIn = std::min (n, static_cast<std::size_t> (std::max (0.0, s.fadeInMs) * 0.001 * sampleRate));
        const auto fadeOut = std::min (n, static_cast<std::size_t> (std::max (0.0, s.fadeOutMs) * 0.001 * sampleRate));
        if (fadeIn > 0)
            fade (a, 0, fadeIn, true, FadeCurve::equalPower);
        if (fadeOut > 0)
            fade (a, n - fadeOut, n, false, FadeCurve::equalPower);
        if (progress)
            progress (1.0);
        return true;
    }
}
