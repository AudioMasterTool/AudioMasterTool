#pragma once

#include "core/RtPublisher.h"
#include "instruments/InstrumentHost.h"
#include "studio/MidiSequence.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <vector>

namespace amt
{
    /**
        Reproductor de notas sencillo con su propio instrumento (el sintetizador incluido): para
        oír acordes, escalas y progresiones en las herramientas de composición, con el tempo
        exacto (los eventos se colocan en la muestra que toca dentro del hilo de audio).

        Hilos: process() es del hilo de audio (sin reservas ni bloqueos); el resto, del de interfaz.
    */
    class SequencePlayer
    {
    public:
        SequencePlayer();
        ~SequencePlayer();

        void prepare (double sampleRate, int maxBlockSize);
        void deviceStopped();

        /**
            Toca unas notas (en bucle si 'loop'). Sustituye lo que sonara. Con 'from' (segundos) empieza por ahí: las notas
            que ya estarían sonando se oyen, y las que sonaban y siguen en lo nuevo no se cortan ni se repiten.
        */
        void play (const studio::MidiSequence& sequence, bool loop, int channel = 0, double from = 0.0);
        /** Toca un acorde (o una nota) ya: 'strum' > 0 separa las notas de grave a agudo (rasgueo). */
        void playNotes (const std::vector<int>& notes, double seconds, double strum = 0.0, int velocity = 90, int channel = 0);
        void stop();

        bool isPlaying() const noexcept { return playing.load(); }
        double getPosition() const noexcept { return position.load(); }      // segundos
        double getLength() const noexcept { return length.load(); }

        instruments::InstrumentHost& getHost() noexcept { return host; }

        /** Hilo de audio: escribe (no suma) n muestras estéreo. */
        void process (float* left, float* right, int n) noexcept;

        static constexpr int maxChunk = 2048;

    private:
        struct Event
        {
            double seconds;
            std::uint8_t status, data1, data2;
        };
        struct Material
        {
            std::vector<Event> events;    // ordenados; los apagados antes que los encendidos
            double length = 0.0;
            bool loop = false;
            double from = 0.0;            // por dónde se empieza
            std::array<std::uint8_t, 128> held {};    // fuerza de las notas que ya suenan ahí (0: ninguna)
            std::uint8_t channel = 0;
        };

        void emitUntil (const Material& m, double endSeconds, int sampleBase, double blockStart, double rate) noexcept;
        void allOff (int sample) noexcept;
        void changeHeld (const Material& m) noexcept;

        RtPublisher<Material> publisher;
        instruments::InstrumentHost host;
        std::atomic<double> sampleRate { 0.0 };
        std::atomic<bool> playing { false }, stopRequested { false };
        std::atomic<double> position { 0.0 }, length { 0.0 };

        // Solo hilo de audio
        const Material* current = nullptr;
        std::size_t nextEvent = 0;
        double seconds = 0.0;
        std::array<bool, 128> sounding {};
        juce::MidiBuffer buffer;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SequencePlayer)
    };
}
