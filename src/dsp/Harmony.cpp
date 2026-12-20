#include "dsp/Harmony.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>

namespace amt::dsp
{
    namespace
    {
        int wrap12 (int v) noexcept { return ((v % 12) + 12) % 12; }

        constexpr std::array<double, 12> krumhanslMajor { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        constexpr std::array<double, 12> krumhanslMinor { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

        double correlation (const std::array<double, 12>& a, const std::array<double, 12>& b)
        {
            double ma = 0.0, mb = 0.0;
            for (size_t i = 0; i < 12; ++i)
            {
                ma += a[i];
                mb += b[i];
            }
            ma /= 12.0;
            mb /= 12.0;
            double num = 0.0, da = 0.0, db = 0.0;
            for (size_t i = 0; i < 12; ++i)
            {
                num += (a[i] - ma) * (b[i] - mb);
                da += (a[i] - ma) * (a[i] - ma);
                db += (b[i] - mb) * (b[i] - mb);
            }
            return (da > 0.0 && db > 0.0) ? num / std::sqrt (da * db) : 0.0;
        }

        const char* qualitySuffix (ChordQuality q)
        {
            switch (q)
            {
                case ChordQuality::major:      return "";
                case ChordQuality::minor:      return "m";
                case ChordQuality::dominant7:  return "7";
                case ChordQuality::major7:     return "maj7";
                case ChordQuality::minor7:     return "m7";
                case ChordQuality::diminished: return "dim";
                case ChordQuality::sus4:       return "sus4";
            }
            return "";
        }

        const char* qualityLabel (ChordQuality q)
        {
            switch (q)
            {
                case ChordQuality::major:      return "maj";
                case ChordQuality::minor:      return "min";
                case ChordQuality::dominant7:  return "7";
                case ChordQuality::major7:     return "maj7";
                case ChordQuality::minor7:     return "min7";
                case ChordQuality::diminished: return "dim";
                case ChordQuality::sus4:       return "sus4";
            }
            return "maj";
        }

        /** Coste a priori (log) de los tipos menos frecuentes: evita "ver" séptimas en cualquier tríada. */
        double qualityPrior (ChordQuality q)
        {
            switch (q)
            {
                case ChordQuality::major:      return 0.0;
                case ChordQuality::minor:      return 0.0;
                case ChordQuality::dominant7:  return -0.6;
                case ChordQuality::major7:     return -0.9;
                case ChordQuality::minor7:     return -0.8;
                case ChordQuality::diminished: return -1.2;
                case ChordQuality::sus4:       return -1.2;
            }
            return 0.0;
        }

        bool isChordTone (const Chord& c, int pitchClass)
        {
            for (int i : chordIntervals (c.quality))
                if (wrap12 (c.root + i) == pitchClass)
                    return true;
            return false;
        }

        /** Acordes propios de la tonalidad (con las séptimas habituales y la dominante de la menor armónica). */
        bool isDiatonic (const Key& key, int root, ChordQuality q)
        {
            const int degree = wrap12 (root - key.tonic);
            using Q = ChordQuality;
            struct Allowed { int degree; Q quality; };
            static const Allowed majorSet[] = {
                { 0, Q::major }, { 0, Q::major7 }, { 2, Q::minor }, { 2, Q::minor7 }, { 4, Q::minor }, { 4, Q::minor7 },
                { 5, Q::major }, { 5, Q::major7 }, { 7, Q::major }, { 7, Q::dominant7 }, { 7, Q::sus4 }, { 9, Q::minor },
                { 9, Q::minor7 }, { 11, Q::diminished }, { 0, Q::sus4 }, { 2, Q::dominant7 },
            };
            static const Allowed minorSet[] = {
                { 0, Q::minor }, { 0, Q::minor7 }, { 2, Q::diminished }, { 3, Q::major }, { 3, Q::major7 },
                { 5, Q::minor }, { 5, Q::minor7 }, { 7, Q::minor }, { 7, Q::minor7 }, { 7, Q::major },
                { 7, Q::dominant7 }, { 8, Q::major }, { 8, Q::major7 }, { 10, Q::major }, { 10, Q::dominant7 },
                { 11, Q::diminished }, { 7, Q::sus4 },
            };
            if (key.minor)
            {
                for (const auto& a : minorSet)
                    if (a.degree == degree && a.quality == q)
                        return true;
            }
            else
            {
                for (const auto& a : majorSet)
                    if (a.degree == degree && a.quality == q)
                        return true;
            }
            return false;
        }

        std::array<double, 12> normalized (const PitchClasses& v)
        {
            std::array<double, 12> out {};
            double norm = 0.0;
            for (size_t i = 0; i < 12; ++i)
                norm += static_cast<double> (v[i]) * v[i];
            norm = std::sqrt (norm);
            if (norm > 1e-9)
                for (size_t i = 0; i < 12; ++i)
                    out[i] = v[i] / norm;
            return out;
        }

        std::array<double, 12> chordTemplate (int root, ChordQuality q)
        {
            // Armónicos 1-5 con caída 0,6: la nota (1, 2 y 4), su quinta (3) y su tercera mayor (5)
            std::array<double, 12> t {};
            for (int i : chordIntervals (q))
            {
                const int pc = wrap12 (root + i);
                t[static_cast<size_t> (pc)] += 1.0 + 0.6 + 0.216;
                t[static_cast<size_t> (wrap12 (pc + 7))] += 0.36;
                t[static_cast<size_t> (wrap12 (pc + 4))] += 0.1296;
            }
            double norm = 0.0;
            for (double v : t)
                norm += v * v;
            norm = std::sqrt (norm);
            for (auto& v : t)
                v /= norm;
            return t;
        }

        double dot (const std::array<double, 12>& a, const std::array<double, 12>& b)
        {
            double s = 0.0;
            for (size_t i = 0; i < 12; ++i)
                s += a[i] * b[i];
            return s;
        }

        std::string formatTime (double seconds)
        {
            const int total = static_cast<int> (std::floor (std::max (0.0, seconds)));
            char buffer[32];
            std::snprintf (buffer, sizeof (buffer), "%d:%02d", total / 60, total % 60);
            return buffer;
        }
    }

    // =====================================================================================
    const std::vector<int>& chordIntervals (ChordQuality quality)
    {
        static const std::vector<int> major { 0, 4, 7 }, minor { 0, 3, 7 }, dom7 { 0, 4, 7, 10 }, maj7 { 0, 4, 7, 11 },
                                      min7 { 0, 3, 7, 10 }, dim { 0, 3, 6 }, sus4 { 0, 5, 7 };
        switch (quality)
        {
            case ChordQuality::major:      return major;
            case ChordQuality::minor:      return minor;
            case ChordQuality::dominant7:  return dom7;
            case ChordQuality::major7:     return maj7;
            case ChordQuality::minor7:     return min7;
            case ChordQuality::diminished: return dim;
            case ChordQuality::sus4:       return sus4;
        }
        return major;
    }

    Chord Chord::transposed (int semitones) const
    {
        Chord c = *this;
        if (! c.none)
        {
            c.root = wrap12 (root + semitones);
            if (bass >= 0)
                c.bass = wrap12 (bass + semitones);
        }
        return c;
    }

    int Key::fifths() const noexcept
    {
        // Armadura de la tonalidad mayor (o de la relativa mayor): Re b antes que Do #, Fa # antes que Sol b
        static constexpr int majorFifths[12] = { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };
        const int major = minor ? wrap12 (tonic + 3) : tonic;
        return majorFifths[major];
    }

    Key Key::relative() const noexcept
    {
        return minor ? Key { wrap12 (tonic + 3), false } : Key { wrap12 (tonic + 9), true };
    }

    Key Key::transposed (int semitones) const noexcept
    {
        return { wrap12 (tonic + semitones), minor };
    }

    std::string pitchClassName (int pitchClass, NoteNaming naming, bool flats)
    {
        static const char* englishSharps[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        static const char* englishFlats[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        static const char* solfegeSharps[12] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
        static const char* solfegeFlats[12] = { "Do", "Reb", "Re", "Mib", "Mi", "Fa", "Solb", "Sol", "Lab", "La", "Sib", "Si" };
        const auto pc = static_cast<size_t> (wrap12 (pitchClass));
        if (naming == NoteNaming::Solfege)
            return flats ? solfegeFlats[pc] : solfegeSharps[pc];
        return flats ? englishFlats[pc] : englishSharps[pc];
    }

    std::string keyName (const Key& key)
    {
        return pitchClassName (key.tonic, defaultNaming(), key.usesFlats()) + i18n::tr (key.minor ? " menor" : " mayor");
    }

    std::string chordName (const Chord& chord, NoteNaming naming, bool flats)
    {
        if (chord.none)
            return "N.C.";
        std::string name = pitchClassName (chord.root, naming, flats) + qualitySuffix (chord.quality);
        if (chord.bass >= 0 && chord.bass != chord.root)
            name += "/" + pitchClassName (chord.bass, naming, flats);
        return name;
    }

    std::string chordLabel (const Chord& chord)
    {
        if (chord.none)
            return "N";
        std::string label = pitchClassName (chord.root, NoteNaming::English, false) + ":" + qualityLabel (chord.quality);
        if (chord.bass >= 0 && chord.bass != chord.root)
        {
            static const char* degrees[12] = { "1", "b2", "2", "b3", "3", "4", "b5", "5", "#5", "6", "b7", "7" };
            label += "/";
            label += degrees[wrap12 (chord.bass - chord.root)];
        }
        return label;
    }

    // =====================================================================================
    KeyEstimate estimateKey (const PitchClasses& meanChroma, const std::vector<ChordSpan>& chords)
    {
        std::array<double, 12> chroma {};
        for (size_t i = 0; i < 12; ++i)
            chroma[i] = meanChroma[i];

        double totalChordTime = 0.0;
        const ChordSpan* first = nullptr;
        const ChordSpan* last = nullptr;
        for (const auto& s : chords)
            if (! s.chord.none)
            {
                totalChordTime += s.duration();
                if (first == nullptr)
                    first = &s;
                last = &s;
            }

        struct Candidate { Key key; double score; };
        std::vector<Candidate> candidates;
        for (int tonic = 0; tonic < 12; ++tonic)
            for (int minor = 0; minor < 2; ++minor)
            {
                const Key key { tonic, minor != 0 };
                std::array<double, 12> profile {};
                for (size_t i = 0; i < 12; ++i)
                    profile[static_cast<size_t> (wrap12 (tonic + static_cast<int> (i)))] = (minor != 0 ? krumhanslMinor : krumhanslMajor)[i];
                double score = correlation (chroma, profile);

                if (totalChordTime > 0.0)
                {
                    // Cuánto suena a tónica: la tríada (o su séptima propia) del todo; en mayor, el I7 del
                    // blues y del rock a medias (en una canción en Do, un Sol7 largo es dominante, no tónica)
                    auto tonicWeight = [&key] (const Chord& c)
                    {
                        if (c.none || c.root != key.tonic)
                            return 0.0;
                        if (key.minor)
                            return (c.quality == ChordQuality::minor || c.quality == ChordQuality::minor7) ? 1.0 : 0.0;
                        if (c.quality == ChordQuality::major || c.quality == ChordQuality::major7)
                            return 1.0;
                        return c.quality == ChordQuality::dominant7 ? 0.5 : 0.0;
                    };
                    // Acordes que caben en la tonalidad: los propios y, en mayor, el I7 y el IV7 del blues
                    auto fitsKey = [&key] (const Chord& c)
                    {
                        if (c.none)
                            return false;
                        if (isDiatonic (key, c.root, c.quality))
                            return true;
                        const int degree = wrap12 (c.root - key.tonic);
                        return ! key.minor && c.quality == ChordQuality::dominant7 && (degree == 0 || degree == 5);
                    };
                    double tonicTime = 0.0, diatonicTime = 0.0;
                    for (const auto& s : chords)
                    {
                        tonicTime += tonicWeight (s.chord) * s.duration();
                        if (fitsKey (s.chord))
                            diatonicTime += s.duration();
                    }
                    score += 0.5 * tonicTime / totalChordTime + 0.5 * diatonicTime / totalChordTime;
                    if (last != nullptr)
                        score += 0.15 * tonicWeight (last->chord);
                    if (first != nullptr)
                        score += 0.2 * tonicWeight (first->chord);
                }
                candidates.push_back ({ key, score });
            }
        std::sort (candidates.begin(), candidates.end(), [] (const Candidate& a, const Candidate& b) { return a.score > b.score; });

        KeyEstimate result;
        result.key = candidates[0].key;
        result.alternative = candidates[1].key;
        result.confidence = std::clamp ((candidates[0].score - candidates[1].score) * 5.0, 0.0, 1.0);
        bool any = false;
        for (double v : chroma)
            any = any || v > 0.0;
        if (! any)
            result.confidence = 0.0;
        return result;
    }

    // =====================================================================================
    std::vector<ChordSpan> recognizeChords (const std::vector<ChromaSegment>& segments, const Key* key, const ChordOptions& options)
    {
        std::vector<ChordSpan> result;
        if (segments.empty())
            return result;

        // Estados: 12 fundamentales por tipo + "sin acorde" (el último)
        struct State { int root; ChordQuality quality; std::array<double, 12> pattern; double prior; };
        std::vector<State> states;
        const int qualities = options.detail == ChordDetail::basic ? 2 : numChordQualities;
        for (int q = 0; q < qualities; ++q)
            for (int r = 0; r < 12; ++r)
            {
                const auto quality = static_cast<ChordQuality> (q);
                double prior = qualityPrior (quality);
                if (key != nullptr && isDiatonic (*key, r, quality))
                    prior += options.keyBonus;
                states.push_back ({ r, quality, chordTemplate (r, quality), prior });
            }
        const size_t numStates = states.size() + 1;
        const size_t noneState = states.size();
        std::array<double, 12> flat {};
        flat.fill (1.0 / std::sqrt (12.0));

        const double stay = std::log (std::clamp (options.selfTransition, 0.01, 0.99));
        const double change = std::log ((1.0 - std::clamp (options.selfTransition, 0.01, 0.99)) / static_cast<double> (numStates - 1));

        const size_t count = segments.size();
        std::vector<double> score (numStates), next (numStates), emission (numStates);
        std::vector<std::vector<unsigned short>> back (count, std::vector<unsigned short> (numStates));

        auto computeEmission = [&] (const ChromaSegment& seg)
        {
            double bassMax = 0.0;
            for (float b : seg.bass)
                bassMax = std::max (bassMax, static_cast<double> (b));
            std::array<double, 12> bass {};
            if (bassMax > 0.0)
                for (size_t i = 0; i < 12; ++i)
                    bass[i] = seg.bass[i] / bassMax;

            // Con el acorde invertido, el tercer armónico de la nota del bajo (su quinta, una octava y
            // pico más arriba) suena en los agudos aunque nadie la toque: en un Fa/La aparece un Mi y el
            // acorde parece Lam. Para las hipótesis de inversión se descuenta; para las de estado
            // fundamental no (ahí esa quinta es nota del acorde).
            PitchClasses compressed {}, compressedInverted {};
            size_t strongestBass = 0;
            for (size_t pc = 1; pc < 12; ++pc)
                if (bass[pc] > bass[strongestBass])
                    strongestBass = pc;
            const auto bassFifth = static_cast<size_t> (wrap12 (static_cast<int> (strongestBass) + 7));
            for (size_t i = 0; i < 12; ++i)
            {
                const float v = std::max (0.0f, seg.treble[i]);
                compressed[i] = static_cast<float> (std::pow (v, options.compression));
                const float inverted = i == bassFifth && bass[strongestBass] > 0.0
                    ? std::max (0.0f, v - static_cast<float> (options.bassHarmonic) * std::max (0.0f, seg.treble[strongestBass]))
                    : v;
                compressedInverted[i] = static_cast<float> (std::pow (inverted, options.compression));
            }
            const auto x = normalized (compressed);
            const auto xInverted = normalized (compressedInverted);

            double tonal = 0.0;
            for (double v : x)
                tonal += v;
            for (size_t s = 0; s < states.size(); ++s)
            {
                const auto& st = states[s];
                double toneBass = 0.0;
                for (int i : chordIntervals (st.quality))
                    toneBass = std::max (toneBass, bass[static_cast<size_t> (wrap12 (st.root + i))]);
                const bool inversion = static_cast<int> (strongestBass) != st.root && bass[strongestBass] > 0.0
                                       && std::find (chordIntervals (st.quality).begin(), chordIntervals (st.quality).end(),
                                                     wrap12 (static_cast<int> (strongestBass) - st.root)) != chordIntervals (st.quality).end();
                emission[s] = options.sharpness * dot (inversion ? xInverted : x, st.pattern)
                            + options.bassWeight * (0.6 * bass[static_cast<size_t> (st.root)] + 0.4 * toneBass)
                            + st.prior;
            }
            double none = options.sharpness * dot (x, flat);
            if (tonal <= 1e-9)
                none += 10.0;
            if (seg.levelDb < options.silenceDb)
                none += 50.0;
            emission[noneState] = none;
        };

        computeEmission (segments[0]);
        for (size_t s = 0; s < numStates; ++s)
            score[s] = emission[s];

        for (size_t t = 1; t < count; ++t)
        {
            size_t bestPrev = 0;
            for (size_t s = 1; s < numStates; ++s)
                if (score[s] > score[bestPrev])
                    bestPrev = s;
            computeEmission (segments[t]);
            for (size_t s = 0; s < numStates; ++s)
            {
                const double keep = score[s] + stay;
                const double jump = score[bestPrev] + change;
                if (keep >= jump || bestPrev == s)
                {
                    next[s] = keep + emission[s];
                    back[t][s] = static_cast<unsigned short> (s);
                }
                else
                {
                    next[s] = jump + emission[s];
                    back[t][s] = static_cast<unsigned short> (bestPrev);
                }
            }
            score.swap (next);
        }

        std::vector<size_t> path (count);
        size_t best = 0;
        for (size_t s = 1; s < numStates; ++s)
            if (score[s] > score[best])
                best = s;
        path[count - 1] = best;
        for (size_t t = count - 1; t > 0; --t)
            path[t - 1] = back[t][path[t]];

        // Tramos (y la inversión: el bajo más fuerte, si es nota del acorde y no la fundamental)
        size_t begin = 0;
        for (size_t t = 1; t <= count; ++t)
        {
            if (t < count && path[t] == path[begin])
                continue;
            ChordSpan span;
            span.start = segments[begin].start;
            span.end = segments[t - 1].end;
            if (path[begin] != noneState)
            {
                const auto& st = states[path[begin]];
                span.chord.none = false;
                span.chord.root = st.root;
                span.chord.quality = st.quality;
                if (options.detail == ChordDetail::full)
                {
                    std::array<double, 12> bass {};
                    for (size_t i = begin; i < t; ++i)
                        for (size_t pc = 0; pc < 12; ++pc)
                            bass[pc] += segments[i].bass[pc] * (segments[i].end - segments[i].start);
                    size_t strongest = 0;
                    for (size_t pc = 1; pc < 12; ++pc)
                        if (bass[pc] > bass[strongest])
                            strongest = pc;
                    const int b = static_cast<int> (strongest);
                    // Inversiones habituales: tercera o quinta en el bajo (o la séptima menor de los
                    // acordes de séptima: C7/Bb). Las demás suelen ser otro acorde (Bsus4/E = Esus2).
                    const int interval = wrap12 (b - st.root);
                    const bool third = interval == 3 || interval == 4;
                    const bool fifth = interval == 7 || (interval == 6 && st.quality == ChordQuality::diminished);
                    const bool seventh = interval == 10 && (st.quality == ChordQuality::dominant7 || st.quality == ChordQuality::minor7);
                    if (b != st.root && bass[strongest] > 1.3 * bass[static_cast<size_t> (st.root)]
                        && st.quality != ChordQuality::sus4 && isChordTone (span.chord, b) && (third || fifth || seventh))
                        span.chord.bass = b;
                }
            }
            result.push_back (span);
            begin = t;
        }
        return result;
    }

    // =====================================================================================
    Chord chordAt (const std::vector<ChordSpan>& chords, double seconds)
    {
        const auto it = std::upper_bound (chords.begin(), chords.end(), seconds,
                                          [] (double t, const ChordSpan& s) { return t < s.start; });
        if (it == chords.begin())
            return {};
        const auto& span = *(it - 1);
        return seconds < span.end ? span.chord : Chord {};
    }

    MeterEstimate estimateMeter (const std::vector<double>& beats, const std::vector<ChordSpan>& chords,
                                 const std::vector<double>& beatAccent)
    {
        MeterEstimate result;
        if (beats.size() < 8)
            return result;

        std::vector<double> change (beats.size(), 0.0);
        Chord previous;
        for (size_t i = 0; i < beats.size(); ++i)
        {
            const double period = i + 1 < beats.size() ? beats[i + 1] - beats[i] : beats[i] - beats[i - 1];
            const Chord c = chordAt (chords, beats[i] + 0.25 * period);
            if (! c.none && (i == 0 || ! (c.root == previous.root && c.quality == previous.quality && ! previous.none)))
                change[i] = 1.0;
            previous = c;
        }
        double totalChanges = 0.0;
        for (double c : change)
            totalChanges += c;

        double accentMean = 0.0;
        const bool useAccent = beatAccent.size() == beats.size();
        if (useAccent)
        {
            for (double a : beatAccent)
                accentMean += a;
            accentMean /= static_cast<double> (beatAccent.size());
        }

        struct Best { int phase = 0; double share = 0.0; double score = -1e9; };
        auto evaluate = [&] (int meter)
        {
            Best best;
            for (int phase = 0; phase < meter; ++phase)
            {
                double on = 0.0, accent = 0.0;
                int accentCount = 0;
                for (size_t i = static_cast<size_t> (phase); i < beats.size(); i += static_cast<size_t> (meter))
                {
                    on += change[i];
                    if (useAccent)
                    {
                        accent += beatAccent[i];
                        ++accentCount;
                    }
                }
                const double share = totalChanges > 0.0 ? on / totalChanges : 0.0;
                double score = share;
                if (useAccent && accentMean > 0.0 && accentCount > 0)
                    score += 0.2 * (accent / accentCount / accentMean - 1.0);
                if (score > best.score)
                    best = { phase, share, score };
            }
            return best;
        };
        const auto four = evaluate (4);
        const auto three = evaluate (3);
        // 3/4 solo con pruebas: bastantes cambios de acorde y casi todos en el "1"
        if (totalChanges >= 8.0 && three.score > four.score + 0.12 && three.share > 0.55)
            result = { 3, three.phase, three.share };
        else
            result = { 4, four.phase, four.share };
        return result;
    }

    CapoSuggestion suggestCapo (const std::vector<ChordSpan>& chords)
    {
        using Q = ChordQuality;
        auto easy = [] (int root, Q q)
        {
            switch (q)
            {
                // Abiertas, más Fa y Sim: las dos cejillas que se aprenden primero
                case Q::major:      return root == 0 || root == 2 || root == 4 || root == 5 || root == 7 || root == 9;
                case Q::minor:      return root == 2 || root == 4 || root == 9 || root == 11;
                case Q::dominant7:  return root == 0 || root == 2 || root == 4 || root == 7 || root == 9 || root == 11;
                case Q::major7:     return root == 0 || root == 2 || root == 4 || root == 5 || root == 7 || root == 9;
                case Q::minor7:     return root == 2 || root == 4 || root == 9;
                case Q::sus4:       return root == 2 || root == 4 || root == 9;
                case Q::diminished: return false;
            }
            return false;
        };
        double total = 0.0;
        for (const auto& s : chords)
            if (! s.chord.none)
                total += s.duration();
        CapoSuggestion result;
        if (total <= 0.0)
            return result;
        double bestScore = -1.0;
        for (int fret = 0; fret <= 5; ++fret)
        {
            double share = 0.0;
            for (const auto& s : chords)
                if (! s.chord.none && easy (wrap12 (s.chord.root - fret), s.chord.quality))
                    share += s.duration();
            share /= total;
            if (fret == 0)
                result.easyShareWithout = share;
            const double score = share - 0.02 * fret;      // a igualdad, la cejilla más baja
            if (score > bestScore + 1e-9)
            {
                bestScore = score;
                result.fret = fret;
                result.easyShare = share;
            }
        }
        return result;
    }

    std::string chordSheet (const std::vector<ChordSpan>& rawChords, const std::vector<double>& beats,
                            int beatsPerBar, int downbeat, const SheetOptions& options)
    {
        std::vector<ChordSpan> chords = rawChords;
        for (auto& c : chords)
            c.chord = c.chord.transposed (options.transpose);
        auto name = [&options] (const Chord& c) { return chordName (c, options.naming, options.flats); };

        std::string out;
        if (beats.size() < 2 || beatsPerBar < 1)
        {
            // Sin pulsos: lista con tiempos
            for (const auto& c : chords)
                if (! c.chord.none)
                    out += formatTime (c.start) + "  " + name (c.chord) + "\n";
            return out;
        }

        size_t width = 4;                                   // al menos "N.C."
        for (const auto& c : chords)
            width = std::max (width, name (c.chord).size());
        width += 2;

        auto chordAtBeat = [&] (size_t i)
        {
            const double period = i + 1 < beats.size() ? beats[i + 1] - beats[i] : beats[i] - beats[i - 1];
            return chordAt (chords, beats[i] + 0.25 * period);
        };

        auto barText = [&] (size_t from, size_t to, Chord& previous, bool& hasPrevious)
        {
            std::string text = "| ";
            for (size_t i = from; i < to; ++i)
            {
                const Chord c = chordAtBeat (i);
                std::string token = (i == from || ! hasPrevious || ! (c == previous)) ? name (c) : std::string (".");
                previous = c;
                hasPrevious = true;
                token.resize (width, ' ');
                text += token;
            }
            return text;
        };

        // Sin los compases finales que solo tienen silencio
        size_t usedBeats = beats.size();
        while (usedBeats > 0 && chordAtBeat (usedBeats - 1).none)
            --usedBeats;
        if (usedBeats == 0)
            return out;

        // Anacrusa (los pulsos antes del primer "1") en su propia línea; después, los compases
        const auto m = static_cast<size_t> (beatsPerBar);
        const auto first = std::min (beats.size(), static_cast<size_t> (std::clamp (downbeat, 0, beatsPerBar - 1)));
        Chord previous;
        bool hasPrevious = false;
        if (first > 0)
            out += "     " + barText (0, first, previous, hasPrevious) + "|\n";

        const auto perLine = static_cast<size_t> (std::max (1, options.barsPerLine));
        size_t barNumber = 1;
        for (size_t start = first; start < usedBeats; )
        {
            char number[16];
            std::snprintf (number, sizeof (number), "%4zu ", barNumber);
            std::string line = number;
            for (size_t k = 0; k < perLine && start < usedBeats; ++k, ++barNumber, start += m)
                line += barText (start, std::min (start + m, beats.size()), previous, hasPrevious);
            out += line + "|\n";
        }
        return out;
    }

    std::string chordLab (const std::vector<ChordSpan>& chords, int transpose)
    {
        std::string out;
        char buffer[96];
        for (const auto& c : chords)
        {
            std::snprintf (buffer, sizeof (buffer), "%.3f %.3f ", c.start, c.end);
            out += buffer + chordLabel (c.chord.transposed (transpose)) + "\n";
        }
        return out;
    }
}
