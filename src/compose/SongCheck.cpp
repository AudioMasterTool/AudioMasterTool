#include "compose/SongCheck.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <tuple>

namespace amt::compose
{
    namespace
    {
        constexpr double tolerance = 0.03;           // lo que mueve humanizar no cuenta

        struct Grid
        {
            const CheckOptions& o;
            int bars() const { return static_cast<int> (o.barStarts.size()) - 1; }
            /** Compás (desde 0) en el que cae un pulso; una nota adelantada unas milésimas cuenta en el siguiente. */
            int at (double beat) const
            {
                const auto it = std::upper_bound (o.barStarts.begin(), o.barStarts.end(), beat + tolerance);
                return std::clamp (static_cast<int> (it - o.barStarts.begin()) - 1, 0, std::max (0, bars() - 1));
            }
            double start (int bar) const { return o.barStarts[static_cast<std::size_t> (bar)]; }
        };

        double overlap (const Note& a, const Note& b) { return std::min (a.start + a.length, b.start + b.length) - std::max (a.start, b.start); }

        void clashes (const std::vector<CheckTrack>& tracks, const Grid& grid, std::vector<Finding>& out)
        {
            std::map<std::tuple<int, std::size_t, std::size_t>, Finding> worst;      // una por compás y pareja de pistas
            for (std::size_t a = 0; a < tracks.size(); ++a)
                for (std::size_t b = a + 1; b < tracks.size(); ++b)
                {
                    if (tracks[a].drums || tracks[b].drums)
                        continue;
                    std::size_t first = 0;
                    double longest = 0.0;
                    for (const auto& n : tracks[b].notes)
                        longest = std::max (longest, n.length);
                    for (const auto& x : tracks[a].notes)
                    {
                        while (first < tracks[b].notes.size() && tracks[b].notes[first].start + longest < x.start)
                            ++first;
                        for (std::size_t k = first; k < tracks[b].notes.size() && tracks[b].notes[k].start < x.start + x.length; ++k)
                        {
                            const auto& y = tracks[b].notes[k];
                            const int distance = std::abs (x.pitch - y.pitch);
                            const double together = overlap (x, y);
                            // Segundas menores y novenas menores que duran; las séptimas mayores son color de acorde
                            if ((distance != 1 && distance != 13) || together < 0.45)
                                continue;
                            const double at = std::max (x.start, y.start);
                            const int bar = grid.at (at);
                            auto& found = worst[{ bar, a, b }];
                            if (together > found.amount)
                                found = { Finding::Kind::clash, bar + grid.o.firstBar, 1, std::max (0.0, at - grid.start (bar)) + 1.0,
                                          { static_cast<int> (a), static_cast<int> (b) }, { x.pitch, y.pitch }, together, {}, {} };
                        }
                    }
                }
            for (auto& [where, finding] : worst)
                out.push_back (std::move (finding));
        }

        void outOfKey (const std::vector<CheckTrack>& tracks, const Grid& grid, std::vector<Finding>& out)
        {
            if (! grid.o.key)
                return;
            std::array<bool, 12> inside {};
            const auto& key = *grid.o.key;
            for (const int step : key.minor ? std::vector<int> { 0, 2, 3, 5, 7, 8, 10, 11 } : std::vector<int> { 0, 2, 4, 5, 7, 9, 11 })
                inside[static_cast<std::size_t> ((key.tonic + step) % 12)] = true;       // en menor, la séptima natural y la sensible
            for (std::size_t t = 0; t < tracks.size(); ++t)
            {
                if (tracks[t].drums)
                    continue;
                for (const auto& n : tracks[t].notes)
                    if (! inside[static_cast<std::size_t> (n.pitch % 12)] && n.length >= 0.9)      // las de paso no
                    {
                        const int bar = grid.at (n.start);
                        out.push_back ({ Finding::Kind::outOfKey, bar + grid.o.firstBar, 1, std::max (0.0, n.start - grid.start (bar)) + 1.0,
                                         { static_cast<int> (t) }, { n.pitch }, n.length, {}, {} });
                    }
            }
        }

        /** Lo que suena en un compás, sin fuerza ni humanizar: para saber si dos son iguales. */
        using BarShape = std::vector<std::pair<int, int>>;

        std::vector<BarShape> shapes (const CheckTrack& track, const Grid& grid)
        {
            std::vector<BarShape> out (static_cast<std::size_t> (std::max (0, grid.bars())));
            for (const auto& n : track.notes)
                if (! out.empty())
                {
                    const int bar = grid.at (n.start);
                    out[static_cast<std::size_t> (bar)].emplace_back (static_cast<int> (std::lround ((n.start - grid.start (bar)) * 12.0)), n.pitch);
                }
            for (auto& s : out)
                std::sort (s.begin(), s.end());
            return out;
        }

        void repetitions (const std::vector<CheckTrack>& tracks, const Grid& grid, SongReport& report, std::vector<Finding>& out)
        {
            for (std::size_t t = 0; t < tracks.size(); ++t)
            {
                const auto bars = shapes (tracks[t], grid);
                std::set<BarShape> distinct;
                for (const auto& b : bars)
                    if (! b.empty())
                    {
                        distinct.insert (b);
                        ++report.tracks[t].usedBars;
                    }
                report.tracks[t].distinctBars = static_cast<int> (distinct.size());
                // El mismo dibujo de 1, 2 o 4 compases ocho compases o más seguidos (la batería, dieciséis)
                const int enough = tracks[t].drums ? 16 : 8;
                for (int from = 0; from < static_cast<int> (bars.size());)
                {
                    int best = 0;
                    for (const int period : { 1, 2, 4 })
                    {
                        int length = period;
                        while (from + length < static_cast<int> (bars.size())
                               && bars[static_cast<std::size_t> (from + length)] == bars[static_cast<std::size_t> (from + length - period)])
                            ++length;
                        const bool silent = std::all_of (bars.begin() + from, bars.begin() + std::min<std::ptrdiff_t> (static_cast<std::ptrdiff_t> (bars.size()), from + period),
                                                         [] (const BarShape& s) { return s.empty(); });
                        if (! silent && length >= std::max (enough, 2 * period))
                            best = std::max (best, length);
                    }
                    if (best > 0)
                        out.push_back ({ Finding::Kind::repetition, from + grid.o.firstBar, best, 0.0, { static_cast<int> (t) }, {}, static_cast<double> (best), {}, {} });
                    from += std::max (1, best);
                }
            }
        }

        void gaps (const std::vector<CheckTrack>& tracks, const Grid& grid, std::vector<Finding>& out)
        {
            std::vector<bool> sounding (static_cast<std::size_t> (std::max (0, grid.bars())), false);
            for (const auto& t : tracks)
                for (const auto& n : t.notes)
                    for (int bar = grid.at (n.start); bar < grid.bars() && grid.start (bar) < n.start + n.length - tolerance; ++bar)
                        sounding[static_cast<std::size_t> (bar)] = true;
            for (int bar = 0; bar < grid.bars();)
            {
                int length = 0;
                while (bar + length < grid.bars() && ! sounding[static_cast<std::size_t> (bar + length)])
                    ++length;
                if (length > 0)
                    out.push_back ({ Finding::Kind::gap, bar + grid.o.firstBar, length, 0.0, {}, {}, static_cast<double> (length), {}, {} });
                bar += std::max (1, length);
            }
        }

        /** Dos instrumentos por debajo de Do3 a la vez con notas distintas: el grave se emborrona. */
        void lowRegister (const std::vector<CheckTrack>& tracks, const Grid& grid, std::vector<Finding>& out)
        {
            constexpr int low = 48;
            for (std::size_t a = 0; a < tracks.size(); ++a)
                for (std::size_t b = a + 1; b < tracks.size(); ++b)
                {
                    if (tracks[a].drums || tracks[b].drums)
                        continue;
                    std::map<int, double> perBar;
                    for (const auto& x : tracks[a].notes)
                        if (x.pitch < low)
                            for (const auto& y : tracks[b].notes)
                            {
                                if (y.start >= x.start + x.length)
                                    break;
                                if (y.pitch < low && (x.pitch - y.pitch) % 12 != 0)
                                    if (const double together = overlap (x, y); together > 0.2)
                                        perBar[grid.at (std::max (x.start, y.start))] += together;
                            }
                    int from = -1, count = 0;
                    double total = 0.0;
                    const auto close = [&]
                    {
                        if (count >= 2)
                            out.push_back ({ Finding::Kind::lowRegister, from + grid.o.firstBar, count, 0.0, { static_cast<int> (a), static_cast<int> (b) }, {}, total, {}, {} });
                        count = 0;
                        total = 0.0;
                    };
                    for (const auto& [bar, beats] : perBar)
                    {
                        if (beats < 1.0)
                            continue;
                        if (count > 0 && bar != from + count)
                            close();
                        if (count == 0)
                            from = bar;
                        ++count;
                        total += beats;
                    }
                    close();
                }
        }
    }

    const char* findingKey (Finding::Kind kind) noexcept
    {
        switch (kind)
        {
            case Finding::Kind::clash:        return "clash";
            case Finding::Kind::outOfKey:     return "out_of_key";
            case Finding::Kind::repetition:   return "repetition";
            case Finding::Kind::gap:          return "gap";
            case Finding::Kind::lowRegister:  return "low_register";
            case Finding::Kind::mechanical:   return "mechanical";
            case Finding::Kind::flatDynamics: return "flat_dynamics";
        }
        return "";
    }

    SongReport checkSong (const std::vector<CheckTrack>& tracks, const CheckOptions& options)
    {
        SongReport report;
        report.tracks.resize (tracks.size());
        if (options.barStarts.size() < 2)
            return report;
        const Grid grid { options };

        std::vector<Finding> mechanical;
        for (std::size_t t = 0; t < tracks.size(); ++t)
        {
            auto& s = report.tracks[t];
            const auto& notes = tracks[t].notes;
            s.notes = static_cast<int> (notes.size());
            if (notes.empty())
                continue;
            std::vector<int> pitches;
            double sum = 0.0, squares = 0.0;
            int onGrid = 0;
            for (const auto& n : notes)
            {
                pitches.push_back (n.pitch);
                sum += n.velocity;
                squares += static_cast<double> (n.velocity) * n.velocity;
                const double step = (n.start - grid.start (grid.at (n.start))) * 12.0;
                onGrid += std::abs (step - std::round (step)) < 0.01 ? 1 : 0;
            }
            std::sort (pitches.begin(), pitches.end());
            s.lowest = pitches.front();
            s.highest = pitches.back();
            s.median = pitches[pitches.size() / 2];
            s.velocityMean = sum / s.notes;
            s.velocitySpread = std::sqrt (std::max (0.0, squares / s.notes - s.velocityMean * s.velocityMean));
            if (s.notes >= 24 && s.velocitySpread < 3.0 && onGrid > s.notes * 95 / 100)
                mechanical.push_back ({ Finding::Kind::mechanical, 0, 0, 0.0, { static_cast<int> (t) }, {}, s.velocitySpread, {}, {} });
        }

        std::vector<std::vector<Finding>> all (6);
        clashes (tracks, grid, all[0]);
        outOfKey (tracks, grid, all[1]);
        lowRegister (tracks, grid, all[2]);
        repetitions (tracks, grid, report, all[3]);
        gaps (tracks, grid, all[4]);
        all[5] = std::move (mechanical);
        for (auto& s : report.tracks)
            s.notesPerBar = s.usedBars > 0 ? static_cast<double> (s.notes) / s.usedBars : 0.0;

        // Densidad y fuerza por sección; una con más energía que la de antes debería tocar más o más fuerte
        for (const auto& section : options.sections)
        {
            double notes = 0.0, force = 0.0;
            for (const auto& t : tracks)
                for (const auto& n : t.notes)
                    if (const int bar = grid.at (n.start) + options.firstBar; bar >= section.bar && bar < section.bar + section.bars)
                    {
                        notes += 1.0;
                        force += n.velocity;
                    }
            report.sectionDensity.push_back (notes / std::max (1, section.bars));
            report.sectionVelocity.push_back (notes > 0.0 ? force / notes : 0.0);
        }
        std::vector<Finding> flat;
        for (std::size_t i = 1; i < options.sections.size(); ++i)
        {
            const auto& now = options.sections[i];
            const auto& before = options.sections[i - 1];
            if (now.energy && before.energy && *now.energy >= *before.energy + 2.0
                && report.sectionDensity[i] < report.sectionDensity[i - 1] * 1.1 && report.sectionVelocity[i] < report.sectionVelocity[i - 1] + 5.0)
                flat.push_back ({ Finding::Kind::flatDynamics, now.bar, now.bars, 0.0, {}, {}, report.sectionDensity[i] / std::max (0.01, report.sectionDensity[i - 1]), now.name, before.name });
        }
        all.push_back (std::move (flat));

        for (auto& kind : all)
        {
            if (static_cast<int> (kind.size()) > options.maxPerKind)
            {
                // Los que más pesan, y otra vez en orden
                std::stable_sort (kind.begin(), kind.end(), [] (const Finding& a, const Finding& b) { return a.amount > b.amount; });
                report.omitted += static_cast<int> (kind.size()) - options.maxPerKind;
                kind.resize (static_cast<std::size_t> (options.maxPerKind));
                std::stable_sort (kind.begin(), kind.end(), [] (const Finding& a, const Finding& b) { return a.bar < b.bar; });
            }
            report.findings.insert (report.findings.end(), kind.begin(), kind.end());
        }
        return report;
    }
}
