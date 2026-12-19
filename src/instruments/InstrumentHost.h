#pragma once

#include "instruments/Instrument.h"

#include <atomic>
#include <memory>

namespace amt::instruments
{
    /**
        Mantiene el instrumento activo y lo hace sonar dentro del callback de audio.

        El cambio de instrumento se hace desde el hilo de interfaz sin bloquear
        el hilo de audio: se publica el nuevo puntero y se espera (como mucho un
        bloque de audio) a que el hilo de audio deje de usar el anterior antes de
        destruirlo.
    */
    class InstrumentHost
    {
    public:
        InstrumentHost();
        ~InstrumentHost();

        /** El dispositivo de audio va a arrancar (no se está procesando). */
        void prepare (double sampleRate, int maxBlockSize);

        /** Sustituye el instrumento (hilo de interfaz). Devuelve el anterior ya fuera de uso, o nullptr. */
        std::unique_ptr<Instrument> setInstrument (std::unique_ptr<Instrument> instrument);

        /** Instrumento actual (hilo de interfaz). */
        Instrument* getInstrument() const noexcept { return owned.get(); }

        double getSampleRate() const noexcept   { return sampleRate.load(); }
        int    getMaxBlockSize() const noexcept { return blockSize.load(); }

        /** Hilo de audio: suma el instrumento a las salidas. */
        void process (float* const* outputs, int numOutputs, int numSamples, const juce::MidiBuffer& midi) noexcept;

        void  setGain (float linearGain) noexcept { gain.store (linearGain); }
        float getGain() const noexcept            { return gain.load(); }

        /** Corta todas las notas (se aplica en el siguiente bloque). */
        void panic() noexcept { panicRequested.store (true); }

        /** Pico de salida desde la última lectura (hilo de interfaz). */
        float consumeOutputPeak() noexcept { return outputPeak.exchange (0.0f); }

    private:
        std::unique_ptr<Instrument> owned;              // propiedad (hilo de interfaz)
        std::atomic<Instrument*> active { nullptr };    // lo que ve el hilo de audio
        std::atomic<bool> audioBusy { false };

        juce::CriticalSection prepareLock;              // prepare() frente a setInstrument(); nunca en process()
        std::atomic<double> sampleRate { 44100.0 };
        std::atomic<int>    blockSize { 512 };
        bool prepared = false;

        juce::AudioBuffer<float> scratch;               // reservado en prepare()
        juce::MidiBuffer emptyMidi;

        std::atomic<float> gain { 0.8f };
        std::atomic<bool>  panicRequested { false };
        std::atomic<float> outputPeak { 0.0f };
        float smoothedGain = 0.8f;
    };
}
