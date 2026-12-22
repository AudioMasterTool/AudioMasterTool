#include "singing/Lyrics.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace amt::singing
{
    namespace
    {
        // --- UTF-8 ---------------------------------------------------------------------------
        using Letters = std::u32string;

        Letters decode (std::string_view s)
        {
            Letters out;
            for (std::size_t i = 0; i < s.size();)
            {
                const auto b = static_cast<unsigned char> (s[i]);
                const std::size_t n = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : (b >> 3) == 30 ? 4 : 0;
                if (n == 0 || i + n > s.size())
                {
                    out.push_back (U'\uFFFD');
                    ++i;
                    continue;
                }
                char32_t c = n == 1 ? b : b & (0xffu >> (n + 1));
                bool good = true;
                for (std::size_t k = 1; k < n; ++k)
                {
                    const auto next = static_cast<unsigned char> (s[i + k]);
                    good = good && (next & 0xc0) == 0x80;
                    c = (c << 6) | (next & 0x3fu);
                }
                out.push_back (good ? c : U'\uFFFD');
                i += good ? n : 1;
            }
            return out;
        }

        std::string encode (std::u32string_view s)
        {
            std::string out;
            auto put = [&out] (std::uint32_t v) { out.push_back (static_cast<char> (static_cast<unsigned char> (v))); };
            for (const auto c : s)
            {
                const auto v = static_cast<std::uint32_t> (c);
                if (v < 0x80)
                    put (v);
                else if (v < 0x800)
                {
                    put (0xc0u | (v >> 6));
                    put (0x80u | (v & 0x3fu));
                }
                else if (v < 0x10000)
                {
                    put (0xe0u | (v >> 12));
                    put (0x80u | ((v >> 6) & 0x3fu));
                    put (0x80u | (v & 0x3fu));
                }
                else
                {
                    put (0xf0u | (v >> 18));
                    put (0x80u | ((v >> 12) & 0x3fu));
                    put (0x80u | ((v >> 6) & 0x3fu));
                    put (0x80u | (v & 0x3fu));
                }
            }
            return out;
        }

        char32_t lower (char32_t c) noexcept
        {
            if (c >= U'A' && c <= U'Z')
                return c + 32;
            if (c >= 0xc0 && c <= 0xde && c != 0xd7)
                return c + 32;
            return c;
        }

        /** Junta la tilde suelta (letra + acento combinado, como escribe macOS) con su letra. */
        Letters compose (const Letters& in)
        {
            Letters out;
            for (const auto c : in)
            {
                if (! out.empty() && (c == 0x301 || c == 0x303 || c == 0x308))
                {
                    static constexpr struct { char32_t base, mark, result; } table[] {
                        { U'a', 0x301, U'á' }, { U'e', 0x301, U'é' }, { U'i', 0x301, U'í' }, { U'o', 0x301, U'ó' }, { U'u', 0x301, U'ú' },
                        { U'A', 0x301, U'Á' }, { U'E', 0x301, U'É' }, { U'I', 0x301, U'Í' }, { U'O', 0x301, U'Ó' }, { U'U', 0x301, U'Ú' },
                        { U'n', 0x303, U'ñ' }, { U'N', 0x303, U'Ñ' }, { U'u', 0x308, U'ü' }, { U'U', 0x308, U'Ü' } };
                    const auto it = std::find_if (std::begin (table), std::end (table),
                                                  [&] (const auto& t) { return t.base == out.back() && t.mark == c; });
                    if (it != std::end (table))
                    {
                        out.back() = it->result;
                        continue;
                    }
                }
                out.push_back (c);
            }
            return out;
        }

        bool isApostrophe (char32_t c) noexcept { return c == U'\'' || c == 0x2019 || c == 0x2018; }

        bool isLetter (char32_t c) noexcept
        {
            c = lower (c);
            return (c >= U'a' && c <= U'z') || (c >= 0xdf && c <= 0xff && c != 0xf7);
        }

        bool isAnyOf (char32_t c, std::u32string_view set) noexcept { return set.find (c) != std::u32string_view::npos; }

        // --- Español -------------------------------------------------------------------------
        /** Un sonido y las letras de la palabra de las que sale. */
        struct Sound
        {
            std::string phoneme;
            std::size_t letter = 0;     // primera letra
            bool nucleus = false;
        };

        bool isVowelLetter (char32_t c) noexcept { return isAnyOf (c, U"aeiouáéíóúüàèìòù"); }
        char32_t plain (char32_t c) noexcept
        {
            switch (c)
            {
                case U'á': case U'à': case U'ä': case U'â': case U'ã': return U'a';
                case U'é': case U'è': case U'ë': case U'ê': return U'e';
                case U'í': case U'ì': case U'ï': case U'î': return U'i';
                case U'ó': case U'ò': case U'ö': case U'ô': case U'õ': return U'o';
                case U'ú': case U'ù': case U'û': return U'u';
                default: return c;
            }
        }

        /** Sonidos de una palabra española en minúsculas. 'breaks': posiciones donde se ha escrito un guion. */
        bool spanishSounds (const Letters& w, const std::vector<std::size_t>& breaks, bool seseo, std::vector<Sound>& out)
        {
            const auto n = w.size();
            const auto at = [&w, n] (std::size_t i) { return i < n ? w[i] : U'\0'; };
            const auto brokenAt = [&breaks] (std::size_t i) { return std::find (breaks.begin(), breaks.end(), i) != breaks.end(); };
            const auto add = [&out] (const char* p, std::size_t letter, bool nucleus = false)
            { out.push_back ({ std::string ("es/") + p, letter, nucleus }); };
            const auto afterNasal = [&out] { return ! out.empty() && (out.back().phoneme == "es/n" || out.back().phoneme == "es/m"); };
            const auto isFrontVowel = [] (char32_t c) { return isAnyOf (plain (c), U"ei"); };
            const char* const z = seseo ? "s" : "T";

            for (std::size_t i = 0; i < n;)
            {
                const auto c = w[i];
                const auto next = at (i + 1);
                const bool initial = i == 0;
                std::size_t used = 1;
                switch (c)
                {
                    case U'b': case U'v': add (initial || afterNasal() ? "b" : "B", i); break;
                    case U'c':
                        if (next == U'h')               { add ("ch", i); used = 2; }
                        else if (isFrontVowel (next))   add (z, i);
                        else                            add ("k", i);
                        break;
                    case U'ç': add ("s", i); break;
                    case U'd': add (initial || afterNasal() ? "d" : "D", i); break;
                    case U'f': add ("f", i); break;
                    case U'g':
                    {
                        const char* const soft = initial || afterNasal() ? "g" : "G";
                        if (isFrontVowel (next))                                    add ("x", i);
                        else if (next == U'u' && isFrontVowel (at (i + 2)))         { add (soft, i); used = 2; }
                        else                                                        add (soft, i);
                        break;
                    }
                    case U'h': break;
                    case U'j': add ("x", i); break;
                    case U'k': add ("k", i); break;
                    case U'l':
                        if (next == U'l')   { add ("jh", i); used = 2; }
                        else                add ("l", i);
                        break;
                    case U'm': add ("m", i); break;
                    case U'n': add (isAnyOf (next, U"bvpf") ? "m" : "n", i); break;
                    case U'ñ': add ("nJ", i); break;
                    case U'p':
                        if (next == U'h')   { add ("f", i); used = 2; }
                        else                add ("p", i);
                        break;
                    case U'q': add ("k", i); used = next == U'u' && isFrontVowel (at (i + 2)) ? 2 : 1; break;
                    case U'r':
                        if (next == U'r')                                                       { add ("rr", i); used = 2; }
                        else if (initial || isAnyOf (at (i - 1), U"nls"))                       add ("rr", i);
                        else                                                                    add ("r", i);
                        break;
                    case U's': add ("s", i); used = next == U's' ? 2 : 1; break;
                    case U't': add ("t", i); used = next == U't' ? 2 : 1; break;
                    case U'w': add ("w", i); break;
                    case U'x':
                        if (initial)                                                            add ("s", i);
                        else if (std::u32string_view (w).substr (0, 5) == U"méxic" || std::u32string_view (w).substr (0, 5) == U"mexic") add ("x", i);
                        else                                                                    { add ("k", i); add ("s", i); }
                        break;
                    case U'y':
                        if (isVowelLetter (next))                                               add ("y", i);
                        else if (! out.empty() && out.back().nucleus)                           add ("I", i);       // rey, hoy
                        else                                                                    add ("i", i, true); // y
                        break;
                    case U'z': add (z, i); used = next == U'z' ? 2 : 1; break;
                    default:
                    {
                        const auto v = plain (c);
                        if (v == U'a' || v == U'e' || v == U'o')
                        {
                            add (v == U'a' ? "a" : v == U'e' ? "e" : "o", i, true);
                            break;
                        }
                        if (v != U'i' && v != U'u' && c != U'ü')
                            return false;                           // cifras, símbolos y letras de otros idiomas
                        // La i y la u sin tilde se juntan con la vocal de al lado, salvo que haya un guion o una h entre las dos
                        const bool isI = v == U'i';
                        const bool stressed = c == U'í' || c == U'ú';
                        const bool vowelAfter = isVowelLetter (next) && ! brokenAt (i + 1);
                        const bool vowelBefore = i > 0 && isVowelLetter (at (i - 1)) && ! brokenAt (i) && ! out.empty() && out.back().nucleus;
                        const bool yAfter = next == U'y' && ! isVowelLetter (at (i + 2));        // muy
                        if (stressed)
                            add (isI ? "i" : "u", i, true);
                        else if (vowelBefore)
                            add (isI ? "I" : "U", i);
                        else if (vowelAfter && ! yAfter && plain (next) != v)
                            add (isI ? "y" : "w", i);
                        else
                            add (isI ? "i" : "u", i, true);
                        break;
                    }
                }
                i += used;
            }
            return true;
        }

        bool startsTogether (const std::string& a, const std::string& b)
        {
            static constexpr std::array<std::string_view, 9> stops { "es/p", "es/b", "es/B", "es/f", "es/k", "es/g", "es/G", "es/t", "es/d" };
            const bool stop = std::find (stops.begin(), stops.end(), a) != stops.end() || a == "es/D";
            if (b == "es/r")
                return stop;
            return b == "es/l" && stop && a != "es/t" && a != "es/d" && a != "es/D";
        }

        /** Primer sonido de cada sílaba (menos la primera): entre dos núcleos, la consonante se va con el segundo. */
        std::vector<std::size_t> spanishBoundaries (const std::vector<Sound>& s, const std::vector<std::size_t>& breaks)
        {
            std::vector<std::size_t> out;
            std::size_t last = s.size();
            for (std::size_t i = 0; i < s.size(); ++i)
            {
                if (! s[i].nucleus)
                    continue;
                if (last < s.size())
                {
                    std::size_t cut = i;
                    const auto isGlide = [&s] (std::size_t k) { return s[k].phoneme == "es/y" || s[k].phoneme == "es/w"; };
                    const auto isOffglide = [&s] (std::size_t k) { return s[k].phoneme == "es/I" || s[k].phoneme == "es/U"; };
                    if (cut > last + 1 && isGlide (cut - 1))
                        --cut;
                    if (cut > last + 1 && ! isOffglide (cut - 1))
                    {
                        --cut;
                        // «ks» de una x: la s se queda con la vocal siguiente
                        if (cut > last + 1 && startsTogether (s[cut - 1].phoneme, s[cut].phoneme))
                            --cut;
                    }
                    for (const auto b : breaks)      // un guion escrito manda
                        for (std::size_t k = last + 1; k <= i; ++k)
                            if (s[k].letter >= b && (k == last + 1 || s[k - 1].letter < b))
                                cut = k;
                    out.push_back (cut);
                }
                last = i;
            }
            return out;
        }

        // --- Inglés --------------------------------------------------------------------------
        bool isArpabetVowel (std::string_view p)
        {
            static constexpr std::array<std::string_view, 16> vowels { "aa", "ae", "ah", "ao", "aw", "ax", "ay", "eh",
                                                                       "er", "ey", "ih", "iy", "ow", "oy", "uh", "uw" };
            return std::find (vowels.begin(), vowels.end(), p) != vowels.end();
        }

        std::vector<std::string> split (std::string_view s)
        {
            std::vector<std::string> out;
            std::size_t i = 0;
            while (i < s.size())
            {
                while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == ','))
                    ++i;
                const auto from = i;
                while (i < s.size() && s[i] != ' ' && s[i] != '\t' && s[i] != ',')
                    ++i;
                if (i > from)
                    out.emplace_back (s.substr (from, i - from));
            }
            return out;
        }

        /** Trozos de una palabra inglesa para enseñarla (aproximado: la ortografía no dice dónde se parte). */
        std::vector<std::string> englishPieces (const Letters& word, std::size_t count)
        {
            std::vector<std::pair<std::size_t, std::size_t>> groups;        // letras vocales seguidas
            for (std::size_t i = 0; i < word.size(); ++i)
                if (isAnyOf (lower (word[i]), U"aeiou") || (i > 0 && lower (word[i]) == U'y'))
                {
                    if (! groups.empty() && groups.back().second == i)
                        groups.back().second = i + 1;
                    else
                        groups.push_back ({ i, i + 1 });
                }
            if (groups.size() == count + 1 && lower (word.back()) == U'e')
                groups.pop_back();                                          // e muda
            std::vector<std::string> out;
            if (groups.size() != count || count == 0)
            {
                out.push_back (encode (word));
                while (out.size() < count)
                    out.emplace_back ("…");
                return out;
            }
            std::size_t from = 0;
            for (std::size_t g = 0; g < count; ++g)
            {
                std::size_t to = word.size();
                if (g + 1 < count)
                {
                    const auto gap = groups[g + 1].first - groups[g].second;
                    to = groups[g].second + (gap >= 2 ? gap / 2 : 0);
                }
                out.push_back (encode (std::u32string_view (word).substr (from, to - from)));
                from = to;
            }
            return out;
        }

        // --- Palabras ------------------------------------------------------------------------
        struct Word
        {
            Letters letters;                        // tal como está escrita, sin guiones
            std::vector<std::size_t> breaks;        // guiones: posición de la letra siguiente
            bool joinPrevious = false;              // «~» delante
        };

        void addSpanish (const Word& word, bool seseo, std::vector<Syllable>& out, std::vector<std::string>& unknown)
        {
            Letters letters;
            for (const auto c : word.letters)
                letters.push_back (lower (c));
            std::vector<Sound> sounds;
            const bool understood = spanishSounds (letters, word.breaks, seseo, sounds);
            const bool hasNucleus = std::any_of (sounds.begin(), sounds.end(), [] (const Sound& s) { return s.nucleus; });
            if (! understood || ! hasNucleus)
            {
                unknown.push_back (encode (word.letters));
                return;
            }
            auto bounds = spanishBoundaries (sounds, word.breaks);
            bounds.push_back (sounds.size());
            std::size_t from = 0;
            for (std::size_t k = 0; k < bounds.size(); ++k)
            {
                Syllable s;
                for (auto i = from; i < bounds[k]; ++i)
                    s.phonemes.push_back (sounds[i].phoneme);
                auto firstLetter = from == 0 ? std::size_t { 0 } : sounds[from].letter;
                auto lastLetter = bounds[k] < sounds.size() ? sounds[bounds[k]].letter : word.letters.size();
                // Una h muda delante de la sílaba se enseña con ella
                if (firstLetter > 0 && lower (word.letters[firstLetter - 1]) == U'h' && ! isAnyOf (letters[firstLetter], U"h")
                    && isVowelLetter (letters[firstLetter]) && (firstLetter < 2 || ! isAnyOf (letters[firstLetter - 2], U"cp")))
                    --firstLetter;
                if (lastLetter < word.letters.size() && lastLetter > 0 && letters[lastLetter - 1] == U'h' && isVowelLetter (letters[lastLetter])
                    && (lastLetter < 2 || ! isAnyOf (letters[lastLetter - 2], U"cp")))
                    --lastLetter;
                s.text = encode (std::u32string_view (word.letters).substr (firstLetter, lastLetter - firstLetter));
                s.startsWord = k == 0;
                out.push_back (std::move (s));
                from = bounds[k];
            }
        }

        void addEnglish (const Word& word, const Pronunciation& english, std::vector<Syllable>& out, std::vector<std::string>& unknown)
        {
            Letters letters;
            for (const auto c : word.letters)
                letters.push_back (isApostrophe (c) ? U'\'' : lower (c));
            std::string key = encode (letters), found = english ? english (key) : std::string();
            if (found.empty() && key.size() > 3 && key.compare (key.size() - 3, 3, "in'") == 0)       // singin' = singing
                found = english ? english (key.substr (0, key.size() - 1) + "g") : std::string();
            while (found.empty() && ! key.empty() && (key.front() == '\'' || key.back() == '\''))      // comillas simples
            {
                key = key.front() == '\'' ? key.substr (1) : key.substr (0, key.size() - 1);
                found = english && ! key.empty() ? english (key) : std::string();
            }
            const auto phones = split (found);
            std::vector<std::size_t> nuclei;
            for (std::size_t i = 0; i < phones.size(); ++i)
                if (isArpabetVowel (phones[i]))
                    nuclei.push_back (i);
            if (nuclei.empty())
            {
                unknown.push_back (encode (word.letters));
                return;
            }
            const auto pieces = englishPieces (word.letters, nuclei.size());
            std::size_t from = 0;
            for (std::size_t k = 0; k < nuclei.size(); ++k)
            {
                std::size_t to = phones.size();
                if (k + 1 < nuclei.size())
                    to = nuclei[k + 1] - (nuclei[k + 1] - nuclei[k] > 1 ? 1 : 0);
                Syllable s;
                for (auto i = from; i < to; ++i)
                    s.phonemes.push_back (phones[i] == "hh" ? std::string ("hh") : "en/" + phones[i]);
                s.text = pieces[k];
                s.startsWord = k == 0;
                out.push_back (std::move (s));
                from = to;
            }
        }

        bool isSpanishNucleus (const std::string& p)
        {
            return p == "es/a" || p == "es/e" || p == "es/i" || p == "es/o" || p == "es/u";
        }

        /** Junta la última sílaba de una palabra con la primera de la siguiente (sinalefa). */
        void join (Syllable& first, Syllable second)
        {
            auto& a = first.phonemes;
            auto& b = second.phonemes;
            if (! a.empty() && ! b.empty() && isSpanishNucleus (a.back()) && isSpanishNucleus (b.front()))
            {
                if (a.back() == b.front())
                    b.erase (b.begin());                                    // la~alma
                else if (a.back() == "es/i" || a.back() == "es/u")
                    a.back() = a.back() == "es/i" ? "es/y" : "es/w";        // mi~amor
                else if (b.front() == "es/i" || b.front() == "es/u")
                    b.front() = b.front() == "es/i" ? "es/I" : "es/U";      // la~ilusión
            }
            a.insert (a.end(), b.begin(), b.end());
            first.text += "~" + second.text;
            first.holds += second.holds;
        }

        bool endsInVowel (const Syllable& s)   { return ! s.phonemes.empty() && isSpanishNucleus (s.phonemes.back()); }
        bool startsInVowel (const Syllable& s) { return ! s.phonemes.empty() && isSpanishNucleus (s.phonemes.front()); }
    }

    // =====================================================================================
    const char* languageCode (Language language) noexcept
    {
        switch (language)
        {
            case Language::spanish:         return "es";
            case Language::spanishAmerican: return "es-419";
            case Language::english:         return "en";
        }
        return "es";
    }

    bool languageFromCode (std::string_view code, Language& out) noexcept
    {
        for (const auto l : { Language::spanish, Language::spanishAmerican, Language::english })
            if (code == languageCode (l))
            {
                out = l;
                return true;
            }
        return false;
    }

    PhonemeInfo builtinPhonemes()
    {
        static constexpr std::array<std::string_view, 32> spanish {
            "es/a", "es/e", "es/i", "es/o", "es/u", "es/b", "es/B", "es/ch", "es/d", "es/D", "es/f", "es/g", "es/G", "es/nJ", "es/I", "es/k",
            "es/l", "es/jh", "es/m", "es/n", "es/p", "es/r", "es/rr", "es/s", "es/t", "es/U", "es/w", "es/x", "es/y", "es/T", "cl", "vf" };
        static constexpr std::array<std::string_view, 25> consonants {
            "b", "ch", "d", "dh", "dr", "dx", "f", "g", "jh", "k", "l", "m", "n", "ng", "p", "r", "s", "sh", "t", "th", "tr", "v", "w", "y", "z" };
        PhonemeInfo info;
        info.isVowel = [] (const std::string& p)
        {
            return isSpanishNucleus (p) || p == "AP" || p == "SP" || (p.compare (0, 3, "en/") == 0 && isArpabetVowel (std::string_view (p).substr (3)));
        };
        info.isKnown = [vowel = info.isVowel] (const std::string& p)
        {
            if (vowel (p) || p == "hh" || p == "en/zh" || std::find (spanish.begin(), spanish.end(), p) != spanish.end())
                return true;
            return p.compare (0, 3, "en/") == 0 && std::find (consonants.begin(), consonants.end(), std::string_view (p).substr (3)) != consonants.end();
        };
        return info;
    }

    int Lyrics::notesNeeded() const noexcept
    {
        int n = 0;
        for (const auto& s : syllables)
            n += 1 + s.holds;
        return n;
    }

    Lyrics parseLyrics (std::string_view text, Language language, const PhonemeInfo& phonemes, const Pronunciation& english)
    {
        Lyrics out;
        const auto input = compose (decode (text));
        const std::string prefix = language == Language::english ? "en/" : "es/";
        bool joinNext = false;
        Word word;

        const auto place = [&] (std::vector<Syllable> found)
        {
            if (found.empty())
            {
                joinNext = false;
                return;
            }
            std::size_t first = 0;
            if (joinNext && ! out.syllables.empty())
            {
                join (out.syllables.back(), std::move (found.front()));
                first = 1;
            }
            else if (language != Language::english && ! out.syllables.empty() && out.syllables.back().holds == 0
                     && endsInVowel (out.syllables.back()) && startsInVowel (found.front()))
                out.possibleJoins.push_back (out.syllables.back().text + "~" + found.front().text);
            joinNext = false;
            for (auto i = first; i < found.size(); ++i)
                out.syllables.push_back (std::move (found[i]));
        };
        const auto finishWord = [&]
        {
            if (word.letters.empty())
                return;
            std::vector<Syllable> found;
            if (language == Language::english)
                addEnglish (word, english, found, out.unknownWords);
            else
                addSpanish (word, language == Language::spanishAmerican, found, out.unknownWords);
            word = {};
            place (std::move (found));
        };

        for (std::size_t i = 0; i < input.size(); ++i)
        {
            const auto c = input[i];
            if (c == U'[')
            {
                finishWord();
                const auto end = input.find (U']', i);
                const auto inside = encode (std::u32string_view (input).substr (i + 1, (end == Letters::npos ? input.size() : end) - i - 1));
                Syllable s;
                bool good = end != Letters::npos, vowel = false;
                for (auto p : split (inside))
                {
                    if (! phonemes.isKnown (p) && phonemes.isKnown (prefix + p))
                        p = prefix + p;
                    good = good && phonemes.isKnown (p);
                    vowel = vowel || phonemes.isVowel (p);
                    s.phonemes.push_back (p);
                }
                s.text = "[" + inside + "]";
                if (good && vowel)
                    place ({ std::move (s) });
                else
                    out.badPhonemes.push_back (s.text);
                if (end == Letters::npos)
                    break;
                i = end;
                continue;
            }
            const auto next = i + 1 < input.size() ? input[i + 1] : U' ';
            if (c == U'-' && ! word.letters.empty() && isLetter (next))
            {
                if (language == Language::english)
                    finishWord();                               // well-known = dos palabras
                else
                    word.breaks.push_back (word.letters.size());
                continue;
            }
            if (isLetter (c) || (isApostrophe (c) && language == Language::english && (! word.letters.empty() || isLetter (next)))
                || (c >= U'0' && c <= U'9') || c == U'\uFFFD' || c > 0x2fff || (c >= 0x100 && c < 0x2000))
            {
                word.letters.push_back (c);
                continue;
            }
            finishWord();
            if (c == U'~')
                joinNext = ! out.syllables.empty();
            else if (c == U'_' && ! out.syllables.empty())
                ++out.syllables.back().holds;
        }
        finishWord();
        return out;
    }

    // =====================================================================================
    EnglishDictionary::EnglishDictionary (std::string sortedText) : text (std::move (sortedText))
    {
        for (std::size_t i = 0; i < text.size();)
        {
            const auto end = std::min (text.find ('\n', i), text.size());
            if (end > i)
                lines.push_back (i);
            i = end + 1;
        }
    }

    std::string EnglishDictionary::find (std::string_view word) const
    {
        const std::string_view all (text);
        const auto keyAt = [&all] (std::size_t at) { return all.substr (at, std::min (all.find (' ', at), all.size()) - at); };
        const auto it = std::lower_bound (lines.begin(), lines.end(), word, [&keyAt] (std::size_t at, std::string_view w) { return keyAt (at) < w; });
        if (word.empty() || it == lines.end() || keyAt (*it) != word)
            return {};
        const auto from = *it + word.size() + 1;
        const auto end = std::min (all.find ('\n', *it), all.size());
        return from < end ? std::string (all.substr (from, end - from)) : std::string();
    }
}
