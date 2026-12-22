#include "singing/VocalLine.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace amt::singing
{
    namespace
    {
        constexpr double chordSeconds = 0.03;       // notas que empiezan casi a la vez: un acorde
        constexpr double shortestSeconds = 0.04;
    }

    Melody singleVoice (std::vector<MelodyNote> notes)
    {
        Melody out;
        notes.erase (std::remove_if (notes.begin(), notes.end(), [] (const MelodyNote& n) { return ! (n.length > 0.0) || ! std::isfinite (n.start); }), notes.end());
        std::sort (notes.begin(), notes.end(), [] (const MelodyNote& a, const MelodyNote& b)
                   { return a.start < b.start || (a.start == b.start && a.pitch > b.pitch); });
        for (const auto& n : notes)
        {
            if (! out.notes.empty() && n.start - out.notes.back().start < chordSeconds)
            {
                ++out.chordNotesDropped;
                auto& kept = out.notes.back();
                if (n.pitch > kept.pitch)
                {
                    kept.pitch = n.pitch;
                    kept.length = std::max (kept.length, n.start + n.length - kept.start);
                }
                continue;
            }
            if (! out.notes.empty())
            {
                auto& before = out.notes.back();
                before.length = std::min (before.length, n.start - before.start);
            }
            out.notes.push_back (n);
        }
        const auto tooShort = std::remove_if (out.notes.begin(), out.notes.end(), [] (const MelodyNote& n) { return n.length < shortestSeconds; });
        out.tooShortDropped = static_cast<int> (std::distance (tooShort, out.notes.end()));
        out.notes.erase (tooShort, out.notes.end());
        return out;
    }

    Assignment assignLyrics (const Lyrics& lyrics, const std::vector<MelodyNote>& notes)
    {
        Assignment out;
        std::size_t at = 0;
        for (std::size_t s = 0; s < lyrics.syllables.size(); ++s)
        {
            if (at >= notes.size())
            {
                ++out.syllablesWithoutNote;
                continue;
            }
            for (int k = 0; k <= lyrics.syllables[s].holds && at < notes.size(); ++k, ++at)
                out.notes.push_back ({ notes[at].start, notes[at].length, notes[at].pitch, static_cast<int> (s), k > 0 });
        }
        out.notesWithoutLyrics = static_cast<int> (notes.size() - at);
        return out;
    }

    int Phrase::phonemeCount() const noexcept
    {
        int n = 0;
        for (const auto& g : groups)
            n += static_cast<int> (g.phonemes.size());
        return n;
    }

    std::vector<Phrase> buildPhrases (const std::vector<SungNote>& notes, const Lyrics& lyrics, const PhonemeInfo& phonemes)
    {
        std::vector<Phrase> out;
        for (const auto& n : notes)
        {
            const double start = n.start * 1000.0, end = (n.start + n.length) * 1000.0;
            const double gap = out.empty() ? phraseGapMs : start - out.back().endMs;
            // En la primera pausa; si no hay ninguna (una melodía toda ligada), al empezar una palabra
            const double sung = out.empty() ? 0.0 : start - out.back().startMs;
            const bool wordStart = ! n.hold && lyrics.syllables[static_cast<std::size_t> (n.syllable)].startsWord;
            const bool tooLong = (gap >= restMs && sung > longPhraseMs) || (wordStart && sung > longestPhraseMs);
            if (out.empty() || gap >= phraseGapMs || tooLong)
            {
                Phrase p;
                p.startMs = start;
                p.groups.push_back ({ start - leadMs, n.pitch, { "SP" } });
                out.push_back (std::move (p));
            }
            else if (gap >= restMs)
            {
                auto& p = out.back();
                const int before = p.notes.back().pitch;
                p.groups.push_back ({ p.endMs, before, { "SP" } });
                p.notes.push_back ({ gap, before });
            }
            else if (gap > 0.0)
            {
                out.back().notes.back().durationMs += gap;          // ligada con la siguiente
            }

            auto& p = out.back();
            p.notes.push_back ({ end - start, n.pitch });
            p.endMs = end;
            // Una sílaba que sigue tras una pausa vuelve a atacar la vocal: el grupo de la pausa ya cortó la anterior
            const bool newPhrase = p.notes.size() == 1 || (gap >= restMs && ! p.groups.empty() && p.groups.back().phonemes == std::vector<std::string> { "SP" });
            if (n.hold && ! newPhrase)
                continue;
            const auto& syllable = lyrics.syllables[static_cast<std::size_t> (n.syllable)].phonemes;
            const auto nucleus = std::find_if (syllable.begin(), syllable.end(), phonemes.isVowel);
            const auto split = nucleus == syllable.end() ? syllable.begin() : nucleus;
            if (! n.hold)
                p.groups.back().phonemes.insert (p.groups.back().phonemes.end(), syllable.begin(), split);
            Group g { start, n.pitch, {} };
            if (n.hold && nucleus != syllable.end())
                g.phonemes = { *nucleus };
            else
                g.phonemes.assign (split, syllable.end());
            p.groups.push_back (std::move (g));
        }
        return out;
    }

    std::vector<std::int64_t> framesFor (const std::vector<double>& durationsMs, double frameMs)
    {
        std::vector<std::int64_t> out;
        out.reserve (durationsMs.size());
        double total = 0.0;
        std::int64_t previous = 0;
        for (const auto ms : durationsMs)
        {
            total += std::max (0.0, ms);
            const auto frame = static_cast<std::int64_t> (std::nearbyint (total / frameMs + 0.5));
            out.push_back (frame - previous);
            previous = frame;
        }
        return out;
    }

    void fitFrames (std::vector<std::int64_t>& frames, std::int64_t total)
    {
        auto missing = total - std::accumulate (frames.begin(), frames.end(), std::int64_t { 0 });
        for (auto it = frames.rbegin(); it != frames.rend() && missing != 0; ++it)
        {
            const auto change = std::max (missing, -*it);
            *it += change;
            missing -= change;
        }
    }

    std::vector<TimedPhoneme> alignPhonemes (const Phrase& phrase, const std::vector<float>& predictedFrames, double frameMs)
    {
        std::vector<TimedPhoneme> out;
        if (static_cast<int> (predictedFrames.size()) != phrase.phonemeCount() || phrase.groups.size() < 2)
            return out;
        // Ningún fonema puede quedarse sin tiempo, diga lo que diga el modelo
        const auto frames = [&] (std::size_t i) { return std::isfinite (predictedFrames[i]) ? std::max (0.1, static_cast<double> (predictedFrames[i])) : 1.0; };
        std::size_t index = 0;
        for (std::size_t g = 0; g < phrase.groups.size(); ++g)
        {
            const auto& group = phrase.groups[g];
            const auto count = group.phonemes.size();
            const double end = g + 1 < phrase.groups.size() ? phrase.groups[g + 1].startMs : phrase.endMs;
            const std::size_t skip = g == 0 ? 1 : 0;        // el «SP» de la entrada
            double sum = 0.0;
            for (auto i = skip; i < count; ++i)
                sum += frames (index + i);
            double scale = g == 0 ? frameMs : (sum > 0.0 ? (end - group.startMs) / sum : 0.0);
            if (g == 0 && sum * scale > leadMs)
                scale = leadMs / sum;
            double at = g == 0 ? end - sum * scale : group.startMs;
            for (auto i = skip; i < count; ++i)
            {
                const double length = frames (index + i) * scale;
                out.push_back ({ group.phonemes[i], at, at + length });
                at += length;
            }
            index += count;
        }
        return out;
    }

    std::string phonemeLanguage (const std::string& phoneme)
    {
        const auto slash = phoneme.find ('/');
        return slash == std::string::npos ? std::string() : phoneme.substr (0, slash);
    }
}
