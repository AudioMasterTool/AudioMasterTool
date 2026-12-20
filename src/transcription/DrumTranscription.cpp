#include "transcription/DrumTranscription.h"

#include "dsp/DrumSynth.h"
#include "dsp/Fft.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <numeric>

namespace amt::transcription
{
    namespace
    {
        constexpr double hopSeconds = 0.005;
        constexpr double windowSeconds = 0.046;
        constexpr double lowestHz = 30.0;
        constexpr double highestHz = 16000.0;
        constexpr int numBands = 48;
        constexpr int numFree = 2;                   // componentes libres (toms, restos)
        constexpr int numComponents = numDrumComponents + numFree;
        constexpr int iterations = 50;
        constexpr int riseLag = 2;                   // la subida se mide frente a 10 ms antes
        constexpr double medianSeconds = 0.1;
        constexpr int peakHalfWidth = 3;             // un pico manda en ±15 ms
        constexpr int coincidence = 3;               // ±15 ms: el mismo instante
        constexpr double timeOffsetSeconds = 0.015;   // la subida llega antes que el golpe (ventana de 46 ms)
        constexpr double pi = 3.14159265358979323846;

        // ---------------------------------------------------------------------------------
        /** Espectrograma (magnitud) en bandas logarítmicas: bandas × tramas, por filas. */
        struct BandSpectrogram
        {
            int bands = 0;
            int frames = 0;
            double framesPerSecond = 0.0;
            std::vector<float> data;          // data[band * frames + frame]
            std::vector<float> hatDb, lowDb, noiseDb, totalDb;
        };

        BandSpectrogram bandSpectrogram (const float* mono, std::size_t length, double sampleRate,
                                         const std::function<bool (double)>& keepGoing, double progressFrom, double progressTo)
        {
            BandSpectrogram out;
            const int hop = std::max (1, static_cast<int> (std::lround (sampleRate * hopSeconds)));
            const int fftSize = dsp::Fft::nextPowerOfTwo (static_cast<int> (std::ceil (sampleRate * windowSeconds)));
            const int bins = fftSize / 2 + 1;
            const double binHz = sampleRate / fftSize;
            const double top = std::min (highestHz, sampleRate * 0.49);

            // Banda de cada bin (por su frecuencia central); se quitan las bandas sin bins
            std::vector<int> bandOfBin (static_cast<size_t> (bins), -1);
            std::vector<int> used (numBands, 0);
            for (int k = 1; k < bins; ++k)
            {
                const double hz = k * binHz;
                if (hz < lowestHz || hz > top)
                    continue;
                const int b = std::clamp (static_cast<int> (std::floor (numBands * std::log (hz / lowestHz) / std::log (highestHz / lowestHz))), 0, numBands - 1);
                bandOfBin[static_cast<size_t> (k)] = b;
                used[static_cast<size_t> (b)] = 1;
            }
            std::vector<int> compact (numBands, -1);
            for (int b = 0; b < numBands; ++b)
                if (used[static_cast<size_t> (b)] != 0)
                    compact[static_cast<size_t> (b)] = out.bands++;
            for (auto& b : bandOfBin)
                if (b >= 0)
                    b = compact[static_cast<size_t> (b)];
            const int hatFirstBin = static_cast<int> (std::ceil (6000.0 / binHz));
            const int hatLastBin = std::min (bins - 1, static_cast<int> (std::floor (top / binHz)));
            const int lowFirstBin = std::max (1, static_cast<int> (std::ceil (30.0 / binHz)));
            const int lowLastBin = std::max (lowFirstBin, static_cast<int> (std::floor (150.0 / binHz)));
            const int noiseFirstBin = static_cast<int> (std::ceil (1000.0 / binHz));
            const int noiseLastBin = std::min (bins - 1, static_cast<int> (std::floor (std::min (6000.0, top) / binHz)));

            out.frames = static_cast<int> (length / static_cast<std::size_t> (hop)) + 1;
            out.framesPerSecond = sampleRate / hop;
            out.data.assign (static_cast<size_t> (out.bands) * static_cast<size_t> (out.frames), 0.0f);
            out.hatDb.assign (static_cast<size_t> (out.frames), -120.0f);
            out.lowDb.assign (static_cast<size_t> (out.frames), -120.0f);
            out.noiseDb.assign (static_cast<size_t> (out.frames), -120.0f);
            out.totalDb.assign (static_cast<size_t> (out.frames), -120.0f);

            dsp::Fft fft (fftSize);
            std::vector<double> window (static_cast<size_t> (fftSize)), frame (static_cast<size_t> (fftSize)), mags;
            for (int i = 0; i < fftSize; ++i)
                window[static_cast<size_t> (i)] = 0.5 - 0.5 * std::cos (2.0 * pi * i / fftSize);
            const double norm = 4.0 / fftSize;   // una senoide de amplitud 1 → magnitud ≈ 1

            for (int t = 0; t < out.frames; ++t)
            {
                if (keepGoing && (t & 1023) == 0
                    && ! keepGoing (progressFrom + (progressTo - progressFrom) * t / out.frames))
                    return {};
                const auto centre = static_cast<std::int64_t> (t) * hop;
                for (int i = 0; i < fftSize; ++i)
                {
                    const auto s = centre - fftSize / 2 + i;
                    frame[static_cast<size_t> (i)] = (s >= 0 && s < static_cast<std::int64_t> (length))
                                                         ? mono[static_cast<size_t> (s)] * window[static_cast<size_t> (i)] : 0.0;
                }
                fft.magnitudes (frame, mags);
                double hat = 0.0, low = 0.0, noise = 0.0, total = 0.0;
                for (int k = 1; k < bins; ++k)
                {
                    const double m = mags[static_cast<size_t> (k)] * norm;
                    total += m * m;
                    if (k >= hatFirstBin && k <= hatLastBin)
                        hat += m * m;
                    if (k >= lowFirstBin && k <= lowLastBin)
                        low += m * m;
                    if (k >= noiseFirstBin && k <= noiseLastBin)
                        noise += m * m;
                    const int b = bandOfBin[static_cast<size_t> (k)];
                    if (b >= 0)
                        out.data[static_cast<size_t> (b) * static_cast<size_t> (out.frames) + static_cast<size_t> (t)] += static_cast<float> (m);
                }
                out.hatDb[static_cast<size_t> (t)] = static_cast<float> (10.0 * std::log10 (hat + 1.0e-12));
                out.lowDb[static_cast<size_t> (t)] = static_cast<float> (10.0 * std::log10 (low + 1.0e-12));
                out.noiseDb[static_cast<size_t> (t)] = static_cast<float> (10.0 * std::log10 (noise + 1.0e-12));
                out.totalDb[static_cast<size_t> (t)] = static_cast<float> (10.0 * std::log10 (total + 1.0e-12));
            }
            return out;
        }

        // ---------------------------------------------------------------------------------
        /**
            Plantilla (espectro en bandas, suma 1) de unos sonidos del kit sintetizado: media
            de los tres estilos, con las tramas del ataque (las primeras 60 ms).
        */
        std::vector<float> templateFor (std::initializer_list<dsp::DrumSound> sounds, double sampleRate, int expectedBands)
        {
            std::vector<float> sum (static_cast<size_t> (expectedBands), 0.0f);
            for (auto sound : sounds)
                for (auto style : { dsp::KitStyle::acoustic, dsp::KitStyle::tr808, dsp::KitStyle::tr909 })
                {
                    auto audio = dsp::synthesiseDrum (sound, style, sampleRate);
                    std::vector<float> padded (static_cast<size_t> (sampleRate * 0.05), 0.0f);
                    padded.insert (padded.end(), audio.begin(), audio.end());
                    const auto spec = bandSpectrogram (padded.data(), padded.size(), sampleRate, {}, 0.0, 1.0);
                    if (spec.bands != expectedBands)
                        continue;
                    const int first = static_cast<int> (std::lround (0.05 * spec.framesPerSecond));
                    const int last = std::min (spec.frames, first + static_cast<int> (std::lround (0.06 * spec.framesPerSecond)));
                    std::vector<float> one (static_cast<size_t> (spec.bands), 0.0f);
                    for (int t = first; t < last; ++t)
                        for (int b = 0; b < spec.bands; ++b)
                            one[static_cast<size_t> (b)] += spec.data[static_cast<size_t> (b) * static_cast<size_t> (spec.frames) + static_cast<size_t> (t)];
                    const float total = std::accumulate (one.begin(), one.end(), 0.0f);
                    if (total > 0.0f)
                        for (int b = 0; b < spec.bands; ++b)
                            sum[static_cast<size_t> (b)] += one[static_cast<size_t> (b)] / total;
                }
            const float total = std::accumulate (sum.begin(), sum.end(), 0.0f);
            for (auto& v : sum)
                v = total > 0.0f ? v / total + 1.0e-4f : 1.0f / static_cast<float> (expectedBands);
            const float again = std::accumulate (sum.begin(), sum.end(), 0.0f);
            for (auto& v : sum)
                v /= again;
            return sum;
        }

        /** Plantillas fijas por frecuencia de muestreo y número de bandas (se calculan una vez). */
        std::vector<std::vector<float>> drumTemplates (double sampleRate, int bands)
        {
            static std::mutex lock;
            static double cachedRate = 0.0;
            static int cachedBands = 0;
            static std::vector<std::vector<float>> cached;
            const std::scoped_lock guard (lock);
            if (cachedRate != sampleRate || cachedBands != bands)
            {
                cached.clear();
                cached.push_back (templateFor ({ dsp::DrumSound::kick }, sampleRate, bands));
                cached.push_back (templateFor ({ dsp::DrumSound::snare, dsp::DrumSound::clap }, sampleRate, bands));
                cached.push_back (templateFor ({ dsp::DrumSound::hatClosed, dsp::DrumSound::hatPedal }, sampleRate, bands));
                cached.push_back (templateFor ({ dsp::DrumSound::crash, dsp::DrumSound::ride }, sampleRate, bands));
                cachedRate = sampleRate;
                cachedBands = bands;
            }
            return cached;   // copia: otro hilo puede recalcular la caché
        }

        // ---------------------------------------------------------------------------------
        float robustScale (const std::vector<float>& v)
        {
            if (v.empty())
                return 0.0f;
            std::vector<float> sorted (v);
            const auto k = static_cast<size_t> (0.995 * static_cast<double> (sorted.size() - 1));
            std::nth_element (sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t> (k), sorted.end());
            return sorted[k];
        }

        std::vector<float> slidingMedian (const std::vector<float>& v, int half)
        {
            const int n = static_cast<int> (v.size());
            std::vector<float> out (v.size(), 0.0f), window;
            window.reserve (static_cast<size_t> (2 * half + 1));
            for (int t = 0; t < n; ++t)
            {
                window.assign (v.begin() + std::max (0, t - half), v.begin() + std::min (n, t + half + 1));
                const auto mid = window.begin() + static_cast<std::ptrdiff_t> (window.size() / 2);
                std::nth_element (window.begin(), mid, window.end());
                out[static_cast<size_t> (t)] = *mid;
            }
            return out;
        }

        struct Peak { int frame; float value; };

        /**
            Picos por encima del umbral adaptativo. Dos picos más cerca que minGap son el mismo
            golpe (en el primero, con la subida del mayor). Un pico que llega sin que la activación haya bajado desde el anterior (en
            menos de 150 ms) es el mismo golpe que sigue creciendo, no uno nuevo.
        */
        std::vector<Peak> pickPeaks (const std::vector<float>& odf, const std::vector<float>& level, const std::vector<float>& median,
                                     float delta, float floor, int minGap, int sameHitFrames)
        {
            std::vector<Peak> peaks;
            const int n = static_cast<int> (odf.size());
            for (int t = 0; t < n; ++t)
            {
                const float v = odf[static_cast<size_t> (t)];
                if (v <= floor || v <= median[static_cast<size_t> (t)] + delta)
                    continue;
                bool isMax = true;
                for (int k = 1; k <= peakHalfWidth && isMax; ++k)
                {
                    if (t - k >= 0 && odf[static_cast<size_t> (t - k)] >= v)
                        isMax = false;
                    if (t + k < n && odf[static_cast<size_t> (t + k)] > v)
                        isMax = false;
                }
                if (! isMax)
                    continue;
                if (! peaks.empty() && t - peaks.back().frame < minGap)
                {
                    // El mismo golpe: empieza en la primera subida y cuenta la más fuerte
                    peaks.back().value = std::max (peaks.back().value, v);
                    continue;
                }
                if (! peaks.empty() && t - peaks.back().frame < sameHitFrames)
                {
                    // ¿Bajó la activación después del máximo del golpe anterior?
                    const int from = peaks.back().frame;
                    float top = 0.0f;
                    for (int f = from; f <= t; ++f)
                        top = std::max (top, level[static_cast<size_t> (f)]);
                    float after = top;
                    bool seenTop = false;
                    for (int f = from; f <= t; ++f)
                    {
                        const float l = level[static_cast<size_t> (f)];
                        if (! seenTop) { if (l >= top) seenTop = true; continue; }
                        after = std::min (after, l);
                    }
                    if (after > 0.8f * top)
                    {
                        // El golpe sigue: cuenta su subida más fuerte. Si la primera era solo un
                        // repunte pequeño (umbral bajo), el golpe empieza en la nueva.
                        if (v > 4.0f * peaks.back().value)
                            peaks.back() = { t, v };
                        else
                            peaks.back().value = std::max (peaks.back().value, v);
                        continue;
                    }
                }
                peaks.push_back ({ t, v });
            }
            return peaks;
        }

        /** Primer pico entre frame - coincidence y frame + after. */
        const Peak* peakNear (const std::vector<Peak>& peaks, int frame, int after = coincidence)
        {
            auto it = std::lower_bound (peaks.begin(), peaks.end(), frame - coincidence,
                                        [] (const Peak& p, int f) { return p.frame < f; });
            return it != peaks.end() && it->frame <= frame + after ? &*it : nullptr;
        }
    }

    int drumClassNote (DrumClass c) noexcept
    {
        switch (c)
        {
            case DrumClass::kick:      return 36;
            case DrumClass::snare:     return 38;
            case DrumClass::hatClosed: return 42;
            case DrumClass::hatOpen:   return 46;
            case DrumClass::crash:     return 49;
        }
        return 36;
    }

    const char* drumClassName (DrumClass c) noexcept
    {
        switch (c)
        {
            case DrumClass::kick:      return "Bombo";
            case DrumClass::snare:     return "Caja";
            case DrumClass::hatClosed: return "Charles cerrado";
            case DrumClass::hatOpen:   return "Charles abierto";
            case DrumClass::crash:     return "Plato";
        }
        return "";
    }

    // =====================================================================================
    DrumActivations analyseDrums (const float* mono, std::size_t length, double sampleRate,
                                  const std::function<bool (double)>& keepGoing)
    {
        DrumActivations a;
        if (mono == nullptr || length == 0 || sampleRate < 8000.0)
            return a;

        auto spec = bandSpectrogram (mono, length, sampleRate, keepGoing, 0.0, 0.3);
        if (spec.frames <= 0 || spec.bands <= 0)
            return a;
        const int F = spec.bands;
        const int T = spec.frames;
        const auto fixed = drumTemplates (sampleRate, F);
        a.frames = T;
        a.framesPerSecond = spec.framesPerSecond;
        const int half = static_cast<int> (std::lround (medianSeconds * a.framesPerSecond));

        // V normalizada (media 1): las tolerancias no dependen del volumen
        auto& V = spec.data;
        const double mean = std::accumulate (V.begin(), V.end(), 0.0) / static_cast<double> (V.size());
        if (mean <= 1.0e-9)
        {
            for (int k = 0; k < numDrumComponents; ++k)
            {
                a.odf[static_cast<size_t> (k)].assign (static_cast<size_t> (T), 0.0f);
                a.level[static_cast<size_t> (k)].assign (static_cast<size_t> (T), 0.0f);
                a.median[static_cast<size_t> (k)].assign (static_cast<size_t> (T), 0.0f);
                a.scale[static_cast<size_t> (k)] = 1.0f;
            }
            a.hatEnergy = std::move (spec.hatDb);
            a.lowEnergy = std::move (spec.lowDb);
        a.noiseEnergy = std::move (spec.noiseDb);
            a.noiseEnergy = std::move (spec.noiseDb);
            a.totalEnergy = std::move (spec.totalDb);
            return a;
        }
        for (auto& v : V)
            v = static_cast<float> (v / mean);

        // Plantillas: 4 fijas (semiadaptativas) + libres (graves-medios y plana). W[f * K + k]
        const auto at = [] (int f, int k) { return static_cast<size_t> (f * numComponents + k); };
        std::vector<float> W (static_cast<size_t> (F * numComponents));
        for (int f = 0; f < F; ++f)
        {
            for (int k = 0; k < numDrumComponents; ++k)
                W[at (f, k)] = fixed[static_cast<size_t> (k)][static_cast<size_t> (f)];
            const double x = (f + 0.5) / F;   // 0..1 en escala logarítmica de frecuencia
            W[at (f, numDrumComponents)] = static_cast<float> (std::exp (-std::pow ((x - 0.35) / 0.12, 2.0)) + 0.01);
            W[at (f, numDrumComponents + 1)] = 1.0f;
        }
        for (int k = numDrumComponents; k < numComponents; ++k)
        {
            double sum = 0.0;
            for (int f = 0; f < F; ++f) sum += W[at (f, k)];
            for (int f = 0; f < F; ++f) W[at (f, k)] = static_cast<float> (W[at (f, k)] / sum);
        }
        const auto Winit = W;

        const auto T_ = static_cast<size_t> (T);
        std::vector<float> H (static_cast<size_t> (numComponents) * T_, 1.0f / numComponents);   // H[k * T + t]
        std::vector<float> R (static_cast<size_t> (F) * T_);
        std::vector<double> acc (T_), numer (static_cast<size_t> (F * numComponents)), hSum (static_cast<size_t> (numComponents));
        constexpr float eps = 1.0e-9f;

        auto computeRatio = [&]
        {
            for (int f = 0; f < F; ++f)
            {
                const float* w = &W[at (f, 0)];
                const float* v = &V[static_cast<size_t> (f) * T_];
                float* r = &R[static_cast<size_t> (f) * T_];
                for (size_t t = 0; t < T_; ++t)
                {
                    float wh = eps;
                    for (int k = 0; k < numComponents; ++k)
                        wh += w[k] * H[static_cast<size_t> (k) * T_ + t];
                    r[t] = v[t] / wh;
                }
            }
        };

        for (int iter = 0; iter < iterations; ++iter)
        {
            if (keepGoing && ! keepGoing (0.3 + 0.65 * iter / iterations))
                return {};

            // H ← H · (Wᵀ R) / (Wᵀ 1), con R = V / (WH); las columnas de W suman 1
            computeRatio();
            for (int k = 0; k < numComponents; ++k)
            {
                float* h = &H[static_cast<size_t> (k) * T_];
                std::fill (acc.begin(), acc.end(), 0.0);
                double wSum = 0.0;
                for (int f = 0; f < F; ++f)
                {
                    const float w = W[at (f, k)];
                    wSum += w;
                    const float* r = &R[static_cast<size_t> (f) * T_];
                    for (size_t t = 0; t < T_; ++t)
                        acc[t] += w * r[t];
                }
                for (size_t t = 0; t < T_; ++t)
                    h[t] = static_cast<float> (h[t] * acc[t] / std::max (1.0e-12, wSum));
            }

            // W ← W · (R Hᵀ) / (1 Hᵀ); las fijas se acercan poco a poco a lo aprendido (semiadaptativo)
            computeRatio();
            for (int k = 0; k < numComponents; ++k)
            {
                const float* h = &H[static_cast<size_t> (k) * T_];
                hSum[static_cast<size_t> (k)] = std::accumulate (h, h + T, 0.0);
                for (int f = 0; f < F; ++f)
                {
                    const float* r = &R[static_cast<size_t> (f) * T_];
                    double sum = 0.0;
                    for (size_t t = 0; t < T_; ++t)
                        sum += r[t] * h[t];
                    numer[at (f, k)] = sum;
                }
            }
            const double progress = static_cast<double> (iter + 1) / iterations;
            const auto adapt = static_cast<float> (0.5 * progress * progress);   // peso de lo aprendido en las fijas
            for (int k = 0; k < numComponents; ++k)
            {
                double sum = 0.0;
                for (int f = 0; f < F; ++f)
                {
                    auto& w = W[at (f, k)];
                    w = static_cast<float> (w * numer[at (f, k)] / std::max (1.0e-12, hSum[static_cast<size_t> (k)]));
                    sum += w;
                }
                for (int f = 0; f < F; ++f)
                {
                    auto& w = W[at (f, k)];
                    w = sum > 0.0 ? static_cast<float> (w / sum) : Winit[at (f, k)];
                    if (k < numDrumComponents)
                        w = (1.0f - adapt) * Winit[at (f, k)] + adapt * w;
                }
            }
        }

        // Subida de cada activación (raíz: comprime sin aplastar los golpes suaves)
        for (int k = 0; k < numDrumComponents; ++k)
        {
            const float* h = &H[static_cast<size_t> (k) * T_];
            auto& level = a.level[static_cast<size_t> (k)];
            level.resize (T_);
            for (size_t t = 0; t < T_; ++t)
                level[t] = std::sqrt (h[t]);
            auto& odf = a.odf[static_cast<size_t> (k)];
            odf.assign (T_, 0.0f);
            for (int t = riseLag; t < T; ++t)
                odf[static_cast<size_t> (t)] = std::max (0.0f, level[static_cast<size_t> (t)] - level[static_cast<size_t> (t - riseLag)]);
            a.scale[static_cast<size_t> (k)] = std::max (1.0e-6f, robustScale (odf));
            a.median[static_cast<size_t> (k)] = slidingMedian (odf, half);
        }
        // Un instrumento que no suena en la grabación tendría una escala diminuta y sus restos
        // parecerían golpes: ninguna escala baja del 60 % de la mediana de las otras
        {
            const auto raw = a.scale;
            for (int k = 0; k < numDrumComponents; ++k)
            {
                std::vector<float> others;
                for (int j = 0; j < numDrumComponents; ++j)
                    if (j != k)
                        others.push_back (raw[static_cast<size_t> (j)]);
                std::nth_element (others.begin(), others.begin() + 1, others.end());
                a.scale[static_cast<size_t> (k)] = std::max (raw[static_cast<size_t> (k)], 0.6f * others[1]);
            }
        }
        a.hatEnergy = std::move (spec.hatDb);
        a.lowEnergy = std::move (spec.lowDb);
        a.noiseEnergy = std::move (spec.noiseDb);
        a.totalEnergy = std::move (spec.totalDb);
        if (keepGoing)
            keepGoing (1.0);
        return a;
    }

    // =====================================================================================
    std::vector<DrumHit> decodeDrums (const DrumActivations& a, const DrumDecodeOptions& options)
    {
        std::vector<DrumHit> hits;
        if (a.frames <= 0 || a.framesPerSecond <= 0.0 || a.totalEnergy.size() != static_cast<size_t> (a.frames))
            return hits;
        const double s = std::clamp (options.sensitivity, 0.0, 1.0);
        const auto delta = static_cast<float> (0.42 - 0.32 * s);   // en unidades de la escala de cada activación
        const int minGap = std::max (1, static_cast<int> (std::lround (options.minGapMs / 1000.0 * a.framesPerSecond)));
        const int sameHit = static_cast<int> (std::lround (0.15 * a.framesPerSecond));

        // Las últimas tramas no tienen una ventana completa: ahí no se buscan golpes
        const int lastFrame = a.frames - 1 - static_cast<int> (std::lround (windowSeconds * 0.5 * a.framesPerSecond));

        // Nada de golpes donde casi no suena nada
        const float loudest = *std::max_element (a.totalEnergy.begin(), a.totalEnergy.end());
        const float silenceDb = loudest - 45.0f;

        std::array<std::vector<Peak>, numDrumComponents> peaks;
        for (int k = 0; k < numDrumComponents; ++k)
        {
            const float scale = a.scale[static_cast<size_t> (k)];
            auto found = pickPeaks (a.odf[static_cast<size_t> (k)], a.level[static_cast<size_t> (k)], a.median[static_cast<size_t> (k)],
                                    delta * scale, 0.1f * scale, minGap, sameHit);
            found.erase (std::remove_if (found.begin(), found.end(), [&] (const Peak& p)
            {
                if (p.frame > lastFrame)
                    return true;
                float e = -120.0f;
                for (int d = 0; d <= 4 && p.frame + d < a.frames; ++d)
                    e = std::max (e, a.totalEnergy[static_cast<size_t> (p.frame + d)]);
                return e < silenceDb;
            }), found.end());
            peaks[static_cast<size_t> (k)] = std::move (found);
        }

        // Lo que una plantilla no explica del todo se escapa un poco a otra: un pico
        // pequeño a la vez que uno grande de otro componente es casi siempre ese reflejo
        auto relative = [&] (int k, const Peak& p) { return p.value / a.scale[static_cast<size_t> (k)]; };
        // El máximo de la subida del bombo puede llegar hasta 45 ms después del clic
        const int kickLate = static_cast<int> (std::lround (0.045 * a.framesPerSecond));
        auto dropEchoes = [&] (int k, std::initializer_list<int> sources, float ratio)
        {
            auto& list = peaks[static_cast<size_t> (k)];
            list.erase (std::remove_if (list.begin(), list.end(), [&] (const Peak& p)
            {
                for (int other : sources)
                    if (const auto* q = peakNear (peaks[static_cast<size_t> (other)], p.frame, other == componentKick ? kickLate : coincidence))
                        if (relative (k, p) < ratio * relative (other, *q))
                            return true;
                return false;
            }), list.end());
        };
        // Instante del golpe: donde empieza la subida (no su máximo), que llega antes
        for (int k = 0; k < numDrumComponents; ++k)
        {
            // El cuerpo del bombo puede crecer 20–30 ms después del clic: se busca más atrás
            const auto& odf = a.odf[static_cast<size_t> (k)];
            const float fraction = k == componentKick ? 0.2f : 0.5f;
            const int reach = k == componentKick ? 12 : 8;
            for (auto& p : peaks[static_cast<size_t> (k)])
            {
                int f = p.frame;
                while (f > 0 && p.frame - f < reach && odf[static_cast<size_t> (f - 1)] > fraction * p.value)
                    --f;
                p.frame = f;
            }
        }
        // Bombo de verdad: los graves suben de golpe (no el vaivén de un bajo que se cuela)
        {
            const int beforeFrames = static_cast<int> (std::lround (0.02 * a.framesPerSecond));
            auto& kicks = peaks[componentKick];
            kicks.erase (std::remove_if (kicks.begin(), kicks.end(), [&] (const Peak& p)
            {
                float after = -120.0f, noise = -120.0f;
                for (int d = 0; d <= 8 && p.frame + d < a.frames; ++d)
                {
                    after = std::max (after, a.lowEnergy[static_cast<size_t> (p.frame + d)]);
                    noise = std::max (noise, a.noiseEnergy[static_cast<size_t> (p.frame + d)]);
                }
                const float pre = a.lowEnergy[static_cast<size_t> (std::max (0, p.frame - beforeFrames))];
                // ...y mandan sobre 1–6 kHz (en una caja sola, su golpe grave queda por debajo del chasquido)
                return after - pre < 3.0f || after - noise < 3.0f;
            }), kicks.end());
        }

        // Caja de verdad: los bordones siguen sonando; el clic de un bombo (o un golpe seco
        // que la plantilla de caja explica a medias) se apaga en unos milisegundos
        {
            const int sustainFrames = static_cast<int> (std::lround (0.03 * a.framesPerSecond));
            const int baseFrames = static_cast<int> (std::lround (0.04 * a.framesPerSecond));
            const auto& level = a.level[componentSnare];
            auto& snares = peaks[componentSnare];
            snares.erase (std::remove_if (snares.begin(), snares.end(), [&] (const Peak& p)
            {
                int top = p.frame;
                for (int d = 0; d <= 6 && p.frame + d < a.frames; ++d)
                    if (level[static_cast<size_t> (p.frame + d)] > level[static_cast<size_t> (top)])
                        top = p.frame + d;
                const float base = level[static_cast<size_t> (std::max (0, p.frame - baseFrames))];
                const float later = level[static_cast<size_t> (std::min (a.frames - 1, top + sustainFrames))];
                const float rise = level[static_cast<size_t> (top)] - base;
                return rise <= 0.0f || (later - base) < 0.35f * rise;
            }), snares.end());
        }
        dropEchoes (componentSnare, { componentKick, componentHat }, 0.6f);
        // (El bombo que solo es el golpe grave de una caja ya lo quita la comprobación de graves)
        dropEchoes (componentHat, { componentKick, componentSnare }, 0.3f);
        dropEchoes (componentCymbal, { componentKick, componentSnare }, 0.6f);

        auto velocityOf = [&] (int k, const Peak& p)
        {
            return static_cast<float> (std::clamp (0.3 + 0.7 * relative (k, p) / 1.5, 0.15, 1.0));
        };
        auto timeOf = [&] (int frame) { return std::max (0.0, frame / a.framesPerSecond + timeOffsetSeconds); };

        for (const auto& p : peaks[componentKick])
            hits.push_back ({ timeOf (p.frame), DrumClass::kick, velocityOf (componentKick, p) });
        for (const auto& p : peaks[componentSnare])
            hits.push_back ({ timeOf (p.frame), DrumClass::snare, velocityOf (componentSnare, p) });

        // Golpes de agudos (charles y plato juntos): se clasifican por lo que tarda en apagarse
        // la energía de 6–16 kHz. El componente de plato de la NMF sirve sobre todo para que
        // los platos no ensucien la caja y el charles; sus picos fuertes cuentan como golpes.
        struct High { int frame; float velocity; bool cymbal; };
        std::vector<High> highs;
        for (const auto& p : peaks[componentHat])
            highs.push_back ({ p.frame, velocityOf (componentHat, p), false });
        for (const auto& p : peaks[componentCymbal])
            if (relative (componentCymbal, p) >= 0.5f)
                highs.push_back ({ p.frame, velocityOf (componentCymbal, p), true });
        std::sort (highs.begin(), highs.end(), [] (const High& x, const High& y) { return x.frame < y.frame; });
        {
            // Charles y plato a menos de 30 ms: el mismo golpe
            std::vector<High> merged;
            for (const auto& h : highs)
            {
                if (! merged.empty() && h.frame - merged.back().frame <= 2 * coincidence)
                {
                    merged.back().velocity = std::max (merged.back().velocity, h.velocity);
                    merged.back().cymbal = merged.back().cymbal || h.cymbal;
                    continue;
                }
                merged.push_back (h);
            }
            highs = std::move (merged);
        }

        // Siguiente golpe que tapa los agudos (ventana de 46 ms: se ve 23 ms antes)
        std::vector<int> covering;
        for (int k : { componentHat, componentCymbal, componentSnare })
            for (const auto& p : peaks[static_cast<size_t> (k)])
                covering.push_back (p.frame);
        std::sort (covering.begin(), covering.end());
        const int lookAhead = static_cast<int> (std::lround (windowSeconds * 0.5 * a.framesPerSecond));
        const int maxScan = static_cast<int> (std::lround (2.0 * a.framesPerSecond));
        const int before = static_cast<int> (std::lround (0.03 * a.framesPerSecond));
        // Nivel normal de un golpe de charles (los que no van con bombo ni caja): con el bombo,
        // si los agudos quedan muy por debajo, solo es el clic del bombo
        auto highPeakDb = [&] (int start)
        {
            float peakDb = -120.0f;
            for (int d = 0; d <= 6 && start + d < a.frames; ++d)
                peakDb = std::max (peakDb, a.hatEnergy[static_cast<size_t> (start + d)]);
            return peakDb;
        };
        float typicalHatDb = -1000.0f;
        {
            std::vector<float> levels;
            for (const auto& h : highs)
                if (! h.cymbal && peakNear (peaks[componentKick], h.frame, kickLate) == nullptr && peakNear (peaks[componentSnare], h.frame) == nullptr)
                    levels.push_back (highPeakDb (h.frame));
            if (levels.size() >= 4)
            {
                std::nth_element (levels.begin(), levels.begin() + static_cast<std::ptrdiff_t> (levels.size() / 2), levels.end());
                typicalHatDb = levels[levels.size() / 2];
            }
        }

        for (const auto& h : highs)
        {
            const int start = h.frame;
            if (highPeakDb (start) < typicalHatDb - 8.0f && peakNear (peaks[componentKick], start, kickLate) != nullptr)
                continue;
            float peakDb = -120.0f, preDb = -120.0f;
            for (int d = 0; d <= 6 && start + d < a.frames; ++d)
                peakDb = std::max (peakDb, a.hatEnergy[static_cast<size_t> (start + d)]);
            if (start - before >= 0)
                preDb = a.hatEnergy[static_cast<size_t> (start - before)];
            if (peakDb - preDb < 2.5f)
                continue;   // apenas sube: un vaivén de la cola de un plato, no un golpe
            // Objetivo: bajar 15 dB o la mitad de lo que subió (si suena sobre la cola de un plato)
            const float target = std::max (peakDb - 15.0f, preDb + 0.5f * (peakDb - preDb));
            const auto next = std::upper_bound (covering.begin(), covering.end(), start + std::max (2 * coincidence, lookAhead));
            const int limit = std::min ({ a.frames, start + maxScan, next != covering.end() ? *next - lookAhead : a.frames });
            int end = -1;
            for (int t = start + 2; t < limit; ++t)
                if (a.hatEnergy[static_cast<size_t> (t)] < target)
                {
                    end = t;
                    break;
                }
            double decay = 0.0;
            if (end >= 0)
                decay = (end - start) / a.framesPerSecond;
            else if (limit - start >= static_cast<int> (std::lround (0.08 * a.framesPerSecond)))
            {
                // Cortado antes de apagarse: se extrapola la caída que llevaba
                const double elapsed = (limit - 1 - start) / a.framesPerSecond;
                const double drop = std::max (0.1, static_cast<double> (peakDb - a.hatEnergy[static_cast<size_t> (limit - 1)]));
                decay = elapsed * (peakDb - target) / drop;
            }
            else
                decay = 0.05;   // sin sitio para medir: lo más probable es un charles cerrado

            // Con la caja a la vez, sus bordones alargan los agudos unos 250 ms
            const bool withSnare = peakNear (peaks[componentSnare], start) != nullptr;
            DrumClass type = DrumClass::hatClosed;
            if (options.cymbals && (decay >= 0.9 || (h.cymbal && decay >= 0.45)) && peakDb - preDb >= 6.0f)
                type = DrumClass::crash;
            else if (options.openHats && decay >= (withSnare ? 0.35 : 0.16))
                type = DrumClass::hatOpen;
            hits.push_back ({ timeOf (start), type, h.velocity });
        }

        std::sort (hits.begin(), hits.end(), [] (const DrumHit& x, const DrumHit& y)
        {
            return x.time != y.time ? x.time < y.time : static_cast<int> (x.type) < static_cast<int> (y.type);
        });
        return hits;
    }

    std::array<int, numDrumClasses> countDrumHits (const std::vector<DrumHit>& hits) noexcept
    {
        std::array<int, numDrumClasses> counts {};
        for (const auto& h : hits)
            ++counts[static_cast<size_t> (h.type)];
        return counts;
    }
}
