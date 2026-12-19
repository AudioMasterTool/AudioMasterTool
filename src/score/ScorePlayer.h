#pragma once

#include "core/RtPublisher.h"
#include "instruments/InstrumentHost.h"
#include "score/Score.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace amt::score
{
    /**
        Reproduce una partitura: un instrumento por parte (sintetizador incluido, SFZ,
        SoundFont o VST3), con volumen, panorama, silencio y solo por parte.

        También graba lo que se toca en un teclado MIDI (con clic y cuenta previa) para
        pasarlo a notas, y deja escuchar las notas al escribirlas.

        Hilos: process() es del hilo de audio (sin reservas ni bloqueos); el resto, del de
        interfaz. renderOffline() bloquea: hilo de trabajo.
    */
    class ScorePlayer
    {
    public:
        static constexpr int maxChunk = 2048;

        ScorePlayer();
        ~ScorePlayer();

        void prepare (double sampleRate, int maxBlockSize);
        void deviceStopped();
        double getSampleRate() const noexcept { return sampleRate.load(); }

        /** Publica la partitura que se va a tocar (notas, tempo, mezcla). */
        void setScore (const Score& score);

        /** Instrumento de una parte (nullptr = sintetizador incluido). Devuelve el anterior. */
        std::unique_ptr<instruments::Instrument> setPartInstrument (int part, std::unique_ptr<instruments::Instrument> instrument);
        instruments::Instrument* getPartInstrument (int part) const noexcept;
        /** Mueve los instrumentos al reordenar o borrar partes (el orden nuevo, con -1 = vacío). */
        std::vector<std::unique_ptr<instruments::Instrument>> remapParts (const std::vector<int>& newToOld);

        void play (int fromTick, bool loop, int loopStartTick, int loopEndTick);
        /** Graba desde 'fromTick' con un compás de cuenta previa. */
        void record (int fromTick, int recordPart);
        void stop();
        bool isPlaying() const noexcept   { return playing.load(); }
        bool isRecording() const noexcept { return recording.load(); }
        /** Tick que suena ahora (negativo durante la cuenta previa). */
        int getPlayTick() const noexcept  { return playTick.load(); }
        void setClickDuringPlayback (bool shouldClick) noexcept { clickAlways.store (shouldClick); }

        /** Hace sonar una nota corta en una parte (al escribirla). */
        void preview (int part, int midiNote, int velocity);

        /** Hilo de audio: escribe (no suma) n muestras estéreo. 'live' es el MIDI de los teclados. */
        void process (float* left, float* right, int n, const juce::MidiBuffer& live) noexcept;

        struct RecordedNote { double seconds; double length; int midi; int velocity; };
        /** Notas grabadas hasta ahora (hilo de interfaz; las va recogiendo del hilo de audio). */
        std::vector<RecordedNote> takeRecordedNotes();
        int getRecordPart() const noexcept { return recordPart.load(); }
        int getRecordStartTick() const noexcept { return recordStart.load(); }

        juce::String renderOffline (juce::AudioBuffer<float>& out, double sampleRate,
                                    const std::function<bool (double)>& keepGoing);
        bool isRendering() const noexcept { return rendering.load(); }

    private:
        struct Ev
        {
            double seconds;
            int part;
            int midi;
            int velocity;
            bool on;
        };

        struct Snapshot
        {
            std::vector<Ev> events;          // ordenados por tiempo (los apagados antes que los encendidos)
            std::array<float, maxParts> gainL {}, gainR {};
            std::array<bool, maxParts> percussion {};
            int numParts = 0;
            double totalSeconds = 0.0;
            TempoMap map;
            std::vector<double> beatSeconds;  // inicio de cada pulso (clic de grabación)
            std::vector<bool> downbeat;
            double firstMeasureSeconds = 2.0;
            std::array<bool, maxParts> recordMuted {};
        };

        void renderBlock (const Snapshot& snap, float* left, float* right, int n, bool offline) noexcept;
        void allNotesOff() noexcept;

        RtPublisher<Snapshot> snapshot;
        std::array<std::unique_ptr<instruments::InstrumentHost>, maxParts> hosts;
        std::array<bool, maxParts> usingBuiltin {};
        std::array<bool, maxParts> builtinIsDrums {};
        std::array<juce::MidiBuffer, maxParts> midi;
        juce::AudioBuffer<float> scratch { 2, maxChunk };
        std::vector<float> clickBuffer = std::vector<float> (maxChunk, 0.0f);
        std::atomic<bool> deviceRunning { false };

        std::atomic<double> sampleRate { 44100.0 };
        std::atomic<bool> playing { false }, recording { false }, rendering { false };
        std::atomic<bool> suspended { false }, processing { false };
        std::atomic<bool> clickAlways { false };
        std::atomic<int> playTick { 0 };
        std::atomic<int> recordPart { 0 }, recordStart { 0 };
        std::atomic<double> startSeconds { 0.0 };
        std::atomic<double> silentBefore { -1.0e9 };   // en la cuenta previa no suena la partitura
        std::atomic<bool> startRequested { false }, stopRequested { false };
        std::atomic<bool> loopEnabled { false };
        std::atomic<double> loopStartSeconds { 0.0 }, loopEndSeconds { 0.0 };

        // Estado del hilo de audio
        double position = 0.0;               // segundos de partitura (negativo en la cuenta previa)
        std::size_t nextEvent = 0;
        std::size_t nextBeat = 0;
        double clickPhase = 0.0;
        int clickRemaining = 0;
        float clickFrequency = 1000.0f;
        std::array<double, 128> heldSince {};      // < -1e8: no se está tocando
        std::array<int, 128> heldVelocity {};

        // Notas de prueba (de la interfaz al audio)
        struct Preview { int part, midi, velocity; };
        std::array<Preview, 64> previews {};
        std::atomic<int> previewWrite { 0 }, previewRead { 0 };
        struct PendingOff { int part, midi, remaining; };
        std::array<PendingOff, 64> pendingOffs {};
        int numPendingOffs = 0;

        // Grabación (del audio a la interfaz)
        std::array<RecordedNote, 4096> recorded {};
        std::atomic<int> recordWrite { 0 }, recordRead { 0 };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScorePlayer)
    };
}
