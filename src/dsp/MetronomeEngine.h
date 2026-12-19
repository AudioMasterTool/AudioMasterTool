#pragma once

#include "dsp/ClickSynth.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace amt::dsp
{
    enum class BeatAccent : std::uint8_t
    {
        Accent = 0,
        Normal,
        Mute
    };

    /**
        Motor del metrónomo con precisión de muestra.

        Hilos:
         - Los setters y start()/stop() se llaman desde la interfaz.
         - process() se llama desde el hilo de audio (sin reservas de memoria ni bloqueos).
         - prepare() se llama con el audio detenido (antes de arrancar el dispositivo).
    */
    class MetronomeEngine
    {
    public:
        static constexpr int    maxBeatsPerBar = 16;
        static constexpr int    maxSubdivision = 4;
        static constexpr double minBpm = 20.0;
        static constexpr double maxBpm = 300.0;

        MetronomeEngine();

        void prepare (double sampleRate);

        // --- Parámetros (seguros desde cualquier hilo) ------------------------
        void setTempo (double bpm) noexcept;
        void setBeatsPerBar (int beats) noexcept;
        void setSubdivision (int ticksPerBeat) noexcept;
        void setAccent (int beatIndex, BeatAccent accent) noexcept;
        void setSound (ClickSound sound) noexcept;
        void setVolume (float linearGain) noexcept;

        double     getTempo() const noexcept       { return bpm.load(); }
        int        getBeatsPerBar() const noexcept { return beatsPerBar.load(); }
        int        getSubdivision() const noexcept { return subdivision.load(); }
        BeatAccent getAccent (int beatIndex) const noexcept;
        ClickSound getSound() const noexcept       { return static_cast<ClickSound> (sound.load()); }
        float      getVolume() const noexcept      { return volume.load(); }

        void start() noexcept { running.store (true, std::memory_order_release); }
        void stop() noexcept  { running.store (false, std::memory_order_release); }
        bool isRunning() const noexcept { return running.load (std::memory_order_acquire); }

        /** Tiempo que está sonando (0-based) o -1 si está parado. */
        int getCurrentBeat() const noexcept { return currentBeat.load (std::memory_order_acquire); }

        /** Se incrementa en cada tiempo; la interfaz lo usa para detectar golpes nuevos. */
        std::uint32_t getBeatCounter() const noexcept { return beatCounter.load (std::memory_order_acquire); }

        /** Suma el metrónomo a la salida (no borra lo que ya hubiera). */
        void process (float* const* outputs, int numChannels, int numSamples) noexcept;

    private:
        struct Voice
        {
            const std::vector<float>* wave = nullptr;
            size_t position = 0;
            float gain = 0.0f;
        };

        void renderVoices (float* const* outputs, int numChannels, int from, int to) noexcept;
        void fireTick() noexcept;
        void trigger (const std::vector<float>& wave, float gain) noexcept;
        double samplesPerTick() const noexcept;

        // Parámetros compartidos con la interfaz
        std::atomic<double> bpm { 120.0 };
        std::atomic<int>    beatsPerBar { 4 };
        std::atomic<int>    subdivision { 1 };
        std::atomic<int>    sound { 0 };
        std::atomic<float>  volume { 0.8f };
        std::array<std::atomic<std::uint8_t>, maxBeatsPerBar> accents;
        std::atomic<bool>   running { false };

        // Estado publicado para la interfaz
        std::atomic<int>           currentBeat { -1 };
        std::atomic<std::uint32_t> beatCounter { 0 };

        // Estado exclusivo del hilo de audio
        double sampleRate = 44100.0;
        bool   wasRunning = false;
        double samplesUntilTick = 0.0;
        int    subIndex = 0;
        int    beatIndex = 0;
        std::array<Voice, 4> voices {};

        // [sonido][tipo]
        std::array<std::array<std::vector<float>, static_cast<size_t> (ClickType::count)>,
                   static_cast<size_t> (ClickSound::count)> waves;
    };
}
