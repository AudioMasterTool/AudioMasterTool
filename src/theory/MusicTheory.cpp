#include "theory/MusicTheory.h"
#include "i18n/I18n.h"

#include "score/MidiFile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <random>
#include <set>

namespace amt::theory
{
    namespace
    {
        constexpr std::array<int, 7> naturalPc { 0, 2, 4, 5, 7, 9, 11 };       // Do Re Mi Fa Sol La Si
        constexpr std::array<int, 7> majorScale { 0, 2, 4, 5, 7, 9, 11 };
        constexpr std::array<int, 7> minorScale { 0, 2, 3, 5, 7, 8, 10 };
        constexpr std::array<int, 7> harmonicMinor { 0, 2, 3, 5, 7, 8, 11 };

        const char* englishLetters[7] = { "C", "D", "E", "F", "G", "A", "B" };
        const char* solfegeLetters[7] = { "Do", "Re", "Mi", "Fa", "Sol", "La", "Si" };

        /** Número de grado (1, 3, 5, b7, 9...) a partir del intervalo y el grado de la letra. */
        std::string intervalLabel (int interval, int degree)
        {
            static const int naturalSemitones[7] = { 0, 2, 4, 5, 7, 9, 11 };
            const bool compound = interval >= 12;
            int number = degree + 1;
            if (compound && (degree == 1 || degree == 3 || degree == 5))
                number += 7;                      // 9, 11, 13
            const int natural = naturalSemitones[degree] + (compound ? 12 : 0);
            const int diff = interval - natural;
            std::string acc = diff == -2 ? "bb" : diff == -1 ? "b" : diff == 1 ? "#" : diff == 2 ? "##" : "";
            return acc + std::to_string (number);
        }

        /** Tipo de acorde a partir de los intervalos (tercera, quinta y séptima opcional) apilados en una escala. */
        int typeFromStack (int third, int fifth, int seventh)
        {
            const char* id = "maj";
            if (seventh < 0)
            {
                if (third == 4 && fifth == 7) id = "maj";
                else if (third == 3 && fifth == 7) id = "m";
                else if (third == 3 && fifth == 6) id = "dim";
                else if (third == 4 && fifth == 8) id = "aug";
            }
            else
            {
                if (third == 4 && fifth == 7) id = seventh == 11 ? "maj7" : "7";
                else if (third == 3 && fifth == 7) id = seventh == 11 ? "mmaj7" : "m7";
                else if (third == 3 && fifth == 6) id = seventh == 9 ? "dim7" : "m7b5";
                else if (third == 4 && fifth == 8) id = seventh == 11 ? "augmaj7" : "aug7";
            }
            return chordTypeIndex (id);
        }

        const char* romanNumerals[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };

        std::string lower (std::string s)
        {
            for (auto& c : s)
                c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
            return s;
        }

        bool isMinorish (const std::string& id)
        {
            return id == "m" || id == "m6" || id == "m7" || id == "mmaj7" || id == "madd9" || id == "m9" || id == "dim" || id == "dim7" || id == "m7b5";
        }

        /** Grado romano con la forma del acorde: "ii", "V7", "vii°", "Imaj7"... */
        std::string romanWithQuality (const std::string& numeral, const ChordType& type)
        {
            const std::string id = type.id;
            std::string base = isMinorish (id) ? lower (numeral) : numeral;
            if (id == "maj" || id == "m") return base;
            if (id == "dim") return base + "°";
            if (id == "dim7") return base + "°7";
            if (id == "m7b5") return base + "ø7";
            if (id == "aug") return base + "+";
            if (id == "m7") return base + "7";
            if (id == "mmaj7") return base + "(maj7)";
            if (id == "m6") return base + "6";
            if (id == "m9") return base + "9";
            if (id == "madd9") return base + "add9";
            return base + type.symbol;
        }
    }

    int wrap12 (int value) noexcept
    {
        return ((value % 12) + 12) % 12;
    }

    // =====================================================================================
    const std::vector<ChordType>& chordTypes()
    {
        static const std::vector<ChordType> list = {
            { "maj",    "",        "Mayor",                          { 0, 4, 7 },          { 0, 2, 4 } },
            { "m",      "m",       "Menor",                          { 0, 3, 7 },          { 0, 2, 4 } },
            { "7",      "7",       "Séptima (dominante)",            { 0, 4, 7, 10 },      { 0, 2, 4, 6 } },
            { "maj7",   "maj7",    "Séptima mayor",                  { 0, 4, 7, 11 },      { 0, 2, 4, 6 } },
            { "m7",     "m7",      "Menor con séptima",              { 0, 3, 7, 10 },      { 0, 2, 4, 6 } },
            { "dim",    "dim",     "Disminuido",                     { 0, 3, 6 },          { 0, 2, 4 } },
            { "m7b5",   "m7b5",    "Semidisminuido",                 { 0, 3, 6, 10 },      { 0, 2, 4, 6 } },
            { "dim7",   "dim7",    "Disminuido con séptima",         { 0, 3, 6, 9 },       { 0, 2, 4, 6 } },
            { "aug",    "aug",     "Aumentado",                      { 0, 4, 8 },          { 0, 2, 4 } },
            { "sus2",   "sus2",    "Suspendido de segunda",          { 0, 2, 7 },          { 0, 1, 4 } },
            { "sus4",   "sus4",    "Suspendido de cuarta",           { 0, 5, 7 },          { 0, 3, 4 } },
            { "7sus4",  "7sus4",   "Séptima suspendido de cuarta",   { 0, 5, 7, 10 },      { 0, 3, 4, 6 } },
            { "5",      "5",       "Quinta (power chord)",           { 0, 7 },             { 0, 4 } },
            { "6",      "6",       "Sexta",                          { 0, 4, 7, 9 },       { 0, 2, 4, 5 } },
            { "m6",     "m6",      "Menor con sexta",                { 0, 3, 7, 9 },       { 0, 2, 4, 5 } },
            { "add9",   "add9",    "Mayor con novena añadida",       { 0, 4, 7, 14 },      { 0, 2, 4, 1 } },
            { "madd9",  "madd9",   "Menor con novena añadida",       { 0, 3, 7, 14 },      { 0, 2, 4, 1 } },
            { "9",      "9",       "Novena (dominante)",             { 0, 4, 7, 10, 14 },  { 0, 2, 4, 6, 1 } },
            { "maj9",   "maj9",    "Novena mayor",                   { 0, 4, 7, 11, 14 },  { 0, 2, 4, 6, 1 } },
            { "m9",     "m9",      "Menor con novena",               { 0, 3, 7, 10, 14 },  { 0, 2, 4, 6, 1 } },
            { "mmaj7",  "m(maj7)", "Menor con séptima mayor",        { 0, 3, 7, 11 },      { 0, 2, 4, 6 } },
            { "aug7",   "7#5",     "Séptima aumentado",              { 0, 4, 8, 10 },      { 0, 2, 4, 6 } },
            { "augmaj7", "maj7#5", "Séptima mayor aumentado",        { 0, 4, 8, 11 },      { 0, 2, 4, 6 } },
        };
        return list;
    }

    int chordTypeIndex (const std::string& id)
    {
        const auto& list = chordTypes();
        for (size_t i = 0; i < list.size(); ++i)
            if (id == list[i].id)
                return static_cast<int> (i);
        return -1;
    }

    const std::vector<ScaleType>& scaleTypes()
    {
        static const std::vector<ScaleType> list = {
            { "major",            "Mayor (jónica)",                 { 0, 2, 4, 5, 7, 9, 11 } },
            { "minor",            "Menor natural (eólica)",         { 0, 2, 3, 5, 7, 8, 10 } },
            { "harmonicMinor",    "Menor armónica",                 { 0, 2, 3, 5, 7, 8, 11 } },
            { "melodicMinor",     "Menor melódica",                 { 0, 2, 3, 5, 7, 9, 11 } },
            { "majorPentatonic",  "Pentatónica mayor",              { 0, 2, 4, 7, 9 } },
            { "minorPentatonic",  "Pentatónica menor",              { 0, 3, 5, 7, 10 } },
            { "blues",            "Blues",                          { 0, 3, 5, 6, 7, 10 } },
            { "dorian",           "Dórica",                         { 0, 2, 3, 5, 7, 9, 10 } },
            { "phrygian",         "Frigia",                         { 0, 1, 3, 5, 7, 8, 10 } },
            { "lydian",           "Lidia",                          { 0, 2, 4, 6, 7, 9, 11 } },
            { "mixolydian",       "Mixolidia",                      { 0, 2, 4, 5, 7, 9, 10 } },
            { "locrian",          "Locria",                         { 0, 1, 3, 5, 6, 8, 10 } },
            { "phrygianDominant", "Frigia dominante (flamenco)",    { 0, 1, 4, 5, 7, 8, 10 } },
            { "wholeTone",        "Tonos enteros",                  { 0, 2, 4, 6, 8, 10 } },
            { "diminished",       "Disminuida (semitono-tono)",     { 0, 1, 3, 4, 6, 7, 9, 10 } },
            { "chromatic",        "Cromática",                      { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } },
        };
        return list;
    }

    int scaleTypeIndex (const std::string& id)
    {
        const auto& list = scaleTypes();
        for (size_t i = 0; i < list.size(); ++i)
            if (id == list[i].id)
                return static_cast<int> (i);
        return -1;
    }

    // =====================================================================================
    int letterOf (int pitchClass, bool flats) noexcept
    {
        const int pc = wrap12 (pitchClass);
        for (int l = 0; l < 7; ++l)
            if (naturalPc[static_cast<size_t> (l)] == pc)
                return l;
        // Alterada: con sostenido es la letra de abajo, con bemol la de arriba
        for (int l = 0; l < 7; ++l)
            if (naturalPc[static_cast<size_t> (l)] == wrap12 (pc + (flats ? 1 : -1)))
                return l;
        return 0;
    }

    std::string spelledName (int letter, int pitchClass, NoteNaming naming)
    {
        letter = ((letter % 7) + 7) % 7;
        int diff = wrap12 (pitchClass - naturalPc[static_cast<size_t> (letter)]);
        if (diff > 6)
            diff -= 12;
        std::string acc;
        if (diff > 0)
            acc = std::string (static_cast<size_t> (std::min (diff, 3)), '#');
        else if (diff < 0)
            acc = std::string (static_cast<size_t> (std::min (-diff, 3)), 'b');
        return std::string (naming == NoteNaming::Solfege ? solfegeLetters[letter] : englishLetters[letter]) + acc;
    }

    std::string pitchName (int pitchClass, NoteNaming naming, bool flats)
    {
        return spelledName (letterOf (pitchClass, flats), pitchClass, naming);
    }

    std::vector<std::string> scaleNoteNames (int root, int scaleType, NoteNaming naming, bool flats)
    {
        std::vector<std::string> out;
        if (scaleType < 0 || scaleType >= static_cast<int> (scaleTypes().size()))
            return out;
        const auto& intervals = scaleTypes()[static_cast<size_t> (scaleType)].intervals;
        if (intervals.size() == 7)
        {
            const int rootLetter = letterOf (root, flats);
            for (size_t i = 0; i < 7; ++i)
                out.push_back (spelledName (rootLetter + static_cast<int> (i), root + intervals[i], naming));
            return out;
        }
        for (int i : intervals)
            out.push_back (pitchName (root + i, naming, flats));
        return out;
    }

    std::vector<std::string> scaleDegreeLabels (int scaleType)
    {
        std::vector<std::string> out;
        if (scaleType < 0 || scaleType >= static_cast<int> (scaleTypes().size()))
            return out;
        const auto& intervals = scaleTypes()[static_cast<size_t> (scaleType)].intervals;
        if (intervals.size() == 7)
        {
            for (size_t i = 0; i < 7; ++i)
                out.push_back (intervalLabel (intervals[i], static_cast<int> (i)));
            return out;
        }
        const bool wholeTone = intervals.size() == 6 && intervals[3] == 6 && intervals[4] == 8;
        static const char* generic[12] = { "1", "b2", "2", "b3", "3", "4", "b5", "5", "b6", "6", "b7", "7" };
        for (int i : intervals)
            out.push_back (wholeTone && i == 6 ? "#4" : wholeTone && i == 8 ? "#5" : generic[wrap12 (i)]);
        return out;
    }

    // =====================================================================================
    std::string chordName (const Chord& chord, NoteNaming naming, bool flats)
    {
        if (chord.type < 0 || chord.type >= static_cast<int> (chordTypes().size()))
            return "?";
        std::string name = pitchName (chord.root, naming, flats) + chordTypes()[static_cast<size_t> (chord.type)].symbol;
        if (chord.bass >= 0 && wrap12 (chord.bass) != wrap12 (chord.root))
            name += "/" + pitchName (chord.bass, naming, flats);
        return name;
    }

    std::vector<int> chordPitchClasses (const Chord& chord)
    {
        std::vector<int> out;
        if (chord.type < 0 || chord.type >= static_cast<int> (chordTypes().size()))
            return out;
        for (int i : chordTypes()[static_cast<size_t> (chord.type)].intervals)
        {
            const int pc = wrap12 (chord.root + i);
            if (std::find (out.begin(), out.end(), pc) == out.end())
                out.push_back (pc);
        }
        return out;
    }

    std::vector<std::string> chordNoteNames (const Chord& chord, NoteNaming naming, bool flats)
    {
        std::vector<std::string> out;
        if (chord.type < 0 || chord.type >= static_cast<int> (chordTypes().size()))
            return out;
        const auto& t = chordTypes()[static_cast<size_t> (chord.type)];
        const int rootLetter = letterOf (chord.root, flats);
        for (size_t i = 0; i < t.intervals.size(); ++i)
            out.push_back (spelledName (rootLetter + t.degrees[i], chord.root + t.intervals[i], naming));
        return out;
    }

    std::vector<std::string> chordIntervalLabels (const Chord& chord)
    {
        std::vector<std::string> out;
        if (chord.type < 0 || chord.type >= static_cast<int> (chordTypes().size()))
            return out;
        const auto& t = chordTypes()[static_cast<size_t> (chord.type)];
        for (size_t i = 0; i < t.intervals.size(); ++i)
            out.push_back (intervalLabel (t.intervals[i], t.degrees[i]));
        return out;
    }

    std::vector<int> pianoVoicing (const Chord& chord, int centre, bool withBass)
    {
        std::vector<int> notes;
        if (chord.type < 0 || chord.type >= static_cast<int> (chordTypes().size()))
            return notes;
        // Fundamental entre centre-6 y centre+5
        int rootMidi = centre - 6 + wrap12 (chord.root - (centre - 6));
        const auto& t = chordTypes()[static_cast<size_t> (chord.type)];
        const bool slash = chord.bass >= 0 && wrap12 (chord.bass) != wrap12 (chord.root);
        if (withBass || slash)
            notes.push_back (rootMidi - 12 + (slash ? wrap12 (chord.bass - chord.root) - (wrap12 (chord.bass - chord.root) > 4 ? 12 : 0) : 0));
        for (int i : t.intervals)
            notes.push_back (rootMidi + i);
        std::sort (notes.begin(), notes.end());
        notes.erase (std::unique (notes.begin(), notes.end()), notes.end());
        for (auto& n : notes)
            n = std::clamp (n, 0, 127);
        return notes;
    }

    std::vector<Chord> identifyChords (const std::vector<int>& pitchClasses, int bass)
    {
        std::set<int> wanted;
        for (int p : pitchClasses)
            wanted.insert (wrap12 (p));
        if (bass >= 0)
            wanted.insert (wrap12 (bass));
        std::vector<std::pair<int, Chord>> found;     // (rango, acorde)
        if (wanted.size() < 2)
            return {};
        const auto& types = chordTypes();
        // Primero acordes completos; si no hay, los de 4 o más notas sin la quinta (se suele quitar)
        for (int pass = 0; pass < 2 && found.empty(); ++pass)
            for (int root : wanted)
                for (size_t t = 0; t < types.size(); ++t)
                {
                    const auto& intervals = types[t].intervals;
                    const bool hasFifth = std::find (intervals.begin(), intervals.end(), 7) != intervals.end();
                    if (pass == 1 && (intervals.size() < 4 || ! hasFifth))
                        continue;
                    std::set<int> have;
                    for (int i : intervals)
                        if (! (pass == 1 && i == 7))
                            have.insert (wrap12 (root + i));
                    if (have != wanted)
                        continue;
                    Chord c { root, static_cast<int> (t), -1 };
                    int rank = static_cast<int> (t) + pass * 100;
                    if (bass >= 0 && wrap12 (bass) != root)
                    {
                        c.bass = wrap12 (bass);
                        rank += 50;                        // en inversión: menos probable que en fundamental
                    }
                    found.push_back ({ rank, c });
                }
        std::stable_sort (found.begin(), found.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<Chord> out;
        for (const auto& f : found)
            out.push_back (f.second);
        return out;
    }

    // =====================================================================================
    int Key::fifths() const noexcept
    {
        static constexpr int majorFifths[12] = { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };
        const int major = minor ? wrap12 (tonic + 3) : wrap12 (tonic);
        return majorFifths[major];
    }

    Key Key::relative() const noexcept
    {
        return minor ? Key { wrap12 (tonic + 3), false } : Key { wrap12 (tonic + 9), true };
    }

    std::string keyName (const Key& key, NoteNaming naming)
    {
        return pitchName (key.tonic, naming, key.usesFlats()) + i18n::tr (key.minor ? " menor" : " mayor");
    }

    std::string keySignatureText (const Key& key, NoteNaming naming)
    {
        const int f = key.fifths();
        if (f == 0)
            return "Sin alteraciones";
        static const int sharpLetters[7] = { 3, 0, 4, 1, 5, 2, 6 };   // Fa Do Sol Re La Mi Si
        static const int flatLetters[7] = { 6, 2, 5, 1, 4, 0, 3 };    // Si Mi La Re Sol Do Fa
        std::string out = std::to_string (std::abs (f)) + (f > 0 ? (std::abs (f) == 1 ? amt::i18n::tr (std::string (" sostenido: ")) : amt::i18n::tr (std::string (" sostenidos: ")))
                                                                 : (std::abs (f) == 1 ? amt::i18n::tr (std::string (" bemol: ")) : amt::i18n::tr (std::string (" bemoles: "))));
        for (int i = 0; i < std::abs (f); ++i)
        {
            const int letter = f > 0 ? sharpLetters[i] : flatLetters[i];
            out += (i > 0 ? ", " : "") + spelledName (letter, naturalPc[static_cast<size_t> (letter)] + (f > 0 ? 1 : -1), naming);
        }
        return out;
    }

    const char* functionName (Function f) noexcept
    {
        switch (f)
        {
            case Function::tonic:       return "Tónica";
            case Function::subdominant: return "Subdominante";
            case Function::dominant:    return "Dominante";
        }
        return "";
    }

    std::vector<DiatonicChord> diatonicChords (const Key& key, bool harmonicDominant)
    {
        std::vector<DiatonicChord> out;
        static const Function functions[7] = { Function::tonic, Function::subdominant, Function::tonic, Function::subdominant,
                                               Function::dominant, Function::tonic, Function::dominant };
        for (int d = 0; d < 7; ++d)
        {
            const auto& scale = (key.minor && harmonicDominant && (d == 4 || d == 6)) ? harmonicMinor : key.minor ? minorScale : majorScale;
            auto at = [&] (int i) { return scale[static_cast<size_t> ((d + i) % 7)] + ((d + i) >= 7 ? 12 : 0); };
            const int base = at (0);
            const int third = at (2) - base, fifth = at (4) - base, seventh = at (6) - base;
            DiatonicChord c;
            c.degree = d;
            c.triad = { wrap12 (key.tonic + base), typeFromStack (third, fifth, -1), -1 };
            c.seventh = { wrap12 (key.tonic + base), typeFromStack (third, fifth, seventh), -1 };
            c.roman = romanWithQuality (romanNumerals[d], chordTypes()[static_cast<size_t> (c.triad.type)]);
            c.romanSeventh = romanWithQuality (romanNumerals[d], chordTypes()[static_cast<size_t> (c.seventh.type)]);
            c.function = functions[d];
            out.push_back (c);
        }
        return out;
    }

    std::vector<Chord> scaleTriads (int root, int scaleType)
    {
        std::vector<Chord> out;
        if (scaleType < 0 || scaleType >= static_cast<int> (scaleTypes().size()))
            return out;
        const auto& s = scaleTypes()[static_cast<size_t> (scaleType)].intervals;
        if (s.size() != 7)
            return out;
        for (size_t d = 0; d < 7; ++d)
        {
            auto at = [&] (size_t i) { return s[(d + i) % 7] + ((d + i) >= 7 ? 12 : 0); };
            const int type = typeFromStack (at (2) - at (0), at (4) - at (0), -1);
            out.push_back ({ wrap12 (root + s[d]), type >= 0 ? type : chordTypeIndex ("maj"), -1 });
        }
        return out;
    }

    std::vector<Key> circleOfFifths()
    {
        return { { 0, false }, { 7, false }, { 2, false }, { 9, false }, { 4, false }, { 11, false },
                 { 6, false }, { 1, false }, { 8, false }, { 3, false }, { 10, false }, { 5, false } };
    }

    // =====================================================================================
    const std::vector<ProgressionStyle>& progressionStyles()
    {
        static const std::vector<ProgressionStyle> list = {
            { "Pop (I–V–vi–IV)", "La de cientos de éxitos: alegre y circular.", false,
              { { 0, "maj" }, { 7, "maj" }, { 9, "m" }, { 5, "maj" } } },
            { "Años 50 (I–vi–IV–V)", "Doo-wop y baladas clásicas.", false,
              { { 0, "maj" }, { 9, "m" }, { 5, "maj" }, { 7, "maj" } } },
            { "Épica (vi–IV–I–V)", "Empieza en el relativo menor: más emotiva.", false,
              { { 9, "m" }, { 5, "maj" }, { 0, "maj" }, { 7, "maj" } } },
            { "Folk (I–IV–I–V)", "Sencilla y cantable.", false,
              { { 0, "maj" }, { 5, "maj" }, { 0, "maj" }, { 7, "maj" } } },
            { "Rock (I–bVII–IV–I)", "Con el séptimo grado rebajado, prestado del modo mixolidio.", false,
              { { 0, "maj" }, { 10, "maj" }, { 5, "maj" }, { 0, "maj" } } },
            { "Canon de Pachelbel", "I–V–vi–iii–IV–I–IV–V.", false,
              { { 0, "maj" }, { 7, "maj" }, { 9, "m" }, { 4, "m" }, { 5, "maj" }, { 0, "maj" }, { 5, "maj" }, { 7, "maj" } } },
            { "Jazz ii–V–I", "La cadencia del jazz, con séptimas.", false,
              { { 2, "m7" }, { 7, "7" }, { 0, "maj7", 2 } } },
            { "Royal road (IVmaj7–V7–iii7–vi)", "Muy usada en el pop japonés: nostálgica.", false,
              { { 5, "maj7" }, { 7, "7" }, { 4, "m7" }, { 9, "m" } } },
            { "Blues de 12 compases", "I7 (4) – IV7 (2) – I7 (2) – V7 – IV7 – I7 – V7.", false,
              { { 0, "7", 4 }, { 5, "7", 2 }, { 0, "7", 2 }, { 7, "7" }, { 5, "7" }, { 0, "7" }, { 7, "7" } } },
            { "Cadencia andaluza (i–bVII–bVI–V)", "Flamenco y rumba: baja por grados hasta la dominante.", true,
              { { 0, "m" }, { 10, "maj" }, { 8, "maj" }, { 7, "maj" } } },
            { "Menor épica (i–VI–III–VII)", "Bandas sonoras y rock melódico.", true,
              { { 0, "m" }, { 8, "maj" }, { 3, "maj" }, { 10, "maj" } } },
            { "Menor triste (i–VI–iv–V)", "Con la dominante mayor de la menor armónica.", true,
              { { 0, "m" }, { 8, "maj" }, { 5, "m" }, { 7, "maj" } } },
            { "Menor clásica (i–iv–V7–i)", "La cadencia de siempre en menor.", true,
              { { 0, "m" }, { 5, "m" }, { 7, "7" }, { 0, "m" } } },
            { "Blues menor", "i7 (4) – iv7 (2) – i7 (2) – bVI7 – V7 – i7 (2).", true,
              { { 0, "m7", 4 }, { 5, "m7", 2 }, { 0, "m7", 2 }, { 8, "7" }, { 7, "7" }, { 0, "m7", 2 } } },
        };
        return list;
    }

    std::string romanFor (const Chord& chord, const Key& key, bool* diatonic, Function* function)
    {
        if (chord.type < 0 || chord.type >= static_cast<int> (chordTypes().size()))
            return "?";
        const auto& type = chordTypes()[static_cast<size_t> (chord.type)];
        // ¿Es de la tonalidad? (natural o, en menor, con la dominante de la armónica)
        for (bool harmonic : { false, true })
        {
            if (harmonic && ! key.minor)
                break;
            for (const auto& d : diatonicChords (key, harmonic))
            {
                if (d.triad.root != wrap12 (chord.root))
                    continue;
                const auto pcs = chordPitchClasses (chord);
                const bool fits = std::all_of (pcs.begin(), pcs.end(), [&] (int p)
                {
                    // Cabe si todas sus notas son de la escala (la del grado y sus vecinas)
                    const auto& sc = key.minor ? (harmonic ? harmonicMinor : minorScale) : majorScale;
                    return std::any_of (sc.begin(), sc.end(), [&] (int s) { return wrap12 (key.tonic + s) == p; });
                });
                if (! fits)
                    continue;
                if (diatonic != nullptr) *diatonic = true;
                if (function != nullptr) *function = d.function;
                return romanWithQuality (romanNumerals[d.degree], type);
            }
        }
        // Prestado o cromático: el número respecto a la escala mayor de la tónica
        static const char* chromatic[12] = { "I", "bII", "II", "bIII", "III", "IV", "#IV", "V", "bVI", "VI", "bVII", "VII" };
        const int offset = wrap12 (chord.root - key.tonic);
        if (diatonic != nullptr) *diatonic = false;
        if (function != nullptr)
        {
            const std::string id = type.id;
            *function = (offset == 7 || offset == 11 || id == "7" || id == "dim7") ? Function::dominant
                      : (offset == 0 || offset == 3 || offset == 4 || offset == 9) ? Function::tonic
                                                                                    : Function::subdominant;
        }
        return romanWithQuality (chromatic[offset], type);
    }

    std::vector<ProgressionChord> progressionFromStyle (int style, int tonic, bool sevenths)
    {
        std::vector<ProgressionChord> out;
        if (style < 0 || style >= static_cast<int> (progressionStyles().size()))
            return out;
        const auto& s = progressionStyles()[static_cast<size_t> (style)];
        const Key key { wrap12 (tonic), s.minor };
        for (const auto& step : s.steps)
        {
            std::string id = step.type;
            if (sevenths)
            {
                if (id == "maj") id = step.offset == 7 ? "7" : (s.minor && (step.offset == 8 || step.offset == 3 || step.offset == 10)) ? (step.offset == 10 ? "7" : "maj7") : "maj7";
                else if (id == "m") id = "m7";
                else if (id == "dim") id = "m7b5";
            }
            ProgressionChord pc;
            pc.chord = { wrap12 (tonic + step.offset), chordTypeIndex (id), -1 };
            pc.bars = std::max (1, step.bars);
            pc.roman = romanFor (pc.chord, key, &pc.diatonic, &pc.function);
            out.push_back (pc);
        }
        return out;
    }

    std::vector<ProgressionChord> generateProgression (const Key& key, int length, bool sevenths, std::uint32_t seed)
    {
        length = std::clamp (length, 2, 32);
        // Pesos de paso de un grado a otro (armonía funcional)
        static const std::map<int, std::vector<std::pair<int, int>>> moves = {
            { 0, { { 1, 2 }, { 2, 1 }, { 3, 3 }, { 4, 3 }, { 5, 3 } } },
            { 1, { { 4, 5 }, { 6, 1 }, { 3, 1 } } },
            { 2, { { 5, 3 }, { 3, 2 } } },
            { 3, { { 4, 3 }, { 0, 2 }, { 1, 1 }, { 5, 1 } } },
            { 4, { { 0, 4 }, { 5, 2 } } },
            { 5, { { 1, 2 }, { 3, 3 }, { 4, 1 }, { 2, 1 } } },
            { 6, { { 0, 3 }, { 2, 1 } } },
        };
        const auto natural = diatonicChords (key, false);
        const auto harmonic = diatonicChords (key, true);
        auto chordFor = [&] (int degree)
        {
            // En menor: V de la armónica (dominante de verdad) y VII natural (subtónica)
            const auto& d = (key.minor && degree == 4) ? harmonic[4] : natural[static_cast<size_t> (degree)];
            ProgressionChord pc;
            pc.chord = sevenths ? d.seventh : d.triad;
            pc.roman = sevenths ? d.romanSeventh : d.roman;
            pc.function = d.function;
            pc.diatonic = true;
            return pc;
        };

        std::mt19937 rng (seed);
        std::vector<int> degrees { 0 };
        for (int i = 1; i < length; ++i)
        {
            const int from = degrees.back();
            auto options = moves.at (from);
            if (key.minor)            // el ii° en menor suena raro de más: menos peso
                for (auto& o : options)
                    if (o.first == 1)
                        o.second = std::max (1, o.second / 2);
            // El penúltimo tiene que poder ir a un acorde que prepare la vuelta (si no, se repetiría)
            auto canPrepare = [&] (int degree)
            {
                for (const auto& m : moves.at (degree))
                    if (m.first == 4 || m.first == 3 || m.first == 6)
                        return true;
                return false;
            };
            if (i == length - 2)
            {
                std::vector<std::pair<int, int>> ok;
                for (const auto& o : options)
                    if (canPrepare (o.first))
                        ok.push_back (o);
                if (! ok.empty())
                    options = ok;
            }
            if (i == length - 1)
            {
                // El último prepara la vuelta a la tónica: dominante o subdominante
                std::vector<std::pair<int, int>> last;
                for (const auto& o : options)
                    if (o.first == 4 || o.first == 3 || o.first == 6)
                        last.push_back (o);
                options = last.empty() ? std::vector<std::pair<int, int>> { { 4, 1 } } : last;
            }
            int total = 0;
            for (const auto& o : options)
                total += o.second;
            std::uniform_int_distribution<int> dist (1, total);
            int pick = dist (rng);
            int chosen = options.front().first;
            for (const auto& o : options)
            {
                pick -= o.second;
                if (pick <= 0)
                {
                    chosen = o.first;
                    break;
                }
            }
            degrees.push_back (chosen);
        }
        std::vector<ProgressionChord> out;
        for (int d : degrees)
            out.push_back (chordFor (d));
        return out;
    }

    studio::MidiSequence progressionSequence (const std::vector<ProgressionChord>& chords, double bpm, int beatsPerBar,
                                              Pattern pattern, bool withBass)
    {
        studio::MidiSequence seq;
        bpm = std::clamp (std::isfinite (bpm) ? bpm : 100.0, 20.0, 400.0);
        beatsPerBar = std::clamp (beatsPerBar, 1, 16);
        const double beat = 60.0 / bpm;
        double t = 0.0;
        for (const auto& pc : chords)
        {
            const double length = beat * beatsPerBar * std::max (1, pc.bars);
            auto voicing = pianoVoicing (pc.chord, 60, false);
            // El acorde sin el bajo de la inversión (el bajo va aparte)
            if (pc.chord.bass >= 0 && voicing.size() > 1 && wrap12 (voicing.front()) == wrap12 (pc.chord.bass) && voicing.front() < 60 - 6)
                voicing.erase (voicing.begin());
            const int bassPc = pc.chord.bass >= 0 ? pc.chord.bass : pc.chord.root;
            const int bassNote = 36 + wrap12 (bassPc - 0);       // Do2..Si2
            switch (pattern)
            {
                case Pattern::block:
                    for (int n : voicing)
                        seq.notes.push_back ({ t, length - 0.03, n, 78 });
                    if (withBass)
                        seq.notes.push_back ({ t, length - 0.03, bassNote, 90 });
                    break;
                case Pattern::pulse:
                    for (double b = 0.0; b < length - 1.0e-6; b += beat)
                    {
                        const bool strong = std::fmod (b / beat, static_cast<double> (beatsPerBar)) < 1.0e-6;
                        for (int n : voicing)
                            seq.notes.push_back ({ t + b, beat * 0.85, n, strong ? 88 : 70 });
                        if (withBass && (strong || beatsPerBar % 2 == 0))
                            if (std::fmod (b / beat, 2.0) < 1.0e-6)
                                seq.notes.push_back ({ t + b, beat * 1.8, bassNote, 92 });
                    }
                    break;
                case Pattern::arpeggio:
                {
                    std::vector<int> up = voicing;
                    up.push_back (voicing.front() + 12);
                    const double step = beat / 2.0;
                    int k = 0;
                    for (double b = 0.0; b < length - 1.0e-6; b += step, ++k)
                        seq.notes.push_back ({ t + b, step * 0.95, up[static_cast<size_t> (k) % up.size()], k % 4 == 0 ? 86 : 70 });
                    if (withBass)
                        seq.notes.push_back ({ t, length - 0.03, bassNote, 88 });
                    break;
                }
            }
            t += length;
        }
        seq.length = t;
        seq.normalise();
        return seq;
    }

    score::Score progressionScore (const std::vector<ProgressionChord>& chords, double bpm, int beatsPerBar, const Key& key,
                                   NoteNaming naming, const std::string& title)
    {
        constexpr int ppq = 480;
        beatsPerBar = std::clamp (beatsPerBar, 1, 16);
        score::MidiImport m;
        m.ppq = ppq;
        m.title = title;
        m.tempos.push_back ({ 0, std::clamp (std::isfinite (bpm) ? bpm : 100.0, 20.0, 400.0) });
        m.timeSigs.push_back ({ 0, beatsPerBar, 4 });
        m.keySigs.push_back ({ 0, key.fifths() });
        score::MidiImport::TrackNotes piano, bass;
        piano.name = "Piano";
        bass.name = amt::i18n::tr (std::string ("Bajo"));
        bass.channel = 1;
        bass.program = 33;
        int tick = 0;
        std::vector<std::pair<int, std::string>> symbols;     // (compás, cifrado)
        int bar = 0;
        for (const auto& pc : chords)
        {
            const int length = ppq * beatsPerBar * std::max (1, pc.bars);
            auto voicing = pianoVoicing (pc.chord, 60, false);
            for (int n : voicing)
                piano.notes.push_back ({ tick, length, n, 80 });
            const int bassPc = pc.chord.bass >= 0 ? pc.chord.bass : pc.chord.root;
            bass.notes.push_back ({ tick, length, 36 + wrap12 (bassPc), 90 });
            symbols.push_back ({ bar, chordName (pc.chord, naming, key.usesFlats()) });
            tick += length;
            bar += std::max (1, pc.bars);
        }
        m.tracks.push_back (piano);
        m.tracks.push_back (bass);
        auto score = score::scoreFromMidi (m);
        score.title = title;
        // Al montarla puede quedar un compás vacío al final: fuera
        if (score.numMeasures() > bar && bar > 0)
            score::deleteMeasures (score, bar, score.numMeasures() - bar);
        for (const auto& [measure, text] : symbols)
            score::setChordSymbol (score, 0, measure, 0, text);
        return score;
    }

    // =====================================================================================
    std::vector<int> standardGuitar()
    {
        return { 40, 45, 50, 55, 59, 64 };
    }

    std::vector<GuitarVoicing> guitarVoicings (const Chord& chord, const std::vector<int>& tuning, int maxFret, int maxResults)
    {
        std::vector<GuitarVoicing> out;
        const int strings = static_cast<int> (tuning.size());
        if (strings < 3 || strings > 12 || chord.type < 0 || chord.type >= static_cast<int> (chordTypes().size()))
            return out;
        maxFret = std::clamp (maxFret, 4, 24);
        const auto& type = chordTypes()[static_cast<size_t> (chord.type)];
        std::set<int> allowed;
        for (int i : type.intervals)
            allowed.insert (wrap12 (chord.root + i));
        const int bassPc = chord.bass >= 0 ? wrap12 (chord.bass) : wrap12 (chord.root);
        allowed.insert (bassPc);
        const int fifthPc = wrap12 (chord.root + 7);
        const bool canOmitFifth = type.intervals.size() >= 4 && std::find (type.intervals.begin(), type.intervals.end(), 7) != type.intervals.end();
        std::set<int> required;
        for (int i : type.intervals)
            required.insert (wrap12 (chord.root + i));
        required.insert (bassPc);
        const bool ascending = std::is_sorted (tuning.begin(), tuning.end());
        // Con 4 cuerdas o menos (ukelele, bajo) suenan todas
        const int minSounding = strings <= 4 ? strings : std::min (strings, std::max (3, static_cast<int> (required.size())));

        std::set<std::vector<int>> seen;
        std::vector<int> frets (static_cast<size_t> (strings), -1);

        auto evaluate = [&]
        {
            // Mudas: seguidas por el lado grave; como mucho la más aguda también
            int firstSounding = -1, lastSounding = -1, sounding = 0;
            for (int s = 0; s < strings; ++s)
                if (frets[static_cast<size_t> (s)] >= 0)
                {
                    if (firstSounding < 0) firstSounding = s;
                    lastSounding = s;
                    ++sounding;
                }
            if (sounding < minSounding)
                return;
            if (lastSounding - firstSounding + 1 != sounding)
                return;                                   // muda en medio
            if (lastSounding < strings - 2)
                return;                                   // más de una muda arriba
            const int trebleMutes = strings - 1 - lastSounding;
            const int bassMutes = firstSounding;

            // Notas que suenan
            std::set<int> pcs;
            int lowestPitch = 1000, lowestPc = -1;
            for (int s = 0; s < strings; ++s)
            {
                const int f = frets[static_cast<size_t> (s)];
                if (f < 0) continue;
                const int pitch = tuning[static_cast<size_t> (s)] + f;
                pcs.insert (wrap12 (pitch));
                if (pitch < lowestPitch)
                {
                    lowestPitch = pitch;
                    lowestPc = wrap12 (pitch);
                }
            }
            bool omitsFifth = false;
            for (int r : required)
                if (pcs.count (r) == 0)
                {
                    if (canOmitFifth && r == fifthPc && r != bassPc)
                        omitsFifth = true;
                    else
                        return;
                }
            if (ascending && lowestPc != bassPc)
                return;

            // Dedos: cejilla en el traste más bajo si pisa al menos dos cuerdas y nada más grave entre ellas
            int fm = 100, fM = 0, opens = 0;
            std::vector<int> fretted;
            for (int s = 0; s < strings; ++s)
            {
                const int f = frets[static_cast<size_t> (s)];
                if (f == 0) ++opens;
                if (f > 0)
                {
                    fm = std::min (fm, f);
                    fM = std::max (fM, f);
                    fretted.push_back (s);
                }
            }
            if (fretted.empty())
                fm = 0;
            int barreFrom = -1, barreTo = -1;
            if (! fretted.empty())
            {
                for (int s : fretted)
                    if (frets[static_cast<size_t> (s)] == fm)
                    {
                        if (barreFrom < 0) barreFrom = s;
                        barreTo = s;
                    }
                bool valid = barreTo > barreFrom;
                for (int s = barreFrom; valid && s <= barreTo; ++s)
                    if (frets[static_cast<size_t> (s)] < fm)
                        valid = false;                    // al aire o muda bajo la cejilla
                int atMin = 0;
                for (int s : fretted)
                    if (frets[static_cast<size_t> (s)] == fm)
                        ++atMin;
                if (! valid || atMin < 2)
                    barreFrom = barreTo = -1;
                // La cejilla llega a la cuerda más aguda que suena (como se toca de verdad)
                if (barreFrom >= 0)
                    barreTo = lastSounding;
                for (int s = barreFrom; barreFrom >= 0 && s <= barreTo; ++s)
                    if (frets[static_cast<size_t> (s)] < fm)
                        barreFrom = barreTo = -1;
            }
            int fingers = 0;
            if (barreFrom >= 0)
            {
                fingers = 1;
                for (int s : fretted)
                    if (frets[static_cast<size_t> (s)] > fm)
                        ++fingers;
            }
            else
            {
                fingers = static_cast<int> (fretted.size());
            }
            if (fingers > 4 || fM - fm > 3)
                return;
            if (seen.count (frets) > 0)
                return;
            seen.insert (frets);

            GuitarVoicing v;
            v.frets = frets;
            v.lowestFret = fm;
            v.omitsFifth = omitsFifth;
            if (barreFrom >= 0)
            {
                v.barreFret = fm;
                v.barreFrom = barreFrom;
                v.barreTo = barreTo;
            }
            // Dedos: la cejilla con el índice; el resto por traste y cuerda
            v.fingers.assign (static_cast<size_t> (strings), 0);
            std::vector<std::pair<int, int>> order;
            for (int s : fretted)
            {
                if (barreFrom >= 0 && frets[static_cast<size_t> (s)] == fm)
                    v.fingers[static_cast<size_t> (s)] = 1;
                else
                    order.push_back ({ frets[static_cast<size_t> (s)], s });
            }
            std::sort (order.begin(), order.end());
            // El índice va al traste más bajo (o a la cejilla); el resto según la distancia, sin repetir dedo
            int next = barreFrom >= 0 ? 2 : 1;
            for (const auto& [f, s] : order)
            {
                const int finger = std::min (4, std::max (next, 1 + (f - fm)));
                v.fingers[static_cast<size_t> (s)] = finger;
                next = finger + 1;
            }
            // Cuerdas al aire entre notas pisadas lejos de la cejuela: posibles pero raras
            int innerOpens = 0;
            if (fM >= 4)
                for (int s = firstSounding + 1; s < lastSounding; ++s)
                    if (frets[static_cast<size_t> (s)] == 0)
                        ++innerOpens;
            const double position = fm;
            v.cost = position * 1.0 + (fM - fm) * 0.5 + fingers * 0.6 + bassMutes * 1.2 + trebleMutes * 2.0
                     - opens * 0.3 + (omitsFifth ? 1.0 : 0.0) + (barreFrom >= 0 ? 0.8 : 0.0)
                     + (opens > 0 && fm > 5 ? 1.5 : 0.0) + innerOpens * 2.5;
            out.push_back (std::move (v));
        };

        // Recorrido por ventanas de 4 trastes (más las cuerdas al aire)
        for (int base = 1; base + 3 <= maxFret + 3 && base <= maxFret; ++base)
        {
            std::vector<std::vector<int>> options (static_cast<size_t> (strings));
            for (int s = 0; s < strings; ++s)
            {
                auto& o = options[static_cast<size_t> (s)];
                o.push_back (-1);
                if (allowed.count (wrap12 (tuning[static_cast<size_t> (s)])) > 0)
                    o.push_back (0);
                for (int f = base; f <= std::min (maxFret, base + 3); ++f)
                    if (allowed.count (wrap12 (tuning[static_cast<size_t> (s)] + f)) > 0)
                        o.push_back (f);
            }
            std::function<void (int)> walk = [&] (int s)
            {
                if (s == strings)
                {
                    evaluate();
                    return;
                }
                for (int f : options[static_cast<size_t> (s)])
                {
                    frets[static_cast<size_t> (s)] = f;
                    walk (s + 1);
                }
                frets[static_cast<size_t> (s)] = -1;
            };
            walk (0);
        }
        std::stable_sort (out.begin(), out.end(), [] (const GuitarVoicing& a, const GuitarVoicing& b) { return a.cost < b.cost; });
        if (static_cast<int> (out.size()) > maxResults)
            out.resize (static_cast<size_t> (std::max (0, maxResults)));
        return out;
    }
}
