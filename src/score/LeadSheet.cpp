#include "score/LeadSheet.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>

namespace amt::score
{
    namespace
    {
        Event chordEvent (const std::vector<int>& midis, int keyFifths, const Duration& duration, bool tie)
        {
            Event e;
            e.duration = duration;
            e.rest = midis.empty();
            for (int m : midis)
            {
                Note n = spell (m, keyFifths);
                n.tieToNext = tie;
                e.notes.push_back (n);
            }
            return e;
        }

        /** Escribe 'ticks' de acorde (o silencio) a partir de la posición, ligando las figuras. */
        void writeSpan (Score& score, int part, int measure, int tick, int ticks, const std::vector<int>& writtenMidis, int keyFifths)
        {
            const auto pieces = durationsForTicks (ticks);
            Position pos { part, measure, 0, tick };
            for (size_t i = 0; i < pieces.size(); ++i)
            {
                const auto next = write (score, pos, chordEvent (writtenMidis, keyFifths, pieces[i], i + 1 < pieces.size()));
                if (! next)
                    return;
                pos = *next;
            }
        }
    }

    Score makeLeadSheet (const std::vector<dsp::ChordSpan>& rawChords, const std::vector<double>& beats, const LeadSheetOptions& o)
    {
        const int beatsPerBar = std::clamp (o.beatsPerBar, 1, 16);
        const auto key = o.key.transposed (o.transpose);
        const int fifths = key.fifths();
        const bool flats = key.usesFlats();

        std::vector<dsp::ChordSpan> chords = rawChords;
        for (auto& c : chords)
            c.chord = c.chord.transposed (o.transpose);

        std::vector<Part> parts { makePart (PartPreset::piano) };
        parts[0].name = amt::i18n::tr (std::string ("Acordes"));
        if (o.withBass)
            parts.push_back (makePart (PartPreset::bass));

        // Acorde de cada pulso
        std::vector<dsp::Chord> perBeat;
        for (size_t i = 0; i < beats.size(); ++i)
        {
            const double period = i + 1 < beats.size() ? beats[i + 1] - beats[i] : (i > 0 ? beats[i] - beats[i - 1] : 0.5);
            perBeat.push_back (dsp::chordAt (chords, beats[i] + 0.25 * period));
        }

        // Sin el silencio del final
        while (! perBeat.empty() && perBeat.back().none)
            perBeat.pop_back();

        // Compases: la anacrusa (si la hay) al final del compás 1
        const int pickup = beats.empty() ? 0 : std::clamp (o.downbeat, 0, beatsPerBar - 1);
        const int padding = pickup > 0 ? beatsPerBar - pickup : 0;
        const int totalBeats = padding + static_cast<int> (perBeat.size());
        const int measures = std::clamp ((totalBeats + beatsPerBar - 1) / beatsPerBar, 1, maxMeasures);

        Score score = makeScore (parts, measures, beatsPerBar, 4, fifths, std::clamp (o.bpm, 20.0, 400.0));
        score.title = o.title;

        // Tramos de acorde dentro de cada compás
        for (int slot = padding; slot < std::min (totalBeats, measures * beatsPerBar); )
        {
            const auto& chord = perBeat[static_cast<size_t> (slot - padding)];
            const int measure = slot / beatsPerBar;
            const int barEnd = (measure + 1) * beatsPerBar;
            int end = slot + 1;
            while (end < std::min (totalBeats, barEnd) && perBeat[static_cast<size_t> (end - padding)] == chord)
                ++end;
            const int tick = (slot % beatsPerBar) * ticksPerQuarter;
            const int ticks = (end - slot) * ticksPerQuarter;

            const bool changed = slot == padding || ! (perBeat[static_cast<size_t> (slot - padding - 1)] == chord);
            const bool barStart = slot % beatsPerBar == 0;
            if (! chord.none && (changed || barStart))
                setChordSymbol (score, 0, measure, tick, dsp::chordName (chord, o.naming, flats));

            std::vector<int> piano, bass;
            if (! chord.none)
            {
                int root = 48 + chord.root;
                if (root < 53)
                    root += 12;
                for (int interval : dsp::chordIntervals (chord.quality))
                    piano.push_back (root + interval - parts[0].transpose);
                int low = 36 + (chord.bass >= 0 ? chord.bass : chord.root);
                if (low < 40)
                    low += 12;
                bass.push_back (low - (o.withBass ? parts[1].transpose : 0));
            }
            writeSpan (score, 0, measure, tick, ticks, piano, fifths);
            if (o.withBass)
                writeSpan (score, 1, measure, tick, ticks, bass, fifths);
            slot = end;
        }
        // write() deja un compás de más al llegar al final
        if (score.numMeasures() > measures)
            deleteMeasures (score, measures, score.numMeasures() - measures);
        return score;
    }
}
