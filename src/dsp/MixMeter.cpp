#include "dsp/MixMeter.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amt::dsp
{
    namespace
    {
        double decibels (double power) { return power > 1.0e-10 ? 10.0 * std::log10 (power) : MixMeter::silence; }
    }

    double MixMeter::octaveCentre (int band) noexcept { return 1000.0 * std::pow (2.0, band - 5); }

    MixMeter::MixMeter (double sampleRate, std::shared_ptr<const Fft> transformer)
        : rate (sampleRate), fft (transformer != nullptr ? std::move (transformer) : std::make_shared<const Fft> (fftSize)),
          window (static_cast<std::size_t> (fftSize)), block (static_cast<std::size_t> (fftSize))
    {
        loudness.prepare (sampleRate);
        loudness.setTruePeakEnabled (false);
        for (int i = 0; i < fftSize; ++i)
            window[static_cast<std::size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * i / fftSize);
    }

    void MixMeter::process (const float* left, const float* right, int n)
    {
        loudness.process (left, right, n);
        for (int i = 0; i < n; ++i)
        {
            const double l = left[i], r = right[i];
            power += l * l + r * r;
            peak = std::max ({ peak, std::abs (l), std::abs (r) });
            const double m = 0.5 * (l + r), s = 0.5 * (l - r);
            midPower += m * m;
            sidePower += s * s;
            block[static_cast<std::size_t> (filled)] = { l, r };
            if (++filled == fftSize)
            {
                transform();
                // Bloques solapados a la mitad: con la ventana, todo pesa igual
                std::copy (tail.begin(), tail.end(), block.begin());
                filled = fftSize / 2;
            }
        }
        samples += n;
    }

    void MixMeter::transform()
    {
        tail.assign (block.begin() + fftSize / 2, block.end());
        for (std::size_t i = 0; i < window.size(); ++i)
            block[i] *= window[i];
        fft->forward (block);
        // Dos señales reales en una transformada: se separan por simetría
        const double scale = 1.0 / (static_cast<double> (fftSize) * fftSize * 0.375);     // la ventana de Hann deja 3/8 de la potencia
        const double perBin = rate / fftSize;
        int band = 0;
        for (int k = 1; k < fftSize / 2; ++k)
        {
            const double hz = k * perBin;
            if (hz < octaveCentre (0) / std::numbers::sqrt2)
                continue;
            while (band < octaves && hz >= octaveCentre (band) * std::numbers::sqrt2)
                ++band;
            if (band >= octaves)
                break;
            const auto a = block[static_cast<std::size_t> (k)], b = std::conj (block[static_cast<std::size_t> (fftSize - k)]);
            const auto l = 0.5 * (a + b), r = std::complex<double> (0.0, -0.5) * (a - b);
            mid[static_cast<std::size_t> (band)] += std::norm (0.5 * (l + r)) * 2.0 * scale;
            side[static_cast<std::size_t> (band)] += std::norm (0.5 * (l - r)) * 2.0 * scale;
        }
        frames += 1.0;
    }

    MixMeter::Result MixMeter::finish()
    {
        if (filled > (frames > 0.0 ? fftSize / 2 : 0))
        {
            std::fill (block.begin() + filled, block.end(), std::complex<double> {});
            transform();
        }
        Result r;
        r.lufs = loudness.integratedLufs();
        r.peakDb = decibels (peak * peak);
        if (samples > 0.0 && power > 0.0)
            r.crestDb = r.peakDb - decibels (power / (2.0 * samples));
        r.width = midPower + sidePower > 0.0 ? sidePower / (midPower + sidePower) : 0.0;
        // Media en el tiempo que ha sonado: con 'samples' un trozo final a medias no cuenta como entero
        const double count = std::max (1.0, samples / (fftSize / 2.0));
        for (std::size_t i = 0; i < static_cast<std::size_t> (octaves); ++i)
        {
            const double total = mid[i] + side[i];
            r.octaveDb[i] = decibels (total / count);
            r.octaveWidth[i] = total > 0.0 ? side[i] / total : 0.0;
        }
        filled = 0;
        return r;
    }
}
