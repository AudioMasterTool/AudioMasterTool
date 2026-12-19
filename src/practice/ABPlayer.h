#pragma once

#include "core/RtPublisher.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <memory>

namespace amt::practice
{
    /**
        Reproductor para comparar dos versiones del mismo audio (original y masterizada):
        cambia entre una y otra sin perder la posición, con un fundido de 20 ms, y puede
        igualar su sonoridad para comparar el sonido y no el volumen.

        Hilos: process() es del hilo de audio (sin reservas ni bloqueos); el resto, del de
        interfaz. El audio se lee a su frecuencia con interpolación cúbica (Hermite).
    */
    class ABPlayer
    {
    public:
        struct Material
        {
            std::shared_ptr<const juce::AudioBuffer<float>> original, processed;   // processed puede faltar
            double sampleRate = 44100.0;
            float originalGain = 1.0f, processedGain = 1.0f;    // para igualar la sonoridad
            double lengthSeconds() const noexcept { return original != nullptr ? original->getNumSamples() / sampleRate : 0.0; }
        };

        ABPlayer() = default;

        void prepare (double deviceSampleRate, int maxBlockSize);
        void deviceStopped();

        /** Cambia el material conservando la posición (la anterior se devuelve fuera de uso). */
        std::unique_ptr<Material> setMaterial (std::unique_ptr<Material> material);
        const Material* getMaterial() const noexcept { return publisher.get(); }

        void play() noexcept       { playing.store (true); }
        void pause() noexcept      { playing.store (false); }
        bool isPlaying() const noexcept { return playing.load(); }
        void seek (double seconds) noexcept;
        double getPosition() const noexcept { return position.load(); }

        void setListenProcessed (bool shouldListen) noexcept { listenProcessed.store (shouldListen); }
        bool isListeningProcessed() const noexcept { return listenProcessed.load(); }
        void setMatchLoudness (bool shouldMatch) noexcept { matchLoudness.store (shouldMatch); }
        bool isMatchingLoudness() const noexcept { return matchLoudness.load(); }

        /** Hilo de audio: escribe (no suma) n muestras estéreo. */
        void process (float* left, float* right, int n) noexcept;

    private:
        RtPublisher<Material> publisher;
        std::atomic<double> deviceRate { 0.0 };
        std::atomic<bool> playing { false }, listenProcessed { true }, matchLoudness { true };
        std::atomic<double> position { 0.0 }, seekTarget { 0.0 };
        std::atomic<bool> seekRequested { false };

        // Solo el hilo de audio
        double readPosition = 0.0;     // en muestras del material
        float mix = 1.0f;              // 0 = original, 1 = procesado

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ABPlayer)
    };
}
