#pragma once

#include "studio/MidiSequence.h"
#include "studio/TempoMap.h"

#include <array>
#include <cstdint>
#include <vector>

/**
    Efectos MIDI de una pista: escala, acordes y arpegiador, en ese orden, entre las notas (de las tomas o del teclado)
    y el instrumento. Las notas guardadas no cambian. C++ puro, con tests; process() no reserva memoria ni bloquea.
*/
namespace amt::studio
{
    enum class ChordShape
    {
        scaleTriad, scaleSeventh,                       // con las notas de la escala elegida: cambian según el grado
        major, minor, dominant7, major7, minor7, sus2, sus4, power, octave
    };
    constexpr int numChordShapes = 11;
    const char* chordShapeName (ChordShape shape) noexcept;

    enum class ArpPattern { up, down, upDown, played, random, chord };
    constexpr int numArpPatterns = 6;
    const char* arpPatternName (ArpPattern pattern) noexcept;

    /** Figuras del arpegiador, de 1/4 a 1/32 con tresillos y puntillos. */
    constexpr int numArpRates = 9;
    const char* arpRateName (int rate) noexcept;
    double arpRateBeats (int rate) noexcept;

    struct MidiEffectSettings
    {
        int key = 0;                    // 0 = Do
        int scale = 1;                  // dsp::ScaleType

        bool scaleOn = false;           // lleva cada nota a la más cercana de la escala

        bool chordOn = false;
        ChordShape chord = ChordShape::scaleTriad;
        int inversion = 0;              // 0..3: cuántas notas de abajo suben una octava
        bool bass = false;              // añade la fundamental una octava por debajo
        double strumMs = 0.0;           // 0..120: rasgueo, lo que tarda cada nota tras la anterior

        bool arpOn = false;
        ArpPattern pattern = ArpPattern::up;
        int rate = 6;                   // índice de arpRateName
        int octaves = 1;                // 1..4
        double gate = 0.8;              // 0,05..1: cuánto de la figura suena cada nota
        double swing = 0.0;             // 0..1: retrasa los pasos pares (0,67 = tresillo)
        bool latch = false;             // sigue sonando al soltar las teclas

        bool active() const noexcept { return scaleOn || chordOn || arpOn; }
        void clamp() noexcept;
        bool operator== (const MidiEffectSettings&) const = default;
    };

    /** Nota de la escala más cercana (a igual distancia, la de abajo). */
    int nearestInScale (int pitch, int key, int scale) noexcept;

    struct EffectMidi
    {
        int sample = 0;
        std::uint8_t status = 0, data1 = 0, data2 = 0;
        std::int16_t cents = 0;         // con status == noteBendStatus
    };

    class MidiEffects
    {
    public:
        /** Recibe lo que sale (a veces desordenado dentro del bloque: lo ordena quien lo recibe). */
        class Output
        {
        public:
            virtual ~Output() = default;
            virtual void add (const EffectMidi& event) noexcept = 0;
        };

        void reset() noexcept;
        /** Hay notas encendidas o pendientes: hay que seguir pasando por aquí aunque se apaguen los efectos. */
        bool busy() const noexcept;

        /**
            Un bloque de n muestras. 'in', ordenado por muestra. 'beat': pulso de la canción al empezar; con la canción
            parada no se usa, y el arpegiador lleva su propia cuenta desde la primera tecla.
        */
        void process (const EffectMidi* in, int count, int n, bool playing, double beat, double beatsPerSample, double sampleRate,
                      const MidiEffectSettings& settings, Output& out) noexcept;

    private:
        static constexpr int maxChord = 6, maxArp = 48, maxActive = 64, maxPending = 64;

        struct Held { std::array<std::uint8_t, maxChord> pitches {}; std::uint8_t count = 0; bool arp = false; };
        struct ArpNote { std::uint8_t pitch = 0, velocity = 0, source = 0; bool down = true; std::uint32_t order = 0; };
        struct Active { std::uint8_t pitch = 0; double end = 0.0; };                     // muestra del bloque en la que se apaga
        struct Pending { std::uint8_t pitch = 0, velocity = 0, source = 0; int at = 0; };

        void noteOn (int pitch, int velocity, int sample, const MidiEffectSettings& s, double sampleRate, Output& out) noexcept;
        void noteOff (int pitch, int sample, bool keep, Output& out) noexcept;
        void start (int pitch, int velocity, int sample, Output& out) noexcept;
        void stop (int pitch, int sample, Output& out) noexcept;
        void clearArp (int sample, Output& out) noexcept;
        void dropReleased() noexcept;
        void advance (int from, int to, const MidiEffectSettings& s, Output& out) noexcept;
        void playStep (std::int64_t step, int sample, const MidiEffectSettings& s, Output& out) noexcept;

        std::array<Held, 128> held {};
        std::array<std::uint8_t, 128> sounding {};       // cuántas veces está encendida cada nota de salida
        std::array<ArpNote, maxArp> arp {};
        int arpCount = 0;
        std::array<Active, maxActive> active {};
        int activeCount = 0;
        std::array<Pending, maxPending> pending {};
        int pendingCount = 0;
        std::uint32_t orderCount = 0;
        bool pedal = false, wasPlaying = false, wasArp = false, songRuns = false;
        double blockBeat = 0.0, perSample = 0.0;         // pulso al empezar el bloque y lo que avanza cada muestra
        double nextBeat = 0.0;                           // el que tocaría al empezar el siguiente
        double lastStepBeat = -1.0e18;                   // pulso del último paso tocado
        int lateAt = -1;                                 // muestra en la que tocar ya un paso recién pasado
        int arpIndex = 0;
    };

    /** Las notas de una toma tal como suenan con los efectos (para escribirlas). 'startSeconds': dónde empieza en la canción. */
    MidiSequence renderMidiEffects (const MidiSequence& seq, const MidiEffectSettings& settings, const TempoMap& tempo, double startSeconds);
}
