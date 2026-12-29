#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace amt::drums
{
    constexpr int maxLanes = 16;
    constexpr int maxPatterns = 16;
    constexpr int maxBars = 8;
    constexpr int maxBeatsPerBar = 16;
    constexpr int maxStepsPerBeat = 8;
    constexpr int maxStepsPerPattern = maxBars * maxBeatsPerBar * maxStepsPerBeat;   // 1024
    constexpr int maxSequenceEntries = 64;

    /** Velocidades que pone la rejilla al hacer clic (normal → acento → suave → nada). */
    constexpr std::uint8_t velocityNormal = 100;
    constexpr std::uint8_t velocityAccent = 127;
    constexpr std::uint8_t velocityGhost = 50;
    std::uint8_t nextVelocity (std::uint8_t current) noexcept;

    /** Forma rítmica de un patrón. */
    struct PatternShape
    {
        int beatsPerBar = 4;     // numerador del compás (1..16)
        int beatUnit = 4;        // denominador: 2, 4, 8 o 16
        int stepsPerBeat = 4;    // figura de la rejilla dentro de cada pulso: 1, 2, 3, 4, 6 u 8
        int bars = 1;            // 1..8
        int swing = 50;          // 50 = recto, 66 ≈ tresillo, hasta 75 (solo con rejillas pares)

        int numSteps() const noexcept { return bars * beatsPerBar * stepsPerBeat; }
        double quartersPerBeat() const noexcept { return 4.0 / beatUnit; }
        double stepQuarters() const noexcept { return quartersPerBeat() / stepsPerBeat; }
        double lengthQuarters() const noexcept { return bars * beatsPerBar * quartersPerBeat(); }

        /** Posición de un paso en negras desde el inicio del patrón (con swing). */
        double stepTime (int step) const noexcept;

        bool isValid() const noexcept;
        /** Ajusta los valores fuera de rango. */
        void clamp() noexcept;

        bool operator== (const PatternShape&) const = default;
    };

    struct Pattern
    {
        std::string name;
        PatternShape shape;
        std::vector<std::uint8_t> steps;   // [carril * maxStepsPerPattern + paso], velocidad 0..127

        Pattern();
        std::uint8_t get (int lane, int step) const noexcept;
        void set (int lane, int step, std::uint8_t velocity) noexcept;
        void clear() noexcept;
        bool isEmpty() const noexcept;
        /** Cambia la forma conservando los golpes que caen en el mismo momento musical. */
        void reshape (const PatternShape& newShape);
    };

    struct Lane
    {
        std::string name;
        int sound = 0;           // índice de dsp::DrumSound para el kit sintetizado
        int note = 36;           // nota MIDI para instrumentos de la biblioteca y la exportación MIDI
        float volume = 0.8f;
        float pan = 0.0f;
        bool mute = false;
        bool solo = false;
        std::string sample;      // muestra propia (ruta del archivo): suena en lugar del kit o del instrumento. Vacío: ninguna
    };

    struct SequenceEntry
    {
        int pattern = 0;
        int repeats = 1;         // 1..16
        bool operator== (const SequenceEntry&) const = default;
    };

    struct Song
    {
        double tempo = 100.0;                  // negras por minuto
        std::vector<Lane> lanes;
        std::vector<Pattern> patterns;         // siempre maxPatterns
        std::vector<SequenceEntry> sequence;   // modo canción
        bool songMode = false;                 // false: repite el patrón actual
        bool loop = true;                      // modo canción: volver al principio al acabar
        int currentPattern = 0;

        Song();
        /** Kit por defecto (12 carriles General MIDI). */
        static std::vector<Lane> defaultLanes();

        /** Duración de la canción en negras (o del patrón actual en modo patrón). */
        double lengthQuarters() const noexcept;
        bool laneAudible (int lane) const noexcept;
    };

    /** Un tramo de la línea de tiempo de la canción: qué patrón suena y desde cuándo. */
    struct Segment
    {
        int pattern;
        double start;    // negras
        double length;   // negras
    };

    /** Línea de tiempo (sin bucle) de la canción o del patrón actual. */
    std::vector<Segment> timeline (const Song& song);

    /**
        Golpes que caen en [fromQuarter, toQuarter). Llama a fn (quarterTime, lane, velocity, stepLengthQuarters).
        Si la canción repite (patrón o bucle), la línea de tiempo se repite indefinidamente.
        No reserva memoria si 'segments' ya está calculado (usar la versión con segmentos en tiempo real).
    */
    template <typename StepSource, typename Fn>
    void forEachHit (const std::vector<Segment>& segments, double totalLength, bool repeat,
                     const std::vector<PatternShape>& shapes, const StepSource& steps,
                     double fromQuarter, double toQuarter, Fn&& fn)
    {
        if (segments.empty() || totalLength <= 0.0 || toQuarter <= fromQuarter)
            return;

        const double firstCycle = repeat ? std::floor (fromQuarter / totalLength) : 0.0;
        const double lastCycle = repeat ? std::floor (toQuarter / totalLength) : 0.0;

        for (double cycle = std::max (0.0, firstCycle); cycle <= lastCycle; cycle += 1.0)
        {
            const double cycleStart = cycle * totalLength;
            for (const auto& seg : segments)
            {
                const double segStart = cycleStart + seg.start;
                const double segEnd = segStart + seg.length;
                if (segEnd <= fromQuarter || segStart >= toQuarter)
                    continue;

                const auto& shape = shapes[static_cast<size_t> (seg.pattern)];
                const double stepLen = shape.stepQuarters();
                const int total = shape.numSteps();
                // Pasos candidatos (el swing mueve como mucho medio paso)
                const int first = std::max (0, static_cast<int> (std::floor ((fromQuarter - segStart) / stepLen)) - 1);
                const int last = std::min (total - 1, static_cast<int> (std::ceil ((toQuarter - segStart) / stepLen)) + 1);

                for (int step = first; step <= last; ++step)
                {
                    const double t = segStart + shape.stepTime (step);
                    if (t < fromQuarter || t >= toQuarter || t >= segEnd)
                        continue;
                    for (int lane = 0; lane < steps.numLanes(); ++lane)
                        if (const int v = steps.velocity (seg.pattern, lane, step); v > 0)
                            fn (t, lane, v, stepLen);
                }
            }
        }
    }

    /** Fuente de pasos sobre un Song (para pruebas, exportación y render). */
    struct SongSteps
    {
        const Song& song;
        int numLanes() const noexcept { return static_cast<int> (song.lanes.size()); }
        int velocity (int pattern, int lane, int step) const noexcept
        {
            return song.laneAudible (lane) ? song.patterns[static_cast<size_t> (pattern)].get (lane, step) : 0;
        }
    };

    std::vector<PatternShape> shapesOf (const Song& song);

    // --- Ritmos de fábrica -------------------------------------------------------------
    struct RhythmPreset
    {
        const char* name;        // UTF-8
        const char* style;       // UTF-8 (Rock, Pop, Latino...)
        double tempo;            // tempo habitual del estilo (negras por minuto); se aplica al cargarlo
        PatternShape shape;
        /** Líneas "nota:pasos", con x = normal, X = acento, o = suave, . = nada. */
        std::vector<std::pair<int, const char*>> lines;
    };

    const std::vector<RhythmPreset>& rhythmPresets();

    /**
        Aplica un ritmo a un patrón, poniendo cada nota en el carril que la tenga. Si falta
        un carril para alguna nota (p. ej. pandereta o cencerro) y cabe, se añade.
        @returns true si se han añadido carriles.
    */
    bool applyPreset (const RhythmPreset& preset, std::vector<Lane>& lanes, Pattern& pattern);

    // --- Exportación MIDI -------------------------------------------------------------
    /**
        Archivo MIDI estándar (tipo 0, 480 pulsos por negra, canal 10) con la
        canción una vez (o el patrón actual repetido 'patternRepeats' veces en modo patrón).
        Incluye tempo y cambios de compás.
    */
    std::vector<std::uint8_t> writeMidiFile (const Song& song, int patternRepeats = 4);
}
