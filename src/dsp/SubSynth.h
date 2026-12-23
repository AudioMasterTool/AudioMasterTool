#pragma once

#include "dsp/fx/Effect.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace amt::dsp
{
    /**
        Sintetizador sustractivo (C++ puro, con tests): tres osciladores sin aliasing (polyBLEP) con unísono,
        sub y ruido; saturación, filtro de estado variable con su envolvente, envolvente de volumen, otra de
        tono, un LFO que puede ir con el tempo y portamento.

        Hilos: los mandos son atómicos (se pueden mover desde cualquier hilo); prepare(), las notas y render()
        van en el de audio, que no reserva memoria.
    */
    class SubSynth
    {
    public:
        /** Posición de cada mando en parameters(). */
        enum Param
        {
            osc1Wave, osc1Level, osc1Pitch, osc1Fine, osc2Wave, osc2Level, osc2Pitch, osc2Fine, osc3Wave, osc3Level, osc3Pitch, osc3Fine,
            pulseWidth, unison, detune, spread, sub, noise,
            drive, filterType, cutoff, resonance, keyTrack, filterEnv, filterVelocity, filterAttack, filterDecay, filterSustain, filterRelease,
            attack, decay, sustain, release, velocity,
            pitchEnv, pitchDecay, lfoWave, lfoSync, lfoRate, lfoPitch, lfoFilter, lfoVolume,
            mode, glide, level, numParameters
        };
        static const std::vector<fx::ParamInfo>& parameters();
        static int parameterIndex (std::string_view id) noexcept;

        struct Preset
        {
            const char* name;           // UTF-8, en español
            const char* group;
            std::vector<std::pair<Param, float>> values;    // el resto, en su valor inicial
        };
        static const std::vector<Preset>& presets();

        SubSynth();

        void  setParam (int index, float value) noexcept;
        float getParam (int index) const noexcept;
        void  loadPreset (int index) noexcept;

        void prepare (double sampleRate) noexcept;
        /** Tempo y pulso de la canción en el que empieza el siguiente render() (negativo: parada). */
        void setTransport (double bpm, double beat) noexcept { tempo = bpm > 0.0 ? bpm : 120.0; songBeat = beat; }
        /** Coloca el LFO como si llevara sonando estos segundos. */
        void advance (double seconds) noexcept;

        void noteOn (int note, float velocity) noexcept;     // 0..1 (0 = soltar)
        void noteOff (int note) noexcept;
        void setSustain (bool on) noexcept;
        void setPitchBend (float semitones) noexcept   { wheel = semitones; }
        void setNoteBend (int note, float semitones) noexcept;
        void setModulation (float amount) noexcept     { modulation = amount; }     // rueda: vibrato
        void setExpression (float gain) noexcept       { expression = gain; }
        void allNotesOff() noexcept;
        void allSoundOff() noexcept;

        /** Escribe (no suma) las muestras. */
        void render (float* left, float* right, int numSamples) noexcept;
        int activeVoices() const noexcept;

        static constexpr int maxVoices = 16, maxUnison = 7;

    private:
        struct Envelope
        {
            enum class Stage { idle, attack, decay, release };
            Stage stage = Stage::idle;
            float value = 0.0f;
            void start() noexcept   { stage = Stage::attack; }
            void stop() noexcept    { if (stage != Stage::idle) stage = Stage::release; }
        };
        struct EnvelopeRates { float attack = 1.0f, decay = 0.0f, sustain = 1.0f, release = 0.0f; };
        static float step (Envelope& e, const EnvelopeRates& r) noexcept;

        struct Svf { float s1 = 0.0f, s2 = 0.0f; };
        struct Voice
        {
            int note = -1;
            bool held = false, sustained = false;
            float velocity = 0.0f;
            float pitch = 60.0f, target = 60.0f;             // semitonos (el portamento lleva de uno a otro)
            float pitchEnvelope = 0.0f;
            Envelope amp, filter;
            std::array<std::array<double, maxUnison>, 3> phase {};
            std::array<std::array<float, maxUnison>, 3> triangle {};
            double subPhase = 0.0;
            std::array<std::array<Svf, 2>, 2> svf {};        // [canal][etapa]
            float cutoffNow = 0.0f;                          // Hz (0: sin empezar)
            std::uint64_t startedAt = 0;
            int fading = 0;                                  // muestras que le quedan: la nota de antes, mientras entra la que la sustituye
        };

        float p (Param i) const noexcept { return values[static_cast<std::size_t> (i)].load (std::memory_order_relaxed); }
        Voice& allocate (int note) noexcept;
        void trigger (Voice& v, int note, float velocity, bool legato) noexcept;
        void releaseVoice (Voice& v) noexcept;
        void renderVoice (Voice& v, float* left, float* right, int n, float lfo) noexcept;

        std::array<std::atomic<float>, numParameters> values {};
        std::array<Voice, maxVoices> voices {};
        std::array<float, 128> noteBends {};
        std::array<int, 128> pressed {};                     // teclas pulsadas, la última al final (modo mono)
        std::array<float, 128> pressedVelocity {};
        int numPressed = 0;
        double sampleRate = 48000.0, tempo = 120.0, songBeat = -1.0, lfoPhase = 0.0, pendingPhase = 0.0;
        float lfoHeld = 0.0f;                                // valor del LFO al azar
        float wheel = 0.0f, modulation = 0.0f, expression = 1.0f, expressionNow = 1.0f, levelNow = -1.0f;
        float lastPitch = -1.0f;
        bool pedal = false;
        std::uint64_t counter = 0;
        std::uint32_t random = 0x1234567u;
        float noiseSample() noexcept;
    };
}
