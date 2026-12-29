#include "studio/MidiEffects.h"

#include "dsp/PitchCorrector.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace amt::studio
{
    namespace
    {
        constexpr double never = -1.0e18;

        struct Rate { const char* name; double beats; };
        constexpr Rate rates[numArpRates] { { "1/4", 1.0 }, { "1/8.", 0.75 }, { "1/4T", 2.0 / 3.0 }, { "1/8", 0.5 }, { "1/16.", 0.375 },
                                            { "1/8T", 1.0 / 3.0 }, { "1/16", 0.25 }, { "1/16T", 1.0 / 6.0 }, { "1/32", 0.125 } };

        /** Escala de siete notas de la que salen los acordes (las de cinco y la cromática no dan para tríadas). */
        dsp::ScaleType chordScale (int scale) noexcept
        {
            switch (static_cast<dsp::ScaleType> (scale))
            {
                case dsp::ScaleType::naturalMinor:
                case dsp::ScaleType::minorPentatonic:
                case dsp::ScaleType::blues:           return dsp::ScaleType::naturalMinor;
                case dsp::ScaleType::harmonicMinor:   return dsp::ScaleType::harmonicMinor;
                case dsp::ScaleType::chromatic:
                case dsp::ScaleType::major:
                case dsp::ScaleType::majorPentatonic: break;
            }
            return dsp::ScaleType::major;
        }

        int nearest (int pitch, const dsp::PitchClassSet& set) noexcept
        {
            for (int d = 0; d <= 6; ++d)
                for (const int p : { pitch - d, pitch + d })
                    if (p >= 0 && p <= 127 && set[static_cast<std::size_t> (p % 12)])
                        return p;
            return pitch;
        }

        /** Notas del acorde (sin límites), la fundamental la primera. */
        int buildChord (int pitch, const MidiEffectSettings& s, std::array<int, 4>& notes) noexcept
        {
            const auto fixed = [&] (std::initializer_list<int> steps)
            {
                int n = 0;
                for (const int step : steps)
                    notes[static_cast<std::size_t> (n++)] = pitch + step;
                return n;
            };
            switch (s.chord)
            {
                case ChordShape::major:     return fixed ({ 0, 4, 7 });
                case ChordShape::minor:     return fixed ({ 0, 3, 7 });
                case ChordShape::dominant7: return fixed ({ 0, 4, 7, 10 });
                case ChordShape::major7:    return fixed ({ 0, 4, 7, 11 });
                case ChordShape::minor7:    return fixed ({ 0, 3, 7, 10 });
                case ChordShape::sus2:      return fixed ({ 0, 2, 7 });
                case ChordShape::sus4:      return fixed ({ 0, 5, 7 });
                case ChordShape::power:     return fixed ({ 0, 7 });
                case ChordShape::octave:    return fixed ({ 0, 12 });
                case ChordShape::scaleTriad:
                case ChordShape::scaleSeventh: break;
            }
            const auto set = dsp::scalePitchClasses (s.key, chordScale (s.scale));
            const int wanted = s.chord == ChordShape::scaleSeventh ? 4 : 3;
            int p = nearest (pitch, set), n = 0;
            notes[static_cast<std::size_t> (n++)] = p;
            while (n < wanted)
            {
                for (int skipped = 0; skipped < 2;)             // una nota sí y otra no: terceras de la escala
                    if (set[static_cast<std::size_t> (++p % 12)])
                        ++skipped;
                notes[static_cast<std::size_t> (n++)] = p;
            }
            return n;
        }
    }

    const char* chordShapeName (ChordShape shape) noexcept
    {
        constexpr const char* names[numChordShapes] { "Tríada de la escala", "Séptima de la escala", "Mayor", "Menor", "Séptima (7)", "Mayor 7", "Menor 7",
                                                      "Sus2", "Sus4", "Quinta (power chord)", "Octava" };
        return names[std::clamp (static_cast<int> (shape), 0, numChordShapes - 1)];
    }

    const char* arpPatternName (ArpPattern pattern) noexcept
    {
        constexpr const char* names[numArpPatterns] { "Sube", "Baja", "Sube y baja", "Como se tocó", "Al azar", "Acorde entero" };
        return names[std::clamp (static_cast<int> (pattern), 0, numArpPatterns - 1)];
    }

    const char* arpRateName (int rate) noexcept { return rates[std::clamp (rate, 0, numArpRates - 1)].name; }
    double arpRateBeats (int rate) noexcept     { return rates[std::clamp (rate, 0, numArpRates - 1)].beats; }

    void MidiEffectSettings::clamp() noexcept
    {
        const auto real = [] (double v, double low, double high, double fallback) { return std::isfinite (v) ? std::clamp (v, low, high) : fallback; };
        key = std::clamp (key, 0, 11);
        scale = std::clamp (scale, 0, dsp::numScaleTypes - 1);
        chord = static_cast<ChordShape> (std::clamp (static_cast<int> (chord), 0, numChordShapes - 1));
        inversion = std::clamp (inversion, 0, 3);
        strumMs = real (strumMs, 0.0, 120.0, 0.0);
        pattern = static_cast<ArpPattern> (std::clamp (static_cast<int> (pattern), 0, numArpPatterns - 1));
        rate = std::clamp (rate, 0, numArpRates - 1);
        octaves = std::clamp (octaves, 1, 4);
        gate = real (gate, 0.05, 1.0, 0.8);
        swing = real (swing, 0.0, 1.0, 0.0);
    }

    int nearestInScale (int pitch, int key, int scale) noexcept
    {
        return nearest (pitch, dsp::scalePitchClasses (key, static_cast<dsp::ScaleType> (scale)));
    }

    // =========================================================================================
    void MidiEffects::reset() noexcept
    {
        for (auto& h : held)
            h = {};
        sounding.fill (0);
        arpCount = activeCount = pendingCount = arpIndex = 0;
        orderCount = 0;
        pedal = wasPlaying = wasArp = songRuns = false;
        blockBeat = perSample = nextBeat = 0.0;
        lastStepBeat = never;
        lateAt = -1;
    }

    bool MidiEffects::busy() const noexcept
    {
        return arpCount > 0 || activeCount > 0 || pendingCount > 0
               || std::any_of (sounding.begin(), sounding.end(), [] (std::uint8_t n) { return n > 0; })
               || std::any_of (held.begin(), held.end(), [] (const Held& h) { return h.count > 0; });
    }

    void MidiEffects::start (int pitch, int velocity, int sample, Output& out) noexcept
    {
        auto& times = sounding[static_cast<std::size_t> (pitch)];
        const auto p = static_cast<std::uint8_t> (pitch);
        if (times > 0)
            out.add ({ sample, 0x80, p, 0, 0 });            // ya sonaba (dos acordes con una nota en común): se vuelve a tocar
        if (times < 255)
            ++times;
        out.add ({ sample, 0x90, p, static_cast<std::uint8_t> (std::clamp (velocity, 1, 127)), 0 });
    }

    void MidiEffects::stop (int pitch, int sample, Output& out) noexcept
    {
        auto& times = sounding[static_cast<std::size_t> (pitch)];
        if (times > 0 && --times == 0)
            out.add ({ sample, 0x80, static_cast<std::uint8_t> (pitch), 0, 0 });
    }

    void MidiEffects::clearArp (int sample, Output& out) noexcept
    {
        for (int i = 0; i < activeCount; ++i)
            stop (active[static_cast<std::size_t> (i)].pitch, sample, out);
        activeCount = arpCount = 0;
        lateAt = -1;
    }

    void MidiEffects::dropReleased() noexcept
    {
        const auto end = std::remove_if (arp.begin(), arp.begin() + arpCount, [] (const ArpNote& n) { return ! n.down; });
        arpCount = static_cast<int> (std::distance (arp.begin(), end));
    }

    void MidiEffects::noteOn (int pitch, int velocity, int sample, const MidiEffectSettings& s, double sampleRate, Output& out) noexcept
    {
        noteOff (pitch, sample, false, out);
        std::array<int, 4> chord {};
        const int root = s.scaleOn ? nearestInScale (pitch, s.key, s.scale) : pitch;
        int size = 1;
        chord[0] = root;
        if (s.chordOn)
        {
            size = buildChord (root, s, chord);
            for (int i = 0; i < std::min (s.inversion, size - 1); ++i)
                chord[static_cast<std::size_t> (i)] += 12;
            std::sort (chord.begin(), chord.begin() + size);
        }
        std::array<int, maxChord> notes {};
        int count = 0;
        if (s.chordOn && s.bass)
        {
            // La fundamental, no la nota de abajo del acorde invertido
            std::array<int, 4> plain {};
            buildChord (root, s, plain);
            if (plain[0] >= 12)
                notes[static_cast<std::size_t> (count++)] = plain[0] - 12;
        }
        for (int i = 0; i < size; ++i)
            notes[static_cast<std::size_t> (count++)] = chord[static_cast<std::size_t> (i)];

        auto& h = held[static_cast<std::size_t> (pitch)];
        h.arp = s.arpOn;
        if (s.arpOn && std::none_of (arp.begin(), arp.begin() + arpCount, [] (const ArpNote& n) { return n.down; }))
        {
            // Primera tecla: empieza otro arpegio (lo que siguiera sonando por «Mantener» se sustituye)
            arpCount = 0;
            arpIndex = 0;
            if (! songRuns)
            {
                blockBeat = -static_cast<double> (sample) * perSample;
                lastStepBeat = never;
            }
            else
            {
                // Con la canción sonando, al paso. Una nota que entra un pelo tarde no espera al siguiente
                const double step = arpRateBeats (s.rate), now = blockBeat + sample * perSample;
                const double k = std::floor (now / step + 1.0e-9);
                const double at = k * step + (std::fmod (std::abs (k), 2.0) > 0.5 ? s.swing * step * 0.5 : 0.0);
                if (at <= now + 1.0e-9 && now - at < 0.2 * step && at > lastStepBeat + 1.0e-6)
                    lateAt = sample;
            }
        }
        for (int i = 0; i < count; ++i)
        {
            const int p = notes[static_cast<std::size_t> (i)];
            if (p < 0 || p > 127)
                continue;
            if (s.arpOn)
            {
                const bool there = std::any_of (arp.begin(), arp.begin() + arpCount, [p] (const ArpNote& n) { return n.pitch == p; });
                if (! there && arpCount < maxArp)
                    arp[static_cast<std::size_t> (arpCount++)] = { static_cast<std::uint8_t> (p), static_cast<std::uint8_t> (velocity), static_cast<std::uint8_t> (pitch), true, orderCount++ };
                h.pitches[h.count++] = static_cast<std::uint8_t> (p);
                continue;
            }
            const int wait = static_cast<int> (std::lround (s.chordOn ? s.strumMs * 0.001 * sampleRate * h.count : 0.0));
            if (wait > 0)
            {
                if (pendingCount == maxPending)
                    continue;
                pending[static_cast<std::size_t> (pendingCount++)] = { static_cast<std::uint8_t> (p), static_cast<std::uint8_t> (velocity), static_cast<std::uint8_t> (pitch), sample + wait };
            }
            else
                start (p, velocity, sample, out);
            h.pitches[h.count++] = static_cast<std::uint8_t> (p);
        }
    }

    void MidiEffects::noteOff (int pitch, int sample, bool keep, Output& out) noexcept
    {
        auto& h = held[static_cast<std::size_t> (pitch)];
        if (h.count == 0)
            return;
        if (h.arp)
        {
            for (int i = 0; i < arpCount; ++i)
                if (arp[static_cast<std::size_t> (i)].source == pitch)
                    arp[static_cast<std::size_t> (i)].down = false;
            if (! keep)
                dropReleased();
        }
        else
        {
            for (int i = 0; i < h.count; ++i)
            {
                const auto p = h.pitches[static_cast<std::size_t> (i)];
                const auto end = pending.begin() + pendingCount;
                const auto waiting = std::find_if (pending.begin(), end, [&] (const Pending& x) { return x.source == pitch && x.pitch == p; });
                if (waiting != end)
                {
                    std::move (waiting + 1, end, waiting);          // aún no había sonado: ya no suena
                    --pendingCount;
                }
                else
                    stop (p, sample, out);
            }
        }
        h = {};
    }

    void MidiEffects::playStep (std::int64_t step, int sample, const MidiEffectSettings& s, Output& out) noexcept
    {
        if (arpCount == 0)
            return;
        auto order = arp;                                          // copia en la pila
        const auto end = order.begin() + arpCount;
        if (s.pattern == ArpPattern::played)
            std::sort (order.begin(), end, [] (const ArpNote& a, const ArpNote& b) { return a.order < b.order; });
        else
            std::sort (order.begin(), end, [] (const ArpNote& a, const ArpNote& b) { return a.pitch < b.pitch; });
        const double length = std::max (1.0, s.gate * arpRateBeats (s.rate) / std::max (1.0e-12, perSample));
        const auto play = [&] (int which, int octave)
        {
            const auto& n = order[static_cast<std::size_t> (which)];
            const int p = n.pitch + 12 * octave;
            if (p > 127 || activeCount == maxActive)
                return;
            start (p, n.velocity, sample, out);
            active[static_cast<std::size_t> (activeCount++)] = { static_cast<std::uint8_t> (p), sample + length };
        };

        const int total = arpCount * s.octaves;
        const int turn = arpIndex++;
        if (s.pattern == ArpPattern::chord)
        {
            for (int i = 0; i < arpCount; ++i)
                play (i, turn % s.octaves);
            return;
        }
        int at = turn % total;
        switch (s.pattern)
        {
            case ArpPattern::down: at = total - 1 - at; break;
            case ArpPattern::upDown:
                if (total > 1)
                {
                    at = turn % (2 * total - 2);                    // sin repetir los extremos
                    at = at < total ? at : 2 * total - 2 - at;
                }
                break;
            case ArpPattern::random:
            {
                // Depende solo del sitio de la canción: al exportar sale lo mismo que se ha oído
                auto h = static_cast<std::uint64_t> (step) * 0x9e3779b97f4a7c15ull;
                h ^= h >> 29;
                h *= 0xbf58476d1ce4e5b9ull;
                h ^= h >> 32;
                at = static_cast<int> (h % static_cast<std::uint64_t> (total));
                break;
            }
            case ArpPattern::up:
            case ArpPattern::played:
            case ArpPattern::chord: break;
        }
        play (at % arpCount, at / arpCount);
    }

    void MidiEffects::advance (int from, int to, const MidiEffectSettings& s, Output& out) noexcept
    {
        const double step = arpRateBeats (s.rate);
        while (from < to)
        {
            // Lo primero que toca en el trozo: apagar, luego lo rasgueado y luego el paso
            int endAt = to, endIndex = -1;
            for (int i = 0; i < activeCount; ++i)
                if (const int at = std::max (from, static_cast<int> (std::ceil (active[static_cast<std::size_t> (i)].end))); at < endAt)
                {
                    endAt = at;
                    endIndex = i;
                }
            int pendingAt = to, pendingIndex = -1;
            for (int i = 0; i < pendingCount; ++i)
                if (const int at = std::max (from, pending[static_cast<std::size_t> (i)].at); at < pendingAt)
                {
                    pendingAt = at;
                    pendingIndex = i;
                }
            int stepAt = to;
            std::int64_t stepNumber = 0;
            double stepBeat = 0.0;
            if (s.arpOn && arpCount > 0 && perSample > 0.0)
            {
                if (lateAt >= 0)
                {
                    stepAt = std::max (from, lateAt);
                    stepBeat = blockBeat + lateAt * perSample;
                    stepNumber = static_cast<std::int64_t> (std::floor (stepBeat / step + 1.0e-9));
                }
                else
                {
                    const double now = blockBeat + from * perSample;
                    for (auto k = static_cast<std::int64_t> (std::floor (now / step)) - 1;; ++k)
                    {
                        const double beat = static_cast<double> (k) * step + ((k & 1) != 0 ? s.swing * step * 0.5 : 0.0);
                        const double at = std::ceil ((beat - blockBeat) / perSample - 1.0e-6);
                        if (at < from || beat <= lastStepBeat + 1.0e-6)
                            continue;
                        if (at < to)
                        {
                            stepAt = static_cast<int> (at);
                            stepBeat = beat;
                            stepNumber = k;
                        }
                        break;
                    }
                }
            }

            if (endIndex >= 0 && endAt <= pendingAt && endAt <= stepAt)
            {
                stop (active[static_cast<std::size_t> (endIndex)].pitch, endAt, out);
                active[static_cast<std::size_t> (endIndex)] = active[static_cast<std::size_t> (--activeCount)];
                from = endAt;
            }
            else if (pendingIndex >= 0 && pendingAt <= stepAt)
            {
                const auto p = pending[static_cast<std::size_t> (pendingIndex)];
                start (p.pitch, p.velocity, pendingAt, out);
                std::move (pending.begin() + pendingIndex + 1, pending.begin() + pendingCount, pending.begin() + pendingIndex);
                --pendingCount;
                from = pendingAt;
            }
            else if (stepAt < to)
            {
                lateAt = -1;
                lastStepBeat = stepBeat;
                playStep (stepNumber, stepAt, s, out);
                from = stepAt;
            }
            else
            {
                break;
            }
        }
    }

    void MidiEffects::process (const EffectMidi* in, int count, int n, bool playing, double beat, double beatsPerSample, double sampleRate,
                               const MidiEffectSettings& s, Output& out) noexcept
    {
        perSample = beatsPerSample;
        if (playing)
        {
            if (! wasPlaying || std::abs (beat - nextBeat) > 0.01)
                lastStepBeat = never;                       // empieza, salta o da la vuelta al bucle
            blockBeat = beat;
        }
        else
        {
            blockBeat = nextBeat;
            if (wasPlaying)
                dropReleased();                             // al parar la canción, lo mantenido se calla
        }
        const bool justStopped = wasPlaying && ! playing;   // en este bloque llegan los apagados de las tomas
        songRuns = playing;
        if (wasArp && ! s.arpOn)
        {
            clearArp (0, out);
            pedal = false;
        }
        if (! s.latch && ! pedal)
            dropReleased();
        wasPlaying = playing;
        wasArp = s.arpOn;

        int position = 0;
        for (int i = 0; i < count; ++i)
        {
            const auto& e = in[i];
            const int at = std::clamp (e.sample, position, std::max (0, n - 1));
            advance (position, at, s, out);
            position = at;
            const auto type = static_cast<std::uint8_t> (e.status & 0xf0);
            const int pitch = e.data1 & 0x7f;
            if (e.status == noteBendStatus || type == 0xa0)
            {
                // Inflexión o presión de una nota: a las que han salido de ella (al arpegio no se le puede aplicar)
                const auto& h = held[static_cast<std::size_t> (pitch)];
                auto copy = e;
                copy.sample = at;
                if (h.count == 0)
                    out.add (copy);
                else if (! h.arp)
                    for (int k = 0; k < h.count; ++k)
                    {
                        copy.data1 = h.pitches[static_cast<std::size_t> (k)];
                        out.add (copy);
                    }
            }
            else if (type == 0x90 && e.data2 > 0)
            {
                noteOn (pitch, e.data2, at, s, sampleRate, out);
            }
            else if (type == 0x80 || type == 0x90)
            {
                noteOff (pitch, at, (s.latch || pedal) && ! justStopped, out);
            }
            else if (type == 0xb0 && pitch == 64 && s.arpOn)
            {
                pedal = e.data2 >= 64;                      // con arpegio, el pedal mantiene las teclas, no las notas
                if (! pedal && ! s.latch)
                    dropReleased();
            }
            else
            {
                if (type == 0xb0 && (pitch == 120 || pitch == 123))
                {
                    clearArp (at, out);
                    pendingCount = 0;
                    for (auto& h : held)
                        h = {};
                    for (int p = 0; p < 128; ++p)
                        if (sounding[static_cast<std::size_t> (p)] > 0)
                        {
                            sounding[static_cast<std::size_t> (p)] = 1;
                            stop (p, at, out);
                        }
                    pedal = false;
                }
                auto copy = e;
                copy.sample = at;
                out.add (copy);
            }
        }
        advance (position, n, s, out);

        for (int i = 0; i < activeCount; ++i)
            active[static_cast<std::size_t> (i)].end -= n;
        for (int i = 0; i < pendingCount; ++i)
            pending[static_cast<std::size_t> (i)].at -= n;
        lateAt = -1;
        nextBeat = blockBeat + n * perSample;
    }

    // =========================================================================================
    MidiSequence renderMidiEffects (const MidiSequence& seq, const MidiEffectSettings& settings, const TempoMap& tempo, double startSeconds)
    {
        constexpr double rate = 48000.0;
        constexpr int block = 256;
        std::vector<ScheduledMidi> events;
        const auto length = static_cast<std::int64_t> (std::ceil (seq.length * rate));
        appendSegmentEvents (events, seq, rate, 0, 0, length, 0);
        sortScheduled (events);

        struct Collector final : MidiEffects::Output
        {
            std::vector<TimedMidiMessage> messages;
            std::int64_t origin = 0;
            void add (const EffectMidi& e) noexcept override
            {
                const auto type = e.status & 0xf0;
                if (e.status != noteBendStatus && (type == 0x80 || type == 0x90))
                    messages.push_back ({ static_cast<double> (origin + e.sample) / rate, e.status, e.data1, e.data2 });
            }
        } collector;
        MidiEffects effects;
        std::vector<EffectMidi> in;
        std::size_t next = 0;
        for (std::int64_t pos = 0; pos < length; pos += block)
        {
            in.clear();
            for (; next < events.size() && events[next].position < pos + block; ++next)
                in.push_back ({ static_cast<int> (events[next].position - pos), events[next].status, events[next].data1, events[next].data2, events[next].cents });
            const double seconds = startSeconds + static_cast<double> (pos) / rate;
            collector.origin = pos;
            effects.process (in.data(), static_cast<int> (in.size()), static_cast<int> (std::min<std::int64_t> (block, length - pos)), true,
                             tempo.beatAtSeconds (seconds), tempo.bpmAtSeconds (seconds) / 60.0 / rate, rate, settings, collector);
        }
        std::stable_sort (collector.messages.begin(), collector.messages.end(), [] (const auto& a, const auto& b) { return a.seconds < b.seconds; });
        auto result = sequenceFromMessages (collector.messages, seq.length);
        result.controls = seq.controls;
        // Sin arpegio cada nota sigue siendo una de las de antes: conserva su inflexión
        if (! settings.arpOn)
            for (auto& note : result.notes)
            {
                const MidiNote* from = nullptr;
                for (const auto& original : seq.notes)
                    if (! original.bend.empty() && std::abs (original.start - note.start) < 0.0005 + settings.strumMs * 0.004
                        && (from == nullptr || std::abs (original.pitch - note.pitch) < std::abs (from->pitch - note.pitch)))
                        from = &original;
                if (from != nullptr && std::abs (from->pitch - note.pitch) <= 24)
                    note.bend = from->bend;
            }
        result.length = seq.length;
        result.normalise();
        return result;
    }
}
