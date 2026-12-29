#include "dsp/Repair.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace amt::dsp::repair
{
    namespace
    {
        constexpr std::size_t clickOrder = 32;      // del modelo autorregresivo para los clics

        /** Suma a r la autocorrelación de x (con ventana de Hann). */
        void addCorrelation (std::vector<double>& r, const std::vector<double>& x)
        {
            const auto n = x.size();
            std::vector<double> w (n);
            for (std::size_t i = 0; i < n; ++i)
                w[i] = x[i] * (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * (static_cast<double> (i) + 0.5) / static_cast<double> (n)));
            for (std::size_t k = 0; k < std::min (r.size(), n); ++k)
                for (std::size_t i = k; i < n; ++i)
                    r[k] += w[i] * w[i - k];
        }

        /** Coeficientes a[1..orden] tales que x[n] ≈ Σ a[k]·x[n-k] (Levinson-Durbin). Vacío si no hay señal. */
        std::vector<double> model (std::vector<double> r)
        {
            if (r[0] < 1.0e-12)
                return {};
            r[0] *= 1.0 + 1.0e-9;                   // un pelo de ruido blanco: con tonos puros no se vuelve inestable

            std::vector<double> a (r.size(), 0.0), previous;
            double error = r[0];
            for (std::size_t i = 1; i < r.size(); ++i)
            {
                double k = r[i];
                for (std::size_t j = 1; j < i; ++j)
                    k -= a[j] * r[i - j];
                k /= error;
                previous = a;
                a[i] = k;
                for (std::size_t j = 1; j < i; ++j)
                    a[j] = previous[j] - k * previous[i - j];
                error *= 1.0 - k * k;
                if (error <= r[0] * 1.0e-14)
                    break;
            }
            return a;
        }

        /** Resuelve A·x = b con A simétrica definida positiva (Cholesky). false si no lo es. */
        bool solve (std::vector<double>& A, std::vector<double>& b)
        {
            const auto n = b.size();
            for (std::size_t j = 0; j < n; ++j)
            {
                double d = A[j * n + j];
                for (std::size_t k = 0; k < j; ++k)
                    d -= A[j * n + k] * A[j * n + k];
                if (d <= 1.0e-18)
                    return false;
                d = std::sqrt (d);
                A[j * n + j] = d;
                for (std::size_t i = j + 1; i < n; ++i)
                {
                    double s = A[i * n + j];
                    for (std::size_t k = 0; k < j; ++k)
                        s -= A[i * n + k] * A[j * n + k];
                    A[i * n + j] = s / d;
                }
            }
            for (std::size_t i = 0; i < n; ++i)
            {
                for (std::size_t k = 0; k < i; ++k)
                    b[i] -= A[i * n + k] * b[k];
                b[i] /= A[i * n + i];
            }
            for (std::size_t i = n; i-- > 0;)
            {
                for (std::size_t k = i + 1; k < n; ++k)
                    b[i] -= A[k * n + i] * b[k];
                b[i] /= A[i * n + i];
            }
            return true;
        }

        std::vector<double> model (const std::vector<double>& x, std::size_t order)
        {
            if (x.size() <= 2 * order)
                return {};
            std::vector<double> r (order + 1, 0.0);
            addCorrelation (r, x);
            return model (std::move (r));
        }

        double median (std::vector<double> v)
        {
            if (v.empty())
                return 0.0;
            const auto middle = v.begin() + static_cast<std::ptrdiff_t> (v.size() / 2);
            std::nth_element (v.begin(), middle, v.end());
            return *middle;
        }

        /**
            Rehace x[from, to) minimizando el error de predicción del modelo en todo lo que toca al hueco (LSAR).
            Hacen falta tantas muestras buenas como el orden del modelo a cada lado.
        */
        bool interpolate (std::vector<double>& x, std::size_t from, std::size_t to, const std::vector<double>& a)
        {
            const auto m = to - from;
            if (a.empty())
                return false;
            const auto p = a.size() - 1;
            if (m == 0 || from < p || to + p > x.size())
                return false;
            // e[n] = Σ c[k]·x[n-k], con c[0] = 1 y c[k] = -a[k]
            std::vector<double> c (p + 1), corr (p + 1, 0.0);
            c[0] = 1.0;
            for (std::size_t k = 1; k <= p; ++k)
                c[k] = -a[k];
            for (std::size_t lag = 0; lag <= p; ++lag)
                for (std::size_t k = lag; k <= p; ++k)
                    corr[lag] += c[k] * c[k - lag];
            std::vector<double> A (m * m, 0.0), b (m, 0.0);
            for (std::size_t i = 0; i < m; ++i)
            {
                for (std::size_t j = i >= p ? i - p : 0; j < std::min (m, i + p + 1); ++j)
                    A[i * m + j] = corr[i > j ? i - j : j - i];
                A[i * m + i] *= 1.0 + 1.0e-10;
                const auto at = from + i;
                for (std::size_t lag = 1; lag <= p; ++lag)
                {
                    if (const auto before = at - lag; before < from)
                        b[i] -= corr[lag] * x[before];
                    if (const auto after = at + lag; after >= to)
                        b[i] -= corr[lag] * x[after];
                }
            }
            if (! solve (A, b))
                return false;
            for (const double v : b)
                if (! std::isfinite (v))
                    return false;
            std::copy (b.begin(), b.end(), x.begin() + static_cast<std::ptrdiff_t> (from));
            return true;
        }

        void clampRange (const Channels& a, std::size_t& from, std::size_t& to)
        {
            to = std::min (to, edit::length (a));
            from = std::min (from, to);
        }
    }

    // =========================================================================================
    bool removeClicks (Channels& audio, std::size_t from, std::size_t to, double sampleRate, const ClickSettings& settings,
                       ClickReport* report, const Progress& progress)
    {
        clampRange (audio, from, to);
        ClickReport total;
        const auto total0 = edit::length (audio);
        const double s = std::clamp (settings.sensitivity, 1.0, 10.0);
        const double threshold = 24.0 * std::pow (5.0 / 24.0, (s - 1.0) / 9.0);          // en veces la desviación: de 24 a 5
        const auto longest = static_cast<std::size_t> (std::clamp (settings.longestMs, 0.05, 10.0) * 0.001 * sampleRate) + 1;
        const std::size_t block = 2048, margin = 512;       // el modelo se calcula con lo de alrededor
        const auto p = clickOrder;

        Channels result = audio;
        const auto blocks = to > from ? (to - from + block - 1) / block : 0;
        std::size_t done = 0;
        for (auto& channel : result)
        {
            for (std::size_t start = from; start < to; start += block)
            {
                if (progress && ! progress (static_cast<double> (done) / static_cast<double> (std::max<std::size_t> (1, blocks * result.size()))))
                    return false;
                ++done;
                const auto end = std::min (to, start + block);
                const auto a0 = start > margin ? start - margin : 0, a1 = std::min (total0, end + margin);
                std::vector<double> x (channel.begin() + static_cast<std::ptrdiff_t> (a0), channel.begin() + static_cast<std::ptrdiff_t> (a1));

                // Dos pasadas: un clic grande estropea el modelo con el que se buscan los pequeños
                for (int pass = 0; pass < 2; ++pass)
                {
                    const auto a = model (x, p);
                    if (a.empty())
                        break;
                    std::vector<double> e (x.size(), 0.0);
                    for (std::size_t i = p; i < x.size(); ++i)
                    {
                        double v = x[i];
                        for (std::size_t k = 1; k <= p; ++k)
                            v -= a[k] * x[i - k];
                        e[i] = std::abs (v);
                    }
                    // Mediana → desviación. Suelo: el ruido de un archivo de 16 bits no es un clic
                    const auto deviation = [&e, p] (std::size_t first, std::size_t last)
                    {
                        first = std::max (first, p);
                        last = std::min (last, e.size());
                        return first < last ? median ({ e.begin() + static_cast<std::ptrdiff_t> (first), e.begin() + static_cast<std::ptrdiff_t> (last) }) / 0.6745 : 0.0;
                    };
                    const double limit = threshold * std::max (deviation (p, e.size()), 2.0e-5);

                    std::vector<std::pair<std::size_t, std::size_t>> found;
                    for (std::size_t i = p; i < x.size(); ++i)
                        if (e[i] > limit)
                        {
                            if (! found.empty() && i < found.back().second + p / 2)
                                found.back().second = i + 1;
                            else
                                found.emplace_back (i, i + 1);
                        }
                    bool any = false;
                    for (auto [first, last] : found)
                    {
                        // El error sigue alto unas muestras después del clic: se da por acabado donde deja de ser grande
                        if (last - first > longest + p / 2)
                            continue;
                        // Un clic vuelve a lo de antes; si lo de los lados también es fuerte, es el ataque de un golpe
                        const double around = std::max (deviation (first > 160 ? first - 160 : 0, first), deviation (last + p, last + p + 160));
                        if (*std::max_element (e.begin() + static_cast<std::ptrdiff_t> (first), e.begin() + static_cast<std::ptrdiff_t> (last)) < threshold * around)
                            continue;
                        first = first > p + 2 ? first - 2 : p;
                        last = std::min (last + 2, x.size());
                        const auto absolute = a0 + first;
                        if (absolute < start || absolute >= end || last + p > x.size())
                            continue;           // es del trozo vecino, o está en el borde del archivo
                        if (a0 + last > to)
                            continue;
                        if (interpolate (x, first, last, a))
                        {
                            ++total.clicks;
                            total.samples += last - first;
                            for (std::size_t i = first; i < last; ++i)
                                channel[a0 + i] = static_cast<float> (x[i]);
                            any = true;
                        }
                    }
                    if (! any)
                        break;
                }
            }
        }
        audio = std::move (result);
        if (report != nullptr)
            *report = total;
        return true;
    }

    bool rebuild (Channels& audio, std::size_t from, std::size_t to, double sampleRate)
    {
        clampRange (audio, from, to);
        const auto total = edit::length (audio);
        const auto gap = to - from;
        if (gap == 0 || gap > maxRebuildSamples || static_cast<double> (gap) > maxRebuildSeconds * sampleRate)
            return false;
        // Cuanto más largo el hueco, más hay que mirar: el modelo tiene que abarcarlo varias veces
        const auto order = std::clamp<std::size_t> (gap * 3 + 2, 64, 1000);
        const auto context = std::max<std::size_t> (4096, order * 6);
        const auto a0 = from > context ? from - context : 0, a1 = std::min (total, to + context);
        if (from - a0 < 2 * order || a1 - to < 2 * order)
            return false;
        Channels result = audio;
        for (auto& channel : result)
        {
            const std::vector<double> before (channel.begin() + static_cast<std::ptrdiff_t> (a0), channel.begin() + static_cast<std::ptrdiff_t> (from));
            const std::vector<double> after (channel.begin() + static_cast<std::ptrdiff_t> (to), channel.begin() + static_cast<std::ptrdiff_t> (a1));
            std::vector<double> correlation (order + 1, 0.0);
            addCorrelation (correlation, before);
            addCorrelation (correlation, after);
            const auto a = model (std::move (correlation));
            std::vector<double> x (channel.begin() + static_cast<std::ptrdiff_t> (a0), channel.begin() + static_cast<std::ptrdiff_t> (a1));
            if (a.empty() || ! interpolate (x, from - a0, to - a0, a))
            {
                // Silencio alrededor: una recta entre los dos lados
                const double l = channel[from - 1], r = channel[to];
                for (std::size_t i = 0; i < gap; ++i)
                    x[from - a0 + i] = l + (r - l) * static_cast<double> (i + 1) / static_cast<double> (gap + 1);
            }
            for (std::size_t i = from; i < to; ++i)
                channel[i] = static_cast<float> (x[i - a0]);
        }
        audio = std::move (result);
        return true;
    }

    // =========================================================================================
    // Zumbido
    // =========================================================================================
    namespace
    {
        /** Energía de una frecuencia en x (DFT de un punto, con ventana de Hann). */
        double powerAt (const float* x, std::size_t n, double frequency, double sampleRate)
        {
            // Oscilador por rotación: mucho más rápido que un seno por muestra
            const double w = 2.0 * std::numbers::pi * frequency / sampleRate, h = 2.0 * std::numbers::pi / static_cast<double> (n);
            const double cw = std::cos (w), sw = std::sin (w), ch = std::cos (h), sh = std::sin (h);
            double c = 1.0, s = 0.0, hc = 1.0, hs = 0.0, re = 0.0, im = 0.0;
            for (std::size_t i = 0; i < n; ++i)
            {
                const double v = static_cast<double> (x[i]) * (0.5 - 0.5 * hc);
                re += v * c;
                im -= v * s;
                const double nc = c * cw - s * sw;
                s = s * cw + c * sw;
                c = nc;
                const double nh = hc * ch - hs * sh;
                hs = hs * ch + hc * sh;
                hc = nh;
            }
            const double scale = 2.0 / (0.5 * static_cast<double> (n));
            return (re * re + im * im) * scale * scale;
        }

        /** Mezcla mono a una frecuencia baja (unos 4 kHz) para buscar: con filtro de media, basta para medir. */
        std::vector<float> lowRate (const Channels& audio, std::size_t from, std::size_t to, double sampleRate, double& rate)
        {
            const auto factor = std::max<std::size_t> (1, static_cast<std::size_t> (sampleRate / 4000.0));
            rate = sampleRate / static_cast<double> (factor);
            std::vector<float> out ((to - from) / factor);
            for (const auto& c : audio)
                for (std::size_t i = 0; i < out.size(); ++i)
                {
                    float sum = 0.0f;
                    for (std::size_t k = 0; k < factor; ++k)
                        sum += c[from + i * factor + k];
                    out[i] += sum / static_cast<float> (factor * audio.size());
                }
            return out;
        }

        /** Cuánto sobresale una frecuencia de lo de alrededor (dB) en el trozo donde menos lo hace de cada cuatro. */
        double steadyExcess (const std::vector<float>& x, double rate, double frequency, double seconds)
        {
            const auto window = static_cast<std::size_t> (rate * seconds);
            if (x.size() < window || frequency > rate * 0.4)
                return 0.0;
            const std::size_t count = std::min<std::size_t> (12, 1 + (x.size() - window) / (window / 2));
            std::vector<double> excess;
            for (std::size_t k = 0; k < count; ++k)
            {
                const auto at = count > 1 ? (x.size() - window) * k / (count - 1) : 0;
                const auto* d = x.data() + at;
                const double here = powerAt (d, window, frequency, rate);
                const double around = 0.25 * (powerAt (d, window, frequency - 5.0, rate) + powerAt (d, window, frequency + 5.0, rate)
                                              + powerAt (d, window, frequency - 3.0, rate) + powerAt (d, window, frequency + 3.0, rate));
                // Por debajo de -90 dBFS no hay zumbido que quitar
                excess.push_back (here < 1.0e-9 ? 0.0 : 10.0 * std::log10 (here / std::max (around, 1.0e-14)));
            }
            std::sort (excess.begin(), excess.end());
            return std::max (0.0, excess[excess.size() / 4]);
        }
    }

    Hum Hum::upTo (double f, int highest)
    {
        Hum h;
        h.frequency = f;
        for (int k = 1; k <= std::clamp (highest, 1, maxHarmonics); ++k)
            h.harmonics.push_back (k);
        return h;
    }

    Hum findHum (const Channels& audio, std::size_t from, std::size_t to, double sampleRate)
    {
        clampRange (audio, from, to);
        Hum hum;
        if (audio.empty() || static_cast<double> (to - from) < sampleRate * 2.1)
            return hum;
        // Un minuto repartido basta, pero seguido: del centro
        const auto most = static_cast<std::size_t> (sampleRate * 60.0);
        if (to - from > most)
        {
            from += (to - from - most) / 2;
            to = from + most;
        }
        double rate = 0.0;
        const auto x = lowRate (audio, from, to, sampleRate, rate);

        constexpr double clear = 12.0, weak = 6.0;      // dB por encima de lo de alrededor
        const int tested[] { 1, 2, 3, 4, 5, 6, 8, 10 };
        const auto score = [&] (double f)
        {
            double sum = 0.0;
            for (const int h : tested)
                sum += std::min (40.0, steadyExcess (x, rate, f * h, 2.0));
            return sum;
        };
        double best = 0.0, frequency = 0.0;
        for (const double nominal : { 50.0, 60.0 })
            for (double f = nominal - 0.6; f <= nominal + 0.61; f += 0.1)
                if (const double v = score (f); v > best)
                {
                    best = v;
                    frequency = f;
                }
        if (best <= 0.0)
            return hum;

        // Qué armónicos sobresalen. Con alguno claro ya se sabe que hay zumbido: para los demás basta con menos
        const double window = static_cast<double> (x.size()) >= rate * 6.0 ? 4.0 : 2.0;     // más largo distingue mejor lo fijo de lo que se mueve
        const auto listHarmonics = [&]
        {
            std::vector<int> list;
            bool sure = false;
            for (int h = 1; h <= maxHarmonics && frequency * h < rate * 0.4; ++h)
            {
                const double v = steadyExcess (x, rate, frequency * h, 2.0);
                sure = sure || v >= clear;
                if (v >= weak || (window > 2.0 && steadyExcess (x, rate, frequency * h, window) >= weak))
                    list.push_back (h);
            }
            return sure ? list : std::vector<int> {};
        };
        // Afinar con la energía de los que hay (los altos multiplican el error) y volver a mirar
        const auto longest = std::min (x.size(), static_cast<std::size_t> (rate * 8.0));
        const auto* centre = x.data() + (x.size() - longest) / 2;
        for (int round = 0; round < 2; ++round)
        {
            hum.harmonics = listHarmonics();
            if (hum.harmonics.empty())
                return hum;
            const auto energy = [&] (double f)
            {
                double sum = 0.0;
                for (const int h : hum.harmonics)
                    sum += powerAt (centre, longest, f * h, rate);
                return sum;
            };
            double top = energy (frequency);
            const double around = round == 0 ? 0.12 : 0.03;
            const double start = frequency;
            for (double f = start - around; f <= start + around; f += around / 24.0)
                if (const double v = energy (f); v > top)
                {
                    top = v;
                    frequency = f;
                }
        }
        hum.harmonics = listHarmonics();
        // Un solo tono fijo que no sea la fundamental ni el doble puede ser una nota pedal
        const bool plausible = ! hum.harmonics.empty() && hum.harmonics.front() <= 2;
        if (plausible)
            hum.frequency = frequency;
        else
            hum.harmonics.clear();
        return hum;
    }

    bool removeHum (Channels& audio, std::size_t from, std::size_t to, double sampleRate, const HumSettings& settings, const Progress& progress)
    {
        clampRange (audio, from, to);
        if (! settings.hum.found() || to <= from)
            return false;
        const double floorGain = std::pow (10.0, -std::clamp (settings.reductionDb, 3.0, 80.0) / 20.0);
        const double width = std::clamp (settings.widthHz, 0.2, 10.0);
        const auto total = edit::length (audio);
        // Un corte de 1 Hz tarda en asentarse: se le da contexto a los dos lados y, en los extremos del archivo, la señal reflejada
        const auto settle = static_cast<std::size_t> (sampleRate * std::min (4.0, 3.0 / width));
        const auto a0 = from > settle ? from - settle : 0, a1 = std::min (total, to + settle);
        const auto span = a1 - a0;
        const auto padLeft = std::min (settle - (from - a0), span - 1), padRight = std::min (settle - (a1 - to), span - 1);
        const auto fade = std::min<std::size_t> (static_cast<std::size_t> (0.02 * sampleRate), (to - from) / 2);

        Channels result = audio;
        std::size_t done = 0;
        for (auto& channel : result)
        {
            std::vector<double> x (padLeft + span + padRight);
            for (std::size_t i = 0; i < x.size(); ++i)
            {
                std::size_t at = 0;
                if (i < padLeft)              at = padLeft - i;
                else if (i < padLeft + span)  at = i - padLeft;
                else                          at = span - 2 - std::min (span - 2, i - padLeft - span);
                x[i] = static_cast<double> (channel[a0 + at]);
            }
            for (const int h : settings.hum.harmonics)
            {
                if (progress && ! progress (static_cast<double> (done) / static_cast<double> (result.size() * settings.hum.harmonics.size())))
                    return false;
                ++done;
                const double f = settings.hum.frequency * h;
                if (f <= 0.0 || f >= sampleRate * 0.49)
                    continue;
                // Corte de segundo orden; dos pasadas (ida y vuelta) duplican los dB, así que cada una hace la mitad
                const double g = std::sqrt (floorGain);
                const double w = 2.0 * std::numbers::pi * f / sampleRate;
                const double t = std::tan (std::numbers::pi * width / sampleRate);
                const double b0 = (1.0 + g * t) / (1.0 + t), b1 = -2.0 * std::cos (w) / (1.0 + t), b2 = (1.0 - g * t) / (1.0 + t);
                const double c1 = b1, c2 = (1.0 - t) / (1.0 + t);
                for (int pass = 0; pass < 2; ++pass)
                {
                    double z1 = 0.0, z2 = 0.0;
                    for (auto& v : x)
                    {
                        const double y = b0 * v + z1;
                        z1 = b1 * v - c1 * y + z2;
                        z2 = b2 * v - c2 * y;
                        v = y;
                    }
                    std::reverse (x.begin(), x.end());
                }
            }
            for (std::size_t i = from; i < to; ++i)
            {
                double blend = 1.0;
                if (from > 0 && i - from < fade)      blend = static_cast<double> (i - from) / static_cast<double> (fade);
                if (to < total && to - i <= fade)     blend = std::min (blend, static_cast<double> (to - i) / static_cast<double> (fade));
                const double v = x[padLeft + i - a0];
                channel[i] = static_cast<float> (static_cast<double> (channel[i]) * (1.0 - blend) + v * blend);
            }
        }
        audio = std::move (result);
        return true;
    }
}
