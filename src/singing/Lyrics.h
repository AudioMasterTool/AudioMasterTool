#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

/**
    Letra de una canción para la voz cantada (C++ puro, con tests): la parte en sílabas, da los
    fonemas de cada una con los nombres que usa el banco de voz (DiffSinger multilingüe: «es/a»,
    «en/ae»...) y la reparte entre las notas de una melodía.

    Escritura de la letra:
      - Palabras normales. Cada sílaba va en una nota.
      - «_»  suelto: la sílaba anterior sigue en la nota siguiente (melisma): «luna _» o «luna_».
      - «~»  une dos palabras en la misma nota: «te~amo» son dos notas (tea-mo).
      - «-»  dentro de una palabra obliga a separar ahí: «su-a-ve» son tres notas.
      - «[es/l es/a]»  una sílaba escrita con sus fonemas (para otros idiomas o corregir una pronunciación).
    Los signos de puntuación y los saltos de línea no cuentan.
*/
namespace amt::singing
{
    enum class Language
    {
        spanish,            // con «z» y «ce, ci» de España
        spanishAmerican,    // con seseo
        english
    };

    /** "es", "es-419", "en" (los códigos que se guardan en los proyectos y usa la IA). */
    const char* languageCode (Language language) noexcept;
    bool languageFromCode (std::string_view code, Language& out) noexcept;

    struct Syllable
    {
        std::string text;                       // lo escrito, para enseñarlo
        std::vector<std::string> phonemes;      // consonantes, un núcleo y lo que lo sigue
        bool startsWord = true;
        int holds = 0;                          // notas de más que ocupa («_»)
    };

    /** Lo que se sabe de los fonemas del banco de voz. */
    struct PhonemeInfo
    {
        std::function<bool (const std::string&)> isKnown;
        std::function<bool (const std::string&)> isVowel;
    };
    /** Los del español y el inglés, para cuando la voz no está instalada. */
    PhonemeInfo builtinPhonemes();

    /** Pronunciación de una palabra inglesa en minúsculas (ARPAbet sin acentos: "hh aa r t"), o vacío si no está. */
    using Pronunciation = std::function<std::string (const std::string& word)>;

    struct Lyrics
    {
        std::vector<Syllable> syllables;
        std::vector<std::string> unknownWords;      // sin pronunciación (inglés) o con letras que no se entienden
        std::vector<std::string> badPhonemes;       // entre corchetes, que el banco no tiene o sin ninguna vocal
        std::vector<std::string> possibleJoins;     // «te~amo»: vocales que se suelen cantar juntas y no se han unido

        /** Notas que necesita (sílabas y sus «_»). */
        int notesNeeded() const noexcept;
        bool ok() const noexcept { return unknownWords.empty() && badPhonemes.empty(); }
    };

    Lyrics parseLyrics (std::string_view text, Language language, const PhonemeInfo& phonemes, const Pronunciation& english);

    /** Diccionario inglés: texto con «palabra fonema fonema...» por línea, ordenado por palabra. */
    class EnglishDictionary
    {
    public:
        EnglishDictionary() = default;
        explicit EnglishDictionary (std::string sortedText);
        std::string find (std::string_view word) const;
        std::size_t size() const noexcept { return lines.size(); }

    private:
        std::string text;
        std::vector<std::size_t> lines;     // dónde empieza cada una
    };
}
