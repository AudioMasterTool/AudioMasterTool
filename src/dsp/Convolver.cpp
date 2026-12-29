#include "dsp/Convolver.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amt::dsp
{
    // =========================================================================================
    RealFft::RealFft (int n) : size (n), half (n / 2)
    {
        int bits = 0;
        while ((1 << bits) < half)
            ++bits;
        bitReverse.resize (static_cast<std::size_t> (half));
        for (int i = 0; i < half; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                r |= ((i >> b) & 1) << (bits - 1 - b);
            bitReverse[static_cast<std::size_t> (i)] = r;
        }
        for (int len = 2; len <= half; len *= 2)
            for (int k = 0; k < len / 2; ++k)
            {
                const double a = -2.0 * std::numbers::pi * k / len;
                twiddleRe.push_back (static_cast<float> (std::cos (a)));
                twiddleIm.push_back (static_cast<float> (std::sin (a)));
            }
        for (int k = 0; k <= half; ++k)
        {
            const double a = -2.0 * std::numbers::pi * k / size;
            splitRe.push_back (static_cast<float> (std::cos (a)));
            splitIm.push_back (static_cast<float> (std::sin (a)));
        }
    }

    void RealFft::transform (float* re, float* im) const noexcept
    {
        for (int i = 0; i < half; ++i)
            if (const int j = bitReverse[static_cast<std::size_t> (i)]; j > i)
            {
                std::swap (re[i], re[j]);
                std::swap (im[i], im[j]);
            }
        const float* wr = twiddleRe.data();
        const float* wi = twiddleIm.data();
        for (int len = 2; len <= half; len *= 2)
        {
            const int m = len / 2;
            for (int start = 0; start < half; start += len)
            {
                float* ar = re + start;
                float* ai = im + start;
                float* br = ar + m;
                float* bi = ai + m;
                for (int k = 0; k < m; ++k)
                {
                    const float tr = br[k] * wr[k] - bi[k] * wi[k];
                    const float ti = br[k] * wi[k] + bi[k] * wr[k];
                    br[k] = ar[k] - tr;
                    bi[k] = ai[k] - ti;
                    ar[k] += tr;
                    ai[k] += ti;
                }
            }
            wr += m;
            wi += m;
        }
    }

    void RealFft::forward (const float* in, float* re, float* im, float* work) const noexcept
    {
        float* zr = work;
        float* zi = work + half;
        for (int i = 0; i < half; ++i)
        {
            zr[i] = in[2 * i];
            zi[i] = in[2 * i + 1];
        }
        transform (zr, zi);
        re[0] = zr[0] + zi[0];
        im[0] = 0.0f;
        re[half] = zr[0] - zi[0];
        im[half] = 0.0f;
        for (int k = 1; k < half; ++k)
        {
            const int j = half - k;
            const float er = 0.5f * (zr[k] + zr[j]), ei = 0.5f * (zi[k] - zi[j]);
            const float odr = 0.5f * (zi[k] + zi[j]), odi = 0.5f * (zr[j] - zr[k]);
            const float c = splitRe[static_cast<std::size_t> (k)], s = splitIm[static_cast<std::size_t> (k)];
            re[k] = er + odr * c - odi * s;
            im[k] = ei + odr * s + odi * c;
        }
    }

    void RealFft::inverse (const float* re, const float* im, float* out, float* work) const noexcept
    {
        float* zr = work;
        float* zi = work + half;
        for (int k = 0; k < half; ++k)
        {
            const int j = half - k;
            const float er = 0.5f * (re[k] + re[j]), ei = 0.5f * (im[k] - im[j]);
            const float dr = 0.5f * (re[k] - re[j]), di = 0.5f * (im[k] + im[j]);
            const float c = splitRe[static_cast<std::size_t> (k)], s = -splitIm[static_cast<std::size_t> (k)];
            const float odr = dr * c - di * s, odi = dr * s + di * c;
            zr[k] = er - odi;
            zi[k] = -(ei + odr);            // conjugada: la inversa se hace con la directa
        }
        transform (zr, zi);
        const float scale = 1.0f / static_cast<float> (half);
        for (int i = 0; i < half; ++i)
        {
            out[2 * i] = zr[i] * scale;
            out[2 * i + 1] = -zi[i] * scale;
        }
    }

    namespace
    {
        const RealFft& smallTransform() { static const RealFft fft (2 * ConvolutionKernel::block); return fft; }
        const RealFft& bigTransform()   { static const RealFft fft (2 * ConvolutionKernel::bigBlock); return fft; }

        /** acc += x · h, bin a bin. */
        void multiplyAdd (const float* xr, const float* xi, const float* hr, const float* hi, float* ar, float* ai, int bins) noexcept
        {
            for (int k = 0; k < bins; ++k)
            {
                ar[k] += xr[k] * hr[k] - xi[k] * hi[k];
                ai[k] += xr[k] * hi[k] + xi[k] * hr[k];
            }
        }

        void spectra (const std::vector<float>& h, std::size_t from, int parts, const RealFft& fft, std::vector<float>& re, std::vector<float>& im)
        {
            const auto bins = static_cast<std::size_t> (fft.numBins()), n = static_cast<std::size_t> (fft.getSize()), step = n / 2;
            re.assign (bins * static_cast<std::size_t> (parts), 0.0f);
            im.assign (bins * static_cast<std::size_t> (parts), 0.0f);
            std::vector<float> time (n), work (n);
            for (std::size_t p = 0; p < static_cast<std::size_t> (parts); ++p)
            {
                std::fill (time.begin(), time.end(), 0.0f);
                const auto a = std::min (h.size(), from + p * step), b = std::min (h.size(), a + step);
                std::copy (h.begin() + static_cast<std::ptrdiff_t> (a), h.begin() + static_cast<std::ptrdiff_t> (b), time.begin());
                fft.forward (time.data(), re.data() + p * bins, im.data() + p * bins, work.data());
            }
        }
    }

    // =========================================================================================
    ConvolutionKernel::ConvolutionKernel (const std::vector<float>& h) : impulseLength (h.size())
    {
        for (std::size_t i = 0; i < std::min<std::size_t> (h.size(), block); ++i)
            head[block - 1 - i] = h[i];
        const int length = static_cast<int> (h.size());
        if (length > block)
            smallParts = std::min (2 * ratio - 1, (length - block + block - 1) / block);
        if (length > 2 * bigBlock)
            bigParts = (length - 2 * bigBlock + bigBlock - 1) / bigBlock;
        spectra (h, static_cast<std::size_t> (block), smallParts, smallTransform(), smallRe, smallIm);
        spectra (h, static_cast<std::size_t> (2 * bigBlock), bigParts, bigTransform(), bigRe, bigIm);
    }

    // =========================================================================================
    Convolver::Convolver (std::shared_ptr<const ConvolutionKernel> k)
        : kernel (std::move (k)), smallFft (smallTransform()), bigFft (bigTransform())
    {
        const auto small = static_cast<std::size_t> (kernel->smallParts * smallFft.numBins());
        lineRe.assign (small, 0.0f);
        lineIm.assign (small, 0.0f);
        const bool big = kernel->bigParts > 0;
        const auto bins = static_cast<std::size_t> (big ? bigFft.numBins() : smallFft.numBins());
        const auto length = static_cast<std::size_t> (big ? bigFft.getSize() : smallFft.getSize());
        if (big)
        {
            const auto large = static_cast<std::size_t> (kernel->bigParts) * bins;
            bigLineRe.assign (large, 0.0f);
            bigLineIm.assign (large, 0.0f);
            bigHistory.assign (length, 0.0f);
            bigNow.assign (length / 2, 0.0f);
            bigNext.assign (length / 2, 0.0f);
            sumRe.assign (bins, 0.0f);
            sumIm.assign (bins, 0.0f);
        }
        work.assign (length, 0.0f);
        time.assign (length, 0.0f);
        accRe.assign (static_cast<std::size_t> (smallFft.numBins()), 0.0f);
        accIm.assign (static_cast<std::size_t> (smallFft.numBins()), 0.0f);
    }

    void Convolver::reset() noexcept
    {
        history.fill (0.0f);
        ready.fill (0.0f);
        // Las líneas de espectros no se borran: con los contadores a cero no se leen hasta que se vuelvan a escribir
        pos = lineAt = lineFilled = bigAt = bigFilled = sub = 0;
        bigPending = false;
        std::fill (bigHistory.begin(), bigHistory.end(), 0.0f);
        std::fill (bigNow.begin(), bigNow.end(), 0.0f);
        std::fill (bigNext.begin(), bigNext.end(), 0.0f);
    }

    void Convolver::process (const float* in, float* out, int numSamples) noexcept
    {
        constexpr int block = ConvolutionKernel::block;
        while (numSamples > 0)
        {
            const int n = std::min (numSamples, block - pos);
            float* now = history.data() + block + pos;
            std::copy (in, in + n, now);
            for (int i = 0; i < n; ++i)
            {
                // Σ h[k]·x[i-k] con la respuesta del revés: dos tramos seguidos, que el compilador vectoriza
                const float* x = now + i - (block - 1);
                const float* h = kernel->head.data();
                float lanes[8] {};
                for (int k = 0; k < block; k += 8)
                    for (int j = 0; j < 8; ++j)
                        lanes[j] += h[k + j] * x[k + j];
                float sum = ready[static_cast<std::size_t> (pos + i)];
                for (const float v : lanes)
                    sum += v;
                out[i] = sum;
            }
            pos += n;
            in += n;
            out += n;
            numSamples -= n;
            if (pos == block)
            {
                finishBlock();
                pos = 0;
            }
        }
    }

    void Convolver::finishBlock() noexcept
    {
        constexpr int block = ConvolutionKernel::block;
        const int bins = smallFft.numBins();
        const int parts = kernel->smallParts;
        if (parts > 0)
        {
            smallFft.forward (history.data(), lineRe.data() + lineAt * bins, lineIm.data() + lineAt * bins, work.data());
            lineFilled = std::min (lineFilled + 1, parts);
            std::fill (accRe.begin(), accRe.end(), 0.0f);
            std::fill (accIm.begin(), accIm.end(), 0.0f);
            for (int p = 0; p < lineFilled; ++p)
            {
                const int at = lineAt >= p ? lineAt - p : lineAt - p + parts;
                multiplyAdd (lineRe.data() + at * bins, lineIm.data() + at * bins, kernel->smallRe.data() + p * bins, kernel->smallIm.data() + p * bins,
                             accRe.data(), accIm.data(), bins);
            }
            smallFft.inverse (accRe.data(), accIm.data(), time.data(), work.data());
            std::copy (time.begin() + block, time.begin() + 2 * block, ready.begin());
            lineAt = lineAt + 1 < parts ? lineAt + 1 : 0;
        }
        else
        {
            ready.fill (0.0f);
        }

        if (kernel->bigParts > 0)
        {
            std::copy (history.begin() + block, history.end(), bigHistory.begin() + ConvolutionKernel::bigBlock + sub * block);
            if (++sub == ConvolutionKernel::ratio)
            {
                sub = 0;
                std::swap (bigNow, bigNext);            // lo calculado durante este trozo suena en el siguiente
                if (! bigPending)
                    std::fill (bigNow.begin(), bigNow.end(), 0.0f);
                bigPending = true;
            }
            if (bigPending)
                bigStep (sub);
            for (int i = 0; i < block; ++i)
                ready[static_cast<std::size_t> (i)] += bigNow[static_cast<std::size_t> (sub * block + i)];
        }
        std::copy (history.begin() + block, history.end(), history.begin());
    }

    void Convolver::bigStep (int step) noexcept
    {
        const int bins = bigFft.numBins(), parts = kernel->bigParts;
        if (step == 0)
        {
            bigFft.forward (bigHistory.data(), bigLineRe.data() + static_cast<std::ptrdiff_t> (bigAt) * bins, bigLineIm.data() + static_cast<std::ptrdiff_t> (bigAt) * bins, work.data());
            std::copy (bigHistory.begin() + ConvolutionKernel::bigBlock, bigHistory.end(), bigHistory.begin());
            bigFilled = std::min (bigFilled + 1, parts);
            std::fill (sumRe.begin(), sumRe.end(), 0.0f);
            std::fill (sumIm.begin(), sumIm.end(), 0.0f);
        }
        const int first = parts * step / ConvolutionKernel::ratio, last = std::min (bigFilled, parts * (step + 1) / ConvolutionKernel::ratio);
        for (int p = first; p < last; ++p)
        {
            const std::ptrdiff_t at = static_cast<std::ptrdiff_t> (bigAt >= p ? bigAt - p : bigAt - p + parts) * bins, h = static_cast<std::ptrdiff_t> (p) * bins;
            multiplyAdd (bigLineRe.data() + at, bigLineIm.data() + at, kernel->bigRe.data() + h, kernel->bigIm.data() + h, sumRe.data(), sumIm.data(), bins);
        }
        if (step == ConvolutionKernel::ratio - 1)
        {
            bigFft.inverse (sumRe.data(), sumIm.data(), time.data(), work.data());
            std::copy (time.begin() + ConvolutionKernel::bigBlock, time.begin() + 2 * ConvolutionKernel::bigBlock, bigNext.begin());
            bigAt = bigAt + 1 < parts ? bigAt + 1 : 0;
        }
    }
}
