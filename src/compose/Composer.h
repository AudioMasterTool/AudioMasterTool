#pragma once

#include "theory/MusicTheory.h"

#include <functional>
#include <map>
#include <utility>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace amt::compose
{
    /**
        Herramientas de composición en C++ puro (con tests): leer notas y acordes escritos,
        y convertir progresiones y ritmos en notas. Los tiempos van en pulsos (los tiempos del
        compás al tempo del proyecto) desde el principio de lo que se escribe; quien los usa
        los pasa a segundos con el tempo.
    */
    /** Barras de compás alrededor de un pulso: {principio de su compás, principio del siguiente}. Vacía: sin barras. */
    using BarGrid = std::function<std::pair<double, double> (double beat)>;

    /** Punto de la inflexión de una nota: pulsos desde que empieza y semitonos. */
    struct Bend
    {
        double beat = 0.0;
        double semitones = 0.0;
        bool operator== (const Bend&) const = default;
    };

    /** Un controlador MIDI: 1 modulación, 11 expresión, 64 pedal... */
    struct Control
    {
        double beat = 0.0;       // pulsos
        int number = 1;
        double value = 0.0;      // 0..127
        bool ramp = false;       // en recta hasta el siguiente punto; si no, se queda
        bool operator== (const Control&) const = default;
    };

    struct Note
    {
        double start = 0.0;      // pulsos
        double length = 1.0;     // pulsos
        int pitch = 60;          // 0..127 (Do central = C4 = 60)
        int velocity = 100;      // 1..127
        std::vector<Bend> bend {};       // recta entre puntos; empieza en su tono si no se dice otra cosa
        bool operator== (const Note&) const = default;
    };

    /** Final de la última nota (pulsos). */
    double endOfNotes (const std::vector<Note>& notes) noexcept;

    /** Ordena por inicio y altura, limita valores y quita notas vacías o repetidas (misma altura e inicio). */
    void normalise (std::vector<Note>& notes);

    // --- Notas y acordes escritos -------------------------------------------------------
    /**
        Nota escrita: "C4" (Do central, 60), "F#3", "Bb2", "Do4", "Sol#2", "Sib3" o un número
        MIDI ("60"). Octavas de -1 a 9. nullopt si no se entiende o sale de 0..127.
    */
    std::optional<int> parsePitch (std::string_view text);

    /** "C4", "F#3"... (con sostenidos). */
    std::string pitchName (int pitch);

    /**
        Cifrado de un acorde en inglés o en español: "Am7", "F#m7b5", "Bb/D", "Cmaj7", "Dsus4",
        "E5", "Lam", "Sol7", "Do/Mi", "Fa#m"... nullopt si no se entiende.
    */
    std::optional<theory::Chord> parseChord (std::string_view text);

    struct ChordSpan
    {
        theory::Chord chord;
        double beats = 4.0;
        bool rest = false;       // "N.C.": sin acorde
    };

    struct Progression
    {
        std::vector<ChordSpan> spans;
        std::string error;       // vacío si se ha entendido
        double lengthBeats() const noexcept;
    };

    /**
        Progresión escrita:
        - "Am F C G": un acorde por compás.
        - "Am | F G | C": con barras de compás, los acordes de un compás se reparten sus pulsos.
        - "Am:2 F:2 C:4": pulsos de cada acorde.
        - "%" repite el acorde anterior y "N.C." es un silencio.
    */
    Progression parseProgression (std::string_view text, int beatsPerBar);

    // --- Acompañamiento ---------------------------------------------------------------------
    enum class ChordStyle { block, pad, pulse, offbeat, arpeggio, arpeggioUpDown, strum, ballad };

    struct StyleInfo
    {
        const char* id;
        const char* description;     // UTF-8
    };
    const std::vector<StyleInfo>& chordStyles();
    std::optional<ChordStyle> chordStyleFromId (std::string_view id);

    struct ChordOptions
    {
        ChordStyle style = ChordStyle::block;
        int centre = 60;             // altura media del acorde (60 = Do central)
        int velocity = 90;
        int beatsPerBar = 4;
        double bpm = 120.0;          // para el rasgueo (separación entre cuerdas)
        bool withBass = false;       // añade la fundamental (o el bajo del acorde) una octava por debajo
    };

    /**
        Notas para tocar la progresión en un teclado o una guitarra, con enlace de voces (cada
        acorde se toca en la inversión más cercana al anterior). Los ritmos siguen la rejilla
        del compás desde el principio de la progresión.
    */
    std::vector<Note> chordNotes (const std::vector<ChordSpan>& spans, const ChordOptions& options);

    enum class BassStyle { whole, root, eighths, rootFifth, octaves, walking, syncopated };
    const std::vector<StyleInfo>& bassStyles();
    std::optional<BassStyle> bassStyleFromId (std::string_view id);

    struct BassOptions
    {
        BassStyle style = BassStyle::root;
        int lowest = 28;             // la fundamental va de 'lowest' a 'lowest' + 11 (28 = Mi1, la cuerda grave del bajo)
        int velocity = 100;
        int beatsPerBar = 4;
    };

    /** Línea de bajo sobre la progresión (en los acordes con barra, el bajo indicado). */
    std::vector<Note> bassNotes (const std::vector<ChordSpan>& spans, const BassOptions& options);

    // --- Batería -----------------------------------------------------------------------------
    struct DrumName
    {
        const char* name;            // "kick", "snare"...
        const char* spanish;         // "bombo", "caja"...
        int note;                    // nota General MIDI
    };
    const std::vector<DrumName>& drumNames();

    /** "kick", "bombo", "hihat", "36"... nullopt si no se conoce. */
    std::optional<int> drumNoteFromName (std::string_view name);

    struct DrumLine
    {
        int note = 36;
        std::string steps;           // x = normal, X = acento, o = suave, . o - = nada; espacios y | se ignoran
    };

    struct DrumPattern
    {
        std::vector<DrumLine> lines;
        int stepsPerBeat = 4;        // 1, 2, 3, 4, 6 u 8
        int swing = 50;              // 50 = recto, hasta 75 (rejillas pares)
    };

    struct DrumOptions
    {
        int beatsPerBar = 4;
        int bars = 1;                // compases que se escriben (el patrón se repite)
        bool fill = false;           // redoble en los dos últimos pulsos del último compás
        bool crashFirst = false;     // platillo al principio
    };

    struct DrumResult
    {
        std::vector<Note> notes;
        std::string error;
        int patternBars = 0;         // compases que dura el patrón
    };

    /** Golpes del patrón repetido durante 'bars' compases. Todas las líneas deben durar lo mismo (compases enteros). */
    DrumResult drumNotes (const DrumPattern& pattern, const DrumOptions& options);

    /** Patrón de un ritmo de fábrica de la caja de ritmos (por nombre, sin distinguir mayúsculas ni tildes). */
    std::optional<DrumPattern> drumPatternFromPreset (std::string_view name, int* beatsPerBar = nullptr, std::string* exactName = nullptr);

    // --- Interpretación ------------------------------------------------------------------------
    /**
        Variaciones pequeñas de fuerza (±12 · amount) y, si 'timing', de tiempo (±0,02 pulsos · amount),
        para que no suene a máquina. La misma semilla da el mismo resultado. amount 0..1.
    */
    void humanize (std::vector<Note>& notes, double amount, std::uint32_t seed, bool timing, const BarGrid& bars = {});

    /** Variaciones con unidades: milisegundos, puntos de fuerza y un desplazamiento fijo por casilla del compás. */
    struct FeelOptions
    {
        double timingMs = 0.0;                      // hasta cuánto se adelanta o se atrasa cada nota (±)
        int velocity = 0;                           // hasta cuánto cambia la fuerza (±)
        int slotsPerBeat = 4;                       // casillas por pulso
        std::map<int, double> slotOffsetsMs;        // casilla del compás (desde 1) -> ms (negativo: se adelanta)
        std::uint32_t seed = 1;
        double earlyMs = 0.0;                       // una nota que cae menos de esto antes de una barra es del compás siguiente
        bool empty() const noexcept { return timingMs <= 0.0 && velocity <= 0 && slotOffsetsMs.empty() && earlyMs <= 0.0; }
    };

    /**
        Aplica las variaciones. Ninguna nota sale de su compás: lo que se adelantaría a la barra se queda en
        ella (o se atrasa lo mismo), así que copiar o borrar compases enteros nunca pierde ni repite notas.
        'touch' decide qué notas se tocan. La misma semilla da siempre lo mismo. Devuelve cuántas estaban
        justo antes de una barra y han pasado a su compás.
    */
    int applyFeel (std::vector<Note>& notes, const FeelOptions& options, const BarGrid& bars,
                   const std::function<double (double beat)>& beatsPerMs, const std::function<bool (const Note&)>& touch = {});
}
