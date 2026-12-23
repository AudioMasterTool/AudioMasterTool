#include "dsp/Mastering.h"

#include "dsp/Fft.h"
#include "dsp/Loudness.h"
#include "dsp/fx/Filters.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <deque>
#include <random>

namespace amt::dsp::mastering
{
    namespace
    {
        constexpr double pi = 3.14159265358979323846;
        using Buffers = std::vector<std::vector<float>>;
        using fx::Biquad;

        double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
        double gainToDb (double g) { return 20.0 * std::log10 (std::max (g, 1e-12)); }

        /** Progreso por etapas: cada etapa ocupa un tramo de 0..1. */
        struct Stages
        {
            const std::function<bool (double)>& callback;
            double from = 0.0, to = 0.0;
            bool cancelled = false;

            void begin (double a, double b) { from = a; to = b; }
            bool report (double fraction)
            {
                if (callback && ! callback (from + (to - from) * std::clamp (fraction, 0.0, 1.0)))
                    cancelled = true;
                return ! cancelled;
            }
        };

        // ------------------------------------------------------------------------------
        /** Filtro Linkwitz-Riley de 4.º orden (dos Butterworth de 2.º orden en cascada). */
        struct LinkwitzRiley
        {
            Biquad a, b;
            void set (bool highPass, double sr, double freq)
            {
                const auto kind = highPass ? Biquad::Kind::highPass : Biquad::Kind::lowPass;
                a.set (kind, sr, freq, std::sqrt (0.5));
                b.set (kind, sr, freq, std::sqrt (0.5));
            }
            float process (float x) noexcept { return b.process (a.process (x)); }
        };

        // ------------------------------------------------------------------------------
        /** Interpolador x4 polifásico (sinc con ventana de Kaiser, 49 coeficientes, retardo de 6 muestras). */
        class Upsampler4
        {
        public:
            static constexpr int taps = 49;
            static constexpr int delay = 6;            // muestras de entrada

            Upsampler4()
            {
                const double cutoff = 0.5 / 4.0 * 0.92;    // ciclos por muestra a 4x
                const double beta = 7.0;
                auto bessel = [] (double x)
                {
                    double sum = 1.0, term = 1.0;
                    for (int k = 1; k < 30; ++k)
                    {
                        term *= (x / (2.0 * k)) * (x / (2.0 * k));
                        sum += term;
                    }
                    return sum;
                };
                double total = 0.0;
                for (int i = 0; i < taps; ++i)
                {
                    const double n = i - (taps - 1) / 2.0;
                    const double sinc = n == 0.0 ? 1.0 : std::sin (2.0 * pi * cutoff * n) / (pi * n);
                    const double r = n / ((taps - 1) / 2.0);
                    const double kaiser = bessel (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / bessel (beta);
                    h[static_cast<size_t> (i)] = (n == 0.0 ? 2.0 * cutoff : sinc) * kaiser;
                    total += h[static_cast<size_t> (i)];
                }
                for (auto& v : h)
                    v *= 4.0 / total;
                history.fill (0.0f);
            }

            void reset() { history.fill (0.0f); pos = 0; }

            /** Empuja una muestra y devuelve las 4 interpoladas (corresponden a la muestra de hace 'delay'). */
            void push (float x, float out[4]) noexcept
            {
                history[static_cast<size_t> (pos)] = x;
                for (int p = 0; p < 4; ++p)
                {
                    double acc = 0.0;
                    int idx = pos;
                    for (int k = p; k < taps; k += 4)
                    {
                        acc += h[static_cast<size_t> (k)] * history[static_cast<size_t> (idx)];
                        idx = idx == 0 ? historySize - 1 : idx - 1;
                    }
                    out[p] = static_cast<float> (acc);
                }
                pos = (pos + 1) % historySize;
            }

            const std::array<double, taps>& coefficients() const noexcept { return h; }

        private:
            static constexpr int historySize = (taps + 3) / 4 + 1;
            std::array<double, taps> h {};
            std::array<float, historySize> history {};
            int pos = 0;
        };

        /** Diezmador /4 con el mismo filtro (retardo total arriba + abajo = 12 muestras). */
        class Downsampler4
        {
        public:
            explicit Downsampler4 (const std::array<double, Upsampler4::taps>& coeffs)
            {
                for (size_t i = 0; i < coeffs.size(); ++i)
                    h[i] = coeffs[i] / 4.0;
                history.fill (0.0f);
            }

            float push (const float in[4]) noexcept
            {
                for (int p = 0; p < 4; ++p)
                {
                    history[static_cast<size_t> (pos)] = in[p];
                    pos = (pos + 1) % Upsampler4::taps;
                }
                double acc = 0.0;
                int idx = pos == 0 ? Upsampler4::taps - 1 : pos - 1;
                for (int k = 0; k < Upsampler4::taps; ++k)
                {
                    acc += h[static_cast<size_t> (k)] * history[static_cast<size_t> (idx)];
                    idx = idx == 0 ? Upsampler4::taps - 1 : idx - 1;
                }
                return static_cast<float> (acc);
            }

        private:
            std::array<double, Upsampler4::taps> h {};
            std::array<float, Upsampler4::taps> history {};
            int pos = 0;
        };

        // ------------------------------------------------------------------------------
        /** Percentil de un histograma de niveles (0,5 dB, de -100 a +20 dB). */
        struct LevelHistogram
        {
            static constexpr int bins = 240;
            std::array<double, bins> count {};
            double total = 0.0;

            void add (double db)
            {
                if (db < -70.0)
                    return;
                const int b = std::clamp (static_cast<int> ((db + 100.0) * 2.0), 0, bins - 1);
                count[static_cast<size_t> (b)] += 1.0;
                total += 1.0;
            }
            double percentile (double p) const
            {
                if (total <= 0.0)
                    return -100.0;
                double acc = 0.0;
                for (int b = 0; b < bins; ++b)
                {
                    acc += count[static_cast<size_t> (b)];
                    if (acc >= p * total)
                        return b / 2.0 - 100.0 + 0.25;
                }
                return 20.0;
            }
        };

        /** Compresor de rodilla suave enlazado en estéreo (detector RMS, suavizado en dB). */
        struct Compressor
        {
            double threshold = 0.0, ratio = 1.0, knee = 6.0;
            double detector = 0.0, gainDb = 0.0;
            double detectorCoef = 0.0, attackCoef = 0.0, releaseCoef = 0.0;
            double maxReduction = 0.0;

            void prepare (double sr, double rmsMs, double attackMs, double releaseMs)
            {
                detectorCoef = std::exp (-1.0 / (rmsMs * 0.001 * sr));
                attackCoef = std::exp (-1.0 / (attackMs * 0.001 * sr));
                releaseCoef = std::exp (-1.0 / (releaseMs * 0.001 * sr));
                detector = 0.0;
                gainDb = 0.0;
            }

            /** Nivel del detector (dB) tras la muestra. */
            double detect (double squared) noexcept
            {
                detector = squared + detectorCoef * (detector - squared);
                return 10.0 * std::log10 (std::max (detector, 1e-12));
            }

            double staticCurve (double levelDb) const noexcept
            {
                const double over = levelDb - threshold;
                const double slope = 1.0 / ratio - 1.0;
                if (over <= -knee / 2.0)
                    return 0.0;
                if (over >= knee / 2.0)
                    return slope * over;
                const double x = over + knee / 2.0;
                return slope * x * x / (2.0 * knee);
            }

            /** Ganancia lineal para la muestra (después de detect). */
            float gain (double levelDb) noexcept
            {
                const double target = staticCurve (levelDb);
                const double coef = target < gainDb ? attackCoef : releaseCoef;
                gainDb = target + coef * (gainDb - target);
                maxReduction = std::max (maxReduction, -gainDb);
                return static_cast<float> (dbToGain (gainDb));
            }
        };

        // ------------------------------------------------------------------------------
        void highPass (Buffers& b, double sr, double freq, int order)
        {
            for (auto& c : b)
            {
                Biquad s1, s2;   // 4.º orden Butterworth: Q 0,541 y 1,307; 2.º orden: Q 0,707
                s1.set (Biquad::Kind::highPass, sr, freq, order >= 4 ? 0.5412 : std::sqrt (0.5));
                s2.set (Biquad::Kind::highPass, sr, freq, 1.3066);
                for (auto& v : c)
                {
                    v = s1.process (v);
                    if (order >= 4)
                        v = s2.process (v);
                }
            }
        }

        void equalizer (Buffers& b, double sr, const std::array<EqBand, 4>& bands)
        {
            for (const auto& band : bands)
            {
                if (! band.enabled || std::abs (band.gainDb) < 0.01)
                    continue;
                const auto kind = band.type == EqBand::Type::lowShelf ? Biquad::Kind::lowShelf
                                : band.type == EqBand::Type::highShelf ? Biquad::Kind::highShelf : Biquad::Kind::peak;
                for (auto& c : b)
                {
                    Biquad f;
                    f.set (kind, sr, band.frequency, band.q, band.gainDb);
                    for (auto& v : c)
                        v = f.process (v);
                }
            }
        }

        /** FIR de fase lineal desde la curva por tercios (interpolada en frecuencia logarítmica). */
        bool matchEq (Buffers& b, double sr, const std::vector<double>& curveDb, double amount, Stages& st)
        {
            constexpr int firLength = 4097, half = firLength / 2;
            constexpr int designSize = 8192;
            auto curveAt = [&] (double f)
            {
                if (f <= bandCentre (0))
                    return curveDb.front();
                if (f >= bandCentre (numBands - 1))
                    return curveDb.back();
                const double pos = 3.0 * std::log2 (f / 1000.0) + 17.0;
                const auto i = static_cast<size_t> (std::floor (pos));
                const double frac = pos - static_cast<double> (i);
                return curveDb[i] * (1.0 - frac) + curveDb[std::min (i + 1, curveDb.size() - 1)] * frac;
            };
            std::vector<std::complex<double>> spectrum (designSize);
            for (int k = 0; k <= designSize / 2; ++k)
            {
                const double f = k * sr / designSize;
                const double g = dbToGain (amount * curveAt (f));
                spectrum[static_cast<size_t> (k)] = g;
                if (k > 0 && k < designSize / 2)
                    spectrum[static_cast<size_t> (designSize - k)] = g;
            }
            const Fft design (designSize);
            design.forward (spectrum);       // real y simétrico: la directa sirve de inversa
            std::vector<double> fir (firLength);
            for (int n = -half; n <= half; ++n)
            {
                const auto idx = static_cast<size_t> ((n + designSize) % designSize);
                const double window = 0.5 + 0.5 * std::cos (pi * n / (half + 1));
                fir[static_cast<size_t> (n + half)] = spectrum[idx].real() / designSize * window;
            }

            // Convolución por bloques (solapar y sumar)
            constexpr int fftSize = 16384, block = fftSize - firLength + 1;
            const Fft fft (fftSize);
            std::vector<std::complex<double>> kernel (fftSize);
            for (int i = 0; i < firLength; ++i)
                kernel[static_cast<size_t> (i)] = fir[static_cast<size_t> (i)];
            fft.forward (kernel);
            const size_t length = b.empty() ? 0 : b[0].size();
            std::vector<std::complex<double>> work (fftSize);
            for (size_t ch = 0; ch < b.size(); ++ch)
            {
                std::vector<float> out (length + firLength, 0.0f);
                for (size_t start = 0; start < length; start += block)
                {
                    std::fill (work.begin(), work.end(), std::complex<double> {});
                    const size_t n = std::min<size_t> (block, length - start);
                    for (size_t i = 0; i < n; ++i)
                        work[i] = b[ch][start + i];
                    fft.forward (work);
                    for (size_t i = 0; i < work.size(); ++i)
                        work[i] = std::conj (work[i] * kernel[i]);
                    fft.forward (work);          // inversa: conj(FFT(conj(X))) / N
                    for (size_t i = 0; i < n + firLength - 1 && start + i < out.size(); ++i)
                        out[start + i] += static_cast<float> (work[i].real() / fftSize);
                    if (! st.report ((static_cast<double> (ch) + static_cast<double> (start) / static_cast<double> (length)) / static_cast<double> (b.size())))
                        return false;
                }
                for (size_t i = 0; i < length; ++i)
                    b[ch][i] = out[i + half];
            }
            return true;
        }

        void setupCompressor (Compressor& c, const CompressorSettings& cs, double sr, double rmsMs)
        {
            c.prepare (sr, rmsMs, cs.attackMs, cs.releaseMs);
            c.threshold = cs.thresholdDb;
            c.ratio = cs.ratio;
            c.knee = cs.kneeDb;
        }

        bool multiband (Buffers& b, double sr, Advanced& a, std::array<double, 3>& maxReduction, Stages& st)
        {
            const size_t length = b[0].size();
            const size_t channels = b.size();
            const double low = a.crossoverLowHz, high = a.crossoverHighHz;
            struct Split
            {
                LinkwitzRiley lp1, hp1, lp2, hp2, apLow, apHigh;
                void prepare (double sr, double lo, double hi)
                {
                    lp1.set (false, sr, lo);  hp1.set (true, sr, lo);
                    lp2.set (false, sr, hi);  hp2.set (true, sr, hi);
                    apLow.set (false, sr, hi); apHigh.set (true, sr, hi);
                }
                void process (float x, float bands[3]) noexcept
                {
                    const float l = lp1.process (x);
                    const float rest = hp1.process (x);
                    bands[0] = apLow.process (l) + apHigh.process (l);   // pasa todo en el 2.º cruce: misma fase
                    bands[1] = lp2.process (rest);
                    bands[2] = hp2.process (rest);
                }
            };

            // Pasada 1 (solo si hay umbrales automáticos): niveles de cada banda
            bool needStats = false;
            for (const auto& band : a.bands)
                needStats = needStats || (band.enabled && std::isnan (band.thresholdDb));
            if (needStats)
            {
                std::array<LevelHistogram, 3> histogram;
                std::vector<Split> split (channels);
                for (auto& sp : split) sp.prepare (sr, low, high);
                std::array<Compressor, 3> det;
                for (size_t k = 0; k < 3; ++k) det[k].prepare (sr, 10.0, 10.0, 100.0);
                for (size_t i = 0; i < length; ++i)
                {
                    std::array<double, 3> peak {};
                    for (size_t c = 0; c < channels; ++c)
                    {
                        float bands[3];
                        split[c].process (b[c][i], bands);
                        for (size_t k = 0; k < 3; ++k)
                            peak[k] = std::max (peak[k], static_cast<double> (bands[k]) * bands[k]);
                    }
                    for (size_t k = 0; k < 3; ++k)
                    {
                        const double db = det[k].detect (peak[k]);
                        if ((i & 63) == 0)
                            histogram[k].add (db);
                    }
                    if ((i & 0xffff) == 0 && ! st.report (0.5 * static_cast<double> (i) / static_cast<double> (length)))
                        return false;
                }
                for (size_t k = 0; k < 3; ++k)
                    if (std::isnan (a.bands[k].thresholdDb))
                        a.bands[k].thresholdDb = histogram[k].percentile (a.bands[k].autoPercentile) - a.bands[k].autoOffsetDb;
            }

            // Pasada 2: compresión, ganancia y anchura por banda
            std::vector<Split> split (channels);
            for (auto& sp : split) sp.prepare (sr, low, high);
            std::array<Compressor, 3> comp;
            std::array<float, 3> makeup {};
            for (size_t k = 0; k < 3; ++k)
            {
                setupCompressor (comp[k], a.bands[k], sr, 10.0);
                makeup[k] = static_cast<float> (dbToGain (a.bands[k].makeupDb));
            }
            std::vector<std::array<float, 3>> bands (channels);
            for (size_t i = 0; i < length; ++i)
            {
                std::array<double, 3> peak {};
                for (size_t c = 0; c < channels; ++c)
                {
                    split[c].process (b[c][i], bands[c].data());
                    for (size_t k = 0; k < 3; ++k)
                        peak[k] = std::max (peak[k], static_cast<double> (bands[c][k]) * bands[c][k]);
                }
                std::array<float, 3> gains {};
                for (size_t k = 0; k < 3; ++k)
                {
                    const double level = comp[k].detect (peak[k]);
                    gains[k] = (a.bands[k].enabled ? comp[k].gain (level) : 1.0f) * makeup[k];
                }
                if (channels == 2)
                {
                    float l = 0.0f, r = 0.0f;
                    for (size_t k = 0; k < 3; ++k)
                    {
                        const float mid = 0.5f * (bands[0][k] + bands[1][k]) * gains[k];
                        const float side = 0.5f * (bands[0][k] - bands[1][k]) * gains[k] * static_cast<float> (a.bandWidth[k]);
                        l += mid + side;
                        r += mid - side;
                    }
                    b[0][i] = l;
                    b[1][i] = r;
                }
                else
                    for (size_t c = 0; c < channels; ++c)
                        b[c][i] = bands[c][0] * gains[0] + bands[c][1] * gains[1] + bands[c][2] * gains[2];
                if ((i & 0xffff) == 0 && ! st.report (0.5 + 0.5 * static_cast<double> (i) / static_cast<double> (length)))
                    return false;
            }
            for (size_t k = 0; k < 3; ++k)
                maxReduction[k] = a.bands[k].enabled ? comp[k].maxReduction : 0.0;
            return true;
        }

        bool glueCompressor (Buffers& b, double sr, CompressorSettings& g, double sidechainHz, double& maxReduction, Stages& st)
        {
            const size_t length = b[0].size();
            auto makeDetectorFilters = [&]
            {
                std::vector<Biquad> f (b.size());
                for (auto& x : f)
                    x.set (Biquad::Kind::highPass, sr, std::max (10.0, sidechainHz), std::sqrt (0.5));
                return f;
            };
            auto detectorInput = [&] (std::vector<Biquad>& filters, size_t i)
            {
                double m = 0.0;
                for (size_t c = 0; c < b.size(); ++c)
                {
                    const double x = sidechainHz > 0.0 ? filters[c].process (b[c][i]) : b[c][i];
                    m = std::max (m, x * x);
                }
                return m;
            };
            if (std::isnan (g.thresholdDb))
            {
                LevelHistogram histogram;
                Compressor det;
                det.prepare (sr, 300.0, 30.0, 250.0);
                auto filters = makeDetectorFilters();
                for (size_t i = 0; i < length; ++i)
                {
                    const double db = det.detect (detectorInput (filters, i));
                    if ((i & 63) == 0)
                        histogram.add (db);
                }
                g.thresholdDb = histogram.percentile (g.autoPercentile) - g.autoOffsetDb;
            }
            Compressor comp;
            setupCompressor (comp, g, sr, 15.0);
            const auto makeup = static_cast<float> (dbToGain (g.makeupDb));
            auto filters = makeDetectorFilters();
            for (size_t i = 0; i < length; ++i)
            {
                const float gain = comp.gain (comp.detect (detectorInput (filters, i))) * makeup;
                for (auto& c : b)
                    c[i] *= gain;
                if ((i & 0xffff) == 0 && ! st.report (static_cast<double> (i) / static_cast<double> (length)))
                    return false;
            }
            maxReduction = comp.maxReduction;
            return true;
        }

        bool saturate (Buffers& b, double driveDb, double mixAmount, Stages& st)
        {
            // Ganancia 1 en señales pequeñas: solo se redondean los picos
            const double drive = dbToGain (driveDb);
            const double norm = 1.0 / drive;
            const auto mix = static_cast<float> (std::clamp (mixAmount, 0.0, 1.0));
            constexpr size_t latency = 2 * Upsampler4::delay;
            for (size_t ch = 0; ch < b.size(); ++ch)
            {
                Upsampler4 up;
                Downsampler4 down (up.coefficients());
                auto& x = b[ch];
                const size_t length = x.size();
                std::vector<float> wet (length + latency, 0.0f);
                float four[4];
                for (size_t i = 0; i < length + latency; ++i)
                {
                    up.push (i < length ? x[i] : 0.0f, four);
                    for (auto& v : four)
                        v = static_cast<float> (std::tanh (drive * v) * norm);
                    wet[i] = down.push (four);
                }
                for (size_t i = 0; i < length; ++i)
                    x[i] = (1.0f - mix) * x[i] + mix * wet[i + latency];
                if (! st.report (static_cast<double> (ch + 1) / static_cast<double> (b.size())))
                    return false;
            }
            return true;
        }

        /** Recorte redondeado a 'limitDb' de 'in' con ganancia. Escribe en 'out' (la ganancia ya aplicada). */
        bool clip (const Buffers& in, double gainDb, double limitDb, Buffers& out, double& maxDb, double& percent, Stages& st)
        {
            const auto gain = static_cast<float> (dbToGain (gainDb));
            const auto limit = static_cast<float> (dbToGain (limitDb));
            const float knee = 0.75f * limit, room = limit - knee;          // de ahí para abajo no se toca nada
            constexpr size_t latency = 2 * Upsampler4::delay;
            out.resize (in.size());
            float highest = 0.0f;
            size_t clipped = 0, total = 0;
            for (size_t ch = 0; ch < in.size(); ++ch)
            {
                Upsampler4 up;
                Downsampler4 down (up.coefficients());
                const auto& x = in[ch];
                const size_t length = x.size();
                auto& y = out[ch];
                y.resize (length);
                float four[4];
                // El sobremuestreo solo se usa donde se recorta (con unas muestras alrededor): lo demás sale intacto
                std::vector<bool> touched (length, false);
                for (size_t i = 0; i < length; ++i)
                    if (std::abs (x[i] * gain) > 0.9f * knee)
                    {
                        highest = std::max (highest, std::abs (x[i] * gain));
                        clipped += std::abs (x[i] * gain) > limit ? 1 : 0;
                        for (size_t k = i >= latency ? i - latency : 0; k < std::min (length, i + latency + 1); ++k)
                            touched[k] = true;
                    }
                total += length;
                for (size_t i = 0; i < length + latency; ++i)
                {
                    up.push (i < length ? x[i] * gain : 0.0f, four);
                    for (auto& v : four)
                        if (const float level = std::abs (v); level > knee)
                            v = std::copysign (knee + room * std::tanh ((level - knee) / room), v);
                    const float wet = down.push (four);
                    if (i >= latency)
                        y[i - latency] = touched[i - latency] ? wet : x[i - latency] * gain;
                }
                if (! st.report (static_cast<double> (ch + 1) / static_cast<double> (in.size())))
                    return false;
            }
            maxDb = std::max (0.0, gainToDb (static_cast<double> (highest)) - limitDb);
            percent = total > 0 ? 100.0 * static_cast<double> (clipped) / static_cast<double> (total) : 0.0;
            return true;
        }

        void stereo (Buffers& b, double sr, double width, double monoBassHz)
        {
            if (b.size() != 2)
                return;
            LinkwitzRiley hp;
            if (monoBassHz > 0.0)
                hp.set (true, sr, monoBassHz);
            for (size_t i = 0; i < b[0].size(); ++i)
            {
                const float mid = 0.5f * (b[0][i] + b[1][i]);
                float side = 0.5f * (b[0][i] - b[1][i]);
                if (monoBassHz > 0.0)
                    side = hp.process (side);
                side *= static_cast<float> (width);
                b[0][i] = mid + side;
                b[1][i] = mid - side;
            }
        }

        /** Pico real de cada muestra (máximo de las muestras y de lo interpolado x4 a su alrededor), sin ganancia. */
        std::vector<float> truePeaks (const Buffers& in)
        {
            const size_t length = in[0].size();
            std::vector<float> peaks (length, 0.0f);
            std::vector<Upsampler4> up (in.size());
            float four[4];
            for (size_t i = 0; i < length + Upsampler4::delay; ++i)
            {
                float peak = 0.0f;
                for (size_t c = 0; c < in.size(); ++c)
                {
                    up[c].push (i < length ? in[c][i] : 0.0f, four);
                    for (float v : four)
                        peak = std::max (peak, std::abs (v));
                    if (i >= static_cast<size_t> (Upsampler4::delay))
                        peak = std::max (peak, std::abs (in[c][i - Upsampler4::delay]));
                }
                if (i >= static_cast<size_t> (Upsampler4::delay))
                {
                    // Las interpoladas caen entre la muestra de hace 'delay' y la siguiente: valen para las dos
                    const size_t at = i - Upsampler4::delay;
                    peaks[at] = std::max (peaks[at], peak);
                    if (at + 1 < length)
                        peaks[at + 1] = std::max (peaks[at + 1], peak);
                }
            }
            return peaks;
        }

        /** Limitador de pico real. Escribe en 'out' (gain · in limitado). Devuelve reducción máxima y media (dB). */
        bool limiter (const Buffers& in, const std::vector<float>& peaks, double gainDb, double ceilingDb, double sr,
                      double lookaheadMs, double releaseMs, Buffers& out, double& maxDb, double& averageDb, Stages& st)
        {
            const size_t length = in[0].size();
            const auto gain = static_cast<float> (dbToGain (gainDb));
            const double ceiling = dbToGain (ceilingDb);
            const int window = std::max (1, static_cast<int> (std::lround (sr * lookaheadMs / 1000.0)));

            // 1. Ganancia necesaria en cada muestra
            std::vector<float> required (length, 1.0f);
            for (size_t n = 0; n < length; ++n)
            {
                const double peak = static_cast<double> (peaks[n]) * gain;
                required[n] = static_cast<float> (peak > ceiling ? ceiling / peak : 1.0);
            }
            if (! st.report (0.2))
                return false;

            // 2. Mínimo de la ventana futura (en el sitio)
            {
                std::deque<size_t> dq;
                size_t next = 0;
                for (size_t n = 0; n < length; ++n)
                {
                    const size_t until = std::min (length, n + static_cast<size_t> (window));
                    for (; next < until; ++next)
                    {
                        while (! dq.empty() && required[dq.back()] >= required[next])
                            dq.pop_back();
                        dq.push_back (next);
                    }
                    while (dq.front() < n)
                        dq.pop_front();
                    const float m = required[dq.front()];
                    required[n] = m;
                }
            }

            // 3. Desvanecimiento que depende del programa y media de la ventana
            out.assign (in.size(), std::vector<float> (length));
            // Antes de la primera muestra se supone la ganancia de la primera ventana (así ya limita desde el principio)
            const double initial = length > 0 ? required[0] : 1.0;
            std::vector<double> ring (static_cast<size_t> (window), initial);
            double sum = initial * window, env = initial, slow = 0.0;
            const double slowCoef = std::exp (-1.0 / sr);
            size_t ringPos = 0;
            maxDb = 0.0;
            double reductionSum = 0.0;
            size_t reductionCount = 0;
            for (size_t n = 0; n < length; ++n)
            {
                const double target = required[n];
                const double releaseSeconds = releaseMs > 0.0 ? releaseMs / 1000.0 : 0.04 + 0.21 * std::clamp (slow / 6.0, 0.0, 1.0);
                const double releaseCoef = 1.0 - std::exp (-1.0 / (releaseSeconds * sr));
                env = target < env ? target : std::min (target, env + (1.0 - env) * releaseCoef);
                sum += env - ring[ringPos];
                ring[ringPos] = env;
                ringPos = (ringPos + 1) % ring.size();
                const double g = std::min (sum / window, 1.0);
                const double reduction = -gainToDb (g);
                slow = reduction + slowCoef * (slow - reduction);
                if (reduction > 0.05)
                {
                    reductionSum += reduction;
                    ++reductionCount;
                }
                maxDb = std::max (maxDb, reduction);
                for (size_t c = 0; c < in.size(); ++c)
                    out[c][n] = static_cast<float> (in[c][n] * gain * g);
                if ((n & 0xffff) == 0 && ! st.report (0.2 + 0.8 * static_cast<double> (n) / static_cast<double> (length)))
                    return false;
            }
            averageDb = reductionCount > 0 ? reductionSum / static_cast<double> (reductionCount) : 0.0;
            return true;
        }

        /** Solo la sonoridad integrada (sin pico real ni LRA): para las pasadas del volumen final. */
        double integratedOf (const Buffers& b, double sr)
        {
            LoudnessMeter meter;
            meter.prepare (sr);
            meter.setTruePeakEnabled (false);
            const size_t length = b[0].size();
            constexpr size_t block = 8192;
            std::vector<float> silence (block, 0.0f);
            for (size_t pos = 0; pos < length; pos += block)
            {
                const auto n = static_cast<int> (std::min (block, length - pos));
                meter.process (b[0].data() + pos, b.size() > 1 ? b[1].data() + pos : silence.data(), n);
            }
            return meter.integratedLufs();
        }

        void measureBuffers (const Buffers& b, double sr, double& lufs, double& tp, double* range)
        {
            std::vector<const float*> ptr;
            for (const auto& c : b)
                ptr.push_back (c.data());
            double r = 0.0;
            measure (ptr.data(), static_cast<int> (ptr.size()), b.empty() ? 0 : b[0].size(), sr, lufs, tp, r);
            if (range != nullptr)
                *range = r;
        }
    }

    // =====================================================================================
    const std::vector<Preset>& presets()
    {
        // Ajustes de partida razonables; el usuario los afina después
        static const std::vector<Preset> list = {
            { "Transparente", "Solo volumen y limitador, con un poco de pegamento: deja la mezcla como está.",
              { 25.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.2, 0.0, 1.0, 0.0, true, -14.0, -1.0, {} } },
            { "Pop / rock", "Más brillo y pegada, graves en mono y un poco de calidez.",
              { 30.0, 1.0, -0.5, 1.0, 1.5, 0.0, 0.4, 0.4, 0.25, 1.1, 120.0, true, -11.0, -1.0, {} } },
            { "Electrónica / club", "Graves firmes en mono, imagen ancha y volumen alto.",
              { 28.0, 1.5, -0.5, 0.5, 1.0, 0.0, 0.5, 0.5, 0.3, 1.15, 150.0, true, -9.0, -1.0, {} } },
            { "Hip hop", "Graves y cuerpo, voz al frente y bastante compacto.",
              { 28.0, 2.0, -0.5, 0.5, 0.5, 0.0, 0.4, 0.5, 0.35, 1.05, 140.0, true, -10.0, -1.0, {} } },
            { "Acústico / jazz", "Muy suave: respeta la dinámica y añade algo de aire.",
              { 25.0, 0.0, -0.5, 0.0, 1.0, 0.0, 0.15, 0.2, 0.15, 1.05, 0.0, true, -14.0, -1.0, {} } },
            { "Clásica / orquesta", "Casi sin compresión y con menos volumen para conservar los matices.",
              { 20.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.1, 0.0, 1.0, 0.0, true, -18.0, -1.0, {} } },
            { "Voz / pódcast", "Voz clara y uniforme: corta graves, más presencia y compresión.",
              { 80.0, 0.0, -1.0, 2.0, 0.5, 0.0, 0.5, 0.6, 0.1, 1.0, 0.0, true, -16.0, -1.0, {} } },
        };
        return list;
    }

    const std::vector<LoudnessTarget>& loudnessTargets()
    {
        static const std::vector<LoudnessTarget> list = {
            { "-14 LUFS (Spotify, YouTube, Tidal)", -14.0 },
            { "-16 LUFS (Apple Music, pódcast)", -16.0 },
            { "-11 LUFS (fuerte)", -11.0 },
            { "-9 LUFS (muy fuerte, club)", -9.0 },
            { "-18 LUFS (clásica, mucha dinámica)", -18.0 },
            { "-23 LUFS (televisión, EBU R128)", -23.0 },
        };
        return list;
    }

    double bandCentre (int band) noexcept
    {
        return 1000.0 * std::pow (2.0, (band - 17) / 3.0);
    }

    Spectrum averageSpectrum (const float* const* channels, int numChannels, std::size_t length, double sr)
    {
        Spectrum result (numBands, -120.0);
        if (channels == nullptr || numChannels < 1 || length == 0 || sr <= 0.0)
            return result;
        constexpr int size = 8192;
        const Fft fft (size);
        std::vector<double> window (size), frame (size), magnitude;
        for (int i = 0; i < size; ++i)
            window[static_cast<size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * pi * i / size);

        struct Frame { std::array<double, numBands> power; double energy; };
        std::vector<Frame> frames;
        for (std::size_t start = 0; start + size <= std::max<std::size_t> (length, size); start += size / 2)
        {
            Frame f {};
            for (int i = 0; i < size; ++i)
            {
                const std::size_t s = start + static_cast<std::size_t> (i);
                double v = 0.0;
                if (s < length)
                    for (int c = 0; c < numChannels; ++c)
                        v += channels[c][s];
                v /= numChannels;
                f.energy += v * v;
                frame[static_cast<size_t> (i)] = v * window[static_cast<size_t> (i)];
            }
            fft.magnitudes (frame, magnitude);
            for (size_t k = 1; k < magnitude.size(); ++k)
            {
                const double freq = static_cast<double> (k) * sr / size;
                const double pos = 3.0 * std::log2 (freq / 1000.0) + 17.0;
                const int band = static_cast<int> (std::lround (pos));
                if (band >= 0 && band < numBands)
                    f.power[static_cast<size_t> (band)] += magnitude[k] * magnitude[k];
            }
            frames.push_back (f);
            if (start + size >= length)
                break;
        }
        double loudest = 0.0;
        for (const auto& f : frames)
            loudest = std::max (loudest, f.energy);
        std::array<double, numBands> total {};
        int used = 0;
        for (const auto& f : frames)
            if (f.energy > loudest * 1e-4 && f.energy > 0.0)   // sin silencios (40 dB bajo lo más fuerte)
            {
                for (size_t b = 0; b < total.size(); ++b)
                    total[b] += f.power[b];
                ++used;
            }
        if (used == 0)
            return result;
        for (size_t b = 0; b < total.size(); ++b)
            result[b] = 10.0 * std::log10 (std::max (total[b] / used, 1e-20));
        return result;
    }

    std::vector<double> matchCurve (const Spectrum& source, const Spectrum& reference)
    {
        std::vector<double> curve (numBands, 0.0);
        if (source.size() != numBands || reference.size() != numBands)
            return curve;
        std::vector<double> diff (numBands);
        for (size_t b = 0; b < diff.size(); ++b)
            diff[b] = reference[b] - source[b];
        // Sin el nivel: media de las bandas de 100 Hz a 10 kHz
        double mean = 0.0;
        int count = 0;
        for (int b = 0; b < numBands; ++b)
            if (bandCentre (b) >= 100.0 && bandCentre (b) <= 10000.0)
            {
                mean += diff[static_cast<size_t> (b)];
                ++count;
            }
        mean /= std::max (1, count);
        for (auto& d : diff)
            d -= mean;
        // Suavizado (tres bandas) y límites: ±6 dB, ±3 dB en los extremos
        for (int b = 0; b < numBands; ++b)
        {
            double acc = 0.0;
            int n = 0;
            for (int k = std::max (0, b - 1); k <= std::min (numBands - 1, b + 1); ++k)
            {
                acc += diff[static_cast<size_t> (k)];
                ++n;
            }
            const double limit = (bandCentre (b) < 40.0 || bandCentre (b) > 16000.0) ? 3.0 : 6.0;
            curve[static_cast<size_t> (b)] = std::clamp (acc / n, -limit, limit);
        }
        return curve;
    }

    void measure (const float* const* channels, int numChannels, std::size_t length, double sr,
                  double& lufs, double& truePeak, double& range)
    {
        lufs = truePeak = LoudnessMeter::silence;
        range = 0.0;
        if (channels == nullptr || numChannels < 1 || length == 0 || sr <= 0.0)
            return;
        LoudnessMeter meter;
        meter.prepare (sr);
        const int block = std::max (1, static_cast<int> (std::lround (sr * 0.1)));
        std::vector<float> silence (static_cast<size_t> (block), 0.0f);
        std::vector<double> shortTerm;
        for (std::size_t pos = 0; pos < length; pos += static_cast<std::size_t> (block))
        {
            const int n = static_cast<int> (std::min<std::size_t> (static_cast<std::size_t> (block), length - pos));
            meter.process (channels[0] + pos, numChannels > 1 ? channels[1] + pos : silence.data(), n);
            const double st = meter.shortTermLufs();
            if (st > LoudnessMeter::silence)
                shortTerm.push_back (st);
        }
        lufs = meter.integratedLufs();
        truePeak = meter.truePeakDb();
        range = loudnessRange (std::move (shortTerm));
    }

    Advanced advancedFromSimple (const Settings& s)
    {
        Advanced a;
        a.enabled = false;
        a.highPassHz = s.highPassHz;
        a.highPassOrder = 4;
        a.eq[0] = { std::abs (s.lowDb) > 0.01, EqBand::Type::lowShelf, 90.0, s.lowDb, 0.7 };
        a.eq[1] = { std::abs (s.lowMidDb) > 0.01, EqBand::Type::peak, 300.0, s.lowMidDb, 1.0 };
        a.eq[2] = { std::abs (s.presenceDb) > 0.01, EqBand::Type::peak, 3000.0, s.presenceDb, 0.9 };
        a.eq[3] = { std::abs (s.airDb) > 0.01, EqBand::Type::highShelf, 12000.0, s.airDb, 0.7 };
        a.crossoverLowHz = 150.0;
        a.crossoverHighHz = 3000.0;
        const double attack[3] = { 20.0, 10.0, 5.0 }, release[3] = { 200.0, 120.0, 80.0 };
        const double m = std::clamp (s.multiband, 0.0, 1.0);
        for (size_t k = 0; k < 3; ++k)
        {
            auto& b = a.bands[k];
            b.enabled = m > 0.0;
            b.thresholdDb = std::numeric_limits<double>::quiet_NaN();
            b.autoPercentile = 0.95;
            b.autoOffsetDb = 1.0 + 5.0 * m;
            b.ratio = 1.3 + 1.2 * m;
            b.attackMs = attack[k];
            b.releaseMs = release[k];
            b.kneeDb = 6.0;
            b.makeupDb = 0.0;
        }
        const double g = std::clamp (s.glue, 0.0, 1.0);
        a.glue.enabled = g > 0.0;
        a.glue.thresholdDb = std::numeric_limits<double>::quiet_NaN();
        a.glue.autoPercentile = 0.90;
        a.glue.autoOffsetDb = 1.0 + 5.0 * g;
        a.glue.ratio = 1.4 + 1.1 * g;
        a.glue.attackMs = 30.0;
        a.glue.releaseMs = 250.0;
        a.glue.kneeDb = 6.0;
        const double w = std::clamp (s.warmth, 0.0, 1.0);
        a.saturationDriveDb = w > 0.0 ? 20.0 * std::log10 (1.0 + 2.0 * w) : 0.0;
        a.saturationMix = w > 0.0 ? 0.2 + 0.4 * w : 0.0;
        a.width = s.width;
        a.monoBassHz = s.monoBassHz;
        a.lookaheadMs = 1.5;
        a.clipDb = s.clipDb;
        a.releaseMs = 0.0;
        return a;
    }

    namespace
    {
        Advanced sanitize (Advanced a, double sr)
        {
            auto clampComp = [] (CompressorSettings& c)
            {
                if (! std::isnan (c.thresholdDb))
                    c.thresholdDb = std::clamp (c.thresholdDb, -80.0, 0.0);
                c.ratio = std::clamp (c.ratio, 1.0, 20.0);
                c.attackMs = std::clamp (c.attackMs, 0.1, 300.0);
                c.releaseMs = std::clamp (c.releaseMs, 5.0, 3000.0);
                c.makeupDb = std::clamp (c.makeupDb, -12.0, 12.0);
                c.kneeDb = std::clamp (c.kneeDb, 0.0, 24.0);
                c.autoPercentile = std::clamp (c.autoPercentile, 0.5, 0.999);
                c.autoOffsetDb = std::clamp (c.autoOffsetDb, 0.0, 24.0);
            };
            a.highPassHz = a.highPassHz > 0.0 ? std::clamp (a.highPassHz, 10.0, 300.0) : 0.0;
            a.highPassOrder = a.highPassOrder >= 4 ? 4 : 2;
            for (auto& e : a.eq)
            {
                e.frequency = std::clamp (e.frequency, 20.0, std::min (20000.0, sr * 0.45));
                e.gainDb = std::clamp (e.gainDb, -12.0, 12.0);
                e.q = std::clamp (e.q, 0.1, 10.0);
            }
            a.crossoverLowHz = std::clamp (a.crossoverLowHz, 40.0, 1000.0);
            a.crossoverHighHz = std::clamp (a.crossoverHighHz, a.crossoverLowHz * 2.0, std::min (16000.0, sr * 0.4));
            for (auto& b : a.bands)
                clampComp (b);
            for (auto& w : a.bandWidth)
                w = std::clamp (w, 0.0, 2.0);
            clampComp (a.glue);
            a.glueSidechainHz = a.glueSidechainHz > 0.0 ? std::clamp (a.glueSidechainHz, 20.0, 500.0) : 0.0;
            a.saturationDriveDb = std::clamp (a.saturationDriveDb, 0.0, 18.0);
            a.saturationMix = std::clamp (a.saturationMix, 0.0, 1.0);
            a.width = std::clamp (a.width, 0.0, 2.0);
            a.monoBassHz = a.monoBassHz > 0.0 ? std::clamp (a.monoBassHz, 40.0, 300.0) : 0.0;
            a.lookaheadMs = std::clamp (a.lookaheadMs, 0.5, 10.0);
            a.releaseMs = a.releaseMs > 0.0 ? std::clamp (a.releaseMs, 10.0, 2000.0) : 0.0;
            return a;
        }
    }

    bool process (const float* const* input, int numChannels, std::size_t length, double sr, const Settings& raw,
                  const std::vector<double>* matchDb, Buffers& out, Report* report, const std::function<bool (double)>& progress)
    {
        out.clear();
        if (input == nullptr || numChannels < 1 || length == 0 || sr < 8000.0)
            return false;
        Settings s = raw;
        s.lowDb = std::clamp (s.lowDb, -6.0, 6.0);
        s.lowMidDb = std::clamp (s.lowMidDb, -6.0, 6.0);
        s.presenceDb = std::clamp (s.presenceDb, -6.0, 6.0);
        s.airDb = std::clamp (s.airDb, -6.0, 6.0);
        s.matchAmount = std::clamp (s.matchAmount, 0.0, 1.0);
        s.multiband = std::clamp (s.multiband, 0.0, 1.0);
        s.glue = std::clamp (s.glue, 0.0, 1.0);
        s.warmth = std::clamp (s.warmth, 0.0, 1.0);
        s.width = std::clamp (s.width, 0.0, 2.0);
        s.monoBassHz = s.monoBassHz > 0.0 ? std::clamp (s.monoBassHz, 40.0, 300.0) : 0.0;
        s.highPassHz = s.highPassHz > 0.0 ? std::clamp (s.highPassHz, 10.0, 200.0) : 0.0;
        s.targetLufs = std::clamp (s.targetLufs, -30.0, -5.0);
        s.ceilingDbTp = std::clamp (s.ceilingDbTp, -6.0, 0.0);

        const auto channels = static_cast<size_t> (std::min (numChannels, 2));
        Report r;
        Stages st { progress };
        {
            double range = 0.0;
            measure (input, static_cast<int> (channels), length, sr, r.inLufs, r.inTruePeak, range);
            r.inRange = range;
        }

        Buffers work (channels);
        for (size_t c = 0; c < channels; ++c)
            work[c].assign (input[c], input[c] + length);

        // Parámetros de cada etapa (los del modo avanzado o los que salen de los mandos sencillos)
        Advanced a = s.advanced.enabled ? sanitize (s.advanced, sr) : sanitize (advancedFromSimple (s), sr);

        st.begin (0.0, 0.05);
        if (a.highPassHz > 0.0)
            highPass (work, sr, a.highPassHz, a.highPassOrder);
        if (! st.report (1.0)) return false;

        st.begin (0.05, 0.2);
        if (matchDb != nullptr && matchDb->size() == static_cast<size_t> (numBands) && s.matchAmount > 0.0)
            if (! matchEq (work, sr, *matchDb, s.matchAmount, st))
                return false;
        equalizer (work, sr, a.eq);

        st.begin (0.2, 0.4);
        bool anyBand = false, anyWidth = false;
        for (size_t k = 0; k < 3; ++k)
        {
            anyBand = anyBand || a.bands[k].enabled || std::abs (a.bands[k].makeupDb) > 0.001;
            anyWidth = anyWidth || std::abs (a.bandWidth[k] - 1.0) > 0.001;
        }
        if ((anyBand || (anyWidth && channels == 2)) && ! multiband (work, sr, a, r.bandMaxDb, st))
            return false;
        st.begin (0.4, 0.5);
        if (a.glue.enabled && ! glueCompressor (work, sr, a.glue, a.glueSidechainHz, r.glueMaxDb, st))
            return false;
        st.begin (0.5, 0.6);
        if (a.saturationDriveDb > 0.0 && a.saturationMix > 0.0 && ! saturate (work, a.saturationDriveDb, a.saturationMix, st))
            return false;
        stereo (work, sr, a.width, a.monoBassHz);
        r.effective = a;

        // Volumen final: varias pasadas hasta la sonoridad pedida (y el techo de pico real)
        const double preLufs = integratedOf (work, sr);
        double gainDb = 0.0;
        if (s.normalize && preLufs > -70.0)
            gainDb = std::clamp (s.targetLufs - preLufs, -30.0, 24.0);
        double ceiling = s.ceilingDbTp;
        const auto peaks = truePeaks (work);
        s.clipDb = std::clamp (s.advanced.enabled ? s.advanced.clipDb : s.clipDb, 0.0, 12.0);
        s.maxReductionDb = std::clamp (s.maxReductionDb, 0.0, 24.0);
        const double highestDb = gainToDb (static_cast<double> (*std::max_element (peaks.begin(), peaks.end())));
        const bool clipping = s.clipDb > 0.0;
        Buffers clippedAudio;
        const int passes = s.normalize ? (clipping || s.maxReductionDb > 0.0 ? 10 : 6) : 2;
        for (int pass = 0; pass < passes; ++pass)
        {
            st.begin (0.6 + 0.35 * pass / passes, 0.6 + 0.35 * (pass + 1) / passes);
            // El recorte se lleva hasta clipDb del golpe más fuerte y el limitador, lo que quede por encima del techo
            const bool clipNow = clipping && highestDb + gainDb > ceiling;
            bool going = true;
            if (clipNow)
                going = clip (work, gainDb, std::max (ceiling, highestDb + gainDb - s.clipDb), clippedAudio, r.clipMaxDb, r.clippedPercent, st);
            else
                r.clipMaxDb = r.clippedPercent = 0.0;
            if (! going || ! limiter (clipNow ? clippedAudio : work, clipNow ? truePeaks (clippedAudio) : peaks, clipNow ? 0.0 : gainDb, ceiling,
                                      sr, a.lookaheadMs, a.releaseMs, out, r.limiterMaxDb, r.limiterAverageDb, st))
            {
                out.clear();
                return false;
            }
            // Se comprueba con el medidor de BS.1770 (el que usan las plataformas)
            bool done = true;
            double lufs = 0.0, peakDb = 0.0;
            measureBuffers (out, sr, lufs, peakDb, nullptr);
            if (peakDb > s.ceilingDbTp + 0.02)
            {
                ceiling -= peakDb - s.ceilingDbTp + 0.02;
                done = false;
            }
            if (s.maxReductionDb > 0.0 && r.limiterMaxDb > s.maxReductionDb + 0.05)
            {
                gainDb -= r.limiterMaxDb - s.maxReductionDb;
                r.reductionCapped = true;
                done = false;
            }
            else if (s.normalize && ! r.reductionCapped)
            {
                if (std::abs (s.targetLufs - lufs) > 0.05 && gainDb < 24.0)
                {
                    gainDb = std::min (24.0, gainDb + (s.targetLufs - lufs));
                    done = false;
                }
            }
            if (done)
                break;
        }
        st.begin (0.95, 1.0);
        measureBuffers (out, sr, r.outLufs, r.outTruePeak, &r.outRange);
        r.gainDb = gainDb;

        if (r.reductionCapped)
            r.warnings.push_back (clipping ? "El limitador ha llegado a su tope: el máster se queda por debajo de la sonoridad pedida. Para acercarse, más recorte o una mezcla con menos picos."
                                           : "El limitador ha llegado a su tope: el máster se queda por debajo de la sonoridad pedida. Para acercarse, prueba a recortar antes los picos.");
        else if (s.normalize && std::abs (s.targetLufs - r.outLufs) > 0.5)
            r.warnings.push_back ("No se ha podido llegar a la sonoridad pedida sin pasar el techo.");
        if (r.limiterAverageDb > 4.0)
            r.warnings.push_back ("El limitador trabaja mucho (más de 4 dB de media): puede sonar aplastado. Prueba un objetivo más bajo.");
        if (r.outRange > 0.0 && r.inRange > 0.0 && r.inRange - r.outRange > 5.0)
            r.warnings.push_back ("Se ha perdido bastante dinámica (rango de sonoridad).");
        if (r.inTruePeak > -0.1)
            r.warnings.push_back ("La mezcla original ya satura (pico real ≥ 0 dBTP): si puedes, expórtala con menos volumen.");
        if (report != nullptr)
            *report = r;
        st.report (1.0);
        return true;
    }

    void addDither (Buffers& audio, int bits, unsigned seed)
    {
        if (bits < 2 || bits > 24)
            return;
        std::mt19937 rng (seed);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        const float lsb = 1.0f / static_cast<float> (1 << (bits - 1));
        for (auto& c : audio)
            for (auto& v : c)
                v += (u (rng) - u (rng)) * lsb;
    }
}
