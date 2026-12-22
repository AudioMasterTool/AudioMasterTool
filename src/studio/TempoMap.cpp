#include "studio/TempoMap.h"

#include <algorithm>

namespace amt::studio
{
    namespace
    {
        // Los pulsos calculados desde segundos o muestras pueden quedarse un pelo antes del pulso exacto
        constexpr double epsilon = 1.0e-9;
    }

    TempoMap::TempoMap (double bpm, int beatsPerBar, std::vector<TempoChange> list)
    {
        auto validBpm = [] (double v) { return std::isfinite (v) ? std::clamp (v, minBpm, maxBpm) : 100.0; };
        auto validBeats = [] (int v) { return std::clamp (v, 1, maxBeatsPerBar); };

        initial = { 1, validBpm (bpm), validBeats (beatsPerBar) };
        segments.push_back ({ 1, 0.0, 0.0, initial.bpm, initial.beatsPerBar });
        std::stable_sort (list.begin(), list.end(), [] (const TempoChange& a, const TempoChange& b) { return a.bar < b.bar; });
        for (size_t i = 0; i < list.size() && changes.size() < static_cast<size_t> (maxChanges); ++i)
        {
            auto c = list[i];
            if (c.bar < 2 || c.bar > maxBar || (i + 1 < list.size() && list[i + 1].bar == c.bar))
                continue;                                  // dos en el mismo compás: vale el último
            c.bpm = validBpm (c.bpm);
            c.beatsPerBar = validBeats (c.beatsPerBar);
            const auto& last = segments.back();
            if (c == TempoChange { c.bar, last.bpm, last.beatsPerBar })
                continue;
            const double beats = static_cast<double> ((c.bar - last.bar) * last.beatsPerBar);
            const Segment next { c.bar, last.beat + beats, last.seconds + beats * 60.0 / last.bpm, c.bpm, c.beatsPerBar };
            segments.push_back (next);
            changes.push_back (c);
        }
    }

    bool TempoMap::hasMeterChanges() const noexcept
    {
        return std::any_of (segments.begin(), segments.end(), [this] (const Segment& s) { return s.beatsPerBar != segments.front().beatsPerBar; });
    }

    const TempoMap::Segment& TempoMap::segmentAtBeat (double beat) const noexcept
    {
        size_t i = segments.size() - 1;
        while (i > 0 && segments[i].beat > beat + epsilon)
            --i;
        return segments[i];
    }

    const TempoMap::Segment& TempoMap::segmentAtSeconds (double seconds) const noexcept
    {
        size_t i = segments.size() - 1;
        while (i > 0 && segments[i].seconds > seconds + epsilon)
            --i;
        return segments[i];
    }

    const TempoMap::Segment& TempoMap::segmentAtBar (std::int64_t bar) const noexcept
    {
        size_t i = segments.size() - 1;
        while (i > 0 && segments[i].bar > bar)
            --i;
        return segments[i];
    }

    double TempoMap::secondsAtBeat (double beat) const noexcept
    {
        const auto& s = segmentAtBeat (beat);
        return s.seconds + (beat - s.beat) * 60.0 / s.bpm;
    }

    double TempoMap::beatAtSeconds (double seconds) const noexcept
    {
        const auto& s = segmentAtSeconds (seconds);
        return s.beat + (seconds - s.seconds) * s.bpm / 60.0;
    }

    double TempoMap::beatOfBar (std::int64_t bar) const noexcept
    {
        const auto& s = segmentAtBar (bar);
        return s.beat + static_cast<double> ((bar - s.bar) * s.beatsPerBar);
    }

    TempoMap::Position TempoMap::positionAtBeat (double beat) const noexcept
    {
        const auto& s = segmentAtBeat (beat);
        const auto bars = static_cast<std::int64_t> (std::floor ((beat - s.beat + epsilon) / s.beatsPerBar));
        return { s.bar + bars, std::max (0.0, beat - s.beat - static_cast<double> (bars * s.beatsPerBar)) };
    }

    double TempoMap::fractionalBar (double beat) const noexcept
    {
        const auto& s = segmentAtBeat (beat);
        return static_cast<double> (s.bar) + (beat - s.beat) / s.beatsPerBar;
    }

    double TempoMap::beatOfFractionalBar (double bar) const noexcept
    {
        const auto& s = segmentAtBar (static_cast<std::int64_t> (std::floor (bar + epsilon)));
        return s.beat + (bar - static_cast<double> (s.bar)) * s.beatsPerBar;
    }

    double TempoMap::bpmAtSeconds (double seconds) const noexcept           { return segmentAtSeconds (seconds).bpm; }
    int TempoMap::beatsPerBarAtSeconds (double seconds) const noexcept      { return segmentAtSeconds (seconds).beatsPerBar; }
    int TempoMap::beatsPerBarOfBar (std::int64_t bar) const noexcept        { return segmentAtBar (bar).beatsPerBar; }

    std::optional<TempoMap> TempoMap::withoutTime (std::int64_t from, std::int64_t to, double sampleRate) const
    {
        const auto first = barBeatAt (from, sampleRate).bar, next = barBeatAt (to, sampleRate).bar;
        if (isConstant() || std::abs (barStartAt (from, sampleRate) - from) > 1 || std::abs (barStartAt (to, sampleRate) - to) > 1 || next <= first)
            return std::nullopt;
        std::vector<TempoChange> list;
        for (const auto& c : changes)
            if (c.bar < first)
                list.push_back (c);
        // Lo que queda después del corte sigue a su tempo
        const auto& after = segmentAtBar (next);
        if (first <= 1)
        {
            for (const auto& c : changes)
                if (c.bar > next)
                    list.push_back ({ static_cast<int> (c.bar - (next - first)), c.bpm, c.beatsPerBar });
            return TempoMap (after.bpm, after.beatsPerBar, std::move (list));
        }
        list.push_back ({ static_cast<int> (first), after.bpm, after.beatsPerBar });
        for (const auto& c : changes)
            if (c.bar > next)
                list.push_back ({ static_cast<int> (c.bar - (next - first)), c.bpm, c.beatsPerBar });
        return TempoMap (getInitialBpm(), getInitialBeatsPerBar(), std::move (list));
    }

    std::optional<TempoMap> TempoMap::withTimeInserted (std::int64_t at, std::int64_t length, double sampleRate) const
    {
        const auto bar = barBeatAt (at, sampleRate).bar;
        if (isConstant() || std::abs (barStartAt (at, sampleRate) - at) > 1)
            return std::nullopt;
        // El hueco va al tempo de lo que hay antes
        const auto& before = segmentAtBar (std::max<std::int64_t> (1, bar - 1));
        const double barSamples = sampleRate * 60.0 / before.bpm * before.beatsPerBar;
        const double bars = static_cast<double> (length) / barSamples;
        const auto count = static_cast<std::int64_t> (std::llround (bars));
        if (count < 1 || std::abs (bars - static_cast<double> (count)) * barSamples > 2.0)
            return std::nullopt;
        auto list = changes;
        for (auto& c : list)
            if (c.bar >= bar)
                c.bar += static_cast<int> (count);
        return TempoMap (getInitialBpm(), getInitialBeatsPerBar(), std::move (list));
    }

    BarBeat TempoMap::barBeatAt (std::int64_t sample, double sampleRate) const noexcept
    {
        if (sampleRate <= 0.0)
            return {};
        // Los pulsos caen en la muestra redondeada: media muestra de margen para que esa muestra ya sea del pulso
        double beat = beatAtSeconds ((static_cast<double> (sample) + 0.5) / sampleRate);
        const auto p = positionAtBeat (beat);
        return { p.bar, static_cast<int> (std::floor (p.beat + epsilon)) + 1 };
    }

    std::int64_t TempoMap::barStartAt (std::int64_t sample, double sampleRate) const noexcept
    {
        return sampleAtBeat (beatOfBar (barBeatAt (sample, sampleRate).bar), sampleRate);
    }

    double TempoMap::snapBeat (double beat, double grid) const noexcept
    {
        const auto p = positionAtBeat (beat);
        const double start = beatOfBar (p.bar), end = beatOfBar (p.bar + 1);
        const double step = grid > 0.0 ? grid : end - start;
        const double snapped = start + std::round ((beat - start) / step) * step;
        return snapped >= end || end - beat < std::abs (snapped - beat) ? end : snapped;
    }

    double TempoMap::floorBeat (double beat, double grid) const noexcept
    {
        const auto p = positionAtBeat (beat);
        const double start = beatOfBar (p.bar);
        return grid > 0.0 ? start + std::floor ((beat - start) / grid + epsilon) * grid : start;
    }

    double TempoMap::gridSecondsAt (double seconds, double grid) const noexcept
    {
        const auto& s = segmentAtSeconds (seconds);
        return (grid > 0.0 ? grid : static_cast<double> (s.beatsPerBar)) * 60.0 / s.bpm;
    }

    TempoMap::Span TempoMap::spanAt (std::int64_t sample, int count, double sampleRate) const noexcept
    {
        Span span;
        if (sampleRate <= 0.0)
            return span;
        const double seconds = static_cast<double> (sample) / sampleRate;
        const auto& s = segmentAtSeconds (seconds);
        span.beat = s.beat + (seconds - s.seconds) * s.bpm / 60.0;
        span.samplesPerBeat = sampleRate * 60.0 / s.bpm;
        if (&s != &segments.back())
        {
            const auto& next = *(&s + 1);
            const auto offset = static_cast<std::int64_t> (std::ceil (next.seconds * sampleRate - epsilon)) - sample;
            if (offset >= 0 && offset < count)
            {
                span.changeOffset = static_cast<int> (offset);
                span.changeBeat = next.beat;
                span.samplesPerBeatAfter = sampleRate * 60.0 / next.bpm;
            }
        }
        return span;
    }
}
