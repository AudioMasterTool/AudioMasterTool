#pragma once

#include "dsp/NoteUtils.h"
#include "score/Score.h"
#include "studio/MidiSequence.h"

#include <cstdint>
#include <string>
#include <vector>

namespace amt::theory
{
    /**
        Teoría para las herramientas de composición (C++ puro, con tests): tipos de acorde y de
        escala, grafía correcta de las notas (Fa# mayor lleva Mi#, no Fa), acordes de una
        tonalidad con su grado y su función, círculo de quintas, progresiones (estilos
        conocidos y una generada con reglas de armonía funcional), digitaciones de guitarra
        calculadas para cualquier afinación y reconocer un acorde a partir de sus notas.
    */
    using dsp::NoteNaming;

    int wrap12 (int value) noexcept;

    // --- Acordes y escalas -------------------------------------------------------------------
    struct ChordType
    {
        const char* id;            // "maj", "m7"...
        const char* symbol;        // lo que va tras la fundamental: "", "m", "7", "maj7"...
        const char* name;          // "Mayor", "Menor con séptima"...
        std::vector<int> intervals;   // semitonos desde la fundamental
        std::vector<int> degrees;     // grado de cada intervalo (0 = fundamental, 2 = tercera, 4 = quinta, 6 = séptima, 1 = novena/segunda, 3 = cuarta, 5 = sexta)
    };
    const std::vector<ChordType>& chordTypes();
    int chordTypeIndex (const std::string& id);   // -1 si no existe

    struct ScaleType
    {
        const char* id;
        const char* name;
        std::vector<int> intervals;
    };
    const std::vector<ScaleType>& scaleTypes();
    int scaleTypeIndex (const std::string& id);

    /** Nombre de nota con la grafía de una tonalidad (bemoles o sostenidos). */
    std::string pitchName (int pitchClass, NoteNaming naming, bool flats);
    /** Nombre de nota a partir de su letra (0 = Do/C ... 6 = Si/B) y su altura: Mi#, Dob, Fa##... */
    std::string spelledName (int letter, int pitchClass, NoteNaming naming);
    /** Letra (0..6) más natural para una nota con sostenidos o bemoles. */
    int letterOf (int pitchClass, bool flats) noexcept;

    /** Notas de una escala bien escritas (para escalas de 7 notas; las demás, con sostenidos o bemoles). */
    std::vector<std::string> scaleNoteNames (int root, int scaleType, NoteNaming naming, bool flats);
    /** Intervalos de la escala como "1 2 b3 4 5 b6 b7". */
    std::vector<std::string> scaleDegreeLabels (int scaleType);

    struct Chord
    {
        int root = 0;              // 0 = Do
        int type = 0;              // índice en chordTypes()
        int bass = -1;             // nota del bajo si no es la fundamental (acorde "barra")
        bool operator== (const Chord&) const = default;
    };
    std::string chordName (const Chord& chord, NoteNaming naming, bool flats);
    std::vector<int> chordPitchClasses (const Chord& chord);
    /** Notas del acorde bien escritas (Do Mi Sol, Fa# La# Do#...). */
    std::vector<std::string> chordNoteNames (const Chord& chord, NoteNaming naming, bool flats);
    /** Intervalos como "1 3 5 b7". */
    std::vector<std::string> chordIntervalLabels (const Chord& chord);
    /**
        Notas MIDI para tocarlo en el piano: posición fundamental desde la fundamental más
        cercana a 'centre' (por defecto Do4) y el bajo una octava por debajo de esa fundamental.
    */
    std::vector<int> pianoVoicing (const Chord& chord, int centre = 60, bool withBass = true);

    /** Acordes que forman exactamente esas notas (de más a menos probable). 'bass' = nota más grave o -1. */
    std::vector<Chord> identifyChords (const std::vector<int>& pitchClasses, int bass);

    // --- Tonalidad ------------------------------------------------------------------------------
    struct Key
    {
        int tonic = 0;
        bool minor = false;
        bool operator== (const Key&) const = default;
        /** Armadura en quintas (-7..7, positivo = sostenidos). */
        int fifths() const noexcept;
        bool usesFlats() const noexcept { return fifths() < 0; }
        Key relative() const noexcept;
    };
    std::string keyName (const Key& key, NoteNaming naming);
    /** "2 sostenidos: Fa#, Do#" / "Sin alteraciones". */
    std::string keySignatureText (const Key& key, NoteNaming naming);

    enum class Function { tonic, subdominant, dominant };
    const char* functionName (Function f) noexcept;

    struct DiatonicChord
    {
        int degree = 0;              // 0..6
        Chord triad, seventh;
        std::string roman;           // "I", "ii", "vii°", "V7"...
        std::string romanSeventh;    // "Imaj7", "ii7", "V7", "viiø7"...
        Function function = Function::tonic;
    };
    /** Acordes de la tonalidad. En menor, el V y el vii° de la menor armónica si 'harmonicDominant'. */
    std::vector<DiatonicChord> diatonicChords (const Key& key, bool harmonicDominant = true);
    /** Acordes (tríadas) de una escala de 7 notas cualquiera (vacío si no tiene 7). */
    std::vector<Chord> scaleTriads (int root, int scaleType);

    // --- Círculo de quintas ---------------------------------------------------------------------
    /** Las 12 tonalidades mayores en orden de quintas (Do, Sol, Re... Fa), con Fa# y Reb/Solb como en la armadura habitual. */
    std::vector<Key> circleOfFifths();

    // --- Progresiones -------------------------------------------------------------------------
    struct ProgressionStep
    {
        int offset = 0;              // semitonos desde la tónica
        const char* type = "maj";    // id del tipo de acorde
        int bars = 1;                // compases que dura (los estilos la llevan; la aleatoria, 1)
    };
    struct ProgressionStyle
    {
        const char* name;
        const char* description;
        bool minor;
        std::vector<ProgressionStep> steps;
    };
    const std::vector<ProgressionStyle>& progressionStyles();

    struct ProgressionChord
    {
        Chord chord;
        int bars = 1;
        std::string roman;           // en la tonalidad ("bVII" si es prestado)
        Function function = Function::tonic;
        bool diatonic = true;
    };
    /** Un estilo llevado a una tonalidad (si el estilo es menor y la tonalidad mayor, se usa la relativa no: la tónica pedida en menor). */
    std::vector<ProgressionChord> progressionFromStyle (int style, int tonic, bool sevenths);
    /**
        Progresión nueva con reglas de armonía funcional (tónica → subdominante → dominante →
        tónica, con sus sustitutos), que empieza en la tónica y acaba en dominante o
        subdominante para volver al principio. La misma semilla da la misma progresión.
    */
    std::vector<ProgressionChord> generateProgression (const Key& key, int length, bool sevenths, std::uint32_t seed);
    /** Grado romano de un acorde en una tonalidad ("V7", "bVI", "ii"...), y si es de la tonalidad. */
    std::string romanFor (const Chord& chord, const Key& key, bool* diatonic = nullptr, Function* function = nullptr);

    enum class Pattern { block, arpeggio, pulse };
    /** Notas de la progresión para el piano (y el bajo) a un tempo: para oírla, al estudio o a .mid. */
    studio::MidiSequence progressionSequence (const std::vector<ProgressionChord>& chords, double bpm, int beatsPerBar,
                                              Pattern pattern, bool withBass);

    /** Partitura de la progresión: piano (un acorde por compás o lo que dure) y bajo, con el cifrado encima. */
    score::Score progressionScore (const std::vector<ProgressionChord>& chords, double bpm, int beatsPerBar, const Key& key,
                                   NoteNaming naming, const std::string& title);

    // --- Guitarra ---------------------------------------------------------------------------------
    struct GuitarVoicing
    {
        std::vector<int> frets;      // por cuerda, de la más grave a la más aguda (-1 = no se toca, 0 = al aire)
        std::vector<int> fingers;    // dedo de cada cuerda (0 = ninguno, 1 = índice ... 4 = meñique)
        int barreFret = 0;           // 0 = sin cejilla
        int barreFrom = -1, barreTo = -1;   // cuerdas que pisa la cejilla
        int lowestFret = 0;          // traste más bajo pisado (para el número del diagrama)
        double cost = 0.0;           // menos = más fácil
        bool omitsFifth = false;
    };
    /**
        Digitaciones de un acorde para una afinación (notas MIDI de la cuerda más grave a la más
        aguda). Como mucho 4 dedos (la cejilla cuenta como uno), 4 trastes de abertura, todas las
        notas del acorde (la quinta se puede quitar en los de 4 o más notas), el bajo correcto
        (salvo en afinaciones reentrantes como la del ukelele) y sin cuerdas sueltas mudas en medio.
    */
    std::vector<GuitarVoicing> guitarVoicings (const Chord& chord, const std::vector<int>& tuning, int maxFret = 15, int maxResults = 8);
    /** Afinación estándar de guitarra (Mi2 La2 Re3 Sol3 Si3 Mi4). */
    std::vector<int> standardGuitar();
}
