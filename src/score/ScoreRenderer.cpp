#include "score/ScoreRenderer.h"
#include "i18n/I18n.h"

#include "AmtBinaryData.h"
#include "score/PdfWriter.h"
#include "ui/AmtLookAndFeel.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace amt::score
{
    namespace
    {
        // --- Glifos SMuFL --------------------------------------------------------------------
        namespace G
        {
            constexpr juce::juce_wchar gClef = 0xE050, gClef8vb = 0xE052, cClef = 0xE05C, fClef = 0xE062;
            constexpr juce::juce_wchar percussionClef = 0xE069, tabClef6 = 0xE06D, tabClef4 = 0xE06E;
            constexpr juce::juce_wchar timeSig0 = 0xE080;
            constexpr juce::juce_wchar headWhole = 0xE0A2, headHalf = 0xE0A3, headBlack = 0xE0A4;
            constexpr juce::juce_wchar xWhole = 0xE0A7, xHalf = 0xE0A8, xBlack = 0xE0A9;
            constexpr juce::juce_wchar dot = 0xE1E7;
            constexpr juce::juce_wchar flatSign = 0xE260, naturalSign = 0xE261, sharpSign = 0xE262, doubleSharp = 0xE263, doubleFlat = 0xE264;
            constexpr juce::juce_wchar flagUp[4]   = { 0xE240, 0xE242, 0xE244, 0xE246 };
            constexpr juce::juce_wchar flagDown[4] = { 0xE241, 0xE243, 0xE245, 0xE247 };
            constexpr juce::juce_wchar rests[7] = { 0xE4E3, 0xE4E4, 0xE4E5, 0xE4E6, 0xE4E7, 0xE4E8, 0xE4E9 };
            constexpr juce::juce_wchar tuplet0 = 0xE880;
        }

        class Glyphs
        {
        public:
            static Glyphs& get()
            {
                static Glyphs instance;
                return instance;
            }

            /** Trazado del glifo en espacios de pentagrama, con el origen en su línea base. */
            const juce::Path& path (juce::juce_wchar c)
            {
                const juce::ScopedLock sl (lock);
                auto it = cache.find (c);
                if (it != cache.end())
                    return it->second;
                juce::Path p;
                if (typeface != nullptr)
                {
                    juce::GlyphArrangement ga;
                    ga.addLineOfText (font, juce::String::charToString (c), 0.0f, 0.0f);
                    ga.createPath (p);
                    p.applyTransform (juce::AffineTransform::scale (1.0f / unit));
                }
                return cache.emplace (c, std::move (p)).first->second;
            }

            float width (juce::juce_wchar c) { return path (c).getBounds().getRight(); }

        private:
            Glyphs()
            {
                typeface = juce::Typeface::createSystemTypefaceFor (AmtBinary::Bravura_otf, AmtBinary::Bravura_otfSize);
                if (typeface != nullptr)
                {
                    font = juce::Font (juce::FontOptions (typeface).withHeight (100.0f));
                    // La cabeza negra mide exactamente un espacio de alto (SMuFL)
                    juce::GlyphArrangement ga;
                    ga.addLineOfText (font, juce::String::charToString (G::headBlack), 0.0f, 0.0f);
                    juce::Path p;
                    ga.createPath (p);
                    const float h = p.getBounds().getHeight();
                    unit = h > 0.0f ? h : 25.0f;
                }
            }

            juce::CriticalSection lock;
            juce::Typeface::Ptr typeface;
            juce::Font font { juce::FontOptions() };
            float unit = 25.0f;
            std::map<juce::juce_wchar, juce::Path> cache;
        };

        void glyph (juce::Graphics& g, juce::juce_wchar c, float x, float y, float sp)
        {
            g.fillPath (Glyphs::get().path (c), juce::AffineTransform::scale (sp).translated (x, y));
        }

        float glyphWidth (juce::juce_wchar c, float sp) { return Glyphs::get().width (c) * sp; }

        // --- Texto como trazado --------------------------------------------------------------
        juce::Path textPath (const juce::String& text, const juce::Font& font, float x, float baseline, juce::Justification just)
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (font, text, 0.0f, 0.0f);
            juce::Path p;
            ga.createPath (p);
            const auto b = ga.getBoundingBox (0, -1, true);
            float dx = x - b.getX();
            if (just.testFlags (juce::Justification::horizontallyCentred))
                dx = x - b.getCentreX();
            else if (just.testFlags (juce::Justification::right))
                dx = x - b.getRight();
            p.applyTransform (juce::AffineTransform::translation (dx, baseline));
            return p;
        }

        float textWidth (const juce::String& text, const juce::Font& font)
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (font, text, 0.0f, 0.0f);
            return ga.getBoundingBox (0, -1, true).getWidth();
        }

        void text (juce::Graphics& g, const juce::String& t, const juce::Font& font, float x, float baseline,
                   juce::Justification just = juce::Justification::left)
        {
            if (t.isNotEmpty())
                g.fillPath (textPath (t, font, x, baseline, just));
        }

        juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

        // --- Medidas (en espacios) ------------------------------------------------------------
        constexpr float staffLine = 0.13f;
        constexpr float stemThick = 0.12f;
        constexpr float ledgerThick = 0.16f;
        constexpr float beamThick = 0.5f;
        constexpr float stemLength = 3.5f;
        constexpr float tabGap = 1.5f;

        float staffAbove (const Part& p) { return p.kind == StaffKind::tablature ? 3.0f : 4.5f; }
        float staffBelow (const Part& p) { return p.kind == StaffKind::tablature ? 6.0f : 4.0f; }
        int staffLines (const Part& p) { return p.kind == StaffKind::tablature ? std::max (2, static_cast<int> (p.tuning.size())) : 5; }
        float staffLineGap (const Part& p, float sp) { return p.kind == StaffKind::tablature ? sp * tabGap : sp; }

        float keyWidth (int fifths, float sp) { return fifths == 0 ? 0.0f : (static_cast<float> (std::abs (fifths)) * 1.0f + 0.8f) * sp; }

        juce::String digits (int v) { return juce::String (v); }

        float timeSigWidth (const MeasureInfo& m, float sp)
        {
            const auto num = digits (m.beats), den = digits (m.beatType);
            float w = 0.0f;
            for (const auto& s : { num, den })
            {
                float sw = 0.0f;
                for (auto c : s)
                    sw += glyphWidth (static_cast<juce::juce_wchar> (G::timeSig0 + (c - '0')), sp);
                w = std::max (w, sw);
            }
            return w + 1.2f * sp;
        }

        float clefWidth (const Part& p, float sp)
        {
            return p.kind == StaffKind::tablature ? 2.6f * sp : 3.4f * sp;
        }

        bool timeChanges (const Score& s, int m)
        {
            if (m == 0)
                return true;
            const auto& a = s.measures[static_cast<size_t> (m - 1)];
            const auto& b = s.measures[static_cast<size_t> (m)];
            return a.beats != b.beats || a.beatType != b.beatType;
        }

        bool keyChanges (const Score& s, int m)
        {
            return m > 0 && s.measures[static_cast<size_t> (m - 1)].keyFifths != s.measures[static_cast<size_t> (m)].keyFifths;
        }

        bool anyPitched (const Score& s)
        {
            return std::any_of (s.parts.begin(), s.parts.end(), [] (const Part& p) { return p.kind == StaffKind::standard; });
        }

        // Natural de cada compás (sin estirar)
        struct Natural
        {
            std::vector<int> ticks;
            std::vector<float> widths;      // segmento tras cada inicio
            float pre = 0.0f;
            float content() const { float w = 0; for (auto x : widths) w += x; return w; }
        };

        Natural naturalOf (const Score& s, int m, float sp)
        {
            Natural n;
            std::set<int> onsets { 0 };
            std::set<int> withAccidental;
            const int length = s.measureLength (m);
            for (const auto& part : s.parts)
            {
                if (m >= static_cast<int> (part.measures.size()))
                    continue;
                const auto& pm = part.measures[static_cast<size_t> (m)];
                for (const auto& voice : pm.voices)
                {
                    int pos = 0;
                    for (const auto& e : voice)
                    {
                        onsets.insert (pos);
                        if (! e.rest && part.kind == StaffKind::standard)
                            for (const auto& note : e.notes)
                                if (note.alter != keyAlter (s.measures[static_cast<size_t> (m)].keyFifths, note.step))
                                    withAccidental.insert (pos);
                        pos += e.ticks();
                    }
                }
                for (const auto& c : pm.chords)
                    onsets.insert (c.tick);
            }
            n.ticks.assign (onsets.begin(), onsets.end());
            for (size_t i = 0; i < n.ticks.size(); ++i)
            {
                const int next = i + 1 < n.ticks.size() ? n.ticks[i + 1] : length;
                const float dt = static_cast<float> (std::max (1, next - n.ticks[i]));
                float w = sp * (1.4f + 1.55f * std::log2 (1.0f + dt / 120.0f));
                if (i + 1 < n.ticks.size() && withAccidental.count (n.ticks[i + 1]) != 0)
                    w += 1.1f * sp;
                n.widths.push_back (w);
            }
            n.ticks.push_back (length);
            n.pre = 1.2f * sp + (withAccidental.count (0) != 0 ? 1.1f * sp : 0.0f);
            if (keyChanges (s, m))
                n.pre += keyWidth (std::max (std::abs (s.measures[static_cast<size_t> (m)].keyFifths),
                                             std::abs (s.measures[static_cast<size_t> (m - 1)].keyFifths)), sp) + 0.5f * sp;
            if (m > 0 && timeChanges (s, m))
                n.pre += timeSigWidth (s.measures[static_cast<size_t> (m)], sp);
            return n;
        }

        float yOfPosition (const StaffLayout& st, int pos) noexcept
        {
            return st.top + static_cast<float> (8 - pos) * st.lineGap * 0.5f;
        }

        int notePosition (const Part& part, const Note& n) noexcept
        {
            if (part.kind == StaffKind::percussion)
            {
                const auto* d = drumInfo (n.midi);
                return d != nullptr ? d->staffStep : 4;
            }
            return staffStep (part.clef, n.step, n.octave);
        }

        bool noteIsCross (const Part& part, const Note& n) noexcept
        {
            if (part.kind != StaffKind::percussion)
                return false;
            const auto* d = drumInfo (n.midi);
            return d != nullptr && d->cross;
        }

        int flagCount (const Duration& d) noexcept
        {
            const int v = static_cast<int> (d.value);
            return v >= 3 ? v - 2 : 0;        // corchea 1, semicorchea 2...
        }

        // Posiciones de las alteraciones de la armadura (clave de sol)
        constexpr int sharpPositions[7] = { 8, 5, 9, 6, 3, 7, 4 };
        constexpr int flatPositions[7]  = { 4, 7, 3, 6, 2, 5, 1 };

        int clefKeyShift (Clef clef)
        {
            const int trebleBase = 30;
            int base = 30;
            switch (clef)
            {
                case Clef::bass: base = 18; break;
                case Clef::alto: base = 24; break;
                case Clef::tenor: base = 22; break;
                case Clef::treble8vb: base = 23; break;
                case Clef::treble:
                case Clef::percussion:
                case Clef::tab: base = 30; break;
            }
            const int raw = trebleBase - base;
            return raw - 7 * static_cast<int> (std::lround (raw / 7.0));
        }

        void drawKey (juce::Graphics& g, const StaffLayout& st, Clef clef, int fifths, int previous, float x, float sp)
        {
            // Becuadros que anulan la armadura anterior si cambia de signo o se reduce
            const int shift = clefKeyShift (clef);
            if (previous != 0 && (fifths == 0 || (previous > 0) != (fifths > 0) || std::abs (fifths) < std::abs (previous)))
            {
                const int from = (previous > 0) == (fifths > 0) ? std::abs (fifths) : 0;
                for (int i = from; i < std::abs (previous); ++i)
                {
                    const int pos = (previous > 0 ? sharpPositions[i] : flatPositions[i]) + shift;
                    glyph (g, G::naturalSign, x, yOfPosition (st, pos), sp);
                    x += 0.9f * sp;
                }
                x += 0.4f * sp;
            }
            for (int i = 0; i < std::abs (fifths); ++i)
            {
                const int pos = (fifths > 0 ? sharpPositions[i] : flatPositions[i]) + shift;
                glyph (g, fifths > 0 ? G::sharpSign : G::flatSign, x, yOfPosition (st, pos), sp);
                x += 1.0f * sp;
            }
        }

        void drawTime (juce::Graphics& g, const StaffLayout& st, const MeasureInfo& m, float x, float sp)
        {
            auto drawNumber = [&] (int v, float baseline)
            {
                const auto s = digits (v);
                float w = 0.0f;
                for (auto c : s)
                    w += glyphWidth (static_cast<juce::juce_wchar> (G::timeSig0 + (c - '0')), sp);
                const float total = timeSigWidth (m, sp) - 1.2f * sp;
                float cx = x + (total - w) * 0.5f;
                for (auto c : s)
                {
                    const auto gl = static_cast<juce::juce_wchar> (G::timeSig0 + (c - '0'));
                    glyph (g, gl, cx, baseline, sp);
                    cx += glyphWidth (gl, sp);
                }
            };
            const float mid = (st.top + st.bottom()) * 0.5f;
            drawNumber (m.beats, mid - 1.0f * sp);
            drawNumber (m.beatType, mid + 1.0f * sp);
        }

        void drawClef (juce::Graphics& g, const StaffLayout& st, const Part& part, float x, float sp)
        {
            switch (part.clef)
            {
                case Clef::treble:     glyph (g, G::gClef, x, yOfPosition (st, 2), sp); break;
                case Clef::treble8vb:  glyph (g, G::gClef8vb, x, yOfPosition (st, 2), sp); break;
                case Clef::bass:       glyph (g, G::fClef, x, yOfPosition (st, 6), sp); break;
                case Clef::alto:       glyph (g, G::cClef, x, yOfPosition (st, 4), sp); break;
                case Clef::tenor:      glyph (g, G::cClef, x, yOfPosition (st, 6), sp); break;
                case Clef::percussion: glyph (g, G::percussionClef, x, yOfPosition (st, 4), sp); break;
                case Clef::tab:
                {
                    const float mid = (st.top + st.bottom()) * 0.5f;
                    glyph (g, st.lines >= 6 ? G::tabClef6 : G::tabClef4, x, mid, sp);
                    break;
                }
            }
        }

        // Dibuja una ligadura curva entre dos puntos
        void tieArc (juce::Graphics& g, float x0, float x1, float y, bool up, float sp)
        {
            if (x1 - x0 < 0.5f * sp)
                return;
            const float h = std::min (1.2f * sp, 0.25f * sp + (x1 - x0) * 0.08f) * (up ? -1.0f : 1.0f);
            const float t = 0.16f * sp * (up ? -1.0f : 1.0f);
            juce::Path p;
            p.startNewSubPath (x0, y);
            p.cubicTo (x0 + (x1 - x0) * 0.25f, y + h, x1 - (x1 - x0) * 0.25f, y + h, x1, y);
            p.cubicTo (x1 - (x1 - x0) * 0.25f, y + h + t, x0 + (x1 - x0) * 0.25f, y + h + t, x0, y);
            p.closeSubPath();
            g.fillPath (p);
        }

        void beamSegment (juce::Graphics& g, float xa, float ya, float xb, float yb, float thick)
        {
            juce::Path p;
            p.startNewSubPath (xa, ya);
            p.lineTo (xb, yb);
            p.lineTo (xb, yb + thick);
            p.lineTo (xa, ya + thick);
            p.closeSubPath();
            g.fillPath (p);
        }

        struct Head
        {
            int part, voice, sequence, midi, system;
            float x, w, y;
            bool tie, stemUp;
        };

        // Información para dibujar un evento
        struct Placed
        {
            int index = 0;
            int start = 0;
            float x = 0.0f;
            bool stemUp = true;
            float stemX = 0.0f;
            float headY = 0.0f;    // y de la nota más alejada de la punta (de donde sale la plica)
            float tipY = 0.0f;     // y de la nota del lado de la punta
            float stemEnd = 0.0f;
            bool beamed = false;
            bool hasStem = false;
            int flags = 0;
        };

        int beatGroupTicks (const MeasureInfo& m)
        {
            if (m.beatType == 8 && m.beats % 3 == 0 && m.beats > 3)
                return 720;
            if (m.beatType == 8)
                return 480;
            if (m.beatType == 2)
                return 960;
            return ticksPerWhole / std::max (1, m.beatType);
        }
    }

    // =====================================================================================
    const SystemLayout* Layout::systemOf (int measure) const noexcept
    {
        for (const auto& s : systems)
            if (! s.measures.empty() && measure >= s.measures.front().measure && measure <= s.measures.back().measure)
                return &s;
        return nullptr;
    }

    const MeasureLayout* Layout::measureLayout (int measure) const noexcept
    {
        if (const auto* s = systemOf (measure))
            for (const auto& m : s->measures)
                if (m.measure == measure)
                    return &m;
        return nullptr;
    }

    float Layout::xForTick (int measure, int tick) const noexcept
    {
        const auto* m = measureLayout (measure);
        if (m == nullptr || m->ticks.empty())
            return 0.0f;
        if (tick <= m->ticks.front())
            return m->xs.front();
        for (size_t i = 0; i + 1 < m->ticks.size(); ++i)
        {
            if (tick >= m->ticks[i] && tick < m->ticks[i + 1])
            {
                const float f = static_cast<float> (tick - m->ticks[i]) / static_cast<float> (m->ticks[i + 1] - m->ticks[i]);
                return m->xs[i] + (m->xs[i + 1] - m->xs[i]) * f;
            }
        }
        return m->xs.back();
    }

    Layout computeLayout (const Score& score, float width, const RenderStyle& style)
    {
        Layout layout;
        const float sp = style.sp;
        layout.sp = sp;
        layout.width = width;
        const float margin = 2.0f * sp;

        const auto nameFont = ui::fixedFont (1.6f * sp);
        float nameWidth = 0.0f, abbrWidth = 0.0f;
        for (const auto& p : score.parts)
        {
            nameWidth = std::max (nameWidth, textWidth (utf8 (p.name), nameFont));
            abbrWidth = std::max (abbrWidth, textWidth (utf8 (p.abbreviation), nameFont));
        }
        const bool multi = score.parts.size() > 1;
        const float firstIndent = margin + (nameWidth > 0.0f ? nameWidth + 1.5f * sp : 0.0f);
        const float otherIndent = margin + (multi && abbrWidth > 0.0f ? abbrWidth + 1.5f * sp : 0.0f);

        float y = margin;
        if (style.title)
        {
            y += 4.0f * sp;          // título
            if (! score.composer.empty())
                y += 2.0f * sp;
            y += 2.0f * sp;          // tempo
        }

        std::vector<Natural> naturals;
        naturals.reserve (static_cast<size_t> (score.numMeasures()));
        for (int m = 0; m < score.numMeasures(); ++m)
            naturals.push_back (naturalOf (score, m, sp));

        float clefW = 0.0f;
        for (const auto& p : score.parts)
            clefW = std::max (clefW, clefWidth (p, sp));
        const bool pitched = anyPitched (score);

        int m = 0;
        bool firstSystem = true;
        while (m < score.numMeasures())
        {
            SystemLayout sys;
            sys.first = firstSystem;
            sys.x0 = firstSystem ? firstIndent : otherIndent;
            sys.x1 = std::max (sys.x0 + 20.0f * sp, width - margin);
            sys.headerX = sys.x0 + 0.8f * sp;

            const auto& info = score.measures[static_cast<size_t> (m)];
            float header = 0.8f * sp + clefW + (pitched ? keyWidth (info.keyFifths, sp) : 0.0f);
            const bool firstTime = m == 0 || timeChanges (score, m);
            if (firstTime)
                header += timeSigWidth (info, sp);
            const float available = sys.x1 - sys.x0 - header;

            // Compases que caben
            int last = m;
            float used = 0.0f;
            while (last < score.numMeasures())
            {
                auto pre = naturals[static_cast<size_t> (last)].pre;
                if (last == m && m > 0)   // los cambios del primer compás van en la cabecera
                {
                    pre = 1.2f * sp;
                }
                const float w = pre + naturals[static_cast<size_t> (last)].content();
                if (last > m && used + w > available)
                    break;
                used += w;
                ++last;
            }

            // Repartir el espacio sobrante (salvo en el último sistema si queda muy corto)
            float contentNatural = 0.0f, preTotal = 0.0f;
            for (int i = m; i < last; ++i)
            {
                contentNatural += naturals[static_cast<size_t> (i)].content();
                preTotal += (i == m && m > 0) ? 1.2f * sp : naturals[static_cast<size_t> (i)].pre;
            }
            float stretch = contentNatural > 0.0f ? (available - preTotal) / contentNatural : 1.0f;
            const bool lastSystem = last >= score.numMeasures();
            if (lastSystem && stretch > 1.0f && used < available * 0.7f)
                stretch = 1.0f;
            stretch = std::max (0.3f, stretch);

            float x = sys.x0 + header;
            for (int i = m; i < last; ++i)
            {
                const auto& n = naturals[static_cast<size_t> (i)];
                MeasureLayout ml;
                ml.measure = i;
                ml.x0 = x;
                const float pre = (i == m && m > 0) ? 1.2f * sp : n.pre;
                ml.showKey = i > m && keyChanges (score, i);
                ml.showTime = i > m && timeChanges (score, i);
                ml.previousKey = i > 0 ? score.measures[static_cast<size_t> (i - 1)].keyFifths : 0;
                float hx = x + 0.6f * sp;
                if (ml.showKey)
                {
                    ml.keyX = hx;
                    hx += keyWidth (std::max (std::abs (score.measures[static_cast<size_t> (i)].keyFifths), std::abs (ml.previousKey)), sp) + 0.5f * sp;
                }
                if (ml.showTime)
                    ml.timeX = hx;
                float cx = x + pre;
                for (size_t k = 0; k < n.ticks.size(); ++k)
                {
                    ml.ticks.push_back (n.ticks[k]);
                    ml.xs.push_back (cx);
                    if (k < n.widths.size())
                        cx += n.widths[k] * stretch;
                }
                ml.x1 = cx;
                x = cx;
                sys.measures.push_back (std::move (ml));
            }
            if (! lastSystem || std::abs (stretch - 1.0f) > 1e-6f)
                sys.x1 = std::max (x, sys.x1);
            if (! sys.measures.empty())
                sys.x1 = sys.measures.back().x1;

            // Pentagramas
            sys.top = y;
            for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
            {
                const auto& part = score.parts[static_cast<size_t> (p)];
                y += staffAbove (part) * sp;
                StaffLayout st;
                st.part = p;
                st.top = y;
                st.lineGap = staffLineGap (part, sp);
                st.lines = staffLines (part);
                y = st.bottom() + staffBelow (part) * sp;
                sys.staves.push_back (st);
            }
            sys.bottom = y;
            y += 1.5f * sp;
            layout.systems.push_back (std::move (sys));
            m = last;
            firstSystem = false;
        }
        layout.height = y + margin;
        return layout;
    }

    // =====================================================================================
    void paintScore (juce::Graphics& g, const Score& score, const Layout& layout, const RenderStyle& style,
                     const Overlay& overlay, juce::Rectangle<float> visible)
    {
        const float sp = layout.sp;
        const auto nameFont = ui::fixedFont (1.6f * sp);
        const auto smallFont = ui::fixedFont (1.25f * sp);
        const auto chordFont = ui::fixedFont (1.7f * sp, true);
        const auto tabFont = ui::fixedFont (1.35f * sp, true);
        const auto titleFont = ui::fixedFont (3.2f * sp, true);
        const auto tupletFont = ui::fixedFont (1.2f * sp, true);

        g.setColour (style.ink);

        // Título
        if (style.title && ! layout.systems.empty() && visible.getY() < layout.systems.front().top)
        {
            const float cx = layout.width * 0.5f;
            float ty = 2.0f * sp + 3.2f * sp;
            text (g, utf8 (score.title), titleFont, cx, ty, juce::Justification::horizontallyCentred);
            if (! score.composer.empty())
            {
                ty += 2.0f * sp;
                text (g, utf8 (score.composer), nameFont, layout.width - 2.0f * sp, ty, juce::Justification::right);
            }
            ty += 2.0f * sp;
            glyph (g, G::headBlack, 2.0f * sp + layout.systems.front().x0 - 2.0f * sp, ty - 0.3f * sp, sp * 0.8f);
            g.fillRect (2.0f * sp + layout.systems.front().x0 - 2.0f * sp + 0.85f * sp, ty - 3.0f * sp, 0.1f * sp, 2.7f * sp);
            text (g, juce::String::fromUTF8 (amt::i18n::tr (" = ")) + juce::String (juce::roundToInt (score.tempo)), nameFont,
                  layout.systems.front().x0 + 1.2f * sp, ty);
        }

        std::vector<Head> heads;
        std::map<std::pair<int, int>, int> sequenceCounter;

        // Posición absoluta de la reproducción
        int playMeasure = -1, playLocal = 0;
        if (overlay.playTick >= 0 && score.numMeasures() > 0)
        {
            playMeasure = score.measureAt (overlay.playTick);
            playLocal = overlay.playTick - score.measureStart (playMeasure);
        }

        for (int si = 0; si < static_cast<int> (layout.systems.size()); ++si)
        {
            const auto& sys = layout.systems[static_cast<size_t> (si)];
            const bool visibleSystem = sys.bottom >= visible.getY() && sys.top <= visible.getBottom();

            // Hay que recorrer también los no visibles para numerar las ligaduras; solo se dibuja si se ve
            for (const auto& st : sys.staves)
            {
                const auto& part = score.parts[static_cast<size_t> (st.part)];
                if (visibleSystem)
                {
                    g.setColour (style.ink);
                    for (int l = 0; l < st.lines; ++l)
                        g.fillRect (sys.x0, st.top + st.lineGap * static_cast<float> (l) - staffLine * sp * 0.5f,
                                    sys.x1 - sys.x0, staffLine * sp);
                    // Nombre de la parte
                    const auto name = utf8 (sys.first ? part.name : (score.parts.size() > 1 ? part.abbreviation : std::string()));
                    text (g, name, nameFont, sys.x0 - 1.2f * sp, (st.top + st.bottom()) * 0.5f + 0.55f * sp, juce::Justification::right);
                    // Cabecera
                    drawClef (g, st, part, sys.headerX, sp);
                    float hx = sys.headerX + clefWidth (part, sp);
                    const auto& firstInfo = score.measures[static_cast<size_t> (sys.measures.front().measure)];
                    if (part.kind == StaffKind::standard)
                        drawKey (g, st, part.clef, firstInfo.keyFifths, 0, hx, sp);
                    if (anyPitched (score))
                        hx += keyWidth (firstInfo.keyFifths, sp);
                    if (sys.measures.front().measure == 0 || timeChanges (score, sys.measures.front().measure))
                        drawTime (g, st, firstInfo, hx, sp);
                }
            }

            if (visibleSystem)
            {
                // Línea inicial del sistema y llave de grupo
                const float top = sys.staves.front().top;
                const float bottom = sys.staves.back().bottom();
                g.fillRect (sys.x0 - 0.08f * sp, top, 0.16f * sp, bottom - top);
                if (sys.staves.size() > 1)
                    g.fillRect (sys.x0 - 0.7f * sp, top, 0.45f * sp, bottom - top);
                // Número de compás
                if (sys.measures.front().measure > 0)
                    text (g, juce::String (sys.measures.front().measure + 1), smallFont, sys.x0, top - 1.6f * sp);
            }

            for (const auto& ml : sys.measures)
            {
                const int m = ml.measure;
                const auto& info = score.measures[static_cast<size_t> (m)];
                const bool lastMeasure = m == score.numMeasures() - 1;

                for (const auto& st : sys.staves)
                {
                    const auto& part = score.parts[static_cast<size_t> (st.part)];
                    if (m >= static_cast<int> (part.measures.size()))
                        continue;
                    const auto& pm = part.measures[static_cast<size_t> (m)];

                    if (visibleSystem)
                    {
                        g.setColour (style.ink);
                        // Barra final
                        if (lastMeasure)
                        {
                            g.fillRect (ml.x1 - 0.9f * sp, st.top, 0.16f * sp, st.bottom() - st.top);
                            g.fillRect (ml.x1 - 0.5f * sp, st.top, 0.5f * sp, st.bottom() - st.top);
                        }
                        else
                        {
                            g.fillRect (ml.x1 - 0.08f * sp, st.top, 0.16f * sp, st.bottom() - st.top);
                        }
                        if (ml.showKey && part.kind == StaffKind::standard)
                            drawKey (g, st, part.clef, info.keyFifths, ml.previousKey, ml.keyX, sp);
                        if (ml.showTime)
                            drawTime (g, st, info, ml.timeX, sp);

                        // Cifrado
                        for (const auto& c : pm.chords)
                            text (g, utf8 (c.text), chordFont, layout.xForTick (m, c.tick),
                                  st.top - (part.kind == StaffKind::tablature ? 1.0f : 2.2f) * sp);
                    }

                    // Alteraciones vigentes en el compás: (paso, octava) -> alteración
                    std::map<std::pair<int, int>, int> current;
                    const bool twoVoices = ! pm.voices[1].empty();

                    for (int v = 0; v < 2; ++v)
                    {
                        const auto& voice = pm.voices[static_cast<size_t> (v)];
                        if (voice.empty())
                            continue;
                        auto& seq = sequenceCounter[{ st.part, v }];
                        const auto ink = (v == 1 && style.colourVoices) ? style.voice2 : style.ink;

                        // --- Plicas y agrupaciones
                        std::vector<Placed> placed;
                        int pos = 0;
                        for (int i = 0; i < static_cast<int> (voice.size()); ++i)
                        {
                            const auto& e = voice[static_cast<size_t> (i)];
                            Placed pl;
                            pl.index = i;
                            pl.start = pos;
                            pl.x = layout.xForTick (m, pos);
                            pl.flags = flagCount (e.duration);
                            pl.hasStem = ! e.rest && e.duration.value != NoteValue::whole;
                            if (! e.rest)
                            {
                                if (part.kind == StaffKind::tablature)
                                {
                                    pl.stemUp = false;
                                    pl.headY = st.bottom() + 1.0f * sp;
                                    pl.tipY = pl.headY;
                                }
                                else
                                {
                                    int lo = 1000, hi = -1000;
                                    for (const auto& n : e.notes)
                                    {
                                        const int p = notePosition (part, n);
                                        lo = std::min (lo, p);
                                        hi = std::max (hi, p);
                                    }
                                    if (twoVoices)
                                        pl.stemUp = v == 0;
                                    else if (part.kind == StaffKind::percussion)
                                        pl.stemUp = true;
                                    else
                                        pl.stemUp = (lo + hi) < 8;
                                    pl.headY = yOfPosition (st, pl.stemUp ? lo : hi);
                                    pl.tipY = yOfPosition (st, pl.stemUp ? hi : lo);
                                }
                            }
                            placed.push_back (pl);
                            pos += e.ticks();
                        }

                        // Grupos de barras por pulso (y por grupo irregular)
                        std::vector<std::vector<int>> beams;
                        {
                            const int beat = beatGroupTicks (info);
                            std::vector<int> group;
                            int groupKey = -1;
                            for (auto& pl : placed)
                            {
                                const auto& e = voice[static_cast<size_t> (pl.index)];
                                const bool beamable = ! e.rest && pl.flags > 0;
                                const int key = pl.start / beat;
                                if (! beamable || key != groupKey)
                                {
                                    if (group.size() >= 2)
                                        beams.push_back (group);
                                    group.clear();
                                    groupKey = key;
                                }
                                if (beamable)
                                    group.push_back (pl.index);
                            }
                            if (group.size() >= 2)
                                beams.push_back (group);
                        }

                        const float headW = glyphWidth (G::headBlack, sp);

                        // Dirección común y extremo de las plicas de cada grupo
                        for (const auto& b : beams)
                        {
                            bool up = true;
                            if (part.kind == StaffKind::tablature)
                                up = false;
                            else if (twoVoices)
                                up = v == 0;
                            else if (part.kind == StaffKind::percussion)
                                up = true;
                            else
                            {
                                float sum = 0.0f;
                                int count = 0;
                                for (int idx : b)
                                    for (const auto& n : voice[static_cast<size_t> (idx)].notes)
                                    {
                                        sum += static_cast<float> (notePosition (part, n));
                                        ++count;
                                    }
                                up = count == 0 || sum / static_cast<float> (count) < 4.0f;
                            }
                            for (int idx : b)
                            {
                                auto& pl = placed[static_cast<size_t> (idx)];
                                pl.beamed = true;
                                if (part.kind != StaffKind::tablature && pl.stemUp != up)
                                {
                                    pl.stemUp = up;
                                    std::swap (pl.headY, pl.tipY);
                                }
                            }
                            auto& first = placed[static_cast<size_t> (b.front())];
                            auto& last = placed[static_cast<size_t> (b.back())];
                            const float dir = up ? -1.0f : 1.0f;
                            const bool tab = part.kind == StaffKind::tablature;
                            // Punto de la plica: a la derecha (arriba), a la izquierda (abajo) o centrada (tablatura)
                            const float stemOffset = tab ? headW * 0.5f : (up ? headW : 0.0f);
                            const float x0 = first.x + stemOffset;
                            const float x1 = last.x + stemOffset;
                            float y0 = first.tipY + dir * stemLength * sp;
                            float y1 = last.tipY + dir * stemLength * sp;
                            if (part.kind == StaffKind::tablature)
                                y0 = y1 = st.bottom() + 4.0f * sp;
                            const float maxSlope = 1.0f * sp;
                            if (std::abs (y1 - y0) > maxSlope)
                                y1 = y0 + (y1 > y0 ? maxSlope : -maxSlope);
                            // Que ninguna plica quede corta
                            float shift = 0.0f;
                            for (int idx : b)
                            {
                                const auto& pl = placed[static_cast<size_t> (idx)];
                                const float sx = pl.x + stemOffset;
                                const float f = x1 > x0 ? (sx - x0) / (x1 - x0) : 0.0f;
                                const float by = y0 + (y1 - y0) * f;
                                const float minLen = (2.5f + 0.75f * static_cast<float> (std::max (0, pl.flags - 1))) * sp;
                                const float len = (pl.tipY - by) * -dir;
                                if (len < minLen)
                                    shift = std::max (shift, minLen - len);
                            }
                            y0 += dir * shift;
                            y1 += dir * shift;
                            for (int idx : b)
                            {
                                auto& pl = placed[static_cast<size_t> (idx)];
                                const float sx = pl.x + stemOffset;
                                const float f = x1 > x0 ? (sx - x0) / (x1 - x0) : 0.0f;
                                pl.stemEnd = y0 + (y1 - y0) * f;
                            }

                            if (visibleSystem)
                            {
                                g.setColour (ink);
                                const float t = beamThick * sp;
                                const float off = up ? 0.0f : -t;
                                beamSegment (g, x0, y0 + off, x1, y1 + off, t);
                                // Barras secundarias
                                for (int level = 2; level <= 4; ++level)
                                {
                                    const float ly = (level - 1) * 0.75f * sp * -dir;
                                    for (size_t k = 0; k < b.size(); ++k)
                                    {
                                        const auto& pl = placed[static_cast<size_t> (b[k])];
                                        if (pl.flags < level)
                                            continue;
                                        const float sx = pl.x + stemOffset;
                                        auto yAt = [&] (float xx) { const float f = x1 > x0 ? (xx - x0) / (x1 - x0) : 0.0f; return y0 + (y1 - y0) * f; };
                                        const bool nextToo = k + 1 < b.size() && placed[static_cast<size_t> (b[k + 1])].flags >= level;
                                        const bool prevToo = k > 0 && placed[static_cast<size_t> (b[k - 1])].flags >= level;
                                        if (nextToo)
                                        {
                                            const auto& nx = placed[static_cast<size_t> (b[k + 1])];
                                            const float ex = nx.x + stemOffset;
                                            beamSegment (g, sx, yAt (sx) + off + ly, ex, yAt (ex) + off + ly, t);
                                        }
                                        else if (! prevToo)
                                        {
                                            const float ex = k + 1 < b.size() ? sx + 1.1f * sp : sx - 1.1f * sp;
                                            beamSegment (g, std::min (sx, ex), yAt (std::min (sx, ex)) + off + ly,
                                                         std::max (sx, ex), yAt (std::max (sx, ex)) + off + ly, t);
                                        }
                                    }
                                }
                            }
                        }

                        // --- Eventos
                        int tupletRemaining = 0;
                        int tupletStartIndex = -1;
                        for (auto& pl : placed)
                        {
                            const auto& e = voice[static_cast<size_t> (pl.index)];
                            const Position here { st.part, m, v, pl.start };
                            const bool selected = overlay.selected.has_value() && *overlay.selected == here;
                            g.setColour (selected ? style.selection : ink);
                            const float x = pl.x;
                            const auto value = e.duration.value;

                            if (e.rest)
                            {
                                if (visibleSystem && part.kind != StaffKind::tablature)
                                {
                                    int restPos = value == NoteValue::whole ? 6 : 4;
                                    if (twoVoices)
                                        restPos += v == 0 ? 2 : -4;
                                    const auto gl = G::rests[static_cast<int> (value)];
                                    glyph (g, gl, x, yOfPosition (st, restPos), sp);
                                    float dx = x + glyphWidth (gl, sp) + 0.4f * sp;
                                    for (int d = 0; d < e.duration.dots; ++d, dx += 0.6f * sp)
                                        glyph (g, G::dot, dx, yOfPosition (st, 5), sp);
                                }
                                seq += 1;
                            }
                            else if (part.kind == StaffKind::tablature)
                            {
                                const auto sf = chordStrings (part, e.notes);
                                for (size_t k = 0; k < e.notes.size(); ++k)
                                {
                                    const auto& n = e.notes[k];
                                    const float ly = st.top + st.lineGap * static_cast<float> (std::max (0, sf[k].string));
                                    const auto label = sf[k].fret >= 0 ? juce::String (sf[k].fret) : juce::String ("?");
                                    if (visibleSystem)
                                    {
                                        const float w = textWidth (label, tabFont) + 0.4f * sp;
                                        const float cx = x + headW * 0.5f;
                                        g.setColour (style.paper);
                                        g.fillRect (cx - w * 0.5f, ly - 0.7f * sp, w, 1.4f * sp);
                                        g.setColour (selected ? style.selection : ink);
                                        text (g, label, tabFont, cx, ly + 0.48f * sp, juce::Justification::horizontallyCentred);
                                    }
                                    heads.push_back ({ st.part, v, seq, n.midi, si, x, headW, ly, n.tieToNext, false });
                                }
                                seq += 1;
                                if (visibleSystem && pl.hasStem)
                                {
                                    const float sx = x + headW * 0.5f;
                                    const float y0 = st.bottom() + 1.0f * sp;
                                    const float y1 = pl.beamed ? pl.stemEnd : st.bottom() + 4.0f * sp;
                                    g.fillRect (sx - stemThick * sp * 0.5f, y0, stemThick * sp, y1 - y0);
                                    if (! pl.beamed && pl.flags > 0)
                                        glyph (g, G::flagDown[std::min (3, pl.flags - 1)], sx - stemThick * sp * 0.5f, y1, sp);
                                    if (value == NoteValue::half)
                                        g.fillRect (sx - 0.4f * sp, y1 - 1.6f * sp, 0.8f * sp, 0.12f * sp);   // marca de blanca
                                }
                                if (visibleSystem)
                                {
                                    float dx = x + headW + 0.6f * sp;
                                    for (int d = 0; d < e.duration.dots; ++d, dx += 0.6f * sp)
                                        glyph (g, G::dot, dx, st.bottom() + 2.5f * sp, sp);
                                }
                            }
                            else
                            {
                                // Cabezas (las segundas se desplazan al otro lado de la plica)
                                std::vector<int> positions;
                                for (const auto& n : e.notes)
                                    positions.push_back (notePosition (part, n));
                                const bool whole = value == NoteValue::whole;
                                float accX = x - 0.3f * sp;
                                int lastAccPos = 1000;
                                for (size_t k = 0; k < e.notes.size(); ++k)
                                {
                                    const auto& n = e.notes[k];
                                    const int p = positions[k];
                                    const bool cross = noteIsCross (part, n);
                                    juce::juce_wchar head = whole ? (cross ? G::xWhole : G::headWhole)
                                                          : value == NoteValue::half ? (cross ? G::xHalf : G::headHalf)
                                                          : (cross ? G::xBlack : G::headBlack);
                                    const float w = glyphWidth (head, sp);
                                    bool displaced = false;
                                    if (k > 0 && positions[k] - positions[k - 1] == 1)
                                        displaced = (k % 2 == 1) == pl.stemUp;
                                    const float hx = x + (displaced ? (pl.stemUp ? headW : -headW) : 0.0f);
                                    const float hy = yOfPosition (st, p);

                                    if (visibleSystem)
                                    {
                                        // Líneas adicionales
                                        g.setColour (ink);
                                        for (int lp = -2; lp >= p; lp -= 2)
                                            g.fillRect (hx - 0.4f * sp, yOfPosition (st, lp) - ledgerThick * sp * 0.5f, w + 0.8f * sp, ledgerThick * sp);
                                        for (int lp = 10; lp <= p; lp += 2)
                                            g.fillRect (hx - 0.4f * sp, yOfPosition (st, lp) - ledgerThick * sp * 0.5f, w + 0.8f * sp, ledgerThick * sp);
                                        g.setColour (selected ? style.selection : ink);
                                        glyph (g, head, hx, hy, sp);

                                        // Alteración
                                        if (part.kind == StaffKind::standard)
                                        {
                                            const auto key = std::make_pair (n.step, n.octave);
                                            auto it = current.find (key);
                                            const int expected = it != current.end() ? it->second : keyAlter (info.keyFifths, n.step);
                                            if (n.alter != expected)
                                            {
                                                const juce::juce_wchar acc = n.alter == 1 ? G::sharpSign : n.alter == -1 ? G::flatSign
                                                                           : n.alter == 2 ? G::doubleSharp : n.alter == -2 ? G::doubleFlat
                                                                           : G::naturalSign;
                                                if (std::abs (lastAccPos - p) < 6)
                                                    accX -= 1.0f * sp;
                                                glyph (g, acc, accX - glyphWidth (acc, sp), hy, sp);
                                                lastAccPos = p;
                                            }
                                            current[key] = n.alter;
                                        }
                                        // Puntillos
                                        float dx = x + w + 0.45f * sp + (displaced && pl.stemUp ? headW : 0.0f);
                                        const int dotPos = (p % 2 == 0) ? p + 1 : p;
                                        for (int d = 0; d < e.duration.dots; ++d, dx += 0.6f * sp)
                                            glyph (g, G::dot, dx, yOfPosition (st, dotPos), sp);
                                    }
                                    else if (part.kind == StaffKind::standard)
                                    {
                                        current[{ n.step, n.octave }] = n.alter;
                                    }
                                    heads.push_back ({ st.part, v, seq, n.midi, si, hx, w, hy, n.tieToNext, pl.stemUp });
                                }
                                seq += 1;

                                // Plica y corchete
                                if (visibleSystem && pl.hasStem)
                                {
                                    g.setColour (selected ? style.selection : ink);
                                    const float sx = pl.stemUp ? x + headW - stemThick * sp : x;
                                    const float dir = pl.stemUp ? -1.0f : 1.0f;
                                    float end = pl.beamed ? pl.stemEnd : pl.tipY + dir * stemLength * sp;
                                    if (! pl.beamed)
                                    {
                                        // Que llegue a la línea central si la nota está muy lejos
                                        const float middle = yOfPosition (st, 4);
                                        if ((pl.stemUp && end > middle && pl.tipY > yOfPosition (st, -3)) || (! pl.stemUp && end < middle && pl.tipY < yOfPosition (st, 11)))
                                            end = middle;
                                        end += dir * 0.6f * sp * static_cast<float> (std::max (0, pl.flags - 2));
                                    }
                                    const float y0 = pl.headY + (pl.stemUp ? -0.15f * sp : 0.15f * sp);
                                    g.fillRect (sx, std::min (y0, end), stemThick * sp, std::abs (end - y0));
                                    if (! pl.beamed && pl.flags > 0)
                                        glyph (g, pl.stemUp ? G::flagUp[std::min (3, pl.flags - 1)] : G::flagDown[std::min (3, pl.flags - 1)],
                                               sx, end, sp);
                                }
                            }

                            // Grupos irregulares: número sobre el grupo
                            if (e.duration.isTuplet())
                            {
                                if (tupletRemaining <= 0)
                                {
                                    tupletRemaining = baseTicks (e.duration.value) * e.duration.tupletNormal;
                                    tupletStartIndex = pl.index;
                                }
                                tupletRemaining -= e.ticks();
                                if (tupletRemaining <= 0 && visibleSystem)
                                {
                                    const auto& a = placed[static_cast<size_t> (tupletStartIndex)];
                                    const float xa = a.x;
                                    const float xb = pl.x + headW;
                                    const bool above = part.kind == StaffKind::tablature ? false : (twoVoices ? v == 0 : true);
                                    float yy = above ? st.top - 1.6f * sp : st.bottom() + (part.kind == StaffKind::tablature ? 5.5f : 2.4f) * sp;
                                    for (int k = tupletStartIndex; k <= pl.index; ++k)
                                    {
                                        const auto& q = placed[static_cast<size_t> (k)];
                                        if (q.hasStem)
                                        {
                                            const float tip = q.beamed ? q.stemEnd : q.tipY + (q.stemUp ? -1.0f : 1.0f) * stemLength * sp;
                                            yy = above ? std::min (yy, tip - 1.2f * sp) : std::max (yy, tip + 1.2f * sp);
                                        }
                                    }
                                    g.setColour (ink);
                                    const auto num = juce::String (e.duration.tupletActual);
                                    const float cx = (xa + xb) * 0.5f;
                                    text (g, num, tupletFont, cx, yy + 0.45f * sp, juce::Justification::horizontallyCentred);
                                    const float gap = textWidth (num, tupletFont) * 0.5f + 0.4f * sp;
                                    const float hook = (above ? 0.6f : -0.6f) * sp;
                                    g.fillRect (xa, yy, std::max (0.0f, cx - gap - xa), 0.1f * sp);
                                    g.fillRect (cx + gap, yy, std::max (0.0f, xb - cx - gap), 0.1f * sp);
                                    g.fillRect (xa, std::min (yy, yy + hook), 0.1f * sp, std::abs (hook));
                                    g.fillRect (xb - 0.1f * sp, std::min (yy, yy + hook), 0.1f * sp, std::abs (hook));
                                }
                            }
                            else
                            {
                                tupletRemaining = 0;
                            }
                        }
                    }
                }

                // Cursor de reproducción
                if (visibleSystem && playMeasure == m)
                {
                    const float px = layout.xForTick (m, playLocal);
                    g.setColour (style.playhead);
                    g.fillRect (px, sys.staves.front().top - 2.0f * sp, 0.25f * sp, sys.staves.back().bottom() - sys.staves.front().top + 4.0f * sp);
                }
            }
        }

        // --- Ligaduras
        std::map<std::pair<int, int>, std::vector<const Head*>> byVoice;
        for (const auto& h : heads)
            byVoice[{ h.part, h.voice }].push_back (&h);
        for (auto& [key, list] : byVoice)
        {
            for (size_t i = 0; i < list.size(); ++i)
            {
                const auto* a = list[i];
                if (! a->tie)
                    continue;
                const Head* b = nullptr;
                for (size_t j = i + 1; j < list.size(); ++j)
                {
                    if (list[j]->sequence == a->sequence)
                        continue;
                    if (list[j]->sequence > a->sequence + 1)
                        break;
                    if (list[j]->midi == a->midi)
                    {
                        b = list[j];
                        break;
                    }
                }
                if (b == nullptr)
                    continue;
                const bool up = ! a->stemUp;
                const float yOff = (up ? -0.55f : 0.55f) * sp;
                g.setColour (key.second == 1 && style.colourVoices ? style.voice2 : style.ink);
                auto isVisible = [&visible] (const SystemLayout& sys) { return sys.bottom >= visible.getY() && sys.top <= visible.getBottom(); };
                if (a->system == b->system)
                {
                    if (isVisible (layout.systems[static_cast<size_t> (a->system)]))
                        tieArc (g, a->x + a->w + 0.15f * sp, b->x - 0.15f * sp, a->y + yOff, up, sp);
                }
                else
                {
                    const auto& sa = layout.systems[static_cast<size_t> (a->system)];
                    const auto& sb = layout.systems[static_cast<size_t> (b->system)];
                    // Cada mitad, solo si se ve su sistema (en el PDF, el siguiente puede estar en otra página)
                    if (isVisible (sa))
                        tieArc (g, a->x + a->w + 0.15f * sp, sa.x1 + 0.5f * sp, a->y + yOff, up, sp);
                    if (isVisible (sb))
                        tieArc (g, sb.measures.front().x0 - 1.0f * sp, b->x - 0.15f * sp, b->y + yOff, up, sp);
                }
            }
        }

        // --- Cursor de edición
        if (overlay.cursor.has_value())
        {
            const auto r = cursorBounds (score, layout, *overlay.cursor);
            if (! r.isEmpty())
            {
                g.setColour (style.cursor);
                g.fillRoundedRectangle (r, 0.3f * sp);
            }
        }
    }

    // =====================================================================================
    Hit hitTest (const Score& score, const Layout& layout, juce::Point<float> point, int voice)
    {
        Hit hit;
        const float sp = layout.sp;
        const SystemLayout* sys = nullptr;
        float best = 1.0e9f;
        for (const auto& s : layout.systems)
        {
            const float d = point.y < s.top ? s.top - point.y : point.y > s.bottom ? point.y - s.bottom : 0.0f;
            if (d < best)
            {
                best = d;
                sys = &s;
            }
        }
        if (sys == nullptr || sys->staves.empty() || sys->measures.empty() || best > 6.0f * sp)
            return hit;

        const StaffLayout* staff = nullptr;
        best = 1.0e9f;
        for (const auto& st : sys->staves)
        {
            const float mid = (st.top + st.bottom()) * 0.5f;
            const float d = std::abs (point.y - mid);
            if (d < best)
            {
                best = d;
                staff = &st;
            }
        }
        const MeasureLayout* ml = &sys->measures.front();
        for (const auto& m : sys->measures)
            if (point.x >= m.x0)
                ml = &m;

        const auto& part = score.parts[static_cast<size_t> (staff->part)];
        const auto& pm = part.measures[static_cast<size_t> (ml->measure)];
        const auto& v = pm.voices[static_cast<size_t> (std::clamp (voice, 0, 1))].empty() ? pm.voices[0] : pm.voices[static_cast<size_t> (std::clamp (voice, 0, 1))];

        int tick = 0;
        int pos = 0;
        const float headW = glyphWidth (G::headBlack, sp);
        for (const auto& e : v)
        {
            const float x = layout.xForTick (ml->measure, pos);
            if (x - 0.8f * sp <= point.x)
                tick = pos;
            pos += e.ticks();
        }
        juce::ignoreUnused (headW);

        hit.valid = true;
        hit.position = { staff->part, ml->measure, std::clamp (voice, 0, 1), tick };
        if (part.kind == StaffKind::tablature)
        {
            hit.string = std::clamp (static_cast<int> (std::lround ((point.y - staff->top) / staff->lineGap)), 0, staff->lines - 1);
        }
        else
        {
            hit.staffPosition = 8 - static_cast<int> (std::lround ((point.y - staff->top) / (staff->lineGap * 0.5f)));
            hit.staffPosition = std::clamp (hit.staffPosition, -12, 20);
        }
        return hit;
    }

    juce::Rectangle<float> cursorBounds (const Score& score, const Layout& layout, const Position& position)
    {
        const auto* sys = layout.systemOf (position.measure);
        if (sys == nullptr || position.part < 0 || position.part >= static_cast<int> (sys->staves.size()))
            return {};
        juce::ignoreUnused (score);
        const float sp = layout.sp;
        const auto& st = sys->staves[static_cast<size_t> (position.part)];
        const float x = layout.xForTick (position.measure, position.tick);
        const float w = glyphWidth (G::headBlack, sp);
        return { x - 0.5f * sp, st.top - 1.5f * sp, w + 1.0f * sp, st.bottom() - st.top + 3.0f * sp };
    }

    std::vector<std::pair<int, int>> paginate (const Layout& layout, float pageHeight)
    {
        std::vector<std::pair<int, int>> pages;
        const int n = static_cast<int> (layout.systems.size());
        int first = 0;
        while (first < n)
        {
            const float start = first == 0 ? 0.0f : layout.systems[static_cast<size_t> (first)].top - 2.0f * layout.sp;
            int last = first + 1;
            while (last < n && layout.systems[static_cast<size_t> (last)].bottom - start <= pageHeight)
                ++last;
            pages.push_back ({ first, last });
            first = last;
        }
        return pages;
    }

    bool exportScorePdf (const Score& score, const juce::File& file, juce::String& error)
    {
        constexpr float pageW = 595.28f, pageH = 841.89f, margin = 28.0f;
        RenderStyle style;
        style.sp = 5.2f;
        style.paper = juce::Colours::white;
        style.ink = juce::Colours::black;
        style.colourVoices = false;
        const auto layout = computeLayout (score, pageW, style);
        const auto pages = paginate (layout, pageH - 2.0f * margin - 14.0f);
        if (pages.empty())
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("La partitura está vacía."));
            return false;
        }
        PdfDocument pdf;
        const auto pageFont = ui::fixedFont (8.0f);
        for (size_t i = 0; i < pages.size(); ++i)
        {
            const int first = pages[i].first;
            const int last = pages[i].second;
            const float start = first == 0 ? 0.0f : layout.systems[static_cast<size_t> (first)].top;
            const float end = layout.systems[static_cast<size_t> (last - 1)].bottom;
            pdf.addPage (pageW, pageH, [&, start, end, i] (juce::Graphics& g)
            {
                g.saveState();
                g.addTransform (juce::AffineTransform::translation (0.0f, (first == 0 ? 0.0f : margin) - start));
                paintScore (g, score, layout, style, {}, { 0.0f, start, layout.width, end - start });
                g.restoreState();
                g.setColour (juce::Colours::black);
                text (g, juce::String (static_cast<int> (i + 1)) + " / " + juce::String (static_cast<int> (pages.size())),
                      pageFont, pageW * 0.5f, pageH - margin * 0.6f, juce::Justification::horizontallyCentred);
            });
        }
        return pdf.write (file, juce::String::fromUTF8 (score.title.c_str()), error);
    }
}
