#include "TestFramework.h"
#include "theory/MusicTheory.h"

#include <set>

using namespace amt::theory;

namespace
{
    Chord chord (int root, const char* type, int bass = -1) { return { root, chordTypeIndex (type), bass }; }

    std::string shape (const GuitarVoicing& v)
    {
        std::string s;
        for (int f : v.frets)
            s += f < 0 ? std::string ("x") : std::to_string (f);
        return s;
    }

    std::string joined (const std::vector<std::string>& v)
    {
        std::string s;
        for (const auto& x : v)
            s += (s.empty() ? "" : " ") + x;
        return s;
    }
}

TEST_CASE ("Teoría: nombres, grafía y armaduras")
{
    CHECK (chordName (chord (9, "m7"), NoteNaming::English, false) == "Am7");
    CHECK (chordName (chord (0, "maj", 4), NoteNaming::Solfege, false) == "Do/Mi");
    CHECK (chordName (chord (10, "maj7"), NoteNaming::English, true) == "Bbmaj7");
    // Fa# mayor lleva Mi#, no Fa; Solb mayor lleva Dob
    CHECK (joined (scaleNoteNames (6, scaleTypeIndex ("major"), NoteNaming::English, false)) == "F# G# A# B C# D# E#");
    CHECK (joined (scaleNoteNames (6, scaleTypeIndex ("major"), NoteNaming::Solfege, true)) == "Solb Lab Sib Dob Reb Mib Fa");
    CHECK (joined (scaleNoteNames (9, scaleTypeIndex ("harmonicMinor"), NoteNaming::English, false)) == "A B C D E F G#");
    CHECK (joined (scaleDegreeLabels (scaleTypeIndex ("dorian"))) == "1 2 b3 4 5 6 b7");
    CHECK (joined (scaleDegreeLabels (scaleTypeIndex ("blues"))) == "1 b3 4 b5 5 b7");
    CHECK (joined (chordNoteNames (chord (6, "maj"), NoteNaming::English, false)) == "F# A# C#");
    CHECK (joined (chordNoteNames (chord (0, "dim7"), NoteNaming::English, false)) == "C Eb Gb Bbb");
    CHECK (joined (chordIntervalLabels (chord (0, "m7b5"))) == "1 b3 b5 b7");
    CHECK (joined (chordIntervalLabels (chord (0, "9"))) == "1 3 5 b7 9");
    CHECK (keySignatureText ({ 2, false }, NoteNaming::Solfege) == "2 sostenidos: Fa#, Do#");
    CHECK (keySignatureText ({ 2, true }, NoteNaming::English) == "1 bemol: Bb");
    CHECK (keySignatureText ({ 0, false }, NoteNaming::English) == "Sin alteraciones");
    CHECK (keyName ({ 3, false }, NoteNaming::Solfege) == "Mib mayor");
    const auto circle = circleOfFifths();
    CHECK (circle.size() == 12 && circle[1].tonic == 7 && circle[11].tonic == 5);
    CHECK (circle[3].relative().tonic == 6 && circle[3].relative().minor);     // La mayor - Fa# menor
}

TEST_CASE ("Teoría: acordes de la tonalidad y reconocer acordes")
{
    const auto c = diatonicChords ({ 0, false });
    CHECK (c.size() == 7);
    CHECK (c[0].roman == "I" && c[1].roman == "ii" && c[6].roman == "vii°");
    CHECK (c[0].romanSeventh == "Imaj7" && c[4].romanSeventh == "V7" && c[6].romanSeventh == "viiø7");
    CHECK (c[4].function == Function::dominant && c[3].function == Function::subdominant);
    const auto am = diatonicChords ({ 9, true });
    CHECK (am[4].triad == chord (4, "maj") && am[4].roman == "V");        // armónica: Mi mayor
    CHECK (am[6].seventh == chord (8, "dim7"));
    const auto amNatural = diatonicChords ({ 9, true }, false);
    CHECK (amNatural[4].triad == chord (4, "m") && amNatural[6].roman == "VII");

    auto id = identifyChords ({ 0, 4, 7, 10 }, 0);
    CHECK (! id.empty() && id[0] == chord (0, "7"));
    id = identifyChords ({ 9, 0, 4 }, 4);
    CHECK (! id.empty() && id[0] == chord (9, "m", 4));              // Am/E
    id = identifyChords ({ 0, 4, 10 }, 0);                           // C7 sin quinta
    CHECK (! id.empty() && id[0] == chord (0, "7"));
    id = identifyChords ({ 0, 3, 6, 9 }, 0);                         // simétrico: Cdim7 primero
    CHECK (id.size() >= 4 && id[0] == chord (0, "dim7"));
    CHECK (identifyChords ({ 0 }, -1).empty());

    const auto v = pianoVoicing (chord (7, "7", 11), 60, false);      // G7/B
    CHECK (v.front() % 12 == 11 && v.size() == 5);

    bool diatonic = true;
    Function f = Function::tonic;
    CHECK (romanFor (chord (10, "maj"), { 0, false }, &diatonic, &f) == "bVII" && ! diatonic && f == Function::subdominant);
    CHECK (romanFor (chord (4, "maj"), { 9, true }, &diatonic) == "V" && diatonic);
    CHECK (romanFor (chord (0, "sus4"), { 0, false }) == "Isus4");
}

TEST_CASE ("Teoría: progresiones")
{
    const auto pop = progressionFromStyle (0, 7, false);    // Pop en Sol
    CHECK (pop.size() == 4 && pop[0].chord == chord (7, "maj") && pop[2].chord == chord (4, "m") && pop[2].roman == "vi");
    const auto blues = progressionFromStyle (8, 9, false);  // Blues en La
    int bars = 0;
    for (const auto& p : blues) bars += p.bars;
    CHECK (bars == 12 && blues[0].chord == chord (9, "7"));
    const auto andaluza = progressionFromStyle (9, 4, false);   // en Mi menor
    CHECK (andaluza[1].chord == chord (2, "maj") && andaluza[3].chord == chord (11, "maj") && andaluza[3].roman == "V");
    const auto jazz7 = progressionFromStyle (0, 0, true);
    CHECK (jazz7[0].chord == chord (0, "maj7") && jazz7[1].chord == chord (7, "7") && jazz7[2].chord == chord (9, "m7"));

    // Generada: misma semilla, mismo resultado; empieza en la tónica y termina preparando la vuelta
    const auto a = generateProgression ({ 2, false }, 8, false, 1234);
    const auto b = generateProgression ({ 2, false }, 8, false, 1234);
    CHECK (a.size() == 8);
    bool same = a.size() == b.size();
    for (size_t i = 0; same && i < a.size(); ++i)
        same = a[i].chord == b[i].chord;
    CHECK (same);
    std::set<std::string> endings;
    for (std::uint32_t seed = 0; seed < 200; ++seed)
    {
        const auto p = generateProgression ({ 9, true }, 6, true, seed);
        CHECK (p.front().chord == chord (9, "m7"));
        endings.insert (p.back().roman);
        for (size_t i = 1; i < p.size(); ++i)
            CHECK (! (p[i].chord == p[i - 1].chord));          // no repite el mismo acorde seguido
    }
    for (const auto& e : endings)
        CHECK (e == "V7" || e == "iv7" || e == "VII7");
    CHECK (endings.count ("V7") == 1);

    // A notas: cuatro acordes en bloque con bajo, a 120, 4/4 = 8 s
    const auto seq = progressionSequence (pop, 120.0, 4, Pattern::block, true);
    CHECK (std::abs (seq.length - 8.0) < 1e-9);
    CHECK (seq.notes.size() == 16);
    const auto arp = progressionSequence (pop, 120.0, 4, Pattern::arpeggio, false);
    CHECK (arp.notes.size() == 4 * 8);

    // Partitura: 12 compases de blues con el cifrado
    const auto sc = progressionScore (blues, 100.0, 4, { 9, false }, NoteNaming::English, "Blues");
    std::cout << "    compases " << sc.numMeasures() << ", partes " << sc.parts.size() << "\n";
    CHECK (sc.numMeasures() == 12 && sc.parts.size() == 2);
    CHECK (! sc.parts[0].measures.empty() && ! sc.parts[0].measures[0].chords.empty() && sc.parts[0].measures[0].chords[0].text == "A7");
    CHECK (sc.parts[0].measures[4].chords.size() == 1 && sc.parts[0].measures[4].chords[0].text == "D7");
    CHECK (sc.parts[0].measures[1].chords.empty());
}

TEST_CASE ("Teoría: digitaciones de guitarra")
{
    const auto g = standardGuitar();
    auto first = [&] (Chord c) { auto v = guitarVoicings (c, g); return v.empty() ? std::string ("-") : shape (v[0]); };
    CHECK (first (chord (0, "maj")) == "x32010");
    CHECK (first (chord (7, "maj")) == "320003");
    CHECK (first (chord (4, "maj")) == "022100");
    CHECK (first (chord (9, "m")) == "x02210");
    CHECK (first (chord (4, "m")) == "022000");
    CHECK (first (chord (2, "maj")) == "xx0232");
    CHECK (first (chord (2, "m")) == "xx0231");
    CHECK (first (chord (5, "maj")) == "133211");
    CHECK (first (chord (11, "m")) == "x24432");
    CHECK (first (chord (9, "7")) == "x02020");
    const auto f = guitarVoicings (chord (5, "maj"), g);
    CHECK (! f.empty() && f[0].barreFret == 1 && f[0].barreFrom == 0 && f[0].barreTo == 5);
    CHECK (! f.empty() && f[0].fingers == std::vector<int> ({ 1, 3, 4, 2, 1, 1 }));
    const auto c = guitarVoicings (chord (0, "maj"), g);
    CHECK (! c.empty() && c[0].fingers == std::vector<int> ({ 0, 3, 2, 0, 1, 0 }));
    // Todas las propuestas cumplen las reglas: notas del acorde, bajo, 4 dedos como mucho
    for (const auto& ch : { chord (1, "m7b5"), chord (8, "9"), chord (10, "maj7", 2), chord (3, "sus2") })
    {
        const auto all = guitarVoicings (ch, g, 15, 20);
        CHECK (! all.empty());
        const auto pcs = chordPitchClasses (ch);
        for (const auto& v : all)
        {
            std::set<int> sounding;
            int lowest = 1000, fingers = 0, maxFinger = 0;
            for (size_t s = 0; s < v.frets.size(); ++s)
                if (v.frets[s] >= 0)
                {
                    sounding.insert ((g[s] + v.frets[s]) % 12);
                    lowest = std::min (lowest, g[s] + v.frets[s]);
                    maxFinger = std::max (maxFinger, v.fingers[s]);
                    if (v.frets[s] > 0) ++fingers;
                }
            for (int p : sounding)
                CHECK ((std::find (pcs.begin(), pcs.end(), p) != pcs.end() || p == wrap12 (ch.bass)));
            CHECK (lowest % 12 == (ch.bass >= 0 ? ch.bass : ch.root));
            CHECK (maxFinger <= 4);
        }
    }
    // Ukelele (reentrante): Do = 0003
    const std::vector<int> uke { 67, 60, 64, 69 };
    const auto u = guitarVoicings (chord (0, "maj"), uke);
    CHECK (! u.empty() && shape (u[0]) == "0003");
    // Drop D: Re = 000232
    const auto dropD = guitarVoicings (chord (2, "maj"), { 38, 45, 50, 55, 59, 64 });
    CHECK (! dropD.empty() && shape (dropD[0]) == "000232");
}
