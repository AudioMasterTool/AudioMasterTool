#pragma once

#include "core/RtPublisher.h"
#include "practice/PracticePlayer.h"

#include <array>
#include <atomic>
#include <memory>

namespace amt::dj
{
    /**
        Muestras de la mesa de DJ: dos bancos de ocho, que se lanzan con los pads. Cada una suena una vez, en bucle o
        mientras se aprieta. Con «al tempo», la velocidad sigue al plato maestro (como un vinilo: también cambia el tono).

        Hilos: process() es del de audio; el resto, del de interfaz.
    */
    class DjSampler
    {
    public:
        static constexpr int slotsPerBank = 8, numBanks = 2, numSlots = slotsPerBank * numBanks;
        enum class Mode { oneShot, loop, hold };

        void prepare (double sampleRate) noexcept { deviceRate = sampleRate; }

        /** Cambia la muestra de un hueco (nullptr = vaciarlo). La anterior se devuelve ya fuera de uso. */
        std::unique_ptr<practice::Track> setSample (int slot, std::unique_ptr<practice::Track> sample);
        const practice::Track* getSample (int slot) const noexcept { return at (slot).sample.get(); }

        void setMode (int slot, Mode m) noexcept        { at (slot).mode.store (static_cast<int> (m)); }
        Mode getMode (int slot) const noexcept          { return static_cast<Mode> (at (slot).mode.load()); }
        void setGain (int slot, float gain) noexcept    { at (slot).gain.store (juce::jlimit (0.0f, 4.0f, gain)); }
        /** Velocidad (1 = la del archivo). */
        void setSpeed (int slot, double speed) noexcept { at (slot).speed.store (juce::jlimit (0.25, 4.0, speed)); }

        void trigger (int slot) noexcept { at (slot).request.store (1); }
        void stop (int slot) noexcept    { at (slot).request.store (2); }
        void stopAll() noexcept          { for (int i = 0; i < numSlots; ++i) stop (i); }
        bool isPlaying (int slot) const noexcept { return at (slot).playing.load(); }
        /** Por dónde va (0..1). */
        double getProgress (int slot) const noexcept { return at (slot).progress.load(); }

        /** Suma lo que suena. */
        void process (float* left, float* right, int n) noexcept;

    private:
        struct Slot
        {
            RtPublisher<practice::Track> sample;
            std::atomic<int> mode { 0 }, request { 0 };
            std::atomic<float> gain { 1.0f };
            std::atomic<double> speed { 1.0 }, progress { 0.0 };
            std::atomic<bool> playing { false };
            // Hilo de audio
            const practice::Track* current = nullptr;
            double pos = 0.0;
            float env = 0.0f;
            bool releasing = false, restart = false;
        };
        Slot& at (int i) noexcept { return slots[static_cast<size_t> (juce::jlimit (0, numSlots - 1, i))]; }
        const Slot& at (int i) const noexcept { return slots[static_cast<size_t> (juce::jlimit (0, numSlots - 1, i))]; }

        std::array<Slot, numSlots> slots;
        std::atomic<double> deviceRate { 0.0 };
    };
}
