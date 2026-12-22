#pragma once

#include "studio/Timeline.h"

#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace amt::studio
{
    /** Cambio de tempo o de compás al empezar un compás (el 1 es el del principio y no va en la lista). */
    struct TempoChange
    {
        int bar = 2;             // compás en el que empieza (2 o más)
        double bpm = 100.0;
        int beatsPerBar = 4;
        bool operator== (const TempoChange&) const = default;
    };

    /**
        Tempo y compás a lo largo de la canción. Los cambios van siempre a principio de compás, así
        que las posiciones «compás y tiempo» no se descolocan al cambiar un tempo de antes.

        Los pulsos («beats») se cuentan desde 0 al principio de la canción; antes del principio (cuenta
        previa) se sigue con el primer tempo. Sin JUCE; las consultas no reservan memoria.
    */
    class TempoMap
    {
    public:
        static constexpr double minBpm = 30.0, maxBpm = 300.0;
        static constexpr int maxBeatsPerBar = 12, maxChanges = 200, maxBar = 9999;

        /** Los cambios se ordenan, se limitan a valores válidos y se quitan los que no cambian nada. */
        explicit TempoMap (double bpm = 100.0, int beatsPerBar = 4, std::vector<TempoChange> changes = {});

        double getInitialBpm() const noexcept      { return segments.front().bpm; }
        int getInitialBeatsPerBar() const noexcept { return segments.front().beatsPerBar; }
        const std::vector<TempoChange>& getChanges() const noexcept { return changes; }
        bool isConstant() const noexcept { return changes.empty(); }
        bool hasMeterChanges() const noexcept;

        /** Los mismos cambios con otro tempo o compás al principio. */
        TempoMap withInitial (double bpm, int beatsPerBar) const { return TempoMap (bpm, beatsPerBar, changes); }

        /** Solo el tempo y el compás del principio. */
        TempoMap withoutChanges() const { return TempoMap (getInitialBpm(), getInitialBeatsPerBar()); }
        /**
            Quitar o insertar un tramo de la canción: si son compases enteros, los cambios de después se mueven
            con ellos. nullopt si el tramo no empieza y acaba en compás (los cambios se quedan donde están).
        */
        std::optional<TempoMap> withoutTime (std::int64_t from, std::int64_t to, double sampleRate) const;
        std::optional<TempoMap> withTimeInserted (std::int64_t at, std::int64_t length, double sampleRate) const;

        double secondsAtBeat (double beat) const noexcept;
        double beatAtSeconds (double seconds) const noexcept;
        /** Pulso en el que empieza un compás (1 = el primero; 0 y negativos, antes del principio). */
        double beatOfBar (std::int64_t bar) const noexcept;
        double secondsOfBar (std::int64_t bar) const noexcept { return secondsAtBeat (beatOfBar (bar)); }

        struct Position
        {
            std::int64_t bar = 1;
            double beat = 0.0;       // pulsos desde el principio del compás
        };
        Position positionAtBeat (double beat) const noexcept;
        /** Compás con decimales (1 = principio; 2,5 = mitad del segundo). */
        double fractionalBar (double beat) const noexcept;
        double beatOfFractionalBar (double bar) const noexcept;

        double bpmAtSeconds (double seconds) const noexcept;
        int beatsPerBarAtSeconds (double seconds) const noexcept;
        int beatsPerBarOfBar (std::int64_t bar) const noexcept;

        // --- En muestras ------------------------------------------------------------------------
        double beatAt (std::int64_t sample, double sampleRate) const noexcept { return beatAtSeconds (static_cast<double> (sample) / sampleRate); }
        /** Muestra en la que cae un pulso (redondeada como el metrónomo). */
        std::int64_t sampleAtBeat (double beat, double sampleRate) const noexcept
        {
            return static_cast<std::int64_t> (std::floor (secondsAtBeat (beat) * sampleRate + 0.5));
        }
        /** Compás y tiempo (de 1 en adelante) de una posición; negativa durante la cuenta previa. */
        BarBeat barBeatAt (std::int64_t sample, double sampleRate) const noexcept;
        /** Primera muestra del compás que contiene la posición. */
        std::int64_t barStartAt (std::int64_t sample, double sampleRate) const noexcept;

        /** Posición más cercana de una rejilla de 'grid' pulsos (0 = compases enteros) que empieza en cada compás. */
        double snapBeat (double beat, double grid) const noexcept;

        /** Principio de la casilla de la rejilla en la que cae (misma rejilla que snapBeat). */
        double floorBeat (double beat, double grid) const noexcept;
        /** Lo que dura la casilla de la rejilla en esa posición (segundos). */
        double gridSecondsAt (double seconds, double grid) const noexcept;

        enum class Line { bar, beat, division };
        /**
            Líneas de la rejilla entre dos momentos: fn (segundos, clase, número de compás). 'grid' en pulsos;
            0 = solo compases. No llama antes del principio de la canción.
        */
        template <typename Fn>
        void forEachLine (double fromSeconds, double toSeconds, double grid, Fn&& fn) const
        {
            for (auto bar = std::max<std::int64_t> (1, positionAtBeat (beatAtSeconds (fromSeconds)).bar);; ++bar)
            {
                const double start = beatOfBar (bar), end = beatOfBar (bar + 1);
                const double startSeconds = secondsAtBeat (start);
                if (startSeconds > toSeconds)
                    return;
                fn (startSeconds, Line::bar, bar);
                if (grid <= 0.0)
                    continue;
                const double perBeat = 60.0 / bpmAtSeconds (startSeconds);
                for (int i = 1; start + i * grid < end - 1.0e-6; ++i)
                    fn (startSeconds + i * grid * perBeat, std::abs (std::remainder (i * grid, 1.0)) < 1.0e-6 ? Line::beat : Line::division, bar);
            }
        }

        /** Tempo en una posición y, si cambia dentro de las 'count' muestras siguientes, dónde. */
        struct Span
        {
            double beat = 0.0;               // pulso de la primera muestra
            double samplesPerBeat = 0.0;
            int changeOffset = -1;           // muestra en la que cambia el tempo (-1: no cambia)
            double changeBeat = 0.0;
            double samplesPerBeatAfter = 0.0;
        };
        Span spanAt (std::int64_t sample, int count, double sampleRate) const noexcept;

        /** Llama a fn (muestra desde 'from', es principio de compás) por cada pulso de [from, from + count). */
        template <typename Fn>
        void forEachBeat (std::int64_t from, int count, double sampleRate, Fn&& fn) const
        {
            if (sampleRate <= 0.0 || count <= 0)
                return;
            for (double beat = std::floor (beatAt (from, sampleRate)) - 1.0;; beat += 1.0)
            {
                const auto sample = sampleAtBeat (beat, sampleRate);
                if (sample >= from + count)
                    break;
                if (sample >= from)
                    fn (static_cast<int> (sample - from), positionAtBeat (beat).beat < 0.5);
            }
        }

        bool operator== (const TempoMap& o) const { return changes == o.changes && initial == o.initial; }

    private:
        struct Segment
        {
            std::int64_t bar;        // primer compás
            double beat, seconds;    // dónde empieza
            double bpm;
            int beatsPerBar;
        };
        const Segment& segmentAtBeat (double beat) const noexcept;
        const Segment& segmentAtSeconds (double seconds) const noexcept;
        const Segment& segmentAtBar (std::int64_t bar) const noexcept;

        TempoChange initial;
        std::vector<TempoChange> changes;
        std::vector<Segment> segments;       // al menos uno
    };
}
