// Letra para la voz cantada: sílabas, fonemas, reparto en notas y tiempos.
#include "TestFramework.h"
#include "singing/Lyrics.h"
#include "singing/VocalLine.h"

#include <cmath>
#include <numeric>

using namespace amt::singing;

namespace
{
    std::string pronounce (const std::string& w)
    {
        static const EnglishDictionary dictionary ("beautiful b y uw t ah f ah l\ndon't d ow n t\nheart hh aa r t\nknown n ow n\n"
                                                   "singing s ih ng ih ng\nwell w eh l\n");
        return dictionary.find (w);
    }

    Lyrics parse (const char* text, Language language = Language::spanish)
    {
        return parseLyrics (text, language, builtinPhonemes(), pronounce);
    }

    std::string syllables (const Lyrics& l)
    {
        std::string out;
        for (const auto& s : l.syllables)
        {
            out += (out.empty() ? "" : s.startsWord ? " " : "·") + s.text;
            out += std::string (static_cast<std::size_t> (s.holds), '_');
        }
        return out;
    }

    std::string sounds (const Lyrics& l)
    {
        std::string out;
        for (const auto& s : l.syllables)
            for (const auto& p : s.phonemes)
                out += (out.empty() ? "" : " ") + (p.find ('/') != std::string::npos ? p.substr (p.find ('/') + 1) : p);
        return out;
    }

    void same (const std::string& a, const std::string& b, int line)
    {
        if (a != b)
            amt::test::reportFailure (__FILE__, line, "«" + a + "», esperado «" + b + "»");
    }
}

#define SAME(a, b) same (a, b, __LINE__)

TEST_CASE ("Voz: sílabas en español")
{
    SAME (syllables (parse ("Luna, que se queda sola")), "Lu·na que se que·da so·la");
    SAME (syllables (parse ("transporte construir alrededor")), "trans·por·te cons·truir al·re·de·dor");
    SAME (syllables (parse ("ahora prohibir búho zanahoria")), "a·ho·ra pro·hi·bir bú·ho za·na·ho·ria");
    SAME (syllables (parse ("país día oír reina ciudad viuda")), "pa·ís dí·a o·ír rei·na ciu·dad viu·da");
    SAME (syllables (parse ("guerra pingüino agua muy rey ayer")), "gue·rra pin·güi·no a·gua muy rey a·yer");
    SAME (syllables (parse ("calle muchacha perro examen atleta")), "ca·lle mu·cha·cha pe·rro e·xa·men at·le·ta");
    SAME (syllables (parse ("¿Quién? ¡Tú!… «y» yo")), "Quién Tú y yo");
}

TEST_CASE ("Voz: fonemas en español")
{
    SAME (sounds (parse ("luna que se baña")), "l u n a k e s e b a nJ a");
    SAME (sounds (parse ("alba envidia sabe un vaso")), "a l B a e m b i D y a s a B e u n b a s o");
    SAME (sounds (parse ("cielo zapato")), "T y e l o T a p a t o");
    SAME (sounds (parse ("cielo zapato", Language::spanishAmerican)), "s y e l o s a p a t o");
    SAME (sounds (parse ("vergüenza guitarra fuego gente")), "b e r G w e n T a g i t a rr a f w e G o x e n t e");
    SAME (sounds (parse ("enredo israel rey hueso méxico")), "e n rr e D o i s rr a e l rr e I w e s o m e x i k o");
    SAME (sounds (parse ("causa baile cuidado muy")), "k a U s a b a I l e k w i D a D o m u I");
    // Mayúsculas con tilde y tilde suelta (como escribe macOS)
    SAME (sounds (parse ("ÁRBOL")), "a r B o l");
    SAME (sounds (parse ("cancio\xcc\x81n")), "k a n T y o n");
}

TEST_CASE ("Voz: cada sílaba tiene un solo núcleo y no se pierde ningún fonema")
{
    const auto info = builtinPhonemes();
    const auto l = parse ("Cuando la lluvia construye un murciélago ahumado, huyó aquel extraño güisqui de Uruguay");
    CHECK (l.ok());
    for (const auto& s : l.syllables)
    {
        int nuclei = 0;
        for (const auto& p : s.phonemes)
        {
            CHECK (info.isKnown (p));
            nuclei += info.isVowel (p) ? 1 : 0;
        }
        CHECK (nuclei == 1);
    }
}

TEST_CASE ("Voz: guiones, ligaduras y sinalefas")
{
    SAME (syllables (parse ("su-a-ve suave")), "su·a·ve sua·ve");
    SAME (syllables (parse ("luna_ sola _ _ mar")), "lu·na_ so·la__ mar");
    CHECK (parse ("luna_ sola _ _ mar").notesNeeded() == 8);
    SAME (syllables (parse ("te~amo mi ~ amor")), "te~a·mo mi~a·mor");
    SAME (sounds (parse ("la~alma mi~amor la~ilusión")), "l a l m a m y a m o r l a I l u s y o n");
    const auto l = parse ("te amo mucho");
    REQUIRE (l.possibleJoins.size() == 1);
    SAME (l.possibleJoins[0], "te~a");
    CHECK (parse ("te~amo").possibleJoins.empty());
}

TEST_CASE ("Voz: fonemas a mano y lo que no se entiende")
{
    const auto l = parse ("[l u] [es/n es/a] [ja/k ja/a] [l] 25 luna");
    CHECK (l.syllables.size() == 4);
    CHECK (l.badPhonemes.size() == 2);      // ja/ no es de los incluidos y [l] no tiene vocal
    CHECK (l.unknownWords.size() == 1);
    CHECK (! l.ok());
    CHECK (parse ("[l u").badPhonemes.size() == 1);
    CHECK (parse ("").syllables.empty());
    CHECK (parse ("_ ~ - ,").syllables.empty());
    CHECK (! parse ("\xff\xfe").ok());
}

TEST_CASE ("Voz: inglés con diccionario")
{
    const auto l = parse ("Beautiful heart, don’t singin' well-known", Language::english);
    CHECK (l.ok());
    SAME (syllables (l), "Beau·ti·ful heart don’t sin·gin' well known");
    CHECK (l.syllables.size() == 9);
    SAME (l.syllables[3].phonemes[0], "hh");
    SAME (l.syllables[0].phonemes[2], "en/uw");
    CHECK (parse ("zzyzx", Language::english).unknownWords.size() == 1);
    CHECK (parse ("'heart'", Language::english).ok());
}

TEST_CASE ("Voz: códigos de idioma")
{
    Language l {};
    for (const auto x : { Language::spanish, Language::spanishAmerican, Language::english })
        CHECK (languageFromCode (languageCode (x), l) && l == x);
    CHECK (! languageFromCode ("xx", l));
}

TEST_CASE ("Voz: una nota cada vez")
{
    const auto m = singleVoice ({ { 1.0, 1.0, 64 }, { 0.0, 1.5, 60 }, { 0.01, 0.5, 67 }, { 2.0, 0.01, 70 }, { 3.0, 0.0, 70 } });
    REQUIRE (m.notes.size() == 2);
    CHECK (m.notes[0].pitch == 67);
    CHECK_NEAR (m.notes[0].length, 1.0, 1.0e-9);        // cortada en la siguiente
    CHECK (m.chordNotesDropped == 1);
    CHECK (m.tooShortDropped == 1);
}

TEST_CASE ("Voz: reparto de sílabas y notas")
{
    const auto l = parse ("lu_na mar");
    const std::vector<MelodyNote> notes { { 0.0, 0.5, 60 }, { 0.5, 0.5, 62 }, { 1.0, 0.5, 64 }, { 1.5, 0.5, 65 }, { 2.0, 0.5, 67 } };
    // «lu_na» son dos palabras: lu (dos notas) y na
    auto a = assignLyrics (l, notes);
    REQUIRE (a.notes.size() == 4);
    CHECK (a.notes[1].hold && a.notes[1].syllable == 0);
    CHECK (a.notes[3].syllable == 2);
    CHECK (a.notesWithoutLyrics == 1 && a.syllablesWithoutNote == 0);
    a = assignLyrics (l, { notes.begin(), notes.begin() + 2 });
    CHECK (a.syllablesWithoutNote == 2 && a.notesWithoutLyrics == 0);
}

TEST_CASE ("Voz: frases, pausas y consonantes antes del pulso")
{
    const auto l = parse ("sol mar flor pan");
    const auto info = builtinPhonemes();
    // Ligada (50 ms), pausa dentro de la frase (200 ms) y frase nueva (1 s)
    const std::vector<MelodyNote> notes { { 1.0, 0.45, 60 }, { 1.5, 0.5, 62 }, { 2.2, 0.5, 64 }, { 3.7, 0.5, 65 } };
    const auto phrases = buildPhrases (assignLyrics (l, notes).notes, l, info);
    REQUIRE (phrases.size() == 2);
    const auto& p = phrases[0];
    REQUIRE (p.groups.size() == 5);
    CHECK ((p.groups[0].phonemes == std::vector<std::string> { "SP", "es/s" }));
    CHECK ((p.groups[1].phonemes == std::vector<std::string> { "es/o", "es/l", "es/m" }));
    CHECK ((p.groups[2].phonemes == std::vector<std::string> { "es/a", "es/r" }));
    CHECK ((p.groups[3].phonemes == std::vector<std::string> { "SP", "es/f", "es/l" }));
    CHECK_NEAR (p.groups[3].startMs, 2000.0, 1.0e-6);
    double total = 0.0;
    for (const auto& n : p.notes)
        total += n.durationMs;
    CHECK_NEAR (total, p.endMs - p.startMs, 1.0e-6);
    CHECK_NEAR (phrases[1].startMs, 3700.0, 1.0e-6);
}

TEST_CASE ("Voz: una ligadura no vuelve a atacar, salvo tras una pausa")
{
    const auto l = parse ("sol__");
    const auto info = builtinPhonemes();
    const auto phrases = buildPhrases (assignLyrics (l, { { 0.0, 0.5, 60 }, { 0.5, 0.5, 62 }, { 1.2, 0.5, 64 } }).notes, l, info);
    REQUIRE (phrases.size() == 1);
    REQUIRE (phrases[0].groups.size() == 4);
    CHECK (phrases[0].notes.size() == 4);
    CHECK ((phrases[0].groups[3].phonemes == std::vector<std::string> { "es/o" }));
}

TEST_CASE ("Voz: los fonemas caen en su sitio sean cuales sean las duraciones del modelo")
{
    const auto l = parse ("canta sol");
    const auto info = builtinPhonemes();
    const auto phrases = buildPhrases (assignLyrics (l, { { 1.0, 0.5, 60 }, { 1.5, 0.5, 62 }, { 2.0, 1.0, 64 } }).notes, l, info);
    REQUIRE (phrases.size() == 1);
    const auto& p = phrases[0];
    const double frame = 512000.0 / 44100.0;
    for (const float value : { 5.0f, 0.0f, -3.0f, 400.0f, std::nanf ("") })
    {
        const auto placed = alignPhonemes (p, std::vector<float> (static_cast<std::size_t> (p.phonemeCount()), value), frame);
        REQUIRE (static_cast<int> (placed.size()) == p.phonemeCount() - 1);
        for (std::size_t i = 0; i < placed.size(); ++i)
        {
            CHECK (placed[i].endMs > placed[i].startMs);
            if (i > 0)
                CHECK_NEAR (placed[i].startMs, placed[i - 1].endMs, 1.0e-6);
        }
        CHECK (placed.front().startMs >= p.startMs - leadMs - 1.0e-6);
        CHECK_NEAR (placed.back().endMs, 3000.0, 1.0e-6);
        CHECK_NEAR (placed[1].startMs, 1000.0, 1.0e-6);     // la «a» de «can», en el pulso
    }
    CHECK (alignPhonemes (p, { 1.0f }, frame).empty());
}

TEST_CASE ("Voz: tramas con redondeo acumulado")
{
    const double frame = 512000.0 / 44100.0;
    const auto f = framesFor (std::vector<double> (100, 17.3), frame);
    const auto sum = std::accumulate (f.begin(), f.end(), std::int64_t { 0 });
    CHECK (std::abs (static_cast<double> (sum) - 1730.0 / frame) <= 1.0);
    std::vector<std::int64_t> g { 5, 3, 2 };
    fitFrames (g, 6);
    CHECK ((g == std::vector<std::int64_t> { 5, 1, 0 }));
    fitFrames (g, 9);
    CHECK ((g == std::vector<std::int64_t> { 5, 1, 3 }));
}

TEST_CASE ("Voz: una canción larga se parte en frases manejables")
{
    std::string text;
    std::vector<MelodyNote> notes;
    for (int i = 0; i < 300; ++i)
    {
        text += "la ";
        notes.push_back ({ i * 0.5, i % 8 == 7 ? 0.3 : 0.5, 60 + i % 5 });
    }
    const auto l = parse (text.c_str());
    const auto phrases = buildPhrases (assignLyrics (l, notes).notes, l, builtinPhonemes());
    CHECK (phrases.size() > 3);
    for (const auto& p : phrases)
        CHECK (p.endMs - p.startMs < longPhraseMs + 5000.0);

    // Toda ligada, sin una sola pausa: también se parte, sin perder notas
    for (auto& n : notes)
        n.length = 0.5;
    const auto tied = buildPhrases (assignLyrics (l, notes).notes, l, builtinPhonemes());
    CHECK (tied.size() >= 6);
    std::size_t sung = 0;
    for (const auto& p : tied)
    {
        CHECK (p.endMs - p.startMs <= longestPhraseMs + 1000.0);
        sung += p.notes.size();
    }
    CHECK (sung == notes.size());
}
