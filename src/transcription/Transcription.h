#pragma once

#include "score/Score.h"
#include "transcription/DrumTranscription.h"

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

    // --- Partitura y MIDI: el instrumento (se usa antes de decodificar) -----------------------
    enum class Instrument { piano, guitar, bass, voice, other };

    /**
        Opciones de decodificación para un instrumento (rango de frecuencias). Sensibilidad y
        ataques van de 0 a 100: 60 y 50 son los valores por defecto de Basic Pitch (umbrales
        de nota 0,3 y de inicio 0,5).
    */
    DecodeOptions decodeOptionsFor (Instrument instrument, double sensitivity, double attacks, double minNoteMs);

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

    /** Limpieza de lo que detecta el modelo (ver cleanNotes). */
    struct CleanOptions
    {
        double mergeGap = 0.035;         // s: una nota partida en dos con un hueco así de corto se une
        double mergeAttack = 1.15;       // ...salvo que la segunda entre bastante más fuerte (nuevo ataque)
        double ghostRatio = 0.45;        // un armónico es una nota mucho más débil que la de debajo
        double ghostOverlap = 0.7;       // ...que suena casi entera dentro de ella
    };

    /**
        Quita los dos errores más habituales del modelo, sin tocar lo que se toca de verdad:
        - notas partidas: la misma nota cortada en trozos por un bajón de volumen se une;
        - armónicos: notas fantasma una octava, una octava y quinta o dos octavas por encima
          de otra, mucho más débiles y sonando dentro de ella, se quitan.
        Devuelve las notas ordenadas por inicio y altura.
    */
    std::vector<NoteEvent> cleanNotes (std::vector<NoteEvent> notes, const CleanOptions& options = {});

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

    /** Piano: el corte entre las manos se decide en cada momento (assignHands). */
    constexpr int automaticSplit = 0;

    struct ScoreOptions
    {
        std::string title = "Transcripción";
        Instrument instrument = Instrument::piano;
        double bpm = 120.0;              // negras por minuto
        double firstBeat = 0.0;          // segundo en el que cae el primer tiempo de un compás
        // Pulsos reales de la grabación (alignBeats), uno por negra: con ellos las notas se
        // colocan siguiendo el tempo aunque la grabación acelere o frene. Vacío: tempo constante.
        std::vector<double> beatTimes;
        int beats = 4;
        int beatType = 4;
        int keyFifths = 0;
        int splitPitch = automaticSplit; // piano: desde aquí, mano derecha (automaticSplit: según lo que se toca)
        bool allowTriplets = true;
    };

    /** Segundos → ticks de la partitura con el tempo y el primer tiempo dados. */
    struct TickMapper
    {
        double bpm = 120.0;
        double firstBeat = 0.0;
        double leadQuarters = 0.0;       // compás de entrada si hay notas antes del primer tiempo
        std::vector<double> beatTimes;   // si hay dos o más: se sigue la rejilla real en vez del tempo
        int ticks (double seconds) const noexcept;
        /** Negras desde el primer tiempo (sin el compás de entrada). */
        double quarters (double seconds) const noexcept;
    };

    /**
        Rejilla de pulsos detectados adaptada al tempo y al primer tiempo elegidos: si el tempo
        elegido es el detectado, su doble o su mitad (±3 %), los pulsos se doblan o se toma uno
        de cada dos; con 1,5 veces el detectado (o el doble o la mitad de eso) se pasa de negras con
        puntillo a negras (6/8, 9/8, 12/8). Después se desplazan para que uno caiga en firstBeat. Si el tempo elegido no tiene
        que ver con el detectado (o no hay pulsos), devuelve una lista vacía: tempo constante.
    */
    std::vector<double> alignBeats (const std::vector<double>& detectedBeats, double bpm, double firstBeat);
    TickMapper makeTickMapper (const std::vector<NoteEvent>& notes, const ScoreOptions& options);
    /** Lo mismo sabiendo solo el primer instante con sonido (segundos). */
    TickMapper makeTickMapper (double earliest, const ScoreOptions& options);

    /**
        Mano de cada nota de piano (true = derecha), en el mismo orden que 'notes'. Con un
        splitPitch fijo, desde esa altura es la derecha. Con automaticSplit, el corte se mueve
        para que cada mano abarque lo que puede (contando lo que aún suena), las líneas no
        salten de una mano a otra y, si no hay otra pista, quede cerca del Do central.
    */
    std::vector<bool> assignHands (const std::vector<NoteEvent>& notes, int splitPitch);

    /** Partitura nueva con las notas (piano: dos partes, mano derecha e izquierda). */
    score::Score notesToScore (const std::vector<NoteEvent>& notes, const ScoreOptions& options);

    /** Partes que tendría notesToScore (para añadirlas a una partitura existente). */
    std::vector<score::Part> partsFor (Instrument instrument, const std::vector<NoteEvent>& notes, int splitPitch);
    /** Notas en ticks de cada parte de partsFor. */
    std::vector<std::vector<score::RawNote>> rawNotesFor (Instrument instrument, const std::vector<NoteEvent>& notes,
                                                          const TickMapper& mapper, int splitPitch);

    // --- Varias pistas a la vez (las del separador) -----------------------------------------
    /** Lo transcrito de una pista: notas (instrumentos con altura) o golpes (batería). */
    struct SourceNotes
    {
        std::string name;                // para el MIDI ("Bajo", "Voz"...)
        Instrument instrument = Instrument::piano;
        bool drums = false;
        std::vector<NoteEvent> notes;    // si no es batería
        std::vector<DrumHit> hits;       // si es batería
    };

    /** Parte de batería (pentagrama de percusión, canal 10). */
    score::Part drumPart();
    /** Golpes en ticks (nota General MIDI de cada clase). */
    std::vector<score::RawNote> drumRawNotes (const std::vector<DrumHit>& hits, const TickMapper& mapper);

    /** Primer instante con sonido de todas las pistas (segundos; 0 si no hay nada). */
    double earliestSound (const std::vector<SourceNotes>& sources);

    /** Tonalidad con las notas de todas las pistas menos la batería. */
    KeyEstimate estimateKey (const std::vector<SourceNotes>& sources);

    struct SourceParts
    {
        std::vector<score::Part> parts;
        std::vector<std::vector<score::RawNote>> notes;   // una lista por parte
        int skippedSources = 0;                           // pistas que no cupieron (máximo de partes)
    };

    /**
        Partes y notas de todas las pistas, en orden, sin pasar de maxParts partes en total
        (el piano ocupa dos). Las pistas sin notas no crean partes.
    */
    SourceParts partsForSources (const std::vector<SourceNotes>& sources, const TickMapper& mapper, int splitPitch,
                                 int maxParts = score::maxParts);

    /** Partitura nueva con todas las pistas (tempo, compás, armadura y primer tiempo comunes). */
    score::Score sourcesToScore (const std::vector<SourceNotes>& sources, const ScoreOptions& options, int* skippedSources = nullptr);

    /**
        MIDI sin cuantizar (tipo 1, 480 PPQ): una pista por cada fuente con notas, con su
        nombre y su programa General MIDI; la batería en el canal 10.
    */
    std::vector<std::uint8_t> writeSourcesMidi (const std::vector<SourceNotes>& sources, double bpm, bool pitchBends);

    /** Programa General MIDI que suena parecido a cada instrumento. */
    int generalMidiProgram (Instrument instrument) noexcept;

    /**
        MIDI sin cuantizar (tipo 0, 480 PPQ), con los tiempos reales y, si se piden, las
        inflexiones de tono (como note_events_to_midi: solo en notas que no se solapan, con
        un rango de ±2 semitonos).
    */
    std::vector<std::uint8_t> writeNotesMidi (const std::vector<NoteEvent>& notes, double bpm, int program, bool pitchBends);
}
