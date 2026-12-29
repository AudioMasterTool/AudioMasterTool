#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace amt::dsp
{
    /** Sonidos ya preparados para cada carril de la caja de ritmos (inmutable una vez creado). */
    struct DrumSampleSet
    {
        std::vector<std::vector<float>> samples;   // uno por carril (puede estar vacío); en estéreo, el izquierdo
        std::vector<std::vector<float>> right;     // el derecho, del mismo largo que el izquierdo; vacío o sin él: mono
        std::vector<int> chokeGroups;              // 0 = ninguno
    };

    /**
        Reproductor polifónico de golpes. Hilo de audio: trigger() y render()
        no reservan memoria ni bloquean. Las muestras las mantiene vivas quien
        las publica (DrumSampleSet).
    */
    class DrumSampler
    {
    public:
        static constexpr int maxVoices = 48;
        static constexpr int maxLanes = 16;

        void setSampleSet (const DrumSampleSet* set) noexcept { samples = set; }
        void reset() noexcept;

        /** Golpe en el carril lane con velocidad 1..127, empezando offset muestras dentro del bloque siguiente. */
        void trigger (int lane, int velocity, int offset) noexcept;

        /** Suma el sonido a left/right. */
        void render (float* left, float* right, int numSamples) noexcept;

        /** Volumen (0..1,5) y panorama (-1..1) de cada carril; atómicos. */
        void setLaneVolume (int lane, float v) noexcept;
        void setLanePan (int lane, float p) noexcept;

        int activeVoices() const noexcept;

    private:
        struct Voice
        {
            int lane = -1;
            int position = 0;      // muestra actual
            int delay = 0;         // muestras hasta empezar
            float gain = 0.0f;
            int fadeOut = 0;       // > 0: se está cortando (grupo de corte)
        };

        const DrumSampleSet* samples = nullptr;
        std::array<Voice, maxVoices> voices {};
        std::array<std::atomic<float>, maxLanes> volumes {};
        std::array<std::atomic<float>, maxLanes> pans {};
        int nextSteal = 0;

    public:
        DrumSampler();
    };
}
