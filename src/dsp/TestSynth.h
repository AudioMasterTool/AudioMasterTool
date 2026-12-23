#pragma once

#include <array>
#include <cstdint>

namespace amt::dsp
{
    /**
        Sintetizador polifónico sencillo (piano eléctrico por FM) incluido en el
        programa para probar teclados MIDI y el teclado en pantalla sin tener que
        cargar ninguna biblioteca. Sin reservas de memoria ni bloqueos: se puede
        usar directamente en el hilo de audio.
    */
    class TestSynth
    {
    public:
        static constexpr int maxVoices = 24;

        void prepare (double sampleRate) noexcept;

        void noteOn (int midiNote, float velocity) noexcept;   // velocity 0..1 (0 = note off)
        void noteOff (int midiNote) noexcept;
        void setSustain (bool on) noexcept;
        void setPitchBend (float semitones) noexcept;          // típicamente ±2
        void setNoteBend (int midiNote, float semitones) noexcept;   // solo esa nota (se queda puesto)
        void allNotesOff() noexcept;                           // con relajación
        void allSoundOff() noexcept;                           // corte inmediato

        /** Suma (no sustituye) numSamples muestras a left y right. */
        void render (float* left, float* right, int numSamples) noexcept;

        int activeVoiceCount() const noexcept;

    private:
        struct Voice
        {
            int      note = -1;
            bool     held = false;       // tecla pulsada
            bool     sustained = false;  // soltada pero retenida por el pedal
            bool     releasing = false;
            double   carrierPhase = 0.0;
            double   modPhase = 0.0;
            double   baseHz = 0.0;
            float    velocity = 0.0f;
            float    envelope = 0.0f;
            float    attackLeft = 0.0f;  // muestras restantes de ataque
            float    modIndex = 0.0f;
            std::uint64_t startedAt = 0;
        };

        Voice* findVoiceFor (int note) noexcept;
        Voice& allocateVoice() noexcept;
        void startRelease (Voice& v) noexcept;

        std::array<Voice, maxVoices> voices {};
        double sampleRate = 44100.0;
        float  decayPerSample = 0.0f;
        float  releasePerSample = 0.0f;
        float  modDecayPerSample = 0.0f;
        float  attackSamples = 1.0f;
        float  pitchBendRatio = 1.0f;
        std::array<float, 128> noteBendRatio = [] { std::array<float, 128> a {}; a.fill (1.0f); return a; }();
        bool   sustainPedal = false;
        std::uint64_t noteCounter = 0;
    };
}
