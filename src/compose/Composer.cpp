#include "compose/Composer.h"

#include "drums/DrumPattern.h"
#include "library/LibraryIndex.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <numeric>
#include <random>
#include <tuple>

namespace amt::compose
{
    namespace
    {
        constexpr double eps = 1.0e-6;

        std::string_view trim (std::string_view s)
        {
            while (! s.empty() && std::isspace (static_cast<unsigned char> (s.front())))
                s.remove_prefix (1);
            while (! s.empty() && std::isspace (static_cast<unsigned char> (s.back())))
                s.remove_suffix (1);
            return s;
        }

        char lower (char c) { return static_cast<char> (std::tolower (static_cast<unsigned char> (c))); }

        bool startsWithNoCase (std::string_view s, std::string_view prefix)
        {
            if (s.size() < prefix.size())
                return false;
            for (size_t i = 0; i < prefix.size(); ++i)
                if (lower (s[i]) != lower (prefix[i]))
                    return false;
            return true;
        }

        bool parseInt (std::string_view s, int& out)
        {
            if (s.empty())
                return false;
            const auto* end = s.data() + s.size();
            const auto r = std::from_chars (s.data(), end, out);
            return r.ec == std::errc() && r.ptr == end;
        }

        bool parseDouble (std::string_view s, double& out)
        {
            // from_chars de double no está en todos los compiladores antiguos: a mano y sin locale
            if (s.empty() || s.size() > 12)
                return false;
            double value = 0.0, scale = 0.0;
            bool digits = false;
            for (char c : s)
            {
                if (c >= '0' && c <= '9')
                {
                    digits = true;
                    if (scale > 0.0)
                    {
                        value += (c - '0') * scale;
                        scale /= 10.0;
                    }
                    else
                    {
                        value = value * 10.0 + (c - '0');
                    }
                }
                else if ((c == '.' || c == ',') && scale == 0.0)
                {
                    scale = 0.1;
                }
                else
                {
                    return false;
                }
            }
            out = value;
            return digits;
        }

        /**
            Nota sin octava al principio de 's': altura sin reducir a 0..11 (Dob = -1, Si# = 12) y
            caracteres usados. Con 'spanish' prueba antes Do, Re, Mi, Fa, Sol, La, Si; si no, la letra.
        */
        std::optional<std::pair<int, size_t>> readNoteName (std::string_view s, bool spanish)
        {
            struct Name { const char* text; int pc; };
            static const Name names[] = { { "sol", 7 }, { "do", 0 }, { "re", 2 }, { "mi", 4 }, { "fa", 5 }, { "la", 9 }, { "si", 11 } };
            int pc = -1;
            size_t used = 0;
            if (spanish)
                for (const auto& n : names)
                    if (startsWithNoCase (s, n.text))
                    {
                        pc = n.pc;
                        used = std::char_traits<char>::length (n.text);
                        break;
                    }
            if (pc < 0)
            {
                if (s.empty())
                    return std::nullopt;
                static const int letters[] = { 9, 11, 0, 2, 4, 5, 7 };   // A..G
                const char c = static_cast<char> (std::toupper (static_cast<unsigned char> (s[0])));
                if (c < 'A' || c > 'G')
                    return std::nullopt;
                pc = letters[c - 'A'];
                used = 1;
            }
            // Alteraciones (como mucho dos): # b ♯ ♭
            for (int k = 0; k < 2 && used < s.size(); ++k)
            {
                const auto rest = s.substr (used);
                if (rest[0] == '#')                              { pc += 1; used += 1; }
                else if (rest[0] == 'b')                         { pc -= 1; used += 1; }
                else if (rest.substr (0, 3) == "\xE2\x99\xAF")   { pc += 1; used += 3; }   // ♯
                else if (rest.substr (0, 3) == "\xE2\x99\xAD")   { pc -= 1; used += 3; }   // ♭
                else break;
            }
            return std::make_pair (pc, used);
        }

        struct Suffix { const char* text; const char* id; };

        /** Sufijos de cifrado admitidos (de más largo a más corto para quedarse con el que encaja entero). */
        const std::vector<Suffix>& suffixes()
        {
            static const std::vector<Suffix> list = {
                { "", "maj" }, { "M", "maj" }, { "maj", "maj" }, { "Maj", "maj" }, { "major", "maj" },
                { "m", "m" }, { "min", "m" }, { "-", "m" },
                { "7", "7" }, { "dom7", "7" },
                { "maj7", "maj7" }, { "M7", "maj7" }, { "Maj7", "maj7" }, { "\xCE\x94", "maj7" }, { "\xCE\x94" "7", "maj7" }, { "j7", "maj7" },
                { "m7", "m7" }, { "min7", "m7" }, { "-7", "m7" },
                { "dim", "dim" }, { "\xC2\xB0", "dim" },
                { "m7b5", "m7b5" }, { "min7b5", "m7b5" }, { "-7b5", "m7b5" }, { "\xC3\xB8", "m7b5" }, { "\xC3\xB8" "7", "m7b5" },
                { "dim7", "dim7" }, { "\xC2\xB0" "7", "dim7" },
                { "aug", "aug" }, { "+", "aug" },
                { "sus2", "sus2" }, { "sus4", "sus4" }, { "sus", "sus4" },
                { "7sus4", "7sus4" }, { "7sus", "7sus4" },
                { "5", "5" },
                { "6", "6" }, { "M6", "6" }, { "m6", "m6" }, { "min6", "m6" }, { "-6", "m6" },
                { "add9", "add9" }, { "add2", "add9" }, { "2", "add9" },
                { "madd9", "madd9" }, { "m(add9)", "madd9" }, { "madd2", "madd9" },
                { "9", "9" }, { "maj9", "maj9" }, { "M9", "maj9" }, { "m9", "m9" }, { "min9", "m9" }, { "-9", "m9" },
                { "mmaj7", "mmaj7" }, { "m(maj7)", "mmaj7" }, { "mM7", "mmaj7" }, { "m(M7)", "mmaj7" }, { "minmaj7", "mmaj7" },
                { "aug7", "aug7" }, { "7#5", "aug7" }, { "+7", "aug7" }, { "7+5", "aug7" },
                { "maj7#5", "augmaj7" }, { "augmaj7", "augmaj7" }, { "+maj7", "augmaj7" }, { "M7#5", "augmaj7" },
            };
            return list;
        }

        std::optional<int> chordTypeForSuffix (std::string_view suffix)
        {
            for (const auto& s : suffixes())
                if (suffix == s.text)
                    return theory::chordTypeIndex (s.id);
            return std::nullopt;
        }

        // --- Voces --------------------------------------------------------------------------
        std::vector<int> pitchClassesOf (const theory::Chord& chord)
        {
            auto pcs = theory::chordPitchClasses (chord);
            std::vector<int> unique;
            for (int p : pcs)
                if (std::find (unique.begin(), unique.end(), theory::wrap12 (p)) == unique.end())
                    unique.push_back (theory::wrap12 (p));
            return unique;
        }

        double mean (const std::vector<int>& v)
        {
            return v.empty() ? 0.0 : static_cast<double> (std::accumulate (v.begin(), v.end(), 0)) / static_cast<double> (v.size());
        }

        /** Inversión del acorde más cercana a la anterior (o al centro si es la primera), dentro de centre ± 14. */
        std::vector<int> voiceLead (const theory::Chord& chord, const std::vector<int>& previous, int centre)
        {
            const auto pcs = pitchClassesOf (chord);
            std::vector<int> best;
            double bestScore = 1.0e9;
            for (size_t r = 0; r < pcs.size(); ++r)
            {
                std::vector<int> v;
                int p = centre - 12 + theory::wrap12 (pcs[r] - (centre - 12));
                v.push_back (p);
                for (size_t k = 1; k < pcs.size(); ++k)
                {
                    const int pc = pcs[(r + k) % pcs.size()];
                    p = p + 1 + theory::wrap12 (pc - (p + 1));
                    v.push_back (p);
                }
                for (int shift : { -12, 0, 12, 24 })
                {
                    std::vector<int> c = v;
                    for (auto& n : c)
                        n += shift;
                    if (c.front() < centre - 14 || c.back() > centre + 14)
                        continue;
                    double score = 0.5 * std::abs (mean (c) - centre);
                    if (previous.empty())
                        score += std::abs (mean (c) - centre);
                    else if (previous.size() == c.size())
                        for (size_t i = 0; i < c.size(); ++i)
                            score += std::abs (c[i] - previous[i]);
                    else
                        score += std::abs (mean (c) - mean (previous)) * static_cast<double> (c.size());
                    if (score < bestScore)
                    {
                        bestScore = score;
                        best = c;
                    }
                }
            }
            if (best.empty())
                best = theory::pianoVoicing (chord, centre, false);
            return best;
        }

        int bassPitchClass (const theory::Chord& chord)
        {
            return chord.bass >= 0 ? theory::wrap12 (chord.bass) : theory::wrap12 (chord.root);
        }

        int clampVelocity (double v) { return std::clamp (static_cast<int> (std::lround (v)), 1, 127); }

        /** Comienzos de cada tramo (pulsos). */
        std::vector<double> spanStarts (const std::vector<ChordSpan>& spans)
        {
            std::vector<double> starts;
            double t = 0.0;
            for (const auto& s : spans)
            {
                starts.push_back (t);
                t += s.beats;
            }
            return starts;
        }

        /** Momentos de un tramo [from, to): su principio y los puntos de la rejilla (cada 'step' desde 'phase') que caen dentro. */
        std::vector<double> eventsIn (double from, double to, double step, double phase = 0.0)
        {
            std::vector<double> out { from };
            double k = std::ceil ((from - phase) / step - eps);
            for (double t = phase + k * step; t < to - eps; t = phase + (++k) * step)
                if (t > from + eps)
                    out.push_back (t);
            return out;
        }

        void add (std::vector<Note>& out, double start, double length, int pitch, int velocity)
        {
            if (length > 0.01 && pitch >= 0 && pitch <= 127)
                out.push_back ({ start, length, pitch, std::clamp (velocity, 1, 127) });
        }
    }

    // =====================================================================================
    double endOfNotes (const std::vector<Note>& notes) noexcept
    {
        double end = 0.0;
        for (const auto& n : notes)
            end = std::max (end, n.start + n.length);
        return end;
    }

    void normalise (std::vector<Note>& notes)
    {
        for (auto& n : notes)
        {
            n.start = std::max (0.0, n.start);
            n.length = std::max (0.01, n.length);
            n.pitch = std::clamp (n.pitch, 0, 127);
            n.velocity = std::clamp (n.velocity, 1, 127);
        }
        std::sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b)
        {
            if (std::abs (a.start - b.start) > eps)
                return a.start < b.start;
            if (a.pitch != b.pitch)
                return a.pitch < b.pitch;
            return a.velocity > b.velocity;
        });
        notes.erase (std::unique (notes.begin(), notes.end(), [] (const Note& a, const Note& b)
                     { return a.pitch == b.pitch && std::abs (a.start - b.start) <= eps; }),
                     notes.end());
    }

    // =====================================================================================
    std::optional<int> parsePitch (std::string_view text)
    {
        text = trim (text);
        if (text.empty() || text.size() > 12)
            return std::nullopt;
        if (int n = 0; parseInt (text, n))
            return n >= 0 && n <= 127 ? std::optional<int> (n) : std::nullopt;
        const auto name = readNoteName (text, true);
        if (! name)
            return std::nullopt;
        int octave = 0;
        if (! parseInt (text.substr (name->second), octave) || octave < -1 || octave > 9)
            return std::nullopt;
        const int pitch = (octave + 1) * 12 + name->first;
        return pitch >= 0 && pitch <= 127 ? std::optional<int> (pitch) : std::nullopt;
    }

    std::string pitchName (int pitch)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return std::string (names[theory::wrap12 (pitch)]) + std::to_string (pitch / 12 - 1);
    }

    std::optional<theory::Chord> parseChord (std::string_view text)
    {
        text = trim (text);
        if (text.empty() || text.size() > 24)
            return std::nullopt;
        std::string_view bassText;
        if (const auto slash = text.rfind ('/'); slash != std::string_view::npos)
        {
            bassText = text.substr (slash + 1);
            text = text.substr (0, slash);
        }
        // Primero español (Do, Re...); si el resto no es un sufijo válido, se prueba la letra inglesa
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            const auto root = readNoteName (text, attempt == 0);
            if (! root)
                continue;
            const auto type = chordTypeForSuffix (text.substr (root->second));
            if (! type || *type < 0)
                continue;
            theory::Chord chord { theory::wrap12 (root->first), *type, -1 };
            if (! bassText.empty())
            {
                const auto bass = readNoteName (bassText, true);
                if (! bass || bass->second != bassText.size())
                    return std::nullopt;
                if (theory::wrap12 (bass->first) != chord.root)
                    chord.bass = theory::wrap12 (bass->first);
            }
            return chord;
        }
        return std::nullopt;
    }

    double Progression::lengthBeats() const noexcept
    {
        double t = 0.0;
        for (const auto& s : spans)
            t += s.beats;
        return t;
    }

    Progression parseProgression (std::string_view text, int beatsPerBar)
    {
        Progression result;
        beatsPerBar = std::clamp (beatsPerBar, 1, 16);

        // Palabras (las barras de compás también son palabras)
        std::vector<std::string> tokens;
        std::string current;
        auto flushWord = [&]
        {
            if (! current.empty())
                tokens.push_back (current);
            current.clear();
        };
        for (char c : text)
        {
            if (std::isspace (static_cast<unsigned char> (c)) || c == ',')
                flushWord();
            else if (c == '|')
            {
                flushWord();
                tokens.emplace_back ("|");
            }
            else
                current += c;
        }
        flushWord();
        if (tokens.empty())
        {
            result.error = "No hay acordes.";
            return result;
        }
        const bool bars = std::find (tokens.begin(), tokens.end(), "|") != tokens.end();

        struct Item { ChordSpan span; bool explicitBeats = false; };
        std::vector<Item> bar;
        std::optional<ChordSpan> previous;

        auto parseToken = [&] (const std::string& token, Item& item) -> bool
        {
            std::string_view chordText = token;
            if (const auto colon = chordText.rfind (':'); colon != std::string_view::npos)
            {
                double beats = 0.0;
                if (! parseDouble (chordText.substr (colon + 1), beats) || beats <= 0.0 || beats > 64.0)
                {
                    result.error = "Pulsos no válidos en «" + token + "» (de 0 a 64).";
                    return false;
                }
                item.span.beats = beats;
                item.explicitBeats = true;
                chordText = chordText.substr (0, colon);
            }
            const auto upper = [&]
            {
                std::string s;
                for (char c : chordText)
                    if (c != '.')
                        s += static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
                return s;
            }();
            if (upper == "NC" || upper == "X")
            {
                item.span.rest = true;
                return true;
            }
            if (chordText == "%")
            {
                if (! previous)
                {
                    result.error = "«%» repite el acorde anterior, pero no hay ninguno antes.";
                    return false;
                }
                item.span.chord = previous->chord;
                item.span.rest = previous->rest;
                return true;
            }
            const auto chord = parseChord (chordText);
            if (! chord)
            {
                result.error = "No se entiende el acorde «" + std::string (chordText) + "».";
                return false;
            }
            item.span.chord = *chord;
            return true;
        };

        auto flushBar = [&]() -> bool
        {
            if (bar.empty())
                return true;
            double used = 0.0;
            int implicitCount = 0;
            for (const auto& it : bar)
            {
                if (it.explicitBeats)
                    used += it.span.beats;
                else
                    ++implicitCount;
            }
            if (implicitCount > 0)
            {
                const double each = (beatsPerBar - used) / implicitCount;
                if (each <= eps)
                {
                    result.error = "Un compás tiene más pulsos de los que caben (" + std::to_string (beatsPerBar) + ").";
                    return false;
                }
                for (auto& it : bar)
                    if (! it.explicitBeats)
                        it.span.beats = each;
            }
            else if (std::abs (used - beatsPerBar) > eps)
            {
                result.error = "Los pulsos de un compás no suman " + std::to_string (beatsPerBar) + ".";
                return false;
            }
            for (const auto& it : bar)
                result.spans.push_back (it.span);
            bar.clear();
            return true;
        };

        for (const auto& token : tokens)
        {
            if (token == "|")
            {
                if (! flushBar())
                    return result;
                continue;
            }
            Item item;
            item.span.beats = beatsPerBar;
            if (! parseToken (token, item))
                return result;
            previous = item.span;
            if (bars)
                bar.push_back (item);
            else
                result.spans.push_back (item.span);
            if (result.spans.size() + bar.size() > 4096)
            {
                result.error = "Demasiados acordes (como mucho 4096).";
                return result;
            }
        }
        if (! flushBar())
            return result;
        if (result.spans.empty())
            result.error = "No hay acordes.";
        return result;
    }

    // =====================================================================================
    const std::vector<StyleInfo>& chordStyles()
    {
        static const std::vector<StyleInfo> list = {
            { "block",     "Acorde entero al principio de cada cambio, casi todo lo que dura." },
            { "pad",       "Acordes ligados y suaves, para colchones de cuerdas o sintetizador." },
            { "pulse",     "El acorde en corcheas, con acento en cada pulso (pop, rock)." },
            { "offbeat",   "Golpes cortos a contratiempo (reggae, ska)." },
            { "arpeggio",  "Arpegio ascendente en corcheas." },
            { "arpeggio_updown", "Arpegio que sube y baja en corcheas." },
            { "strum",     "Rasgueo de guitarra: abajo, abajo-arriba, arriba, abajo-arriba." },
            { "ballad",    "Piano de balada: bajo y quinta en la izquierda, acorde en la derecha." },
        };
        return list;
    }

    std::optional<ChordStyle> chordStyleFromId (std::string_view id)
    {
        static const ChordStyle styles[] = { ChordStyle::block, ChordStyle::pad, ChordStyle::pulse, ChordStyle::offbeat,
                                             ChordStyle::arpeggio, ChordStyle::arpeggioUpDown, ChordStyle::strum, ChordStyle::ballad };
        const auto& list = chordStyles();
        for (size_t i = 0; i < list.size(); ++i)
            if (id == list[i].id)
                return styles[i];
        return std::nullopt;
    }

    std::vector<Note> chordNotes (const std::vector<ChordSpan>& spans, const ChordOptions& o)
    {
        std::vector<Note> out;
        const int centre = std::clamp (o.centre, 36, 96);
        const int bpb = std::clamp (o.beatsPerBar, 1, 16);
        const auto starts = spanStarts (spans);

        // Voces de cada acorde con enlace (los silencios no cambian la anterior)
        std::vector<std::vector<int>> voicings (spans.size());
        std::vector<int> previous;
        for (size_t i = 0; i < spans.size(); ++i)
            if (! spans[i].rest)
            {
                voicings[i] = voiceLead (spans[i].chord, previous, centre);
                previous = voicings[i];
            }

        auto bassFor = [&] (size_t i)
        {
            int p = 36 + theory::wrap12 (bassPitchClass (spans[i].chord) - 36);
            while (! voicings[i].empty() && p >= voicings[i].front())
                p -= 12;
            return p;
        };

        const double stagger = 0.012 * std::max (20.0, o.bpm) / 60.0;   // 12 ms entre cuerdas

        for (size_t i = 0; i < spans.size(); ++i)
        {
            if (spans[i].rest || voicings[i].empty())
                continue;
            const double from = starts[i], to = from + spans[i].beats;
            const auto& v = voicings[i];
            const int vel = o.velocity;

            if (o.withBass && o.style != ChordStyle::ballad)
                add (out, from, spans[i].beats - (o.style == ChordStyle::pad ? 0.0 : 0.05), bassFor (i),
                     o.style == ChordStyle::pad ? clampVelocity (vel * 0.8) : vel);

            switch (o.style)
            {
                case ChordStyle::block:
                    for (int p : v)
                        add (out, from, std::max (0.1, spans[i].beats - 0.05), p, vel);
                    break;

                case ChordStyle::pad:
                    for (int p : v)
                        add (out, from, spans[i].beats, p, clampVelocity (vel * 0.8));
                    break;

                case ChordStyle::pulse:
                {
                    for (double t : eventsIn (from, to, 0.5))
                    {
                        const bool onBeat = std::abs (t - std::round (t)) < eps;
                        for (int p : v)
                            add (out, t, std::min (0.45, to - t - 0.02), p, onBeat ? vel : clampVelocity (vel * 0.82));
                    }
                    break;
                }

                case ChordStyle::offbeat:
                {
                    for (double t : eventsIn (from, to, 1.0, 0.5))
                        if (std::abs (t - std::floor (t) - 0.5) < eps)
                            for (int p : v)
                                add (out, t, std::min (0.3, to - t - 0.02), p, vel);
                    break;
                }

                case ChordStyle::arpeggio:
                case ChordStyle::arpeggioUpDown:
                {
                    std::vector<int> up = v;
                    up.push_back (v.front() + 12);
                    std::vector<int> pattern = up;
                    if (o.style == ChordStyle::arpeggioUpDown && up.size() > 2)
                        for (size_t k = up.size() - 2; k >= 1; --k)
                            pattern.push_back (up[k]);
                    int index = 0;
                    for (double t : eventsIn (from, to, 0.5))
                    {
                        const int p = pattern[static_cast<size_t> (index++) % pattern.size()];
                        add (out, t, std::min (0.48, to - t - 0.02), p, index == 1 ? vel : clampVelocity (vel * 0.88));
                    }
                    break;
                }

                case ChordStyle::strum:
                {
                    // Golpes de cada compás: abajo en 1, abajo-arriba en 2, arriba en el "y" de 3, abajo-arriba en 4
                    struct Stroke { double at; bool down; };
                    std::vector<Stroke> strokes;
                    const double firstBar = std::floor (from / bpb + eps) * bpb;
                    for (double barStart = firstBar; barStart < to - eps; barStart += bpb)
                        for (int b = 0; b < bpb; ++b)
                        {
                            const bool skipDown = bpb == 4 && b == 2;
                            if (! skipDown)
                                strokes.push_back ({ barStart + b, true });
                            if (b >= 1)
                                strokes.push_back ({ barStart + b + 0.5, false });
                        }
                    std::vector<Stroke> inside;
                    bool startCovered = false;
                    for (const auto& s : strokes)
                        if (s.at >= from - eps && s.at < to - eps)
                        {
                            startCovered = startCovered || std::abs (s.at - from) < eps;
                            inside.push_back (s);
                        }
                    if (! startCovered)
                        inside.insert (inside.begin(), { from, true });
                    else if (std::abs (inside.front().at - from) < eps)
                        inside.front().down = true;   // al cambiar de acorde se golpea hacia abajo
                    for (size_t k = 0; k < inside.size(); ++k)
                    {
                        const double t = inside[k].at;
                        const double next = k + 1 < inside.size() ? inside[k + 1].at : to;
                        const double length = std::max (0.1, next - t - 0.02);
                        if (inside[k].down)
                        {
                            for (size_t n = 0; n < v.size(); ++n)
                                add (out, t + static_cast<double> (n) * stagger, length - static_cast<double> (n) * stagger, v[n],
                                     std::abs (t - std::round (t)) < eps ? vel : clampVelocity (vel * 0.85));
                        }
                        else
                        {
                            const size_t count = std::min<size_t> (3, v.size());
                            for (size_t n = 0; n < count; ++n)
                                add (out, t + static_cast<double> (n) * stagger, length - static_cast<double> (n) * stagger,
                                     v[v.size() - 1 - n], clampVelocity (vel * 0.72));
                        }
                    }
                    break;
                }

                case ChordStyle::ballad:
                {
                    // Trozos del acorde dentro de cada compás
                    const int root = bassFor (i);
                    const int fifthPc = theory::wrap12 (spans[i].chord.root + 7);
                    const int fifth = root + 1 + theory::wrap12 (fifthPc - (root + 1));
                    std::vector<double> cuts = eventsIn (from, to, bpb);
                    cuts.push_back (to);
                    for (size_t k = 0; k + 1 < cuts.size(); ++k)
                    {
                        const double a = cuts[k], b = cuts[k + 1], len = b - a;
                        add (out, a, std::min (2.0, len) - 0.05, root, vel);
                        if (len > 2.0 + eps)
                            add (out, a + 2.0, len - 2.0 - 0.05, fifth, clampVelocity (vel * 0.8));
                        const bool restrike = len >= 3.0 - eps;
                        for (int p : v)
                        {
                            add (out, a, (restrike ? 2.0 : len) - 0.05, p, clampVelocity (vel * 0.9));
                            if (restrike)
                                add (out, a + 2.0, len - 2.0 - 0.05, p, clampVelocity (vel * 0.7));
                        }
                    }
                    break;
                }
            }
        }
        normalise (out);
        return out;
    }

    // =====================================================================================
    const std::vector<StyleInfo>& bassStyles()
    {
        static const std::vector<StyleInfo> list = {
            { "whole",      "La fundamental mantenida mientras dura el acorde." },
            { "root",       "La fundamental en cada pulso (negras)." },
            { "eighths",    "La fundamental en corcheas (rock, pop con empuje)." },
            { "root_fifth", "Fundamental y quinta alternando cada medio compás (country, balada)." },
            { "octaves",    "Corcheas saltando de octava (disco, funk)." },
            { "walking",    "Bajo caminante en negras con nota de paso hacia el acorde siguiente (jazz, blues)." },
            { "syncopated", "Ritmo 3+3+2 en corcheas (pop, reguetón, latino)." },
        };
        return list;
    }

    std::optional<BassStyle> bassStyleFromId (std::string_view id)
    {
        static const BassStyle styles[] = { BassStyle::whole, BassStyle::root, BassStyle::eighths, BassStyle::rootFifth,
                                            BassStyle::octaves, BassStyle::walking, BassStyle::syncopated };
        const auto& list = bassStyles();
        for (size_t i = 0; i < list.size(); ++i)
            if (id == list[i].id)
                return styles[i];
        return std::nullopt;
    }

    std::vector<Note> bassNotes (const std::vector<ChordSpan>& spans, const BassOptions& o)
    {
        std::vector<Note> out;
        const int lowest = std::clamp (o.lowest, 12, 72);
        const int bpb = std::clamp (o.beatsPerBar, 1, 16);
        const int vel = o.velocity;
        const auto starts = spanStarts (spans);

        auto pitchIn = [lowest] (int pc) { return lowest + theory::wrap12 (pc - lowest); };
        int walkPrevious = -1;

        for (size_t i = 0; i < spans.size(); ++i)
        {
            if (spans[i].rest)
                continue;
            const auto& chord = spans[i].chord;
            const double from = starts[i], to = from + spans[i].beats;
            const int root = pitchIn (bassPitchClass (chord));
            const int chordRoot = pitchIn (chord.root);
            int fifth = chordRoot + 7;
            if (fifth > lowest + 16)
                fifth -= 12;

            auto lengthTo = [&] (const std::vector<double>& ev, size_t k, double gap)
            {
                const double next = k + 1 < ev.size() ? ev[k + 1] : to;
                return std::max (0.1, next - ev[k] - gap);
            };

            switch (o.style)
            {
                case BassStyle::whole:
                    add (out, from, std::max (0.1, spans[i].beats - 0.05), root, vel);
                    break;

                case BassStyle::root:
                {
                    const auto ev = eventsIn (from, to, 1.0);
                    for (size_t k = 0; k < ev.size(); ++k)
                        add (out, ev[k], lengthTo (ev, k, 0.08), root, k == 0 ? vel : clampVelocity (vel * 0.9));
                    break;
                }

                case BassStyle::eighths:
                {
                    const auto ev = eventsIn (from, to, 0.5);
                    for (size_t k = 0; k < ev.size(); ++k)
                    {
                        const bool onBeat = std::abs (ev[k] - std::round (ev[k])) < eps;
                        add (out, ev[k], lengthTo (ev, k, 0.06), root, onBeat ? vel : clampVelocity (vel * 0.85));
                    }
                    break;
                }

                case BassStyle::rootFifth:
                {
                    const double half = bpb % 2 == 0 ? bpb / 2.0 : 1.0;
                    const auto ev = eventsIn (from, to, half);
                    for (size_t k = 0; k < ev.size(); ++k)
                        add (out, ev[k], lengthTo (ev, k, 0.06), k % 2 == 0 ? root : fifth, vel);
                    break;
                }

                case BassStyle::octaves:
                {
                    const auto ev = eventsIn (from, to, 0.5);
                    for (size_t k = 0; k < ev.size(); ++k)
                    {
                        const bool onBeat = std::abs (ev[k] - std::round (ev[k])) < eps;
                        add (out, ev[k], lengthTo (ev, k, 0.06), onBeat ? root : root + 12, onBeat ? vel : clampVelocity (vel * 0.9));
                    }
                    break;
                }

                case BassStyle::walking:
                {
                    // Cada fundamental en la octava más cercana a la anterior (sin salir del registro)
                    auto nearest = [lowest] (int pc, int reference)
                    {
                        int best = lowest + theory::wrap12 (pc - lowest);
                        for (int p = best; p <= lowest + 17; p += 12)
                            if (std::abs (p - reference) < std::abs (best - reference))
                                best = p;
                        return best;
                    };
                    const int walkRoot = walkPrevious < 0 ? root : nearest (bassPitchClass (chord), walkPrevious);
                    walkPrevious = walkRoot;
                    const int walkChordRoot = nearest (chord.root, walkRoot);
                    const auto ev = eventsIn (from, to, 1.0);
                    const auto& type = theory::chordTypes()[static_cast<size_t> (std::max (0, chord.type))];
                    std::vector<int> tones;
                    for (size_t k = 1; k < type.intervals.size(); ++k)
                        if (type.intervals[k] < 12)
                            tones.push_back (walkChordRoot + type.intervals[k]);
                    if (tones.empty())
                        tones.push_back (walkChordRoot + 7);
                    // Nota de paso: un semitono por debajo (o por encima) de la fundamental siguiente
                    int approach = walkChordRoot + 7;
                    for (size_t j = i + 1; j < spans.size(); ++j)
                        if (! spans[j].rest)
                        {
                            const int next = nearest (bassPitchClass (spans[j].chord), walkRoot);
                            approach = next > walkRoot ? next - 1 : next + 1;
                            break;
                        }
                    for (size_t k = 0; k < ev.size(); ++k)
                    {
                        int p = walkRoot;
                        if (k > 0 && k + 1 == ev.size())
                            p = approach;
                        else if (k > 0)
                            p = tones[(k - 1) % tones.size()];
                        add (out, ev[k], lengthTo (ev, k, 0.1), p, k == 0 ? vel : clampVelocity (vel * 0.88));
                    }
                    break;
                }

                case BassStyle::syncopated:
                {
                    // 3 + 3 + 2 corcheas en cada compás de 4 (en otros compases, cada pulso y medio)
                    std::vector<double> ev { from };
                    const double firstBar = std::floor (from / bpb + eps) * bpb;
                    for (double barStart = firstBar; barStart < to - eps; barStart += bpb)
                        for (double offset = 0.0; offset < bpb - eps; offset += 1.5)
                        {
                            const double t = barStart + offset;
                            if (t > from + eps && t < to - eps)
                                ev.push_back (t);
                        }
                    for (size_t k = 0; k < ev.size(); ++k)
                        add (out, ev[k], lengthTo (ev, k, 0.08), root, k == 0 ? vel : clampVelocity (vel * 0.9));
                    break;
                }
            }
        }
        normalise (out);
        return out;
    }

    // =====================================================================================
    const std::vector<DrumName>& drumNames()
    {
        static const std::vector<DrumName> list = {
            { "kick", "bombo", 36 }, { "kick2", "bombo2", 35 }, { "snare", "caja", 38 }, { "rim", "aro", 37 },
            { "clap", "palmas", 39 }, { "snare2", "caja2", 40 }, { "hihat", "charles", 42 }, { "pedal_hat", "pedal", 44 },
            { "open_hat", "charles_abierto", 46 }, { "crash", "crash", 49 }, { "crash2", "crash2", 57 }, { "ride", "ride", 51 },
            { "ride_bell", "campana_ride", 53 }, { "splash", "splash", 55 }, { "china", "china", 52 },
            { "tom_high", "tom_agudo", 50 }, { "tom_mid", "tom_medio", 47 }, { "tom_low", "tom_grave", 45 }, { "floor_tom", "timbal_base", 43 },
            { "tambourine", "pandereta", 54 }, { "cowbell", "cencerro", 56 }, { "shaker", "shaker", 70 }, { "claves", "claves", 75 },
            { "conga_high", "conga_aguda", 62 }, { "conga_low", "conga_grave", 64 }, { "bongo_high", "bongo_agudo", 60 }, { "bongo_low", "bongo_grave", 61 },
            { "timbale_high", "timbal_agudo", 65 }, { "timbale_low", "timbal_grave", 66 }, { "guiro", "guiro", 73 }, { "triangle", "triangulo", 81 },
        };
        return list;
    }

    std::optional<int> drumNoteFromName (std::string_view name)
    {
        name = trim (name);
        if (int n = 0; parseInt (name, n))
            return n >= 0 && n <= 127 ? std::optional<int> (n) : std::nullopt;
        const auto wanted = library::normaliseForSearch (name);
        for (const auto& d : drumNames())
            if (wanted == d.name || wanted == d.spanish)
                return d.note;
        // Sinónimos habituales
        static const std::pair<const char*, int> extra[] = {
            { "bd", 36 }, { "sd", 38 }, { "hh", 42 }, { "hat", 42 }, { "closed_hat", 42 }, { "oh", 46 }, { "open_hihat", 46 },
            { "hihat_open", 46 }, { "cymbal", 49 }, { "rimshot", 37 }, { "sidestick", 37 }, { "palma", 39 }, { "redoblante", 38 },
        };
        for (const auto& [n, note] : extra)
            if (wanted == n)
                return note;
        return std::nullopt;
    }

    DrumResult drumNotes (const DrumPattern& pattern, const DrumOptions& options)
    {
        DrumResult r;
        const int spb = pattern.stepsPerBeat;
        if (spb != 1 && spb != 2 && spb != 3 && spb != 4 && spb != 6 && spb != 8)
        {
            r.error = "Los pasos por pulso tienen que ser 1, 2, 3, 4, 6 u 8.";
            return r;
        }
        const int bpb = std::clamp (options.beatsPerBar, 1, 16);
        const int bars = options.bars;
        if (bars < 1 || bars > 512)
        {
            r.error = "Los compases tienen que estar entre 1 y 512.";
            return r;
        }
        if (pattern.lines.empty() || pattern.lines.size() > 24)
        {
            r.error = "El patrón necesita de 1 a 24 líneas.";
            return r;
        }
        const int stepsPerBar = spb * bpb;
        std::vector<std::pair<int, std::string>> lines;
        size_t length = 0;
        for (const auto& line : pattern.lines)
        {
            std::string steps;
            for (char c : line.steps)
            {
                if (c == ' ' || c == '|')
                    continue;
                if (c != 'x' && c != 'X' && c != 'o' && c != '.' && c != '-')
                {
                    r.error = std::string ("Carácter no válido en un patrón: '") + c + "' (usa x, X, o, . o -).";
                    return r;
                }
                steps += c;
            }
            if (line.note < 0 || line.note > 127)
            {
                r.error = "Nota de batería fuera de 0..127.";
                return r;
            }
            if (steps.empty() || steps.size() % static_cast<size_t> (stepsPerBar) != 0)
            {
                r.error = "Cada línea tiene que tener compases enteros: múltiplo de " + std::to_string (stepsPerBar)
                          + " pasos (" + std::to_string (bpb) + " pulsos × " + std::to_string (spb) + " pasos); una tiene "
                          + std::to_string (steps.size()) + ".";
                return r;
            }
            if (length != 0 && steps.size() != length)
            {
                r.error = "Todas las líneas del patrón tienen que durar lo mismo.";
                return r;
            }
            length = steps.size();
            lines.emplace_back (line.note, steps);
        }
        r.patternBars = static_cast<int> (length) / stepsPerBar;
        if (r.patternBars > 16)
        {
            r.error = "El patrón puede durar como mucho 16 compases.";
            return r;
        }

        const double stepLen = 1.0 / spb;
        const int swing = std::clamp (pattern.swing, 50, 75);
        auto stepTime = [&] (int step)
        {
            double t = step * stepLen;
            if (swing > 50 && spb % 2 == 0 && step % 2 == 1)
                t += (swing - 50.0) / 50.0 * stepLen;
            return t;
        };

        for (int bar = 0; bar < bars; ++bar)
        {
            const int patternBar = bar % r.patternBars;
            for (const auto& [note, steps] : lines)
                for (int s = 0; s < stepsPerBar; ++s)
                {
                    const char c = steps[static_cast<size_t> (patternBar * stepsPerBar + s)];
                    const int vel = c == 'X' ? 127 : c == 'x' ? 100 : c == 'o' ? 50 : 0;
                    if (vel > 0)
                        r.notes.push_back ({ bar * bpb + stepTime (s), stepLen * 0.9, note, vel });
                }
        }

        const double total = static_cast<double> (bars * bpb);
        if (options.fill && bpb >= 2)
        {
            const double fillBeats = bpb >= 3 ? 2.0 : 1.0;
            const double fillStart = total - fillBeats;
            // Fuera lo que no sea bombo en el redoble
            r.notes.erase (std::remove_if (r.notes.begin(), r.notes.end(), [&] (const Note& n)
                           { return n.start >= fillStart - eps && ! (n.pitch == 36 || n.pitch == 35); }),
                           r.notes.end());
            static const int twoBeats[] = { 38, 38, 38, 38, 50, 50, 47, 43 };
            static const int oneBeat[] = { 38, 50, 47, 43 };
            const int count = static_cast<int> (fillBeats * 4);
            for (int k = 0; k < count; ++k)
            {
                const int note = fillBeats > 1.5 ? twoBeats[k] : oneBeat[k];
                const int vel = 70 + (50 * k) / std::max (1, count - 1);
                r.notes.push_back ({ fillStart + k * 0.25, 0.22, note, vel });
            }
        }
        if (options.crashFirst)
        {
            r.notes.erase (std::remove_if (r.notes.begin(), r.notes.end(), [] (const Note& n)
                           { return n.start < eps && (n.pitch == 42 || n.pitch == 44 || n.pitch == 46); }),
                           r.notes.end());
            r.notes.push_back ({ 0.0, 0.9, 49, 120 });
        }
        normalise (r.notes);
        return r;
    }

    std::optional<DrumPattern> drumPatternFromPreset (std::string_view name, int* beatsPerBar, std::string* exactName)
    {
        const auto wanted = library::normaliseForSearch (trim (name));
        if (wanted.empty())
            return std::nullopt;
        const drums::RhythmPreset* found = nullptr;
        for (const auto& p : drums::rhythmPresets())
            if (library::normaliseForSearch (p.name) == wanted)
                found = &p;
        if (found == nullptr)
        {
            int matches = 0;
            for (const auto& p : drums::rhythmPresets())
                if (library::normaliseForSearch (p.name).find (wanted) != std::string::npos)
                {
                    found = &p;
                    ++matches;
                }
            if (matches != 1)
                return std::nullopt;
        }
        DrumPattern pattern;
        pattern.stepsPerBeat = found->shape.stepsPerBeat;
        pattern.swing = found->shape.swing;
        for (const auto& [note, steps] : found->lines)
            pattern.lines.push_back ({ note, steps });
        if (beatsPerBar != nullptr)
            *beatsPerBar = found->shape.beatsPerBar;
        if (exactName != nullptr)
            *exactName = found->name;
        return pattern;
    }

    // =====================================================================================
    void humanize (std::vector<Note>& notes, double amount, std::uint32_t seed, bool timing, const BarGrid& bars)
    {
        amount = std::clamp (amount, 0.0, 1.0);
        if (amount <= 0.0)
            return;
        std::mt19937 rng (seed);
        std::uniform_real_distribution<double> unit (-1.0, 1.0);
        for (auto& n : notes)
        {
            n.velocity = clampVelocity (n.velocity + unit (rng) * 12.0 * amount);
            if (timing)
            {
                const double shift = unit (rng) * 0.02 * amount;
                const double original = n.start;
                n.start = std::max (0.0, n.start + shift);
                // Sin salir de su compás: adelantada unas milésimas a la barra, se perdería al copiar compases
                if (bars)
                {
                    const auto [from, to] = bars (original);
                    if (n.start < from)
                        n.start = original + std::abs (shift);
                    if (n.start >= to - 1.0e-3)
                        n.start = original;
                }
            }
        }
        normalise (notes);
    }

    int applyFeel (std::vector<Note>& notes, const FeelOptions& o, const BarGrid& bars,
                   const std::function<double (double)>& beatsPerMs, const std::function<bool (const Note&)>& touch)
    {
        normalise (notes);
        std::mt19937 rng (o.seed);
        std::uniform_real_distribution<double> unit (-1.0, 1.0);
        const int slotsPerBeat = std::max (1, o.slotsPerBeat);
        int rescued = 0;
        std::vector<double> settled;                    // dónde estaba cada nota antes de las variaciones
        settled.reserve (notes.size());
        for (auto& n : notes)
        {
            settled.push_back (n.start);
            // Los dos números se sacan siempre: excluir un instrumento no cambia lo que les toca a los demás
            const double timing = unit (rng), force = unit (rng);
            if (touch && ! touch (n))
                continue;
            const double scale = beatsPerMs (n.start);
            auto [from, to] = bars (n.start);
            // (salvo que en la barra ya esté esa misma tecla: serían dos a la vez y se perdería una)
            const auto alreadyThere = [&notes, bar = to, &n] (double margin)
            {
                return std::any_of (notes.begin(), notes.end(), [&] (const Note& other)
                                    { return other.pitch == n.pitch && std::abs (other.start - bar) <= margin; });
            };
            if (o.earlyMs > 0.0 && to - n.start <= o.earlyMs * scale && ! alreadyThere (1.0e-3))
            {
                n.length = std::max (0.01, n.length - (to - n.start));
                n.start = to;
                std::tie (from, to) = bars (n.start + 1.0e-6);
                ++rescued;
                settled.back() = n.start;
            }
            const double last = std::max (n.start, to - scale);         // lo más tarde: un milisegundo antes de la barra
            double at = n.start;
            if (! o.slotOffsetsMs.empty())
            {
                const auto slots = static_cast<int> (std::lround ((to - from) * slotsPerBeat));
                // Con swing 75 la casilla par llega a mitad de camino de la siguiente: sigue siendo la suya
                const auto slot = static_cast<int> (std::floor ((n.start - from) * slotsPerBeat + 0.45)) % std::max (1, slots) + 1;
                if (const auto found = o.slotOffsetsMs.find (slot); found != o.slotOffsetsMs.end())
                    at = std::clamp (at + found->second * scale, from, last);
            }
            if (o.timingMs > 0.0)
            {
                const double shift = timing * o.timingMs * scale;
                double moved = at + shift;
                if (moved < from)
                    moved = at - shift;                                  // hacia el otro lado: no se amontonan en la barra
                at = std::clamp (moved, from, last);
            }
            n.start = at;
            if (o.velocity > 0)
                n.velocity = clampVelocity (n.velocity + force * o.velocity);
        }
        // La misma tecla dos veces seguidas: ni a la vez (una se perdería) ni la primera tapando a la segunda
        std::vector<std::size_t> order (notes.size());
        std::iota (order.begin(), order.end(), std::size_t { 0 });
        const auto sortByPitch = [&]
        {
            std::stable_sort (order.begin(), order.end(), [&notes] (std::size_t a, std::size_t b)
                              { return std::pair (notes[a].pitch, notes[a].start) < std::pair (notes[b].pitch, notes[b].start); });
        };
        for (bool clash = true; clash;)
        {
            clash = false;
            sortByPitch();
            for (std::size_t k = 1; k < order.size(); ++k)
            {
                auto& a = notes[order[k - 1]];
                auto& b = notes[order[k]];
                if (a.pitch != b.pitch || b.start - a.start > 1.0e-3)
                    continue;
                for (const auto i : { order[k - 1], order[k] })
                    if (std::abs (notes[i].start - settled[i]) > 0.0)
                    {
                        notes[i].start = settled[i];
                        clash = true;
                    }
            }
        }
        for (std::size_t k = 1; k < order.size(); ++k)
        {
            auto& a = notes[order[k - 1]];
            const auto& b = notes[order[k]];
            if (a.pitch == b.pitch && a.start + a.length > b.start && settled[order[k - 1]] + a.length <= settled[order[k]] + 1.0e-6)
                a.length = std::max (0.01, b.start - a.start);
        }
        std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
        return rescued;
    }
}
