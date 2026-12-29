#include "dsp/SpectralEdit.h"

#include "dsp/Fft.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>

namespace amt::dsp::spectral
{
    namespace
    {
        using Complex = std::complex<double>;
        constexpr double pi = 3.14159265358979323846;

        int cleanSize (int size) { return std::clamp (Fft::isPowerOfTwo (size) ? size : Fft::nextPowerOfTwo (size), 512, 8192); }
        double octaves (double hz) { return std::log2 (std::max (1.0, hz)); }
    }

    void Shape::bounds (double& t0, double& t1, double& f0, double& f1) const
    {
        t0 = f0 = 1.0e12;
        t1 = f1 = -1.0e12;
        for (const auto& p : points)
        {
            t0 = std::min (t0, p.seconds);
            t1 = std::max (t1, p.seconds);
            f0 = std::min (f0, p.hz);
            f1 = std::max (f1, p.hz);
        }
        if (kind == Kind::brush && ! points.empty())
        {
            t0 -= radiusSeconds;
            t1 += radiusSeconds;
            f0 = radiusOctaves > 0.0 ? f0 * std::exp2 (-radiusOctaves) : f0 - radiusHz;
            f1 = radiusOctaves > 0.0 ? f1 * std::exp2 (radiusOctaves) : f1 + radiusHz;
        }
    }

    bool Shape::isEmpty() const
    {
        if (points.empty() || (kind == Kind::rectangle && points.size() < 2) || (kind == Kind::lasso && points.size() < 3))
            return true;
        double t0, t1, f0, f1;
        bounds (t0, t1, f0, f1);
        return ! (t1 > t0) || ! (f1 > f0);
    }

    bool Shape::contains (double seconds, double hz) const
    {
        if (isEmpty())
            return false;
        if (kind == Kind::brush)
        {
            // Distancia al trazo, con el radio como unidad en cada eje
            const auto x = [this] (double s) { return s / std::max (1.0e-6, radiusSeconds); };
            const auto y = [this] (double f) { return radiusOctaves > 0.0 ? octaves (f) / radiusOctaves : f / std::max (1.0e-6, radiusHz); };
            const double px = x (seconds), py = y (hz);
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                const auto& a = points[i > 0 ? i - 1 : 0];
                const double ax = x (a.seconds), ay = y (a.hz), dx = x (points[i].seconds) - ax, dy = y (points[i].hz) - ay;
                const double length = dx * dx + dy * dy;
                const double k = length > 0.0 ? std::clamp (((px - ax) * dx + (py - ay) * dy) / length, 0.0, 1.0) : 0.0;
                const double ex = px - ax - k * dx, ey = py - ay - k * dy;
                if (ex * ex + ey * ey <= 1.0)
                    return true;
            }
            return false;
        }
        if (kind == Kind::rectangle)
        {
            double t0, t1, f0, f1;
            bounds (t0, t1, f0, f1);
            return seconds >= t0 && seconds <= t1 && hz >= f0 && hz <= f1;
        }
        bool inside = false;
        for (std::size_t i = 0, j = points.size() - 1; i < points.size(); j = i++)
        {
            const auto &a = points[i], &b = points[j];
            if ((a.hz > hz) != (b.hz > hz) && seconds < (b.seconds - a.seconds) * (hz - a.hz) / (b.hz - a.hz) + a.seconds)
                inside = ! inside;
        }
        return inside;
    }

    bool apply (edit::Channels& audio, double sampleRate, const std::vector<Shape>& shapes, const Settings& settings,
                const std::function<bool (double)>& progress)
    {
        const auto length = edit::length (audio);
        if (length == 0 || sampleRate <= 0.0)
            return false;
        double from = 1.0e12, to = -1.0e12;
        for (const auto& s : shapes)
            if (! s.isEmpty())
            {
                double t0, t1, f0, f1;
                s.bounds (t0, t1, f0, f1);
                from = std::min (from, t0);
                to = std::max (to, t1);
            }
        from = std::max (0.0, from);
        to = std::min (to, static_cast<double> (length) / sampleRate);
        if (! (to > from))
            return false;

        const int size = cleanSize (settings.fftSize), hop = size / 4, bins = size / 2 + 1;
        const Fft fft (size);
        std::vector<double> window (static_cast<std::size_t> (size));
        for (int i = 0; i < size; ++i)
            window[static_cast<std::size_t> (i)] = std::sqrt (0.5 - 0.5 * std::cos (2.0 * pi * i / size));

        // Tramas centradas en múltiplos de 'hop'. Para rehacer hacen falta algunas más a cada lado
        const int around = settings.operation == Operation::heal ? 6 : 0;
        const auto begin = static_cast<std::int64_t> (std::floor (from * sampleRate / hop)) - 2 - around;
        const auto stop = static_cast<std::int64_t> (std::ceil (to * sampleRate / hop)) + 2 + around + 1;
        if (settings.operation == Operation::heal && to - from > maxHealSeconds)
            return false;
        auto result = audio;                    // si se cancela, el audio queda como estaba
        bool touched = false;
        // Por tandas de tramas, que una selección larga ocuparía demasiado. Cada una mira una trama más a cada lado
        const std::int64_t batch = settings.operation == Operation::heal ? stop - begin : 1024;
        for (auto mine = begin; mine < stop; mine += batch)
        {
            const auto first = mine - 1, last = std::min (stop, mine + batch);
            const auto frames = static_cast<std::size_t> (last - first + 1);
            const auto progressed = [&] (double p)
            { return ! progress || progress ((static_cast<double> (mine - begin) + p * static_cast<double> (std::min (batch, stop - mine))) / static_cast<double> (stop - begin)); };
            const auto cell = [bins] (std::size_t frame, int bin) { return frame * static_cast<std::size_t> (bins) + static_cast<std::size_t> (bin); };

            // Cuánto se elige de cada casilla (0..1), con un borde suave para que no pite
            std::vector<float> mask (frames * static_cast<std::size_t> (bins), 0.0f);
            const double binHz = sampleRate / size;
            for (const auto& shape : shapes)
            {
                if (shape.isEmpty())
                    continue;
                double t0, t1, f0, f1;
                shape.bounds (t0, t1, f0, f1);
                for (std::size_t f = 0; f < frames; ++f)
                {
                    const double t = static_cast<double> (first + static_cast<std::int64_t> (f)) * hop / sampleRate;
                    const double half = 0.5 * hop / sampleRate;
                    if (t < t0 - half || t > t1 + half)
                        continue;
                    for (int b = 0; b < bins; ++b)
                    {
                        const double hz = b * binHz;
                        const int multiples = settings.harmonics ? std::clamp (static_cast<int> (hz / std::max (1.0, f0)), 1, 40) : 1;
                        for (int h = 1; h <= multiples; ++h)
                        {
                            const double base = hz / h;
                            if (base < f0 - 0.5 * binHz || base > f1 + 0.5 * binHz)
                                continue;
                            // Una casilla estrecha (un rectángulo de menos de una casilla) también cuenta
                            if (shape.contains (std::clamp (t, t0, t1), std::clamp (base, f0, f1)))
                            {
                                mask[cell (f, b)] = 1.0f;
                                break;
                            }
                        }
                    }
                }
            }
            if (std::none_of (mask.begin(), mask.end(), [] (float v) { return v > 0.0f; }) && settings.operation != Operation::isolate)
                continue;
            touched = touched || std::any_of (mask.begin(), mask.end(), [] (float v) { return v > 0.0f; });
            auto soft = mask;
            for (std::size_t f = 0; f < frames; ++f)
                for (int b = 0; b < bins; ++b)
                {
                    float sum = 0.0f, weight = 0.0f;
                    for (int df = -1; df <= 1; ++df)
                        for (int db = -1; db <= 1; ++db)
                        {
                            const auto ff = static_cast<std::int64_t> (f) + df;
                            const int bb = b + db;
                            if (ff < 0 || ff >= static_cast<std::int64_t> (frames) || bb < 0 || bb >= bins)
                                continue;
                            const float w = (df == 0 ? 2.0f : 1.0f) * (db == 0 ? 2.0f : 1.0f);
                            sum += w * mask[cell (static_cast<std::size_t> (ff), bb)];
                            weight += w;
                        }
                    // Lo elegido, entero; el borde suave va por fuera
                    soft[cell (f, b)] = std::max (mask[cell (f, b)], sum / weight);
                }

            const double floor = settings.gainDb <= -80.0 ? 0.0 : std::pow (10.0, settings.gainDb / 20.0);
            std::vector<std::vector<Complex>> spectrum (frames, std::vector<Complex> (static_cast<std::size_t> (bins)));
            std::vector<Complex> buffer (static_cast<std::size_t> (size));
            std::vector<double> difference, level (settings.operation == Operation::heal ? frames * static_cast<std::size_t> (bins) : 0);
            const auto origin = first * hop - size / 2;
            for (std::size_t c = 0; c < audio.size(); ++c)
            {
                const auto& x = audio[c];
                for (std::size_t f = 0; f < frames; ++f)
                {
                    if (f % 32 == 0 && ! progressed ((static_cast<double> (c) + 0.5 * static_cast<double> (f) / static_cast<double> (frames)) / static_cast<double> (audio.size())))
                        return false;
                    for (int i = 0; i < size; ++i)
                    {
                        const auto at = origin + static_cast<std::int64_t> (f) * hop + i;
                        buffer[static_cast<std::size_t> (i)] = at >= 0 && at < static_cast<std::int64_t> (length) ? static_cast<double> (x[static_cast<std::size_t> (at)]) * window[static_cast<std::size_t> (i)] : 0.0;
                    }
                    fft.forward (buffer);
                    std::copy_n (buffer.begin(), bins, spectrum[f].begin());
                }

                // Solo se guarda la diferencia: lo que no se toca queda idéntico, muestra a muestra
                for (int b = 0; b < bins; ++b)
                {
                    for (std::size_t f = 0; f < frames; ++f)
                    {
                        auto& v = spectrum[f][static_cast<std::size_t> (b)];
                        const double w = static_cast<double> (soft[cell (f, b)]);
                        if (settings.operation == Operation::isolate)
                        {
                            const double t = static_cast<double> (first + static_cast<std::int64_t> (f)) * hop / sampleRate;
                            v = t >= from && t <= to ? v * (w - 1.0) : Complex {};
                            continue;
                        }
                        if (settings.operation == Operation::gain)
                            v *= w * (floor - 1.0);
                    }
                    if (settings.operation == Operation::heal)
                        for (std::size_t f = 0; f < frames; ++f)
                            level[cell (f, b)] = std::norm (spectrum[f][static_cast<std::size_t> (b)]);
                }
                if (settings.operation == Operation::heal)
                {
                    std::uint32_t random = 0x9E3779B9u + static_cast<std::uint32_t> (c);
                    for (int b = 0; b < bins; ++b)
                        for (std::size_t f = 0; f < frames;)
                        {
                            if (soft[cell (f, b)] <= 0.0f)
                            {
                                spectrum[f][static_cast<std::size_t> (b)] = {};
                                ++f;
                                continue;
                            }
                            auto end = f;
                            while (end < frames && soft[cell (end, b)] > 0.0f)
                                ++end;
                            // La ventana de una trama pegada al borde aún ve lo elegido: se mira un poco más allá
                            const auto average = [&] (std::int64_t a, std::int64_t e)
                            {
                                double sum = 0.0;
                                int n = 0;
                                for (auto i = std::max<std::int64_t> (0, a); i < std::min (e, static_cast<std::int64_t> (frames)); ++i)
                                    if (soft[cell (static_cast<std::size_t> (i), b)] <= 0.0f)
                                    {
                                        sum += level[cell (static_cast<std::size_t> (i), b)];
                                        ++n;
                                    }
                                return n > 0 ? std::sqrt (sum / n) : -1.0;
                            };
                            const auto begin = static_cast<std::int64_t> (f), stop = static_cast<std::int64_t> (end);
                            double before = average (begin - 5, begin - 1), after = average (stop + 1, stop + 5);
                            if (before < 0.0) before = after;
                            if (after < 0.0)  after = before;
                            for (auto i = begin; i < stop; ++i)
                            {
                                const auto k = static_cast<std::size_t> (i);
                                auto& v = spectrum[k][static_cast<std::size_t> (b)];
                                const double position = (static_cast<double> (i - begin) + 1.0) / (static_cast<double> (stop - begin) + 1.0);
                                const double wanted = before < 0.0 ? 0.0 : std::exp ((1.0 - position) * std::log (before + 1.0e-9) + position * std::log (after + 1.0e-9));
                                const double now = std::abs (v);
                                Complex healed;
                                if (now >= wanted && now > 0.0)
                                    healed = v * (wanted / now);            // sobra: se baja, sin cambiarle la fase
                                else
                                {
                                    random = random * 1664525u + 1013904223u;     // falta: se rellena
                                    healed = v + std::polar (std::sqrt (std::max (0.0, wanted * wanted - now * now)), 2.0 * pi * random / 4294967296.0);
                                }
                                v = (healed - v) * static_cast<double> (soft[cell (k, b)]);
                            }
                            f = end;
                        }
                }

                const auto span = static_cast<std::size_t> ((static_cast<std::int64_t> (frames) - 1) * hop + size);
                difference.assign (span, 0.0);
                for (std::size_t f = 1; f + 1 < frames; ++f)
                {
                    if (f % 32 == 0 && ! progressed ((static_cast<double> (c) + 0.5 + 0.5 * static_cast<double> (f) / static_cast<double> (frames)) / static_cast<double> (audio.size())))
                        return false;
                    for (int b = 0; b < size; ++b)
                        buffer[static_cast<std::size_t> (b)] = b < bins ? std::conj (spectrum[f][static_cast<std::size_t> (b)]) : spectrum[f][static_cast<std::size_t> (size - b)];
                    buffer[0] = buffer[0].real();
                    buffer[static_cast<std::size_t> (size / 2)] = buffer[static_cast<std::size_t> (size / 2)].real();
                    fft.forward (buffer);
                    for (int i = 0; i < size; ++i)
                        difference[f * static_cast<std::size_t> (hop) + static_cast<std::size_t> (i)] += buffer[static_cast<std::size_t> (i)].real() / size * window[static_cast<std::size_t> (i)] * 0.5;
                }
                for (std::size_t i = 0; i < span; ++i)
                    if (const auto at = origin + static_cast<std::int64_t> (i); at >= 0 && at < static_cast<std::int64_t> (length))
                        result[c][static_cast<std::size_t> (at)] += static_cast<float> (difference[i]);
            }
        }
        if (! touched)
            return false;
        audio = std::move (result);
        return true;
    }

    std::vector<std::vector<float>> levels (const std::vector<const float*>& channels, std::size_t length, const std::vector<double>& samples, int fftSize,
                                            const std::function<bool()>& shouldStop)
    {
        const int size = cleanSize (fftSize), bins = size / 2 + 1;
        const Fft fft (size);
        std::vector<double> window (static_cast<std::size_t> (size));
        for (int i = 0; i < size; ++i)
            window[static_cast<std::size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * pi * i / size);
        std::vector<Complex> buffer (static_cast<std::size_t> (size));
        std::vector<std::vector<float>> out;
        out.reserve (samples.size());
        const double scale = 4.0 / size / static_cast<double> (std::max<std::size_t> (1, channels.size()));
        for (const double centre : samples)
        {
            if (shouldStop && shouldStop())
                break;
            const auto start = static_cast<std::int64_t> (std::llround (centre)) - size / 2;
            for (int i = 0; i < size; ++i)
            {
                double v = 0.0;
                if (const auto at = start + i; at >= 0 && at < static_cast<std::int64_t> (length))
                    for (const auto* c : channels)
                        v += static_cast<double> (c[at]);
                buffer[static_cast<std::size_t> (i)] = v * window[static_cast<std::size_t> (i)];
            }
            fft.forward (buffer);
            std::vector<float> column (static_cast<std::size_t> (bins));
            for (int b = 0; b < bins; ++b)
                column[static_cast<std::size_t> (b)] = static_cast<float> (20.0 * std::log10 (std::abs (buffer[static_cast<std::size_t> (b)]) * scale + 1.0e-9));
            out.push_back (std::move (column));
        }
        return out;
    }
}
