#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace amt::score
{
    /**
        Modelo de partitura (C++ puro, sin JUCE).

        Tiempo en ticks: 480 por negra (redonda = 1920). Admite figuras de redonda a
        semifusa, uno o dos puntillos y grupos irregulares (tresillos, etc.).

        Cada parte tiene un tipo de notación (pentagrama, tablatura o percusión) y, por
        compás, dos voces. La voz 1 siempre llena el compás (con silencios donde no hay
        notas); la voz 2 es opcional y queda vacía si no tiene notas.

        Las alturas guardadas son las escritas (número MIDI y su nombre: nota, alteración
        y octava). Lo que suena es escrito + 'transpose' de la parte. En percusión, el
        número MIDI es el sonido General MIDI (36 bombo, 38 caja, 42 charles...).
    */
    constexpr int ticksPerQuarter = 480;
    constexpr int ticksPerWhole = ticksPerQuarter * 4;
    constexpr int maxParts = 16;
    constexpr int maxMeasures = 2000;

    enum class NoteValue { whole, half, quarter, eighth, sixteenth, thirtySecond, sixtyFourth };
    constexpr int numNoteValues = 7;

    struct Duration
    {
        NoteValue value = NoteValue::quarter;
        int dots = 0;              // 0..2
        int tupletActual = 1;      // p. ej. 3 en un tresillo
        int tupletNormal = 1;      // p. ej. 2 en un tresillo

        int ticks() const noexcept;
        bool isTuplet() const noexcept { return tupletActual != tupletNormal; }
        bool operator== (const Duration&) const = default;
    };

    int baseTicks (NoteValue value) noexcept;

    /** Descompone una duración en figuras representables (de mayor a menor). Vacío si no se puede. */
    std::vector<Duration> durationsForTicks (int ticks);

    struct Note
    {
        int midi = 60;             // altura escrita (o sonido GM en percusión)
        int step = 0;              // 0..6 = Do Re Mi Fa Sol La Si
        int alter = 0;             // -2..2
        int octave = 4;
        bool tieToNext = false;
        int string = -1;           // tablatura: cuerda (0 = la más aguda); -1 = automática

        bool operator== (const Note&) const = default;
    };

    /** Nombre de una altura según la armadura (sostenidos o bemoles). */
    Note spell (int midi, int keyFifths);
    int midiFromSpelling (int step, int alter, int octave) noexcept;

    struct Event
    {
        Duration duration;
        bool rest = true;
        std::vector<Note> notes;   // vacío si es silencio; ordenadas de grave a agudo
        int velocity = 90;         // 1..127

        int ticks() const noexcept { return duration.ticks(); }
        bool operator== (const Event&) const = default;
    };

    struct ChordSymbol
    {
        int tick = 0;              // dentro del compás
        std::string text;          // "Am7", "C/E"...
        bool operator== (const ChordSymbol&) const = default;
    };

    struct PartMeasure
    {
        std::array<std::vector<Event>, 2> voices;
        std::vector<ChordSymbol> chords;
        bool operator== (const PartMeasure&) const = default;
    };

    enum class StaffKind { standard, tablature, percussion };
    enum class Clef { treble, bass, alto, tenor, treble8vb, percussion, tab };

    struct Part
    {
        std::string name = "Piano";
        std::string abbreviation;
        StaffKind kind = StaffKind::standard;
        Clef clef = Clef::treble;
        int transpose = 0;                 // semitonos de escrito a sonido
        std::vector<int> tuning;           // tablatura: MIDI de cada cuerda, de la más aguda a la más grave
        int maxFret = 24;

        // Sonido
        int midiProgram = 0;               // General MIDI 0..127 (para MIDI y SoundFont)
        std::string instrumentKind;        // "" = sintetizador incluido; si no, tipo de la biblioteca
        std::string instrumentLocation;    // ruta o identificador del instrumento de la biblioteca
        std::string instrumentName;
        float volume = 0.8f;               // 0..1
        float pan = 0.0f;                  // -1..1
        bool mute = false;
        bool solo = false;

        std::vector<PartMeasure> measures;

        bool operator== (const Part&) const = default;
    };

    struct MeasureInfo
    {
        int beats = 4;                     // compás: beats / beatType
        int beatType = 4;
        int keyFifths = 0;                 // -7..7
        double tempo = 0.0;                // > 0: cambio de tempo (negras por minuto) al empezar el compás
        bool operator== (const MeasureInfo&) const = default;
    };

    struct Score
    {
        std::string title = "Sin título";
        std::string composer;
        double tempo = 100.0;              // inicial, negras por minuto
        std::vector<MeasureInfo> measures;
        std::vector<Part> parts;

        int numMeasures() const noexcept { return static_cast<int> (measures.size()); }
        int measureLength (int measure) const noexcept;
        int measureStart (int measure) const noexcept;     // tick absoluto
        int totalTicks() const noexcept;
        /** Compás que contiene el tick absoluto (el último si se pasa). */
        int measureAt (int absoluteTick) const noexcept;

        bool operator== (const Score&) const = default;
    };

    // --- Partes de fábrica ------------------------------------------------------------------
    enum class PartPreset
    {
        piano, voice, violin, viola, cello, flute, clarinet, trumpet, saxophone,
        guitar, guitarTab, bass, bassTab, ukuleleTab, drums, strings, organ
    };
    constexpr int numPartPresets = 17;
    const char* partPresetName (PartPreset preset) noexcept;
    Part makePart (PartPreset preset);

    /** Afinaciones de tablatura habituales. */
    struct Tuning { const char* name; std::vector<int> strings; };
    const std::vector<Tuning>& tuningPresets();

    /** Partitura nueva con las partes dadas y 'measures' compases vacíos. */
    Score makeScore (const std::vector<Part>& parts, int measures, int beats, int beatType, int keyFifths, double tempo);

    // --- Estructura ----------------------------------------------------------------------
    /** Rehace la voz: recorta lo que sobra del compás y rellena huecos con silencios. */
    void normalizeMeasure (Score& score, int part, int measure);
    void normalizeAll (Score& score);

    void insertMeasures (Score& score, int at, int count);
    void deleteMeasures (Score& score, int from, int count);
    /** Cambia el compás desde 'measure' hasta el siguiente cambio. */
    void setTimeSignature (Score& score, int measure, int beats, int beatType);
    void setKeySignature (Score& score, int measure, int fifths);
    void setTempo (Score& score, int measure, double tempo);
    bool addPart (Score& score, Part part);
    void removePart (Score& score, int part);
    void movePart (Score& score, int from, int to);

    // --- Edición ---------------------------------------------------------------------------
    struct Position
    {
        int part = 0;
        int measure = 0;
        int voice = 0;
        int tick = 0;              // dentro del compás
        bool operator== (const Position&) const = default;
    };

    /** Evento que empieza en el tick o lo contiene (índice), o -1. */
    int eventIndexAt (const std::vector<Event>& voice, int tick) noexcept;
    int eventStart (const std::vector<Event>& voice, int index) noexcept;

    /**
        Escribe una nota, acorde o silencio en la posición, sobrescribiendo lo que hubiera.
        Si no cabe en el compás, continúa en el siguiente con una ligadura (se crean compases
        si hace falta). Los grupos irregulares no pueden cruzar la barra.
        Devuelve la posición siguiente, o nada si no se pudo escribir.
    */
    std::optional<Position> write (Score& score, Position at, const Event& event);

    /** Añade una nota al acorde del evento de la posición (si es silencio, lo convierte). */
    bool addToChord (Score& score, Position at, const Note& note);
    /** Convierte el evento en silencio (en la voz 2 se borra si se queda sin notas). */
    bool erase (Score& score, Position at);
    /** Sube o baja todas las notas del evento (semitonos), recalculando nombres y cuerdas. */
    bool transposeEvent (Score& score, Position at, int semitones);
    /** Cambia la enarmonía de la nota más aguda (Do# <-> Reb). */
    bool respell (Score& score, Position at);
    bool toggleTie (Score& score, Position at);
    bool setVelocity (Score& score, Position at, int velocity);
    /** Cambia la cuerda de las notas (tablatura): +1 hacia las graves. */
    bool moveString (Score& score, Position at, int direction);
    void setChordSymbol (Score& score, int part, int measure, int tick, const std::string& text);

    /** Avanza o retrocede un evento (de la voz de la posición), cruzando compases. */
    Position nextPosition (const Score& score, Position at);
    Position previousPosition (const Score& score, Position at);

    // --- Tablatura y percusión ---------------------------------------------------------------
    /** Cuerda más cómoda (traste más bajo) para una altura; -1 si no cabe. */
    int autoString (const Part& part, int soundingMidi) noexcept;
    /** Cuerda y traste efectivos de una nota (con la cuerda elegida o la automática). */
    struct StringFret { int string = -1; int fret = -1; };
    StringFret stringFret (const Part& part, const Note& note) noexcept;
    /** Cuerdas y trastes de un acorde (cada nota en una cuerda distinta). */
    std::vector<StringFret> chordStrings (const Part& part, const std::vector<Note>& notes);

    struct DrumInfo
    {
        int midi;
        const char* name;
        int staffStep;     // posición en el pentagrama: 0 = 1.ª línea (abajo), 1 = 1.er espacio...
        bool cross;        // cabeza en aspa (platos)
        char key;          // tecla para escribirlo
    };
    const std::vector<DrumInfo>& drumMap();
    const DrumInfo* drumInfo (int midi) noexcept;
    const DrumInfo* drumForStaffStep (int staffStep) noexcept;

    /** Posición en el pentagrama de una nota (0 = 1.ª línea), según la clave. */
    int staffStep (Clef clef, int step, int octave) noexcept;
    /** Altura natural en esa posición del pentagrama (paso y octava). */
    void stepAtStaffPosition (Clef clef, int staffPosition, int& step, int& octave) noexcept;
    /** Alteración de la armadura para ese paso (0, 1 o -1). */
    int keyAlter (int keyFifths, int step) noexcept;

    // --- Reproducción --------------------------------------------------------------------
    struct PlayNote
    {
        int part = 0;
        int start = 0;             // tick absoluto
        int length = 0;            // ticks (ligaduras unidas)
        int midi = 60;             // altura que suena
        int velocity = 90;
    };
    /** Notas que suenan, ordenadas por inicio. */
    std::vector<PlayNote> playNotes (const Score& score);

    struct TempoMap
    {
        struct Point { int tick; double seconds; double bpm; };
        std::vector<Point> points;
        double secondsAt (int tick) const noexcept;
        int tickAt (double seconds) const noexcept;
    };
    TempoMap tempoMap (const Score& score);

    // --- Desde notas sueltas (MIDI importado, grabación, caja de ritmos) ----------------
    struct RawNote
    {
        int start = 0;             // ticks (480 por negra)
        int length = 0;
        int midi = 60;
        int velocity = 90;
    };

    struct PlaceOptions
    {
        bool allowTriplets = true;
        /** Notas de una grabación (finales poco exactos): cierra los huecos cortos y no abre voces por solapes pequeños. */
        bool tidy = false;
    };

    /**
        Coloca notas en una parte a partir del tick absoluto 'offset' y añade compases si hace falta:
        - cuantiza a semicorcheas o tresillos de corchea, lo que mejor encaje en cada pulso;
        - agrupa en acordes las que empiezan juntas;
        - en los pentagramas reparte lo que suena a la vez entre las dos voces, recortando lo menos
          posible (en tablatura y percusión usa solo la primera);
        - escribe las figuras de modo que se vean los pulsos del compás, con ligaduras.
        Con más de dos líneas a la vez, algo se recorta: la partitura tiene dos voces por parte.
    */
    void placeNotes (Score& score, int part, std::vector<RawNote> notes, int offset, const PlaceOptions& options);
    void placeNotes (Score& score, int part, std::vector<RawNote> notes, int offset, bool allowTriplets);
}
