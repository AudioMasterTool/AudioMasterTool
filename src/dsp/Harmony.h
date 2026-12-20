#pragma once

#include "dsp/Chroma.h"
#include "dsp/NoteUtils.h"

#include <string>
#include <vector>

namespace amt::dsp
{
    // =====================================================================================
    // Acordes y tonalidades (C++ puro, con tests)
    // =====================================================================================

    enum class ChordQuality { major, minor, dominant7, major7, minor7, diminished, sus4 };
    constexpr int numChordQualities = 7;

    /** Intervalos (semitonos desde la fundamental) de cada tipo. */
    const std::vector<int>& chordIntervals (ChordQuality quality);

    struct Chord
    {
        bool none = true;                 // sin acorde (silencio, solo percusión, ruido)
        int root = 0;                     // 0 = Do ... 11 = Si
        ChordQuality quality = ChordQuality::major;
        int bass = -1;                    // nota del bajo si no es la fundamental (inversión); -1 = fundamental

        bool operator== (const Chord&) const = default;
        Chord transposed (int semitones) const;
    };

    struct Key
    {
        int tonic = 0;                    // 0 = Do ... 11 = Si
        bool minor = false;
        bool operator== (const Key&) const = default;

        /** Armadura en quintas (-7..7): positivos = sostenidos. */
        int fifths() const noexcept;
        bool usesFlats() const noexcept { return fifths() < 0; }
        Key relative() const noexcept;
        Key transposed (int semitones) const noexcept;
    };

    /** "Do mayor", "La menor", "Fa# menor", "Sib mayor"... (en solfeo, la forma habitual en español). */
    std::string keyName (const Key& key);
    /** Nombre de una nota con la grafía de la tonalidad. */
    std::string pitchClassName (int pitchClass, NoteNaming naming, bool flats);
    /** "Am", "C7", "Cmaj7", "Bdim", "Csus4", "C/E" (o "Lam", "Do7", "Do/Mi"...). "N.C." sin acorde. */
    std::string chordName (const Chord& chord, NoteNaming naming, bool flats);
    /** Etiqueta del formato .lab de MIREX ("A:min", "C:maj", "G:7", "C:maj/3", "N"). */
    std::string chordLabel (const Chord& chord);

    /** Un acorde en un tramo de tiempo. */
    struct ChordSpan
    {
        double start = 0.0, end = 0.0;    // segundos
        Chord chord;
        double duration() const noexcept { return end - start; }
    };

    // --- Tonalidad ----------------------------------------------------------------------
    struct KeyEstimate
    {
        Key key;
        Key alternative;                  // la segunda más probable
        double confidence = 0.0;          // 0..1: separación entre la primera y la segunda
    };

    /**
        Perfiles de Krumhansl y Kessler (1982) correlados con el cromagrama medio (ponderado
        por duración). Con acordes, cuenta además cuánto tiempo suenan acordes de la
        tonalidad y su acorde de tónica (y si cierra o abre la canción): así se corrigen las
        confusiones con la relativa (Do mayor / La menor) y con las vecinas (Sib / Mib).
    */
    KeyEstimate estimateKey (const PitchClasses& meanChroma, const std::vector<ChordSpan>& chords = {});

    // --- Acordes ------------------------------------------------------------------------
    enum class ChordDetail
    {
        basic,     // mayor y menor
        full       // también séptimas, sus4 y disminuidos
    };

    struct ChordOptions
    {
        ChordDetail detail = ChordDetail::full;
        double selfTransition = 0.55;     // probabilidad de seguir en el mismo acorde de un pulso al siguiente
        double sharpness = 22.0;          // confianza en la plantilla (coseno -> logaritmo de verosimilitud)
        double bassWeight = 1.2;
        double keyBonus = 0.6;            // ventaja (log) de los acordes de la tonalidad
        double silenceDb = -55.0;         // por debajo: sin acorde
        double compression = 0.7;         // exponente sobre el cromagrama: que la fundamental (reforzada por
                                          // los armónicos del bajo) no tape la séptima
        double bassHarmonic = 0.5;        // en las hipótesis de inversión, cuánto se descuenta de los agudos la quinta
                                          // que pone el tercer armónico de la nota del bajo
    };

    /** Unidad de análisis (normalmente un pulso): cromagrama de agudos y graves y nivel. */
    struct ChromaSegment
    {
        double start = 0.0, end = 0.0;
        PitchClasses treble {}, bass {};
        double levelDb = -120.0;
    };

    /**
        Reconocimiento por plantillas con armónicos (fundamental, octava, quinta) y modelo
        oculto de Markov (Viterbi) sobre los segmentos: los acordes tienden a durar varios
        pulsos y los de la tonalidad son algo más probables. El bajo ayuda a elegir la
        fundamental y marca las inversiones (C/E). Une segmentos iguales seguidos.
    */
    std::vector<ChordSpan> recognizeChords (const std::vector<ChromaSegment>& segments, const Key* key,
                                            const ChordOptions& options = {});

    // --- Compás ------------------------------------------------------------------------
    struct MeterEstimate
    {
        int beatsPerBar = 4;
        int downbeat = 0;                 // índice del primer pulso que es "1" (0 .. beatsPerBar-1)
        double confidence = 0.0;          // fracción de los cambios de acorde que caen en el "1"
    };

    /** Compás (3 o 4 tiempos) y dónde cae el "1", según dónde cambian los acordes y los acentos. */
    MeterEstimate estimateMeter (const std::vector<double>& beats, const std::vector<ChordSpan>& chords,
                                 const std::vector<double>& beatAccent = {});

    // --- Utilidades para el músico -----------------------------------------------------
    struct CapoSuggestion
    {
        int fret = 0;                     // 0 = sin cejilla
        double easyShare = 0.0;           // fracción del tiempo con posturas abiertas
        double easyShareWithout = 0.0;    // lo mismo sin cejilla
    };
    /** Cejilla (0..5) que deja más tiempo en posturas fáciles de guitarra (las abiertas: Do, Re, Mi, Sol, La, Lam, Rem, Mim..., y Fa y Sim). */
    CapoSuggestion suggestCapo (const std::vector<ChordSpan>& chords);

    /** Acorde que suena en un instante (o "sin acorde"). */
    Chord chordAt (const std::vector<ChordSpan>& chords, double seconds);

    struct SheetOptions
    {
        NoteNaming naming = NoteNaming::English;
        bool flats = false;
        int transpose = 0;                // semitonos
        int barsPerLine = 4;
    };
    /**
        Hoja de acordes en texto: "| Am      | F   C   | ..." con 'barsPerLine' compases por
        línea. Cada compás muestra el acorde con el que empieza y los cambios de dentro.
        Los compases del final que solo tienen silencio no se escriben.
        'downbeat' = índice del primer "1" en 'beats' (los pulsos anteriores son una anacrusa).
    */
    std::string chordSheet (const std::vector<ChordSpan>& chords, const std::vector<double>& beats,
                            int beatsPerBar, int downbeat, const SheetOptions& options);

    /** Acordes con tiempos en formato .lab ("inicio fin etiqueta", segundos). */
    std::string chordLab (const std::vector<ChordSpan>& chords, int transpose = 0);
}
