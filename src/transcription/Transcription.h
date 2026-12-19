#pragma once

#include "score/Score.h"

#include <cstdint>
#include <string>
#include <vector>

namespace amt::transcription
{
    /**
        Transcripción de audio a notas con el modelo Basic Pitch de Spotify (Apache-2.0).
        C++ puro: ventanas de entrada, unión de las salidas del modelo y decodificación a
        notas, portados de basic_pitch/inference.py y note_creation.py (commit fa5997af),
        más la tonalidad y el paso a partitura o a MIDI.

        El modelo recibe ventanas de 43 844 muestras mono a 22 050 Hz y devuelve, por cada
        ventana, 172 tramas de: notas (88 teclas), inicios (88) y contornos (264, tercios de
        semitono).
    */
    constexpr int sampleRate = 22050;
    constexpr int fftHop = 256;
    constexpr int windowSamples = 43844;              // AUDIO_N_SAMPLES
    constexpr int framesPerWindow = 172;              // ANNOT_N_FRAMES
    constexpr int overlapFrames = 30;                 // DEFAULT_OVERLAPPING_FRAMES
    constexpr int overlapSamples = overlapFrames * fftHop;
    constexpr int hopSamples = windowSamples - overlapSamples;
    constexpr int numPitches = 88;                    // A0..C8
    constexpr int contourBins = 264;
    constexpr int midiOffset = 21;

    // --- Ventanas ---------------------------------------------------------------------------
    /** Número de ventanas para 'length' muestras (la señal lleva overlapSamples/2 ceros delante). */
    std::int64_t numWindows (std::int64_t length) noexcept;

    /** Copia la ventana 'index' de la señal (con los ceros de delante y de detrás) en dest[windowSamples]. */
    void fillWindow (const float* mono, std::int64_t length, std::int64_t index, float* dest) noexcept;

    struct Activations
    {
        int frames = 0;
        std::vector<float> note;      // frames × 88
        std::vector<float> onset;     // frames × 88
        std::vector<float> contour;   // frames × 264
    };

    /** Junta las salidas de cada ventana quitando el solape, como unwrap_output. */
    class Unwrapper
    {
    public:
        explicit Unwrapper (std::int64_t originalLength);
        /** Salidas de una ventana: 172 tramas de cada matriz. */
        void add (const float* note, const float* onset, const float* contour);
        Activations finish();

    private:
        std::int64_t originalLength;
        Activations acts;
    };

    // --- Notas ------------------------------------------------------------------------------
    struct DecodeOptions
    {
        double onsetThreshold = 0.5;     // DEFAULT_ONSET_THRESHOLD
        double frameThreshold = 0.3;     // DEFAULT_FRAME_THRESHOLD
        double minNoteMs = 127.7;        // DEFAULT_MINIMUM_NOTE_LENGTH_MS
        double minFrequency = 0.0;       // Hz; 0 = sin límite
        double maxFrequency = 0.0;
        bool inferOnsets = true;
        bool melodiaTrick = true;
        bool pitchBends = true;
    };

    struct NoteEvent
    {
        double start = 0.0;              // segundos
        double end = 0.0;
        int pitch = 60;                  // MIDI
        float amplitude = 0.0f;          // 0..1
        std::vector<int> bends;          // tercios de semitono por trama (vacío = sin inflexiones)
    };

    int minNoteFrames (double ms) noexcept;
    /** Segundo de cada trama (model_frames_to_time, con su corrección por ventana). */
    double frameTime (int frame) noexcept;

    /** output_to_notes_polyphonic + get_pitch_bends. Mismo orden que el original. */
    std::vector<NoteEvent> decodeNotes (const Activations& acts, const DecodeOptions& options);

    /**
        Deja una sola línea (la más aguda en cada momento): para melodías y voces. Las notas
        más graves que suenan bajo otra se acortan o se quitan; las que quedan por debajo de
        minLength segundos se descartan.
    */
    std::vector<NoteEvent> keepHighestLine (std::vector<NoteEvent> notes, double minLength);

    // --- Tonalidad --------------------------------------------------------------------------
    struct KeyEstimate
    {
        int tonic = 0;                   // 0 = Do ... 11 = Si
        bool minor = false;
        int fifths = 0;                  // armadura -7..7 (la más sencilla para esa tónica)
        double confidence = 0.0;         // correlación del mejor perfil (-1..1)
    };

    /** Krumhansl-Kessler sobre la duración de cada clase de nota. */
    KeyEstimate estimateKey (const std::vector<NoteEvent>& notes);
    /** "Do mayor", "La menor"... */
    std::string keyName (const KeyEstimate& key);

    // --- Partitura y MIDI ------------------------------------------------------------------
    enum class Instrument { piano, guitar, bass, voice, other };

    struct ScoreOptions
    {
        std::string title = "Transcripción";
        Instrument instrument = Instrument::piano;
        double bpm = 120.0;              // negras por minuto
        double firstBeat = 0.0;          // segundo en el que cae el primer tiempo de un compás
        int beats = 4;
        int beatType = 4;
        int keyFifths = 0;
        int splitPitch = 60;             // piano: desde aquí, mano derecha
        bool allowTriplets = true;
    };

    /** Segundos → ticks de la partitura con el tempo y el primer tiempo dados. */
    struct TickMapper
    {
        double bpm = 120.0;
        double firstBeat = 0.0;
        double leadQuarters = 0.0;       // compás de entrada si hay notas antes del primer tiempo
        int ticks (double seconds) const noexcept;
    };
    TickMapper makeTickMapper (const std::vector<NoteEvent>& notes, const ScoreOptions& options);

    /** Partitura nueva con las notas (piano: dos partes, mano derecha e izquierda). */
    score::Score notesToScore (const std::vector<NoteEvent>& notes, const ScoreOptions& options);

    /** Partes que tendría notesToScore (para añadirlas a una partitura existente). */
    std::vector<score::Part> partsFor (Instrument instrument, const std::vector<NoteEvent>& notes, int splitPitch);
    /** Notas en ticks de cada parte de partsFor. */
    std::vector<std::vector<score::RawNote>> rawNotesFor (Instrument instrument, const std::vector<NoteEvent>& notes,
                                                          const TickMapper& mapper, int splitPitch);

    /**
        MIDI sin cuantizar (tipo 0, 480 PPQ), con los tiempos reales y, si se piden, las
        inflexiones de tono (como note_events_to_midi: solo en notas que no se solapan, con
        un rango de ±2 semitonos).
    */
    std::vector<std::uint8_t> writeNotesMidi (const std::vector<NoteEvent>& notes, double bpm, int program, bool pitchBends);
}
