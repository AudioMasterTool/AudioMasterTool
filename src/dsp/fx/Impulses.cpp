#include "dsp/fx/Impulses.h"

#include "dsp/Resampler.h"
#include "dsp/fx/Filters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace amt::dsp::fx
{
    namespace
    {
        /** Ruido gaussiano que sale igual en cualquier compilador (std::normal_distribution no lo garantiza). */
        class Noise
        {
        public:
            explicit Noise (std::uint32_t seed) : state (seed * 2654435761u + 1u) {}
            double uniform() noexcept
            {
                state ^= state << 13;
                state ^= state >> 17;
                state ^= state << 5;
                return static_cast<double> (state) / 4294967296.0;
            }
            double gaussian() noexcept
            {
                const double a = std::sqrt (-2.0 * std::log (std::max (1.0e-12, uniform())));
                return a * std::cos (2.0 * std::numbers::pi * uniform());
            }
        private:
            std::uint32_t state;
        };

        constexpr std::array<double, 8> bands { 90.0, 180.0, 360.0, 720.0, 1440.0, 2880.0, 5760.0, 11520.0 };

        struct Space
        {
            const char* name;
            std::array<double, 8> decay;        // segundos en bajar 60 dB, por octava
            std::array<double, 8> level;        // dB, por octava
            double build;                       // segundos en llegar a su densidad
            double reflections;                 // nivel de las primeras reflexiones frente a la cola
            double span;                        // hasta cuándo llegan (segundos)
            std::uint32_t seed;
        };

        const std::vector<Space>& spaces()
        {
            static const std::vector<Space> list {
                { "Habitación",        { 0.45, 0.42, 0.40, 0.38, 0.36, 0.32, 0.27, 0.20 }, { -3, -1, 0, 0, 0, -1, -3, -7 }, 0.004, 1.4, 0.028, 11 },
                { "Sala de grabación", { 0.95, 0.90, 0.85, 0.80, 0.75, 0.66, 0.52, 0.36 }, { -3, -1, 0, 0, 0, -1, -3, -7 }, 0.010, 1.1, 0.055, 23 },
                { "Sala de conciertos",{ 2.60, 2.50, 2.30, 2.15, 1.95, 1.65, 1.20, 0.75 }, { -2, -1, 0, 0, -1, -2, -5, -10 }, 0.030, 0.8, 0.110, 37 },
                { "Catedral",          { 7.00, 6.80, 6.20, 5.60, 4.80, 3.60, 2.10, 1.10 }, { -2, 0, 0, 0, -1, -4, -8, -14 }, 0.090, 0.4, 0.200, 41 },
                { "Placa",             { 1.80, 2.00, 2.20, 2.30, 2.20, 2.00, 1.60, 1.20 }, { -9, -5, -2, 0, 0, 0, -1, -3 }, 0.001, 0.0, 0.0, 53 },
            };
            return list;
        }

        Impulse makeRoom (const Space& s, double sampleRate)
        {
            Impulse out;
            out.sampleRate = sampleRate;
            const double longest = *std::max_element (s.decay.begin(), s.decay.end());
            const auto n = static_cast<std::size_t> (std::min (maxImpulseSeconds, longest * 1.15) * sampleRate);
            for (std::uint32_t c = 0; c < 2; ++c)
            {
                std::vector<double> h (n, 0.0);
                for (std::size_t b = 0; b < bands.size(); ++b)
                {
                    if (bands[b] > sampleRate * 0.42)
                        continue;
                    Noise noise (s.seed + 100u * c + 7u * static_cast<std::uint32_t> (b));
                    Biquad first, second;
                    first.set (Biquad::Kind::bandPass, sampleRate, bands[b], 1.0);
                    second.set (Biquad::Kind::bandPass, sampleRate, bands[b], 1.0);
                    // El ruido filtrado pierde energía según lo estrecha que sea la octava: se compensa
                    const double gain = std::pow (10.0, s.level[b] / 20.0) * std::sqrt (sampleRate / bands[b]);
                    const double fall = std::pow (10.0, -3.0 / (s.decay[b] * sampleRate));
                    double envelope = gain;
                    for (std::size_t i = 0; i < n; ++i)
                    {
                        const double t = static_cast<double> (i) / sampleRate;
                        const double grow = 1.0 - std::exp (-3.0 * (t + 0.0003) / s.build);
                        h[i] += envelope * grow * static_cast<double> (second.process (first.process (static_cast<float> (noise.gaussian()))));
                        envelope *= fall;
                    }
                }
                if (s.reflections > 0.0)
                {
                    double energy = 0.0;
                    for (std::size_t i = 0; i < std::min (n, static_cast<std::size_t> (s.span * sampleRate)); ++i)
                        energy += h[i] * h[i];
                    Noise place (s.seed + 900u + 13u * c);
                    constexpr int count = 14;
                    const double each = s.reflections * std::sqrt (energy / count);
                    for (int k = 0; k < count; ++k)
                    {
                        const double t = s.span * std::pow ((k + 0.35 + 0.6 * place.uniform()) / count, 1.4);
                        const auto at = static_cast<std::size_t> (t * sampleRate);
                        const double g = each * std::pow (10.0, -0.5 * t / s.span) * (place.uniform() < 0.5 ? -1.0 : 1.0);
                        // Cada pared se come algo de agudos: un golpe corto en vez de una sola muestra
                        for (std::size_t j = 0; j < 12 && at + j < n; ++j)
                            h[at + j] += g * 0.6 * std::pow (0.55, static_cast<double> (j)) * (sampleRate > 60000.0 ? 0.7 : 1.0);
                    }
                }
                out.channels.emplace_back (h.begin(), h.end());
            }
            return out;
        }

        Impulse makeSpring (double sampleRate)
        {
            Impulse out;
            out.sampleRate = sampleRate;
            const auto n = static_cast<std::size_t> (2.6 * sampleRate);
            for (int c = 0; c < 2; ++c)
            {
                std::vector<double> h (n, 0.0);
                // Dos muelles por lado, de distinto largo. Cada vuelta dispersa un poco más: los graves llegan antes
                for (const double seconds : { c == 0 ? 0.0337 : 0.0353, c == 0 ? 0.0411 : 0.0398 })
                {
                    const auto delay = static_cast<std::size_t> (seconds * sampleRate);
                    std::vector<double> wave (static_cast<std::size_t> (0.30 * sampleRate), 0.0);
                    wave[0] = 1.0;
                    const int stages = static_cast<int> (90.0 * sampleRate / 48000.0);
                    double gain = 1.0;
                    for (std::size_t echo = 1; echo * delay < n; ++echo)
                    {
                        if (echo <= 14)
                            for (int s = 0; s < (echo == 1 ? stages : 2 * stages / 3); ++s)
                            {
                                double x1 = 0.0, y1 = 0.0;
                                constexpr double a = 0.62;
                                for (auto& v : wave)
                                {
                                    const double y = a * v + x1 - a * y1;
                                    x1 = v;
                                    y1 = y;
                                    v = y;
                                }
                            }
                        for (std::size_t i = 0; i < wave.size() && echo * delay + i < n; ++i)
                            h[echo * delay + i] += gain * wave[i];
                        gain *= -0.80;
                    }
                }
                Biquad low, low2, high;
                low.set (Biquad::Kind::lowPass, sampleRate, 4300.0, 0.7);
                low2.set (Biquad::Kind::lowPass, sampleRate, 5200.0, 0.7);
                high.set (Biquad::Kind::highPass, sampleRate, 130.0, 0.7);
                std::vector<float> channel (n);
                for (std::size_t i = 0; i < n; ++i)
                    channel[i] = low2.process (low.process (high.process (static_cast<float> (h[i]))));
                out.channels.push_back (std::move (channel));
            }
            return out;
        }

        struct Cabinet
        {
            const char* name;
            double resonance, resonanceDb, resonanceQ;      // golpe de graves de la caja
            double lowCut;
            double scoop, scoopDb;                          // hueco de medios graves
            double presence, presenceDb;
            double top;                                     // desde dónde cae el altavoz
            double reflection;                              // nivel de los ecos de la caja y del cono
            std::array<double, 5> delays;                   // en milisegundos
        };

        const std::vector<Cabinet>& cabinets()
        {
            static const std::vector<Cabinet> list {
                { "1×12 abierta",  115.0, 3.0, 1.2, 85.0, 420.0, -2.0, 3000.0, 5.0, 5000.0, 0.16, { 0.19, 0.43, 0.88, 1.52, 2.61 } },
                { "2×12 abierta",  105.0, 3.5, 1.1, 78.0, 450.0, -2.5, 2700.0, 4.5, 4800.0, 0.20, { 0.16, 0.37, 0.71, 1.33, 2.94 } },
                { "4×12 cerrada",  108.0, 6.0, 1.4, 70.0, 480.0, -4.0, 2400.0, 6.0, 4500.0, 0.24, { 0.14, 0.31, 0.62, 1.17, 2.28 } },
                { "Bajo 8×10",      72.0, 4.0, 1.0, 42.0, 520.0, -3.0, 1900.0, 3.5, 4200.0, 0.18, { 0.21, 0.52, 1.07, 1.96, 3.35 } },
                { "Radio pequeña", 420.0, 6.0, 1.6, 320.0, 900.0, -2.0, 2200.0, 7.0, 3600.0, 0.30, { 0.09, 0.22, 0.41, 0.77, 1.29 } },
            };
            return list;
        }
    }

    /**
        Energía de h oída con un sonido de espectro parecido al de la música (ruido rosa): con ruido blanco mandarían los
        agudos, y una sala oscura quedaría mucho más fuerte de la cuenta. Filtro de Paul Kellet.
    */
    static double musicalEnergy (const std::vector<float>& h, std::size_t length)
    {
        double b0 = 0.0, b1 = 0.0, b2 = 0.0, sum = 0.0;
        for (std::size_t i = 0; i < length; ++i)
        {
            const double x = i < h.size() ? static_cast<double> (h[i]) : 0.0;
            b0 = 0.99765 * b0 + x * 0.0990460;
            b1 = 0.96300 * b1 + x * 0.2965164;
            b2 = 0.57000 * b2 + x * 1.0526913;
            const double y = b0 + b1 + b2 + x * 0.1848;
            sum += y * y;
        }
        return sum;
    }

    std::vector<const char*> spaceNames()
    {
        std::vector<const char*> names;
        for (const auto& s : spaces())
            names.push_back (s.name);
        names.push_back ("Muelle");
        return names;
    }

    Impulse makeSpace (int index, double sampleRate)
    {
        const auto& list = spaces();
        if (index < 0 || index > static_cast<int> (list.size()) || sampleRate <= 0.0)
            return {};
        return index == static_cast<int> (list.size()) ? makeSpring (sampleRate) : makeRoom (list[static_cast<std::size_t> (index)], sampleRate);
    }

    std::vector<const char*> cabinetNames()
    {
        std::vector<const char*> names;
        for (const auto& c : cabinets())
            names.push_back (c.name);
        return names;
    }

    Impulse makeCabinet (int index, double sampleRate)
    {
        if (index < 0 || index >= static_cast<int> (cabinets().size()) || sampleRate <= 0.0)
            return {};
        const auto& c = cabinets()[static_cast<std::size_t> (index)];
        std::vector<float> h (static_cast<std::size_t> (0.09 * sampleRate), 0.0f);
        h[0] = 1.0f;
        double sign = -1.0, level = c.reflection;
        for (const double ms : c.delays)
        {
            // Entre dos muestras: así suena igual a cualquier frecuencia de muestreo
            const double at = ms * 0.001 * sampleRate;
            const auto i = static_cast<std::size_t> (at);
            const double f = at - static_cast<double> (i);
            h[i] += static_cast<float> (sign * level * (1.0 - f));
            h[i + 1] += static_cast<float> (sign * level * f);
            sign = -sign;
            level *= 0.72;
        }
        std::array<Biquad, 8> f;
        f[0].set (Biquad::Kind::highPass, sampleRate, c.lowCut, 0.75);
        f[1].set (Biquad::Kind::peak, sampleRate, c.resonance, c.resonanceQ, c.resonanceDb);
        f[2].set (Biquad::Kind::peak, sampleRate, c.scoop, 0.8, c.scoopDb);
        f[3].set (Biquad::Kind::peak, sampleRate, c.presence, 1.1, c.presenceDb);
        f[4].set (Biquad::Kind::peak, sampleRate, c.presence * 1.45, 3.0, -3.0);      // el altavoz se parte: no es liso
        f[5].set (Biquad::Kind::lowPass, sampleRate, c.top, 1.1);
        f[6].set (Biquad::Kind::lowPass, sampleRate, c.top * 1.12, 0.75);
        f[7].set (Biquad::Kind::lowPass, sampleRate, c.top * 1.6, 0.6);
        for (auto& v : h)
            for (auto& b : f)
                v = b.process (v);
        Impulse out;
        out.sampleRate = sampleRate;
        out.channels.push_back (std::move (h));
        return out;
    }

    Impulse shapeImpulse (const Impulse& source, double sampleRate, const ImpulseShape& shape)
    {
        Impulse out;
        if (! source.isValid() || sampleRate <= 0.0)
            return out;
        out.sampleRate = sampleRate;
        float peak = 0.0f;
        std::size_t total = 0;
        for (const auto& c : source.channels)
        {
            total = std::max (total, c.size());
            for (const float v : c)
                if (std::isfinite (v))
                    peak = std::max (peak, std::abs (v));
        }
        if (peak <= 1.0e-9f)
            return out;
        std::size_t start = total;
        for (const auto& c : source.channels)
            for (std::size_t i = 0; i < std::min (start, c.size()); ++i)
                if (std::abs (c[i]) > peak * 0.001f)
                {
                    start = i;
                    break;
                }

        const double size = std::clamp (shape.size, 0.25, 4.0);
        const double limit = std::clamp (shape.maxSeconds, 0.01, maxImpulseSeconds);
        const auto wanted = std::min (total - start, static_cast<std::size_t> (std::ceil (limit / size * source.sampleRate)));
        const Resampler resampler (source.sampleRate / size, sampleRate);       // más grande = la misma respuesta, más despacio
        double energy = 0.0;
        for (std::size_t c = 0; c < std::min<std::size_t> (2, source.channels.size()); ++c)
        {
            std::vector<float> in (wanted, 0.0f);
            const auto& from = source.channels[c];
            for (std::size_t i = 0; i < wanted && start + i < from.size(); ++i)
                in[i] = std::isfinite (from[start + i]) ? from[start + i] : 0.0f;
            auto h = resampler.process (in.data(), static_cast<std::int64_t> (in.size()));
            if (h.empty())
                return {};
            const auto keep = std::max<std::size_t> (16, static_cast<std::size_t> (static_cast<double> (h.size()) * std::clamp (shape.length, 0.02, 1.0)));
            if (keep < h.size())
                h.resize (keep);
            // El final se apaga: cortado en seco sonaría como un golpe
            const auto fade = std::min (h.size() / 2, std::max<std::size_t> (8, static_cast<std::size_t> (static_cast<double> (h.size()) * (shape.length < 0.999 ? 0.5 : 0.05))));
            for (std::size_t i = 0; i < fade; ++i)
                h[h.size() - 1 - i] *= static_cast<float> (0.5 - 0.5 * std::cos (std::numbers::pi * (static_cast<double> (i) + 0.5) / static_cast<double> (fade)));
            energy = std::max (energy, musicalEnergy (h, h.size() + 8192));
            out.channels.push_back (std::move (h));
        }
        if (energy <= 1.0e-18)
            return {};
        const auto gain = static_cast<float> (std::sqrt (musicalEnergy ({ 1.0f }, 8192) / energy));
        for (auto& c : out.channels)
            for (auto& v : c)
                v *= gain;
        return out;
    }
}
