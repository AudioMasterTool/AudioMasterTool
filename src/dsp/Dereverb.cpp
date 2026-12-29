#include "dsp/Dereverb.h"

#include "dsp/Fft.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace amt::dsp
{
    namespace
    {
        using Complex = std::complex<double>;
        constexpr double pi = 3.14159265358979323846;
        constexpr int delayFrames = 3;          // lo que se respeta: el sonido directo y las primeras reflexiones

        /** Resuelve A·X = B por Cholesky (A hermítica y definida positiva, por filas; B, n x m). Deja X en B. */
        bool solve (std::vector<Complex>& a, std::vector<Complex>& b, int n, int m)
        {
            const auto at = [n] (int r, int c) { return static_cast<std::size_t> (r * n + c); };
            for (int j = 0; j < n; ++j)
            {
                double d = a[at (j, j)].real();
                for (int k = 0; k < j; ++k)
                    d -= std::norm (a[at (j, k)]);
                if (! (d > 0.0))
                    return false;
                const double root = std::sqrt (d);
                a[at (j, j)] = root;
                for (int i = j + 1; i < n; ++i)
                {
                    Complex s = a[at (i, j)];
                    for (int k = 0; k < j; ++k)
                        s -= a[at (i, k)] * std::conj (a[at (j, k)]);
                    a[at (i, j)] = s / root;
                }
            }
            for (int col = 0; col < m; ++col)
            {
                const auto y = [&] (int r) -> Complex& { return b[static_cast<std::size_t> (r * m + col)]; };
                for (int i = 0; i < n; ++i)
                {
                    for (int k = 0; k < i; ++k)
                        y (i) -= a[at (i, k)] * y (k);
                    y (i) /= a[at (i, i)].real();
                }
                for (int i = n - 1; i >= 0; --i)
                {
                    for (int k = i + 1; k < n; ++k)
                        y (i) -= std::conj (a[at (k, i)]) * y (k);
                    y (i) /= a[at (i, i)].real();
                }
            }
            return true;
        }

        /** Una frecuencia: spectrum[canal][trama]. Le resta lo que se predice de su pasado. */
        void predictBin (std::vector<std::vector<Complex>>& x, int taps, double amount)
        {
            const int channels = static_cast<int> (x.size()), frames = static_cast<int> (x.front().size());
            const int n = channels * taps;
            if (frames < n + delayFrames + 8)
                return;
            auto y = x;
            std::vector<Complex> correlation, target, past (static_cast<std::size_t> (n));
            const auto readPast = [&] (int t)
            {
                std::size_t i = 0;
                for (int c = 0; c < channels; ++c)
                    for (int k = 0; k < taps; ++k, ++i)
                        past[i] = t - delayFrames - k >= 0 ? x[static_cast<std::size_t> (c)][static_cast<std::size_t> (t - delayFrames - k)] : Complex {};
            };
            double mean = 0.0;
            for (const auto& c : x)
                for (const auto& v : c)
                    mean += std::norm (v);
            mean /= static_cast<double> (frames) * channels;
            if (mean < 1.0e-14)
                return;
            for (int pass = 0; pass < 3; ++pass)
            {
                correlation.assign (static_cast<std::size_t> (n * n), Complex {});
                target.assign (static_cast<std::size_t> (n * channels), Complex {});
                for (int t = delayFrames; t < frames; ++t)
                {
                    const auto f = static_cast<std::size_t> (t);
                    double power = 0.0;
                    for (const auto& c : y)
                        power += std::norm (c[f]);
                    const double weight = 1.0 / std::max (power / channels, 1.0e-4 * mean);
                    readPast (t);
                    for (int r = 0; r < n; ++r)
                    {
                        const Complex pr = past[static_cast<std::size_t> (r)] * weight;
                        for (int c = 0; c <= r; ++c)
                            correlation[static_cast<std::size_t> (r * n + c)] += pr * std::conj (past[static_cast<std::size_t> (c)]);
                        for (int c = 0; c < channels; ++c)
                            target[static_cast<std::size_t> (r * channels + c)] += pr * std::conj (x[static_cast<std::size_t> (c)][f]);
                    }
                }
                double trace = 0.0;
                for (int r = 0; r < n; ++r)
                    trace += correlation[static_cast<std::size_t> (r * n + r)].real();
                for (int r = 0; r < n; ++r)
                    correlation[static_cast<std::size_t> (r * n + r)] += 1.0e-6 * trace / n + 1.0e-12;
                if (! solve (correlation, target, n, channels))
                    return;
                for (int t = delayFrames; t < frames; ++t)
                {
                    readPast (t);
                    for (int c = 0; c < channels; ++c)
                    {
                        Complex predicted {};
                        for (int r = 0; r < n; ++r)
                            predicted += std::conj (target[static_cast<std::size_t> (r * channels + c)]) * past[static_cast<std::size_t> (r)];
                        y[static_cast<std::size_t> (c)][static_cast<std::size_t> (t)] = x[static_cast<std::size_t> (c)][static_cast<std::size_t> (t)] - predicted;
                    }
                }
            }
            for (std::size_t c = 0; c < x.size(); ++c)
                for (std::size_t t = 0; t < x[c].size(); ++t)
                    x[c][t] += amount * (y[c][t] - x[c][t]);
        }

        struct Block
        {
            int size, hop;
            double rate;
            DereverbSettings settings;

            /** Trata un tramo entero (todos los canales, mismo largo). false si se cancela. */
            bool process (edit::Channels& audio, const std::function<bool (double)>& progress) const
            {
                const auto length = audio.front().size();
                const Fft fft (size);
                const int bins = size / 2 + 1;
                const int frames = static_cast<int> ((length + static_cast<std::size_t> (size)) / static_cast<std::size_t> (hop)) + 1;
                std::vector<double> window (static_cast<std::size_t> (size));
                for (int i = 0; i < size; ++i)
                    window[static_cast<std::size_t> (i)] = std::sqrt (0.5 - 0.5 * std::cos (2.0 * pi * i / size));

                // spectrum[frecuencia][canal][trama]: el filtro va por frecuencias
                const auto channels = audio.size();
                std::vector<std::vector<std::vector<Complex>>> spectrum (static_cast<std::size_t> (bins),
                    std::vector<std::vector<Complex>> (channels, std::vector<Complex> (static_cast<std::size_t> (frames))));
                std::vector<Complex> buffer (static_cast<std::size_t> (size));
                const auto start = [this] (int frame) { return static_cast<long long> (frame) * hop - (size - hop); };
                for (std::size_t c = 0; c < channels; ++c)
                    for (int f = 0; f < frames; ++f)
                    {
                        for (int i = 0; i < size; ++i)
                        {
                            const auto at = start (f) + i;
                            const double v = at >= 0 && at < static_cast<long long> (length) ? static_cast<double> (audio[c][static_cast<std::size_t> (at)]) : 0.0;
                            buffer[static_cast<std::size_t> (i)] = std::isfinite (v) ? v * window[static_cast<std::size_t> (i)] : 0.0;
                        }
                        fft.forward (buffer);
                        for (int b = 0; b < bins; ++b)
                            spectrum[static_cast<std::size_t> (b)][c][static_cast<std::size_t> (f)] = buffer[static_cast<std::size_t> (b)];
                    }

                const double frameSeconds = hop / rate;
                // La cola de ahora es lo que sonaba hace 'late' tramas, ya apagado lo que se apaga la sala en ese rato
                const int late = std::max (delayFrames + 1, static_cast<int> (std::lround (0.045 / frameSeconds)));
                const double fall = std::pow (10.0, -6.0 * late * frameSeconds / settings.decaySeconds);
                const double strength = 1.8 * settings.amount, floor = std::pow (10.0, -(4.0 + 14.0 * settings.amount) / 20.0);
                std::vector<double> before (static_cast<std::size_t> (frames)), power (static_cast<std::size_t> (frames)), gain (static_cast<std::size_t> (frames));
                for (int b = 0; b < bins; ++b)
                {
                    if (b % 16 == 0 && progress && ! progress (static_cast<double> (b) / bins))
                        return false;
                    auto& x = spectrum[static_cast<std::size_t> (b)];
                    const double hz = b * rate / size;
                    const auto energy = [&x] (std::size_t f) { double s = 0.0; for (const auto& c : x) s += std::norm (c[f]); return s; };
                    for (std::size_t f = 0; f < before.size(); ++f)
                        before[f] = energy (f);
                    // En los agudos la sala se apaga antes: basta con mirar menos atrás
                    predictBin (x, hz < 1000.0 ? 16 : hz < 4000.0 ? 12 : 8, settings.amount);
                    for (std::size_t f = 0; f < power.size(); ++f)
                    {
                        power[f] = energy (f);
                        // Lo que ya ha quitado el primer paso no se vuelve a descontar
                        const double tail = f >= static_cast<std::size_t> (late) ? fall * before[f - static_cast<std::size_t> (late)] : 0.0;
                        const double left = std::max (0.0, tail - std::max (0.0, before[f] - power[f]));
                        gain[f] = power[f] > 1.0e-16 ? std::max (floor, std::sqrt (std::max (0.0, 1.0 - strength * left / power[f]))) : 1.0;
                    }
                    double smooth = 1.0;
                    for (std::size_t f = 0; f < gain.size(); ++f)
                    {
                        smooth = gain[f] > smooth ? gain[f] : 0.55 * smooth + 0.45 * gain[f];       // los ataques, enteros; al bajar, sin saltos
                        for (auto& c : x)
                            c[f] *= smooth;
                    }
                }

                for (std::size_t c = 0; c < channels; ++c)
                {
                    std::vector<double> out (length, 0.0);
                    for (int f = 0; f < frames; ++f)
                    {
                        // La inversa, con la directa: conjugar antes y después
                        for (int b = 0; b < size; ++b)
                        {
                            const auto v = b < bins ? spectrum[static_cast<std::size_t> (b)][c][static_cast<std::size_t> (f)]
                                                    : std::conj (spectrum[static_cast<std::size_t> (size - b)][c][static_cast<std::size_t> (f)]);
                            buffer[static_cast<std::size_t> (b)] = std::conj (v);
                        }
                        fft.forward (buffer);
                        for (int i = 0; i < size; ++i)
                            if (const auto at = start (f) + i; at >= 0 && at < static_cast<long long> (length))
                                out[static_cast<std::size_t> (at)] += buffer[static_cast<std::size_t> (i)].real() / size * window[static_cast<std::size_t> (i)] * 2.0 * hop / size;
                    }
                    for (std::size_t i = 0; i < length; ++i)
                        audio[c][i] = static_cast<float> (out[i]);
                }
                return true;
            }
        };
    }

    double estimateReverbTime (const edit::Channels& audio, std::size_t from, std::size_t to, double sampleRate)
    {
        if (audio.empty() || sampleRate <= 0.0)
            return 0.0;
        to = std::min (to, audio.front().size());
        const auto hop = static_cast<std::size_t> (std::max (1.0, 0.01 * sampleRate));
        if (to <= from || (to - from) / hop < 30)
            return 0.0;
        std::vector<double> level ((to - from) / hop);
        double loudest = -200.0;
        for (std::size_t f = 0; f < level.size(); ++f)
        {
            double sum = 0.0;
            for (const auto& c : audio)
                for (std::size_t i = from + f * hop; i < from + (f + 1) * hop; ++i)
                    sum += static_cast<double> (c[i]) * static_cast<double> (c[i]);
            level[f] = 10.0 * std::log10 (sum / static_cast<double> (hop * audio.size()) + 1.0e-14);
            loudest = std::max (loudest, level[f]);
        }
        // Ratos en los que solo se apaga: una recta que baja al menos 12 dB en 150 ms o más
        std::vector<double> times;
        constexpr std::size_t window = 15;
        for (std::size_t f = 0; f + window <= level.size(); ++f)
        {
            std::size_t end = f + 1;
            while (end < level.size() && level[end] < level[end - 1] + 1.5 && level[end] < level[f] && level[end] > loudest - 60.0)
                ++end;
            const auto n = end - f;
            if (n < window)
                continue;
            double sx = 0.0, sy = 0.0, sxx = 0.0, sxy = 0.0, syy = 0.0;
            for (std::size_t i = 0; i < n; ++i)
            {
                const double x = static_cast<double> (i) * 0.01, y = level[f + i];
                sx += x; sy += y; sxx += x * x; sxy += x * y; syy += y * y;
            }
            const double count = static_cast<double> (n);
            const double vx = sxx - sx * sx / count, vy = syy - sy * sy / count, vxy = sxy - sx * sy / count;
            const double slope = vxy / vx;
            if (level[f] - level[end - 1] >= 12.0 && slope < 0.0 && vxy * vxy > 0.94 * vx * vy)
            {
                times.push_back (-60.0 / slope);
                f = end - 1;
            }
        }
        if (times.size() < 2)
            return 0.0;
        std::sort (times.begin(), times.end());
        // La sala es lo más lento que se apaga; lo que se corta antes es la propia nota
        return std::clamp (times[times.size() * 2 / 3], 0.1, 8.0);
    }

    bool removeReverb (edit::Channels& audio, std::size_t from, std::size_t to, double sampleRate, const DereverbSettings& settings,
                       const std::function<bool (double)>& progress)
    {
        if (audio.empty() || sampleRate <= 0.0 || settings.amount <= 0.0)
            return false;
        to = std::min (to, audio.front().size());
        if (to <= from || static_cast<double> (to - from) < 0.5 * sampleRate)
            return false;
        Block block;
        block.size = Fft::nextPowerOfTwo (static_cast<int> (0.036 * sampleRate));
        block.hop = block.size / 4;
        block.rate = sampleRate;
        block.settings = settings;
        block.settings.amount = std::clamp (settings.amount, 0.0, 1.0);
        block.settings.decaySeconds = std::clamp (settings.decaySeconds, 0.1, 8.0);

        // Por tramos (la sala de una canción larga ocuparía demasiado) que se cruzan en 1 s
        const auto length = to - from;
        const auto body = static_cast<std::size_t> (20.0 * sampleRate), overlap = static_cast<std::size_t> (sampleRate);
        const auto count = std::max<std::size_t> (1, (length + body - 1) / body);
        const auto step = (length + count - 1) / count;
        edit::Channels result (audio.size(), std::vector<float> (length, 0.0f));
        for (std::size_t n = 0; n < count; ++n)
        {
            const auto first = n * step, last = std::min (length, (n + 1) * step + overlap);
            edit::Channels part;
            for (const auto& c : audio)
                part.emplace_back (c.begin() + static_cast<std::ptrdiff_t> (from + first), c.begin() + static_cast<std::ptrdiff_t> (from + last));
            const auto keepGoing = [&] (double p) { return ! progress || progress ((static_cast<double> (n) + p) / static_cast<double> (count)); };
            if (! block.process (part, keepGoing))
                return false;
            for (std::size_t c = 0; c < audio.size(); ++c)
                for (std::size_t i = 0; i < part[c].size(); ++i)
                {
                    const bool entering = n > 0 && i < overlap, leaving = n + 1 < count && first + i >= (n + 1) * step;
                    const float in = entering ? static_cast<float> (i) / static_cast<float> (overlap) : 1.0f;
                    const float out = leaving ? 1.0f - static_cast<float> (first + i - (n + 1) * step) / static_cast<float> (overlap) : 1.0f;
                    result[c][first + i] += part[c][i] * in * out;
                }
        }
        // Los bordes del trozo elegido, sin chasquido con lo de fuera
        const auto edge = std::min<std::size_t> (static_cast<std::size_t> (0.01 * sampleRate), length / 4);
        for (std::size_t c = 0; c < audio.size(); ++c)
            for (std::size_t i = 0; i < length; ++i)
            {
                float wet = 1.0f;
                if (from > 0 && i < edge)
                    wet = static_cast<float> (i) / static_cast<float> (edge);
                if (to < audio[c].size() && length - 1 - i < edge)
                    wet = std::min (wet, static_cast<float> (length - 1 - i) / static_cast<float> (edge));
                auto& v = audio[c][from + i];
                v += wet * (result[c][i] - v);
            }
        return true;
    }
}
