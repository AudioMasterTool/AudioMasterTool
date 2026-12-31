#include "score/Score.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>

/*
    De notas sueltas (en ticks) a partitura: cuantizar, repartir en dos voces y escribir
    figuras que respeten los pulsos del compás. Lo usan la transcripción, el MIDI importado,
    la grabación con teclado y la caja de ritmos.
*/
namespace amt::score
{
    namespace
    {
        constexpr int sixteenth = ticksPerQuarter / 4;          // 120
        constexpr int tripletEighth = ticksPerQuarter / 3;      // 160

        /** Dónde cae un tick absoluto: compás, pulso y su longitud. */
        struct Beat
        {
            int measureStart = 0, measureLength = ticksPerWhole;
            int start = 0, length = ticksPerQuarter;            // del pulso
            bool compound = false;                              // 6/8, 9/8, 12/8: pulso de negra con puntillo
        };

        /** Compases de la partitura; pasado el último, siguen iguales que él. */
        class Meter
        {
        public:
            explicit Meter (const Score& s) : score (s), total (s.totalTicks())
            {
                int at = 0;
                for (int m = 0; m < s.numMeasures(); ++m)
                {
                    starts.push_back (at);
                    at += s.measureLength (m);
                }
            }

            Beat at (int tick) const
            {
                tick = std::max (0, tick);
                Beat b;
                MeasureInfo info;
                if (! starts.empty())
                {
                    int m = score.numMeasures() - 1;
                    if (tick < total)
                        m = static_cast<int> (std::upper_bound (starts.begin(), starts.end(), tick) - starts.begin()) - 1;
                    info = score.measures[static_cast<size_t> (m)];
                    b.measureLength = std::max (1, score.measureLength (m));
                    b.measureStart = starts[static_cast<size_t> (m)];
                    if (tick >= total)
                        b.measureStart = total + (tick - total) / b.measureLength * b.measureLength;
                }
                else
                    b.measureStart = tick / b.measureLength * b.measureLength;
                b.compound = info.beatType == 8 && info.beats % 3 == 0;
                const int unit = b.compound ? 3 * ticksPerQuarter / 2 : ticksPerQuarter;
                const int inside = (tick - b.measureStart) / unit * unit;
                b.start = b.measureStart + inside;
                b.length = std::min (unit, b.measureLength - inside);
                return b;
            }

        private:
            const Score& score;
            int total = 0;
            std::vector<int> starts;
        };

        // --- Cuantizar --------------------------------------------------------------------
        /** Rejilla de cada pulso: semicorcheas o tresillos de corchea, la que menos mueva las notas. */
        class Quantiser
        {
        public:
            Quantiser (const Meter& m, const std::vector<RawNote>& notes, const PlaceOptions& options) : meter (m)
            {
                struct Error { long straight = 0, triplet = 0; };
                std::map<int, Error> errors;                    // principio del pulso -> error
                for (const auto& n : notes)
                {
                    const auto b = meter.at (n.start);
                    if (b.compound || b.length != ticksPerQuarter)
                        continue;
                    const int inside = n.start - b.start;
                    auto distance = [inside] (int grid) { const int r = inside % grid; return static_cast<long> (std::min (r, grid - r)); };
                    auto& e = errors[b.start];
                    e.straight += distance (sixteenth);
                    e.triplet += distance (tripletEighth);
                }
                // Tocando de verdad, las semicorcheas se desvían y parecen tresillos: ahí se pide más diferencia
                const long margin = options.tidy ? 2 : 1;
                if (options.allowTriplets)
                    for (const auto& [start, e] : errors)
                        if (margin * e.triplet < e.straight)
                            triplets[start] = true;
            }

            int operator() (int tick) const
            {
                tick = std::max (0, tick);
                const auto b = meter.at (tick);
                const int grid = triplets.count (b.start) != 0 ? tripletEighth : sixteenth;
                const int inside = static_cast<int> (std::lround (static_cast<double> (tick - b.start) / grid)) * grid;
                return b.start + std::min (inside, b.length);
            }

            /**
                Final de una nota grabada. Cuándo se suelta una nota larga dice poco de su figura: se lleva
                a la corchea más cercana (o al pulso, si dura tres o más) para no llenar la partitura de
                semicorcheas ligadas.
            */
            int releaseOf (int start, int end) const
            {
                const int length = end - start;
                if (length < ticksPerQuarter)
                    return end;
                const auto b = meter.at (end);
                const int inside = end - b.start;
                const int eighth = ticksPerQuarter / 2;
                const int unit = length >= 3 * ticksPerQuarter && b.length == ticksPerQuarter ? ticksPerQuarter : eighth;
                if (inside < b.length && inside % eighth == 0 && unit == eighth)
                    return end;
                // A medio camino gana el pulso
                const int before = b.start + inside / unit * unit, after = std::min (before + unit, b.start + b.length);
                if (end - before != after - end)
                    return end - before < after - end ? before : after;
                return before == b.start ? before : after;
            }

            int step (int tick) const { return triplets.count (meter.at (tick).start) != 0 ? tripletEighth : sixteenth; }

        private:
            const Meter& meter;
            std::map<int, bool> triplets;
        };

        // --- Voces --------------------------------------------------------------------------
        struct Placed { int end; int midi; int velocity; };
        /** Notas que empiezan a la vez, de grave a aguda. */
        struct Group { int start; std::vector<Placed> notes; };
        /** Lo que toca una voz en un momento: un acorde con una sola duración. */
        struct VoiceEvent { int start; int end; std::vector<Placed> notes; };

        /** Final de un acorde con notas de distinta duración: el del medio (el más largo de los dos si son pares). */
        int commonEnd (const Placed* first, const Placed* last)
        {
            std::array<int, 128> ends {};
            const size_t n = std::min<size_t> (ends.size(), static_cast<size_t> (last - first));
            for (size_t i = 0; i < n; ++i)
                ends[i] = first[i].end;
            std::sort (ends.begin(), ends.begin() + static_cast<std::ptrdiff_t> (n));
            return ends[n / 2];
        }

        /**
            Reparte los grupos entre dos voces: las notas de un grupo se parten por la altura (las
            graves a la segunda voz) y se busca, para toda la pieza, el reparto que menos sonido
            recorta con las voces más seguidas (haz de los mejores caminos). Los costes van en ticks
            de sonido perdido.
        */
        std::array<std::vector<VoiceEvent>, 2> splitVoices (const std::vector<Group>& groups, int tolerance, bool twoVoices)
        {
            struct Active { int group = -1, from = 0, to = 0, end = 0, low = 0, high = 0; };   // notas [from, to) del grupo
            struct Node
            {
                double cost = 0.0;
                int parent = -1;
                int lower = 0;                                   // cuántas notas del grupo van a la segunda voz
                std::array<Active, 2> voice;
            };
            constexpr size_t beam = 48;

            auto add = [&groups, tolerance] (const Active& previous, size_t index, int from, int to, Active& next)
            {
                const auto& g = groups[index];
                const Placed* first = g.notes.data() + from;
                const Placed* last = g.notes.data() + to;
                double cost = 0.0;
                if (previous.group >= 0)
                {
                    // Lo que se recorta de lo que aún sonaba en esa voz
                    const auto& p = groups[static_cast<size_t> (previous.group)];
                    for (int i = previous.from; i < previous.to; ++i)
                    {
                        const int end = p.notes[static_cast<size_t> (i)].end, lost = end - g.start;
                        if (lost > std::min (tolerance, (end - p.start) / 3))
                            cost += std::min (lost, ticksPerWhole);
                    }
                    // Saltos dentro de la voz
                    const int jump = std::abs ((first->midi + (last - 1)->midi) - (previous.low + previous.high)) / 2;
                    cost += 3.0 * std::min (jump, 24);
                }
                next = { static_cast<int> (index), from, to, commonEnd (first, last), first->midi, (last - 1)->midi };
                for (const auto* n = first; n != last; ++n)      // un acorde solo puede tener una duración
                    if (const int off = std::abs (n->end - next.end); off > tolerance)
                        cost += 0.7 * std::min (off, ticksPerWhole);
                return cost;
            };

            std::vector<std::vector<Node>> layers;
            layers.push_back ({ Node {} });
            for (size_t i = 0; i < groups.size(); ++i)
            {
                const auto& g = groups[i];
                const int count = static_cast<int> (g.notes.size());
                std::vector<Node> next;
                const auto& current = layers.back();
                for (size_t c = 0; c < current.size(); ++c)
                    for (int lower = 0; lower <= (twoVoices ? count : 0); ++lower)
                    {
                        Node n = current[c];
                        n.parent = static_cast<int> (c);
                        n.lower = lower;
                        auto sounding = [&g] (const Active& a) { return a.group >= 0 && a.end > g.start; };
                        const bool upperSounds = sounding (n.voice[0]), lowerSounds = sounding (n.voice[1]);
                        if (lower > 0)
                        {
                            // Abrir la segunda voz tiene un precio: sin él, se partirían melodías con notas algo largas
                            const bool open = n.voice[1].group >= 0 && g.start - n.voice[1].end < ticksPerQuarter;
                            n.cost += open ? 15.0 : 100.0;
                            if (lower == count && ! upperSounds)
                                n.cost += 300.0;                 // una sola voz se escribe en la primera
                            n.cost += add (n.voice[1], i, 0, lower, n.voice[1]);
                        }
                        if (lower < count)
                            n.cost += add (n.voice[0], i, lower, count, n.voice[0]);
                        // Voces cruzadas
                        const bool useUpper = lower < count || upperSounds, useLower = lower > 0 || lowerSounds;
                        if (useUpper && useLower && n.voice[0].low < n.voice[1].high)
                            n.cost += 200.0;
                        next.push_back (n);
                    }
                if (next.size() > beam)
                {
                    std::nth_element (next.begin(), next.begin() + static_cast<std::ptrdiff_t> (beam), next.end(),
                                      [] (const Node& a, const Node& b) { return a.cost < b.cost; });
                    next.resize (beam);
                }
                layers.push_back (std::move (next));
            }

            const auto& ends = layers.back();
            int index = static_cast<int> (std::min_element (ends.begin(), ends.end(), [] (const Node& a, const Node& b) { return a.cost < b.cost; })
                                          - ends.begin());
            std::vector<int> lowerCounts (groups.size());
            for (size_t i = groups.size(); i > 0; --i)
            {
                const auto& n = layers[i][static_cast<size_t> (index)];
                lowerCounts[i - 1] = n.lower;
                index = n.parent;
            }

            std::array<std::vector<VoiceEvent>, 2> voices;
            for (size_t i = 0; i < groups.size(); ++i)
            {
                const auto& g = groups[i];
                const int lower = lowerCounts[i], count = static_cast<int> (g.notes.size());
                auto push = [&g] (std::vector<VoiceEvent>& voice, int from, int to)
                {
                    if (from >= to)
                        return;
                    const Placed* first = g.notes.data() + from;
                    const Placed* last = g.notes.data() + to;
                    if (! voice.empty())
                        voice.back().end = std::min (voice.back().end, g.start);
                    voice.push_back ({ g.start, commonEnd (first, last), std::vector<Placed> (first, last) });
                };
                push (voices[1], 0, lower);
                push (voices[0], lower, count);
            }
            return voices;
        }

        // --- Figuras ----------------------------------------------------------------------
        bool singleFigure (int ticks) { return durationsForTicks (ticks).size() == 1; }

        /** Primer trozo de [tick, tick + length) que se escribe con una figura sin tapar los pulsos. */
        int firstPiece (const Meter& meter, int tick, int length, bool rest)
        {
            const auto b = meter.at (tick);
            const int available = std::min (length, b.measureStart + b.measureLength - tick);
            const int inside = tick - b.start;
            const int toBeatEnd = b.start + b.length - tick;
            if (inside != 0)
            {
                // Contratiempo de corchea seguido de negra: la síncopa de siempre
                if (! rest && ! b.compound && inside == ticksPerQuarter / 2 && available == ticksPerQuarter)
                    return available;
                const int piece = std::min (available, toBeatEnd);
                if (singleFigure (piece))
                    return piece;
                const int eighth = ticksPerQuarter / 2;          // compás compuesto: hasta la corchea siguiente
                return std::min (piece, eighth - inside % eighth);
            }
            if (available < b.length)
            {
                if (singleFigure (available))
                    return available;
                for (int piece : { ticksPerQuarter, ticksPerQuarter / 2, sixteenth })
                    if (piece < available)
                        return piece;
                return available;
            }
            if (! rest && ! b.compound && available == 3 * ticksPerQuarter / 2)
                return available;                                // negra con puntillo en el pulso
            for (int piece = available / b.length * b.length; piece > b.length; piece -= b.length)
                if (singleFigure (piece) && (! rest || (tick - b.measureStart) % piece == 0))
                    return piece;
            return b.length;
        }

        void writeSpan (Score& score, const Meter& meter, int part, int voice, int start, int end, Event model)
        {
            while (start < end)
            {
                const int piece = firstPiece (meter, start, end - start, model.rest);
                const auto figures = durationsForTicks (piece);
                if (figures.empty())
                    return;
                for (size_t i = 0; i < figures.size(); ++i)
                {
                    const int measure = score.measureAt (start);
                    model.duration = figures[i];
                    const int ticks = model.ticks();
                    for (auto& n : model.notes)
                        n.tieToNext = start + ticks < end;
                    if (start >= score.totalTicks()
                        || ! write (score, { part, measure, voice, start - score.measureStart (measure) }, model).has_value())
                        return;
                    start += ticks;
                }
            }
        }
    }

    // =====================================================================================
    void placeNotes (Score& score, int part, std::vector<RawNote> notes, int offset, const PlaceOptions& options)
    {
        if (part < 0 || part >= static_cast<int> (score.parts.size()) || score.measures.empty())
            return;
        offset = std::max (0, offset);
        notes.erase (std::remove_if (notes.begin(), notes.end(), [] (const RawNote& n) { return n.midi < 0 || n.midi > 127; }), notes.end());
        if (notes.empty())
            return;
        for (auto& n : notes)
        {
            n.start = offset + std::max (0, n.start);
            n.length = std::max (1, n.length);
        }
        const auto kind = score.parts[static_cast<size_t> (part)].kind;
        const bool percussion = kind == StaffKind::percussion;

        // Cuantizado y en grupos
        std::map<int, std::vector<Placed>> byStart;
        {
            const Meter meter (score);
            const Quantiser quantise (meter, notes, options);
            for (const auto& n : notes)
            {
                const int start = quantise (n.start);
                int end = quantise (n.start + n.length);
                if (end <= start)
                    end = start + quantise.step (start);
                if (options.tidy)
                    end = quantise.releaseOf (start, end);
                byStart[start].push_back ({ end, n.midi, std::clamp (n.velocity, 1, 127) });
            }
        }
        std::vector<Group> groups;
        for (auto& [start, list] : byStart)
        {
            std::sort (list.begin(), list.end(), [] (const Placed& a, const Placed& b) { return a.midi != b.midi ? a.midi < b.midi : a.end > b.end; });
            list.erase (std::unique (list.begin(), list.end(), [] (const Placed& a, const Placed& b) { return a.midi == b.midi; }), list.end());
            groups.push_back ({ start, std::move (list) });
        }
        // Una nota acaba, como mucho, cuando se vuelve a tocar la misma altura
        {
            std::array<int, 128> nextStart;
            nextStart.fill (std::numeric_limits<int>::max());
            for (auto g = groups.rbegin(); g != groups.rend(); ++g)
                for (auto& n : g->notes)
                {
                    auto& next = nextStart[static_cast<size_t> (n.midi)];
                    n.end = std::min (n.end, next);
                    next = g->start;
                }
        }

        auto voices = splitVoices (groups, options.tidy ? 3 * sixteenth / 2 : 0, kind == StaffKind::standard);
        if (options.tidy)
            // Huecos cortos entre notas de la misma voz: casi siempre son el final de la nota, no un silencio
            for (auto& voice : voices)
                for (size_t i = 0; i + 1 < voice.size(); ++i)
                {
                    const int gap = voice[i + 1].start - voice[i].end, length = voice[i].end - voice[i].start;
                    if (gap > 0 && (gap <= sixteenth || (gap <= 2 * sixteenth && length >= 3 * gap)))
                        voice[i].end = voice[i + 1].start;
                }

        int lastEnd = 0;
        for (const auto& voice : voices)
            for (const auto& e : voice)
                lastEnd = std::max (lastEnd, e.end);
        while (score.totalTicks() < lastEnd && score.numMeasures() < maxMeasures)
        {
            const int before = score.numMeasures();
            insertMeasures (score, before, std::max (1, std::min (maxMeasures - before, (lastEnd - score.totalTicks()) / std::max (1, score.measureLength (before - 1)))));
            if (score.numMeasures() == before)
                break;
        }

        const Meter meter (score);
        for (int v = 0; v < 2; ++v)
        {
            const auto& voice = voices[static_cast<size_t> (v)];
            Event rest;
            for (size_t i = 0; i < voice.size(); ++i)
            {
                const auto& e = voice[i];
                Event chord;
                chord.rest = false;
                chord.velocity = 1;
                const int key = score.measures[static_cast<size_t> (score.measureAt (e.start))].keyFifths;
                for (const auto& n : e.notes)
                {
                    chord.notes.push_back (percussion ? Note { n.midi, 0, 0, 4, false, -1 } : spell (n.midi, key));
                    chord.velocity = std::max (chord.velocity, n.velocity);
                }
                const auto beat = meter.at (e.start);
                if (i == 0 || (v == 1 && voice[i - 1].end <= beat.start))
                    writeSpan (score, meter, part, v, beat.start, e.start, rest);
                writeSpan (score, meter, part, v, e.start, e.end, chord);

                // Silencios hasta la nota siguiente. En la segunda voz basta con acabar el pulso
                const auto last = meter.at (e.end - 1);
                int until = last.start + last.length;
                if (i + 1 < voice.size())
                    until = v == 0 ? voice[i + 1].start : std::min (until, voice[i + 1].start);
                writeSpan (score, meter, part, v, e.end, until, rest);
            }
        }
    }

    void placeNotes (Score& score, int part, std::vector<RawNote> notes, int offset, bool allowTriplets)
    {
        PlaceOptions options;
        options.allowTriplets = allowTriplets;
        placeNotes (score, part, std::move (notes), offset, options);
    }
}
