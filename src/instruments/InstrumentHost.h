#pragma once

#include "instruments/Instrument.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

namespace amt::instruments
{
    /**
        Mantiene el instrumento activo y lo hace sonar dentro del callback de audio.

        El cambio de instrumento se hace desde el hilo de interfaz sin bloquear
        el hilo de audio: se publica el nuevo puntero y se espera (como mucho un
        bloque de audio) a que el hilo de audio deje de usar el anterior antes de
        destruirlo.

        Lleva la cuenta de las notas encendidas (por canal) para que ninguna se quede
        colgada: una nota que se vuelve a encender sin haberse apagado se apaga antes
        (algunos motores, como TinySoundFont, apilan voces y solo apagan la primera),
        y el pánico apaga una a una las que sigan encendidas además de cortar el sonido
        (los plugins que ignoran los mensajes de «todo apagado» también se callan).
    */
    class InstrumentHost
    {
    public:
        InstrumentHost();
        ~InstrumentHost();

        /** El dispositivo de audio va a arrancar (no se está procesando). Corta lo que sonara. */
        void prepare (double sampleRate, int maxBlockSize);

        /** Sustituye el instrumento (hilo de interfaz). Devuelve el anterior ya fuera de uso, o nullptr. */
        std::unique_ptr<Instrument> setInstrument (std::unique_ptr<Instrument> instrument);

        /** Instrumento actual (hilo de interfaz). */
        Instrument* getInstrument() const noexcept { return owned.get(); }

        double getSampleRate() const noexcept   { return sampleRate.load(); }
        int    getMaxBlockSize() const noexcept { return blockSize.load(); }

        /** Adónde va una salida de más del instrumento (Instrument::extraOutputs). */
        struct ExtraOutput
        {
            int index = 0;
            float *left = nullptr, *right = nullptr;
        };

        /** Hilo de audio: suma el instrumento a las salidas (y sus salidas de más, a donde se diga). */
        void process (float* const* outputs, int numOutputs, int numSamples, const juce::MidiBuffer& midi,
                      const ExtraOutput* extra = nullptr, int numExtra = 0) noexcept;

        /** Hilo de audio, antes de process(), y solo para ese: dónde va la canción (Instrument::setTransport). */
        void setTransport (const studio::SongPlace& place, int ahead = 0) noexcept { song = place; songAhead = ahead; }
        /** Hilo de audio: mueve un mando del instrumento (automatización). */
        void setParameter (int index, float value) noexcept;

        void  setGain (float linearGain) noexcept { gain.store (linearGain); }
        float getGain() const noexcept            { return gain.load(); }

        /** Corta todas las notas y suelta el pedal (se aplica en el siguiente bloque). */
        void panic() noexcept { panicRequested.store (true); }

        /** Pico de salida desde la última lectura (hilo de interfaz). */
        float consumeOutputPeak() noexcept { return outputPeak.exchange (0.0f); }

        /** Notas encendidas ahora mismo según el seguimiento (para las pruebas; hilo de audio o audio parado). */
        int countHeldNotes() const noexcept;

    private:
        /** Copia el MIDI del bloque a 'filtered' con las correcciones de notas (hilo de audio). */
        void filterMidi (const juce::MidiBuffer& midi, bool addPanic) noexcept;
        void addMessage (std::uint8_t status, std::uint8_t data1, std::uint8_t data2, int sample) noexcept;
        void resetTracking() noexcept;

        std::unique_ptr<Instrument> owned;              // propiedad (hilo de interfaz)
        std::atomic<Instrument*> active { nullptr };    // lo que ve el hilo de audio
        std::atomic<bool> audioBusy { false };

        juce::CriticalSection prepareLock;              // prepare() frente a setInstrument(); nunca en process()
        std::atomic<double> sampleRate { 44100.0 };
        std::atomic<int>    blockSize { 512 };
        bool prepared = false;

        juce::AudioBuffer<float> scratch;               // reservado en prepare()
        juce::AudioBuffer<float> extraScratch;

        std::atomic<float> gain { 0.8f };
        std::atomic<bool>  panicRequested { false };
        std::atomic<bool>  trackingResetRequested { false };
        std::atomic<float> outputPeak { 0.0f };
        float smoothedGain = 0.8f;

        // Solo hilo de audio
        juce::MidiBuffer filtered, chunkMidi;           // reservados en el constructor
        std::array<std::array<bool, 128>, 16> held {};  // [canal][nota] encendidas
        std::array<bool, 16> sustain {};                // pedal pisado por canal
        int heldCount = 0;
        Instrument* lastInstrument = nullptr;
        studio::SongPlace song;
        int songAhead = 0;
    };
}
