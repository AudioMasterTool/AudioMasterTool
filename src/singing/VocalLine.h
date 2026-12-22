#pragma once

#include "singing/Lyrics.h"

#include <cstdint>
#include <string>
#include <vector>

/**
    De una melodía y una letra a lo que piden los modelos de voz (C++ puro, con tests): una nota cada vez,
    sílabas en su nota, frases, y las cuentas de tiempos en tramas. El reparto de consonantes sigue el de
    los fonemizadores DiffSinger de OpenUtau (MIT): las que van antes de la vocal suenan antes del pulso.
*/
namespace amt::singing
{
    struct MelodyNote
    {
        double start = 0.0, length = 0.0;       // segundos
        int pitch = 60;
    };

    struct Melody
    {
        std::vector<MelodyNote> notes;          // sin solapes, en orden
        int chordNotesDropped = 0;              // notas de acorde que no se cantan (se queda la más aguda)
        int tooShortDropped = 0;
    };

    /** Una melodía de una sola voz: de los acordes, la nota más aguda; las notas pisadas se cortan en la siguiente. */
    Melody singleVoice (std::vector<MelodyNote> notes);

    struct SungNote
    {
        double start = 0.0, length = 0.0;
        int pitch = 60;
        int syllable = -1;
        bool hold = false;                      // sigue la sílaba de la nota anterior
    };

    struct Assignment
    {
        std::vector<SungNote> notes;            // solo las que llevan letra
        int notesWithoutLyrics = 0;             // al final
        int syllablesWithoutNote = 0;
    };

    /** Reparte las sílabas en orden (con sus «_»). */
    Assignment assignLyrics (const Lyrics& lyrics, const std::vector<MelodyNote>& notes);

    /** Un tramo entre dos ataques de vocal: el silencio de entrada, una sílaba o una pausa. */
    struct Group
    {
        double startMs = 0.0;
        int pitch = 60;
        std::vector<std::string> phonemes;
    };

    struct PhraseNote
    {
        double durationMs = 0.0;
        int pitch = 60;
    };

    /** Una frase lista para los modelos. Los tiempos son desde el principio de la melodía. */
    struct Phrase
    {
        std::vector<Group> groups;              // el primero, la entrada: «SP» y las consonantes de la primera sílaba
        std::vector<PhraseNote> notes;          // con las pausas de dentro, en la altura de la nota anterior
        double startMs = 0.0, endMs = 0.0;      // primera nota y final de la última
        int phonemeCount() const noexcept;
    };

    /** Silencio de entrada que se da al modelo de duraciones. */
    constexpr double leadMs = 500.0;
    /** Pausas más cortas que esto se cantan ligadas; más largas que 'phraseGapMs', son otra frase. */
    constexpr double restMs = 90.0;
    constexpr double phraseGapMs = 400.0;
    /** Con más de esto, la frase se parte en la primera pausa que haya (memoria). */
    constexpr double longPhraseMs = 16000.0;
    /** Sin pausas, se parte al empezar la primera palabra después de esto. */
    constexpr double longestPhraseMs = 22000.0;

    std::vector<Phrase> buildPhrases (const std::vector<SungNote>& notes, const Lyrics& lyrics, const PhonemeInfo& phonemes);

    /** Duraciones en tramas con el mismo redondeo acumulado que en el entrenamiento: round (suma / trama + 0,5). */
    std::vector<std::int64_t> framesFor (const std::vector<double>& durationsMs, double frameMs);
    /** Cambia lo último para que la suma sea 'total' (si no llega, también lo de antes). */
    void fitFrames (std::vector<std::int64_t>& frames, std::int64_t total);

    struct TimedPhoneme
    {
        std::string phoneme;
        double startMs = 0.0, endMs = 0.0;
    };

    /**
        Coloca los fonemas con las duraciones que da el modelo (en tramas, una por fonema de la frase): las
        consonantes de entrada, tal cual antes de la primera nota; el resto, estirados para que cada grupo
        empiece y acabe en su sitio. Sin el «SP» de la entrada.
    */
    std::vector<TimedPhoneme> alignPhonemes (const Phrase& phrase, const std::vector<float>& predictedFrames, double frameMs);

    /** Idioma de un fonema: "es/a" -> "es"; los comunes (SP, cl...), vacío. */
    std::string phonemeLanguage (const std::string& phoneme);
}
