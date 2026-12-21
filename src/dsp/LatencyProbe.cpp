#include "dsp/LatencyProbe.h"
#include "dsp/Fft.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <random>
#include <thread>

namespace amt::dsp
{
    namespace
    {
        /** Correlación cruzada de 'x' con 'ref' para retardos 0..maxLag (FFT). */
        std::vector<double> crossCorrelate (const std::vector<float>& x, const std::vector<float>& ref, std::int64_t maxLag)
        {
            const int size = Fft::nextPowerOfTwo (static_cast<int> (x.size() + ref.size()));
            Fft fft (size);
            std::vector<std::complex<double>> a (static_cast<size_t> (size)), b (static_cast<size_t> (size));
            for (size_t i = 0; i < x.size(); ++i) a[i] = x[i];
            for (size_t i = 0; i < ref.size(); ++i) b[i] = ref[i];
            fft.forward (a);
            fft.forward (b);
            for (size_t i = 0; i < a.size(); ++i)
                a[i] = std::conj (a[i] * std::conj (b[i]));      // conj para la inversa con la directa
            fft.forward (a);
            std::vector<double> out (static_cast<size_t> (maxLag + 1));
            for (std::int64_t lag = 0; lag <= maxLag && lag < size; ++lag)
                out[static_cast<size_t> (lag)] = std::conj (a[static_cast<size_t> (lag)]).real() / size;
            return out;
        }
    }

    void LatencyProbe::start (double sampleRate, double maxLatencySeconds)
    {
        // Si había una medida en marcha, se espera a que el hilo de audio salga de process()
        // antes de tocar los vectores que lee (dura lo que un bloque como mucho).
        active.store (false);
        while (inProcess.load())
            std::this_thread::yield();
        const double sr = sampleRate > 0.0 ? sampleRate : 48000.0;
        burstLength = static_cast<int> (sr * 0.1);                       // 100 ms de ruido
        const auto gap = static_cast<std::int64_t> (sr * 0.4);
        burstStarts = { 0, gap, 2 * gap };
        const auto signalLength = burstStarts.back() + burstLength;
        maxLag = static_cast<std::int64_t> (sr * maxLatencySeconds);
        captureLength = signalLength + maxLag;

        // Ruido blanco fijo a -12 dBFS con bordes suaves (la misma señal cada vez)
        emitted.assign (static_cast<size_t> (signalLength), 0.0f);
        std::mt19937 rng (20261221u);
        std::uniform_real_distribution<float> dist (-1.0f, 1.0f);
        const int edge = std::max (1, burstLength / 20);
        for (const auto s : burstStarts)
            for (int i = 0; i < burstLength; ++i)
            {
                float w = 1.0f;
                if (i < edge) w = 0.5f - 0.5f * std::cos (std::numbers::pi_v<float> * static_cast<float> (i) / static_cast<float> (edge));
                if (burstLength - 1 - i < edge) w = std::min (w, 0.5f - 0.5f * std::cos (std::numbers::pi_v<float> * static_cast<float> (burstLength - 1 - i) / static_cast<float> (edge)));
                emitted[static_cast<size_t> (s + i)] = 0.25f * w * dist (rng);
            }

        captured.assign (maxChannels, std::vector<float> (static_cast<size_t> (captureLength), 0.0f));
        position = 0;
        numCaptured = 0;
        channelsSeen.store (0);
        finished.store (false);
        active.store (true, std::memory_order_release);
    }

    void LatencyProbe::process (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs, int numSamples) noexcept
    {
        if (! active.load (std::memory_order_acquire))
            return;
        // Orden secuencial (Dekker): o start() ve inProcess, o este hilo ve active = false
        inProcess.store (true);
        if (! active.load())
        {
            inProcess.store (false);
            return;
        }
        struct Leave { std::atomic<bool>& flag; ~Leave() { flag.store (false); } } leave { inProcess };
        const int channels = std::min (numInputs, maxChannels);
        channelsSeen.store (std::max (channelsSeen.load (std::memory_order_relaxed), channels), std::memory_order_relaxed);
        for (int i = 0; i < numSamples && position < captureLength; ++i, ++position)
        {
            const float s = position < static_cast<std::int64_t> (emitted.size()) ? emitted[static_cast<size_t> (position)] : 0.0f;
            for (int ch = 0; ch < numOutputs; ++ch)
                if (outputs != nullptr && outputs[ch] != nullptr)
                    outputs[ch][i] += s;
            for (int ch = 0; ch < channels; ++ch)
                if (inputs != nullptr && inputs[ch] != nullptr)
                    captured[static_cast<size_t> (ch)][static_cast<size_t> (position)] = inputs[ch][i];
        }
        if (position >= captureLength)
        {
            active.store (false, std::memory_order_release);
            finished.store (true, std::memory_order_release);
        }
    }

    LatencyProbe::Result LatencyProbe::analyse() const
    {
        Result best;
        best.problem = "No ha llegado nada por las entradas.";
        const int channels = std::min (channelsSeen.load(), maxChannels);
        if (! finished.load() || channels <= 0)
        {
            best.problem = channels <= 0 ? "El dispositivo no tiene entradas activas." : "La medida no ha terminado.";
            return best;
        }

        for (int ch = 0; ch < channels; ++ch)
        {
            const auto& x = captured[static_cast<size_t> (ch)];
            float peak = 0.0f;
            for (const float v : x)
                peak = std::max (peak, std::abs (v));
            const double levelDb = 20.0 * std::log10 (std::max (static_cast<double> (peak), 1.0e-10));
            if (levelDb < -60.0)
            {
                if (best.channel < 0)
                    best.levelDb = std::max (best.levelDb, levelDb);
                continue;
            }

            const auto corr = crossCorrelate (x, emitted, maxLag);
            size_t at = 0;
            for (size_t i = 1; i < corr.size(); ++i)
                if (corr[i] > corr[at])
                    at = i;
            // Pico frente al ruido de la correlación (lejos del pico)
            double sum = 0.0;
            int count = 0;
            const auto guard = static_cast<size_t> (std::max (32, burstLength / 50));
            for (size_t i = 0; i < corr.size(); ++i)
                if (i + guard < at || i > at + guard)
                {
                    sum += corr[i] * corr[i];
                    ++count;
                }
            const double noise = count > 0 ? std::sqrt (sum / count) : 0.0;
            const double confidence = noise > 0.0 ? corr[at] / noise : 0.0;
            if (corr[at] > 0.0 && confidence > best.confidence)
            {
                best.confidence = confidence;
                best.latencySamples = static_cast<std::int64_t> (at);
                best.channel = ch;
                best.levelDb = levelDb;
            }
        }

        if (best.channel < 0)
        {
            best.problem = "Lo que ha vuelto por las entradas es demasiado flojo. Sube el volumen o conecta el cable.";
            return best;
        }
        if (best.confidence < 8.0)
        {
            best.problem = "No se ha reconocido la señal de prueba: hay demasiado ruido o no es la misma señal. Usa un cable de la salida a la entrada.";
            return best;
        }
        best.ok = true;
        best.problem = "";
        return best;
    }
}
