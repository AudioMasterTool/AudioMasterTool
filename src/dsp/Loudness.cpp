#include "dsp/Loudness.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amt::dsp
{
    namespace
    {
        double toLufs (double meanPower) noexcept
        {
            return meanPower > 1.0e-12 ? -0.691 + 10.0 * std::log10 (meanPower) : LoudnessMeter::silence;
        }

        /**
            Interpolador x8 para el pico real: sinc con ventana de Kaiser, 16 tomas por fase.
            La recomendación BS.1770-4 (anexo 2) usa x4 con 48 coeficientes, pero advierte que puede
            quedarse corta hasta 0,7 dB; con x8 y un filtro más largo el error baja a centésimas y la
            medida coincide con la de los medidores de las plataformas.
        */
        struct Interpolator
        {
            static constexpr int factor = 8, tapsPerPhase = 16;
            std::array<std::array<float, tapsPerPhase>, factor> phases {};

            Interpolator()
            {
                constexpr int taps = factor * tapsPerPhase;
                auto bessel0 = [] (double x)
                {
                    double sum = 1.0, term = 1.0;
                    for (int k = 1; k < 40; ++k)
                    {
                        term *= (x / (2.0 * k)) * (x / (2.0 * k));
                        sum += term;
                    }
                    return sum;
                };
                const double beta = 8.0;
                for (int i = 0; i < taps; ++i)
                {
                    const double t = (i - (taps - 1) / 2.0) / factor;   // en muestras de la señal original
                    const double sinc = std::abs (t) < 1.0e-12 ? 1.0 : std::sin (std::numbers::pi * t) / (std::numbers::pi * t);
                    const double r = 2.0 * i / (taps - 1) - 1.0;
                    const double window = bessel0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel0 (beta);
                    phases[static_cast<size_t> (i % factor)][static_cast<size_t> (i / factor)] = static_cast<float> (sinc * window);
                }
            }
        };

        const Interpolator& interpolator()
        {
            static const Interpolator instance;
            return instance;
        }
    }

    void LoudnessMeter::prepare (double sr)
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        (void) interpolator();   // tablas creadas fuera del hilo de audio

        // Ponderación K (BS.1770): estantería de agudos (+4 dB) y paso alto (~38 Hz), con los
        // coeficientes calculados para cualquier frecuencia de muestreo (como en pyloudnorm)
        for (auto& c : channels)
        {
            {
                const double f0 = 1681.974450955533, gainDb = 3.999843853973347, q = 0.7071752369554196;
                const double k = std::tan (std::numbers::pi * f0 / sampleRate);
                const double vh = std::pow (10.0, gainDb / 20.0);
                const double vb = std::pow (vh, 0.4996667741545416);
                const double a0 = 1.0 + k / q + k * k;
                c.shelf.b0 = static_cast<float> ((vh + vb * k / q + k * k) / a0);
                c.shelf.b1 = static_cast<float> (2.0 * (k * k - vh) / a0);
                c.shelf.b2 = static_cast<float> ((vh - vb * k / q + k * k) / a0);
                c.shelf.a1 = static_cast<float> (2.0 * (k * k - 1.0) / a0);
                c.shelf.a2 = static_cast<float> ((1.0 - k / q + k * k) / a0);
            }
            {
                const double f0 = 38.13547087602444, q = 0.5003270373238773;
                const double k = std::tan (std::numbers::pi * f0 / sampleRate);
                const double a0 = 1.0 + k / q + k * k;
                c.highPass.b0 = static_cast<float> (1.0 / a0);
                c.highPass.b1 = static_cast<float> (-2.0 / a0);
                c.highPass.b2 = static_cast<float> (1.0 / a0);
                c.highPass.a1 = static_cast<float> (2.0 * (k * k - 1.0) / a0);
                c.highPass.a2 = static_cast<float> ((1.0 - k / q + k * k) / a0);
            }
        }
        subBlockLength = std::max (1, static_cast<int> (std::lround (sampleRate * 0.1)));
        reset();
    }

    void LoudnessMeter::reset() noexcept
    {
        for (auto& c : channels)
        {
            c.shelf.reset();
            c.highPass.reset();
            c.history.fill (0.0f);
            c.historyPos = 0;
        }
        subBlockFill = 0;
        subBlockPower = 0.0;
        subBlocks.fill (0.0);
        subBlockCount = subBlockHead = 0;
        binPower.fill (0.0);
        binCount.fill (0);
        peak = truePeak = 0.0;
    }

    float LoudnessMeter::truePeakOf (Channel& c, float x) noexcept
    {
        c.history[static_cast<size_t> (c.historyPos)] = x;
        c.historyPos = (c.historyPos + 1) % static_cast<int> (c.history.size());
        float best = std::abs (x);
        const auto& table = interpolator().phases;
        for (const auto& phase : table)
        {
            float y = 0.0f;
            for (size_t k = 0; k < phase.size(); ++k)
            {
                // history más reciente primero
                const auto idx = static_cast<size_t> ((c.historyPos - 1 - static_cast<int> (k) + 32) % 16);
                y += phase[k] * c.history[idx];
            }
            best = std::max (best, std::abs (y));
        }
        return best;
    }

    void LoudnessMeter::process (const float* left, const float* right, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float l = left[i];
            const float r = right != nullptr ? right[i] : l;
            peak = std::max (peak, static_cast<double> (std::max (std::abs (l), std::abs (r))));
            if (measureTruePeak)
                truePeak = std::max (truePeak, static_cast<double> (std::max (truePeakOf (channels[0], l), truePeakOf (channels[1], r))));

            const double kl = channels[0].highPass.process (channels[0].shelf.process (l));
            const double kr = channels[1].highPass.process (channels[1].shelf.process (r));
            subBlockPower += kl * kl + kr * kr;
            if (++subBlockFill >= subBlockLength)
                finishSubBlock();
        }
    }

    void LoudnessMeter::finishSubBlock() noexcept
    {
        subBlocks[static_cast<size_t> (subBlockHead)] = subBlockPower / subBlockFill;
        subBlockHead = (subBlockHead + 1) % static_cast<int> (subBlocks.size());
        subBlockCount = std::min (subBlockCount + 1, static_cast<int> (subBlocks.size()));
        subBlockFill = 0;
        subBlockPower = 0.0;

        // Bloque de 400 ms (solape del 75 %): a la integrada si pasa la puerta absoluta
        if (subBlockCount >= 4)
        {
            const double power = momentaryLufs() > silence ? std::pow (10.0, (momentaryLufs() + 0.691) / 10.0) : 0.0;
            const double lufs = toLufs (power);
            if (lufs > -70.0)
            {
                const int bin = std::clamp (static_cast<int> ((lufs + 70.0) * 10.0), 0, histogramBins - 1);
                binPower[static_cast<size_t> (bin)] += power;
                ++binCount[static_cast<size_t> (bin)];
            }
        }
    }

    double LoudnessMeter::momentaryLufs() const noexcept
    {
        if (subBlockCount < 4)
            return silence;
        double sum = 0.0;
        for (int k = 1; k <= 4; ++k)
            sum += subBlocks[static_cast<size_t> ((subBlockHead - k + 60) % 30)];
        return toLufs (sum / 4.0);
    }

    double LoudnessMeter::shortTermLufs() const noexcept
    {
        if (subBlockCount < 30)
            return silence;
        double sum = 0.0;
        for (double p : subBlocks)
            sum += p;
        return toLufs (sum / 30.0);
    }

    double LoudnessMeter::integratedLufs() const noexcept
    {
        double sum = 0.0;
        std::uint64_t count = 0;
        for (int b = 0; b < histogramBins; ++b)
        {
            sum += binPower[static_cast<size_t> (b)];
            count += binCount[static_cast<size_t> (b)];
        }
        if (count == 0)
            return silence;
        const double relativeGate = toLufs (sum / static_cast<double> (count)) - 10.0;

        double gatedSum = 0.0;
        std::uint64_t gatedCount = 0;
        for (int b = 0; b < histogramBins; ++b)
        {
            // Bloques por encima de la puerta (el borde del cajón de 0,1 LU decide)
            const double binLufs = -70.0 + (b + 0.5) * 0.1;
            if (binLufs > relativeGate)
            {
                gatedSum += binPower[static_cast<size_t> (b)];
                gatedCount += binCount[static_cast<size_t> (b)];
            }
        }
        return gatedCount > 0 ? toLufs (gatedSum / static_cast<double> (gatedCount)) : silence;
    }

    double LoudnessMeter::truePeakDb() const noexcept
    {
        return truePeak > 1.0e-9 ? 20.0 * std::log10 (truePeak) : silence;
    }

    double LoudnessMeter::samplePeakDb() const noexcept
    {
        return peak > 1.0e-9 ? 20.0 * std::log10 (peak) : silence;
    }

    double loudnessRange (std::vector<double> values)
    {
        std::erase_if (values, [] (double v) { return ! (v > -70.0); });
        if (values.size() < 2)
            return 0.0;
        double power = 0.0;
        for (double v : values)
            power += std::pow (10.0, v / 10.0);
        const double relativeGate = 10.0 * std::log10 (power / static_cast<double> (values.size())) - 20.0;
        std::erase_if (values, [relativeGate] (double v) { return v < relativeGate; });
        if (values.size() < 2)
            return 0.0;
        std::sort (values.begin(), values.end());
        auto percentile = [&values] (double p)
        {
            const double position = p * static_cast<double> (values.size() - 1);
            const auto below = static_cast<size_t> (std::floor (position));
            const auto above = std::min (values.size() - 1, below + 1);
            const double frac = position - static_cast<double> (below);
            return values[below] * (1.0 - frac) + values[above] * frac;
        };
        return percentile (0.95) - percentile (0.10);
    }

    std::optional<LoudnessSummary> measureLoudness (const float* const* channels, int numChannels, std::size_t length,
                                                    double sampleRate, const std::function<bool (double)>& progress)
    {
        LoudnessSummary r;
        if (channels == nullptr || numChannels < 1 || channels[0] == nullptr || sampleRate <= 0.0)
            return r;
        LoudnessMeter meter;
        meter.prepare (sampleRate);
        const int block = std::max (1, static_cast<int> (std::lround (sampleRate * 0.1)));
        std::vector<float> silent (static_cast<size_t> (block), 0.0f);
        std::vector<double> shortTerm;
        const float* left = channels[0];
        const float* right = numChannels > 1 && channels[1] != nullptr ? channels[1] : nullptr;
        for (std::size_t pos = 0; pos < length; pos += static_cast<std::size_t> (block))
        {
            const int n = static_cast<int> (std::min<std::size_t> (static_cast<std::size_t> (block), length - pos));
            meter.process (left + pos, right != nullptr ? right + pos : silent.data(), n);
            const double st = meter.shortTermLufs();
            if (st > LoudnessMeter::silence)
            {
                shortTerm.push_back (st);
                r.maxShortTermLufs = std::max (r.maxShortTermLufs, st);
            }
            r.maxMomentaryLufs = std::max (r.maxMomentaryLufs, meter.momentaryLufs());
            if (progress && (pos / static_cast<std::size_t> (block)) % 50 == 0
                && ! progress (static_cast<double> (pos) / static_cast<double> (length)))
                return std::nullopt;
        }
        r.integratedLufs = meter.integratedLufs();
        r.truePeakDb = meter.truePeakDb();
        r.samplePeakDb = meter.samplePeakDb();
        r.rangeLu = loudnessRange (std::move (shortTerm));
        return r;
    }
}
