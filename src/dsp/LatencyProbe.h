#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace amt::dsp
{
    /**
        Mide la latencia de ida y vuelta del equipo: suena una señal de prueba (tres ráfagas
        de ruido) por las salidas y se graba lo que vuelve por las entradas (con un cable de
        una salida a una entrada, o el micrófono delante del altavoz). La correlación cruzada
        dice cuántas muestras tarda en volver.

        Hilos: start() y analyse() en la interfaz; process() en el de audio, sin reservar
        memoria ni bloquear.
    */
    class LatencyProbe
    {
    public:
        static constexpr int maxChannels = 8;

        struct Result
        {
            bool ok = false;
            std::int64_t latencySamples = 0;     // ida y vuelta
            int channel = -1;                    // entrada donde se encontró
            double levelDb = -200.0;             // nivel de lo que volvió (pico, dBFS)
            double confidence = 0.0;             // pico de la correlación frente al ruido (veces)
            const char* problem = "";            // si no ok: por qué (UTF-8, español)
        };

        /** Prepara la medida (hilo de interfaz). 'maxLatencySeconds' es lo más que se espera. */
        void start (double sampleRate, double maxLatencySeconds = 0.5);
        void cancel() noexcept { active.store (false); }
        bool isRunning() const noexcept { return active.load(); }
        bool isFinished() const noexcept { return finished.load(); }

        /** Hilo de audio: suma la señal a las salidas y graba las entradas. */
        void process (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs, int numSamples) noexcept;

        /** Hilo de interfaz, cuando isFinished(). */
        Result analyse() const;

        /** Señal de prueba (para las pruebas). */
        const std::vector<float>& signal() const noexcept { return emitted; }

    private:
        std::vector<float> emitted;
        std::vector<std::vector<float>> captured;
        std::atomic<bool> active { false }, finished { false };
        std::atomic<bool> inProcess { false };   // el hilo de audio está dentro de process()
        std::int64_t position = 0;          // solo hilo de audio mientras está activa
        std::int64_t captureLength = 0;
        std::int64_t maxLag = 0;
        std::vector<std::int64_t> burstStarts;
        int burstLength = 0;
        int numCaptured = 0;
        std::atomic<int> channelsSeen { 0 };
    };
}
