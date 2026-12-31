#include "modules/studio/PianoRoll.h"
#include "keys/Shortcuts.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        constexpr int rulerHeight = 22;
        constexpr int velocityHeight = 70;
        constexpr int laneGap = 6;
        constexpr int minLaneHeight = 36;

        bool isBlackKey (int pitch)
        {
            const int pc = ((pitch % 12) + 12) % 12;
            return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        }

        struct GridChoice { const char* name; double beats; };
        const GridChoice gridChoices[] = {
            { "Libre", 0.0 },
            { "Compás", -1.0 },          // se calcula con los tiempos del compás
            { "1/4 (negra)", 1.0 },
            { "1/8 (corchea)", 0.5 },
            { "1/16 (semicorchea)", 0.25 },
            { "1/32", 0.125 },
            { "1/8 tresillo", 1.0 / 3.0 },
            { "1/16 tresillo", 1.0 / 6.0 },
        };
        constexpr int defaultGrid = 4;

        /** Con qué se estaba trabajando: el siguiente piano roll que se abra empieza igual. */
        struct Habits
        {
            int grid = defaultGrid + 1, lane = -1, velocity = 100;
            bool pencil = false;
            double length = 0.0;
            float rowHeight = 12.0f;
        };
        Habits habits;
    }

    juce::String PianoRoll::noteName (int pitch)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        pitch = juce::jlimit (0, 127, pitch);
        return juce::String (names[pitch % 12]) + juce::String (pitch / 12 - 1);
    }

    juce::String PianoRoll::drumName (int pitch)
    {
        static const char* names[] = {
            "Bombo acústico", "Bombo", "Aro", "Caja", "Palmada", "Caja eléctrica", "Tom base grave", "Charles cerrado",
            "Tom base", "Charles con pedal", "Tom grave", "Charles abierto", "Tom medio grave", "Tom medio agudo", "Crash 1",
            "Tom agudo", "Ride 1", "Platillo chino", "Campana del ride", "Pandereta", "Splash", "Cencerro", "Crash 2",
            "Vibraslap", "Ride 2", "Bongó agudo", "Bongó grave", "Conga aguda apagada", "Conga aguda", "Conga grave",
            "Timbal agudo", "Timbal grave", "Agogó agudo", "Agogó grave", "Cabasa", "Maracas", "Silbato corto",
            "Silbato largo", "Güiro corto", "Güiro largo", "Claves", "Bloque agudo", "Bloque grave", "Cuíca apagada",
            "Cuíca abierta", "Triángulo apagado", "Triángulo abierto"
        };
        if (pitch < 35 || pitch > 81)
            return {};
        return u (names[pitch - 35]);
    }

    // =====================================================================================
    /** Teclado, regla, rejilla de notas y carril de fuerza, todo en uno. */
    class PianoRoll::Canvas final : public juce::Component
    {
    public:
        explicit Canvas (PianoRoll& o) : owner (o)
        {
            setWantsKeyboardFocus (false);
            rowHeight = habits.rowHeight;
            lastVelocity = habits.velocity;
            lastLength = habits.length;
        }

        // Si el piano roll se cierra o se oculta con el botón del ratón pulsado, la nota de
        // prueba se apaga (el soltar del ratón ya no llegaría).
        ~Canvas() override
        {
            releasePreview();
            habits.rowHeight = rowHeight;
            habits.velocity = lastVelocity;
            habits.length = lastLength;
        }

        void visibilityChanged() override
        {
            if (! isShowing())
            {
                releasePreview();
                mode = Mode::none;
                hoverPitch = -1;
            }
        }

        double viewStart = 0.0;          // segundos del proyecto
        double pxPerSecond = 120.0;
        float rowHeight = 12.0f;
        float topPitch = 84.0f;          // nota de la fila de arriba

        bool moved = false;              // ya la ha movido el usuario: al cambiar de tamaño no se vuelve a centrar
        int laneHeight = velocityHeight;         // se cambia arrastrando el borde de arriba del carril
        int velocityLane() const { return juce::jlimit (minLaneHeight, std::max (minLaneHeight, getHeight() / 2), getHeight() < 260 ? std::min (laneHeight, velocityHeight / 2 + 8) : laneHeight); }
        double bendRange = 2.0;                  // semitonos de arriba abajo en el carril de inflexión

        bool isDragging() const noexcept { return mode != Mode::none; }

        int keysWidth() const { return owner.studio.isDrumTrack (owner.track) ? 150 : 56; }
        juce::Rectangle<int> gridArea() const
        {
            return { keysWidth(), rulerHeight, getWidth() - keysWidth(), getHeight() - rulerHeight - velocityLane() - laneGap };
        }
        juce::Rectangle<int> velocityArea() const
        {
            return { keysWidth(), getHeight() - velocityLane(), getWidth() - keysWidth(), velocityLane() };
        }

        float xOf (double projectSeconds) const
        {
            return static_cast<float> (keysWidth() + (projectSeconds - viewStart) * pxPerSecond);
        }
        double secondsAt (float x) const { return viewStart + (x - static_cast<float> (keysWidth())) / pxPerSecond; }
        float yOf (int pitch) const { return static_cast<float> (rulerHeight) + (topPitch - static_cast<float> (pitch)) * rowHeight; }
        int pitchAt (float y) const
        {
            return juce::jlimit (0, 127, static_cast<int> (std::ceil (topPitch - (y - static_cast<float> (rulerHeight)) / rowHeight)));
        }

        juce::Rectangle<float> noteRect (const studio::MidiNote& n) const
        {
            const float x1 = xOf (owner.projectSeconds (n.start));
            const float x2 = xOf (owner.projectSeconds (n.start + n.length));
            return { x1, yOf (n.pitch), std::max (3.0f, x2 - x1), rowHeight };
        }

        void clampView()
        {
            const float visibleRows = static_cast<float> (gridArea().getHeight()) / rowHeight;
            topPitch = juce::jlimit (visibleRows - 1.0f, 127.0f, topPitch);
            viewStart = std::max (-1.0, viewStart);
            pxPerSecond = juce::jlimit (8.0, 4000.0, pxPerSecond);
            owner.syncBars();
        }

        float visibleRows() const { return static_cast<float> (gridArea().getHeight()) / rowHeight; }
        double visibleSeconds() const { return std::max (1, gridArea().getWidth()) / pxPerSecond; }

        /** Arrastrando fuera de lo que se ve: la vista va detrás, y lo que se arrastra, con ella. */
        void scrollWhileDragging()
        {
            if (mode != Mode::move && mode != Mode::resize && mode != Mode::rubberBand)
                return;
            const auto grid = gridArea().toFloat();
            const auto past = [] (float v, float low, float high) { return v < low ? v - low : v > high ? v - high : 0.0f; };
            const float dx = past (pointer.x, grid.getX(), grid.getRight() - 1.0f), dy = mode == Mode::resize ? 0.0f : past (pointer.y, grid.getY(), grid.getBottom() - 1.0f);
            if (juce::exactlyEqual (dx, 0.0f) && juce::exactlyEqual (dy, 0.0f))
                return;
            viewStart += juce::jlimit (-25.0, 25.0, static_cast<double> (dx) * 0.4) / pxPerSecond;
            topPitch -= juce::jlimit (-1.0f, 1.0f, dy * 0.03f);
            moved = true;
            clampView();
            dragTo (pointer, juce::ModifierKeys::currentModifiers);
        }

        /** Muestra la toma entera y centra las notas. */
        void fitToClip()
        {
            const auto* tc = owner.placement();
            if (tc == nullptr || getWidth() <= keysWidth())
                return;
            const double from = static_cast<double> (tc->start) / owner.sampleRate;
            const double length = std::max (0.5, static_cast<double> (tc->length) / owner.sampleRate);
            pxPerSecond = (getWidth() - keysWidth() - 20) / length;
            viewStart = from - 10.0 / pxPerSecond;
            int lo = 127, hi = 0;
            for (const auto& n : owner.notes)
            {
                lo = std::min (lo, n.note.pitch);
                hi = std::max (hi, n.note.pitch);
            }
            const float visibleRows = static_cast<float> (gridArea().getHeight()) / rowHeight;
            const float centre = lo <= hi ? (static_cast<float> (lo + hi)) * 0.5f : (owner.studio.isDrumTrack (owner.track) ? 45.0f : 60.0f);
            topPitch = centre + visibleRows * 0.5f;
            clampView();
        }

        // --- Dibujo ------------------------------------------------------------------------------
        void paint (juce::Graphics& g) override
        {
            g.fillAll (ui::Colours::recess);
            const auto grid = gridArea();
            const bool drums = owner.studio.isDrumTrack (owner.track);

            // Filas
            g.saveState();
            g.reduceClipRegion (grid);
            for (int p = 0; p < 128; ++p)
            {
                const float y = yOf (p);
                if (y > static_cast<float> (grid.getBottom()) || y + rowHeight < static_cast<float> (grid.getY()))
                    continue;
                g.setColour (isBlackKey (p) && ! drums ? ui::Colours::recess : ui::Colours::panel.withAlpha (0.55f));
                g.fillRect (static_cast<float> (grid.getX()), y, static_cast<float> (grid.getWidth()), rowHeight);
                g.setColour (ui::Colours::outline.withAlpha (p % 12 == 0 ? 0.7f : 0.25f));
                g.fillRect (static_cast<float> (grid.getX()), y + rowHeight - 1.0f, static_cast<float> (grid.getWidth()), 1.0f);
            }
            // La fila de la nota que se está poniendo, moviendo o señalando
            if (const int p = shownPitch(); p >= 0)
            {
                g.setColour (ui::Colours::amber.withAlpha (0.13f));
                g.fillRect (static_cast<float> (grid.getX()), yOf (p), static_cast<float> (grid.getWidth()), rowHeight);
            }
            paintTimeLines (g, grid);

            // Fuera del trozo que suena de la toma: sombreado
            if (const auto* tc = owner.placement())
            {
                const float a = xOf (static_cast<double> (tc->start) / owner.sampleRate);
                const float b = xOf (static_cast<double> (tc->end()) / owner.sampleRate);
                g.setColour (juce::Colours::black.withAlpha (0.45f));
                g.fillRect (juce::Rectangle<float> (static_cast<float> (grid.getX()), static_cast<float> (grid.getY()), a - static_cast<float> (grid.getX()), static_cast<float> (grid.getHeight())));
                g.fillRect (juce::Rectangle<float> (b, static_cast<float> (grid.getY()), static_cast<float> (grid.getRight()) - b, static_cast<float> (grid.getHeight())));
                g.setColour (ui::Colours::brass.withAlpha (0.8f));
                g.fillRect (a - 1.0f, static_cast<float> (grid.getY()), 2.0f, static_cast<float> (grid.getHeight()));
                g.fillRect (b - 1.0f, static_cast<float> (grid.getY()), 2.0f, static_cast<float> (grid.getHeight()));
            }

            // Notas
            const auto colour = owner.studio.getTrack (owner.track).colour;
            for (const auto& n : owner.notes)
            {
                const auto r = noteRect (n.note);
                if (r.getRight() < static_cast<float> (grid.getX()) || r.getX() > static_cast<float> (grid.getRight()))
                    continue;
                const float v = static_cast<float> (n.note.velocity) / 127.0f;
                g.setColour (colour.interpolatedWith (ui::Colours::amber, 0.35f).withMultipliedBrightness (0.55f + 0.6f * v));
                g.fillRoundedRectangle (r.reduced (0.5f, 1.0f), 2.5f);
                g.setColour (n.selected ? ui::Colours::text : juce::Colours::black.withAlpha (0.6f));
                g.drawRoundedRectangle (r.reduced (0.5f, 1.0f), 2.5f, n.selected ? 2.0f : 1.0f);
                if (r.getWidth() > 34.0f && rowHeight >= 11.0f)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.75f));
                    g.setFont (ui::makeFont (std::min (11.0f, rowHeight - 2.0f)));
                    g.drawText (drums ? drumName (n.note.pitch) : noteName (n.note.pitch), r.reduced (4.0f, 0.0f).toNearestInt(),
                                juce::Justification::centredLeft, true);
                }
            }

            // La inflexión, encima de su nota: por dónde va el tono de verdad
            for (const auto& n : owner.notes)
                if (! n.note.bend.empty())
                    paintBendOnNote (g, n, grid);

            // Selección con recuadro
            if (mode == Mode::rubberBand)
            {
                const auto rubber = rubberRect();
                g.setColour (ui::Colours::verdigris.withAlpha (0.18f));
                g.fillRect (rubber);
                g.setColour (ui::Colours::verdigris);
                g.drawRect (rubber, 1.0f);
            }

            // Reproducción
            const float px = xOf (static_cast<double> (owner.studio.getPosition()) / owner.sampleRate);
            g.setColour (owner.studio.isPlaying() ? ui::Colours::text : ui::Colours::brassLight.withAlpha (0.7f));
            g.fillRect (px - 0.5f, static_cast<float> (grid.getY()), 1.5f, static_cast<float> (grid.getHeight()));
            g.restoreState();

            paintRuler (g);
            paintKeys (g, drums);
            if (owner.lane == laneVelocity)
                paintVelocity (g, colour);
            else
                paintCurveLane (g, colour);
            if (const auto tag = tagArea(); ! tag.isEmpty())
            {
                g.setColour (ui::Colours::panelRaised);
                g.fillRoundedRectangle (tag.toFloat(), 4.0f);
                g.setColour (ui::Colours::amber);
                g.drawRoundedRectangle (tag.toFloat().reduced (0.5f), 4.0f, 1.0f);
                g.setColour (ui::Colours::text);
                g.setFont (tagFont());
                g.drawText (pitchText (shownPitch()), tag, juce::Justification::centred, false);
            }
        }

        // --- Qué nota es ---------------------------------------------------------------------------
        /** El nombre de la nota o, en una batería, el del sonido. */
        juce::String pitchText (int pitch) const
        {
            if (! owner.studio.isDrumTrack (owner.track))
                return noteName (pitch);
            const auto name = drumName (pitch);
            return name.isNotEmpty() ? name + " (" + juce::String (pitch) + ")" : juce::String (pitch);
        }

        /** La nota que se marca en el teclado: la que se arrastra o se pone, la tecla pulsada o la que hay bajo el puntero (-1: ninguna). */
        int shownPitch() const
        {
            switch (mode)
            {
                case Mode::keys:   return heldKey;
                case Mode::move:
                case Mode::resize: return lastPreviewPitch;
                case Mode::none:   return hoverPitch;
                case Mode::velocity:
                case Mode::rubberBand:
                case Mode::laneEdge:
                case Mode::curvePoint:
                case Mode::curveStroke: break;
            }
            return -1;
        }

        static juce::Font tagFont() { return ui::makeFont (14.0f, true); }

        /** El cartel con la nota, junto al puntero: al ponerla o moverla y, con el lápiz, antes de pulsar. */
        juce::Rectangle<int> tagArea() const
        {
            const bool placing = mode == Mode::move || mode == Mode::resize || (mode == Mode::none && owner.pencil.getToggleState());
            const int pitch = shownPitch();
            const auto grid = gridArea();
            if (! placing || pitch < 0 || grid.getWidth() < 40 || grid.getHeight() < 24)
                return {};
            const auto font = tagFont();
            const int width = juce::GlyphArrangement::getStringWidthInt (font, pitchText (pitch)) + 14;
            const int height = juce::roundToInt (font.getHeight()) + 6;
            const auto p = pointer.toInt();
            juce::Rectangle<int> tag (p.x + 12, p.y - height - 10, width, height);
            if (tag.getY() < grid.getY())
                tag.setY (p.y + 20);                 // arriba no cabe: debajo del puntero
            if (tag.getRight() > grid.getRight())
                tag.setX (p.x - width - 12);
            return tag.constrainedWithin (grid);
        }

        /** El puntero está en 'p': marca la nota que hay ahí. */
        void pointAt (juce::Point<float> p)
        {
            const auto rows = gridArea().withLeft (0).toFloat();        // también encima de las teclas
            const auto before = tagArea();
            const int pitchBefore = shownPitch();
            pointer = p;
            hoverPitch = rows.contains (p) ? pitchAt (p.y) : -1;
            if (shownPitch() != pitchBefore)
                repaint();
            else if (const auto now = tagArea(); now != before)
            {
                repaint (before.expanded (1));
                repaint (now.expanded (1));
            }
        }

        void paintBendOnNote (juce::Graphics& g, const EditNote& n, juce::Rectangle<int> grid) const
        {
            const auto r = noteRect (n.note);
            if (r.getRight() < static_cast<float> (grid.getX()) || r.getX() > static_cast<float> (grid.getRight()))
                return;
            const auto at = [&] (double seconds)
            {
                return juce::Point<float> (xOf (owner.projectSeconds (n.note.start + seconds)),
                                           r.getCentreY() - static_cast<float> (studio::bendAt (n.note.bend, seconds)) * rowHeight);
            };
            juce::Path path;
            path.startNewSubPath (at (0.0));
            for (const auto& p : n.note.bend)
                if (p.seconds > 0.0 && p.seconds < n.note.length)
                    path.lineTo (at (p.seconds));
            path.lineTo (at (n.note.length));
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.strokePath (path, juce::PathStrokeType (3.5f));
            g.setColour (ui::Colours::verdigris.brighter (0.5f));
            g.strokePath (path, juce::PathStrokeType (1.8f));
        }

        // --- Curvas: controladores e inflexión ------------------------------------------------------
        bool isBendLane() const { return owner.lane == laneBend; }
        double laneMin() const { return isBendLane() ? -bendRange : 0.0; }
        double laneMax() const { return isBendLane() ? bendRange : 127.0; }
        juce::Rectangle<float> curveArea() const { return velocityArea().toFloat().reduced (0.0f, 5.0f); }
        float laneY (double value) const
        {
            const auto a = curveArea();
            return a.getBottom() - static_cast<float> ((juce::jlimit (laneMin(), laneMax(), value) - laneMin()) / (laneMax() - laneMin())) * a.getHeight();
        }
        double laneValueAt (float y, bool free) const
        {
            const auto a = curveArea();
            const double v = laneMin() + static_cast<double> (juce::jlimit (0.0f, 1.0f, (a.getBottom() - y) / a.getHeight())) * (laneMax() - laneMin());
            if (isBendLane())
                return free ? std::round (v * 100.0) / 100.0 : std::round (v * 2.0) / 2.0;      // de medio en medio semitono
            return std::round (v);
        }

        /** Nota cuya inflexión se edita en ese momento: la seleccionada que suene ahí o, si no, la más aguda. */
        int bendNoteAt (double projectTime) const
        {
            int best = -1;
            const double t = owner.sourceSeconds (projectTime);
            for (int i = 0; i < static_cast<int> (owner.notes.size()); ++i)
            {
                const auto& n = owner.notes[static_cast<size_t> (i)];
                if (t < n.note.start || t > n.note.start + n.note.length)
                    continue;
                if (best < 0 || (n.selected && ! owner.notes[static_cast<size_t> (best)].selected)
                    || (n.selected == owner.notes[static_cast<size_t> (best)].selected && n.note.pitch > owner.notes[static_cast<size_t> (best)].note.pitch))
                    best = i;
            }
            return best;
        }

        /** Punto bajo el ratón: su índice en la curva del controlador o de la nota 'curveNote'. */
        int curvePointAt (juce::Point<float> p, int note) const
        {
            const auto near = [&] (double projectTime, double value)
            {
                return p.getDistanceFrom ({ xOf (projectTime), laneY (value) }) < 7.0f;
            };
            if (isBendLane())
            {
                if (note < 0)
                    return -1;
                const auto& n = owner.notes[static_cast<size_t> (note)].note;
                for (int i = 0; i < static_cast<int> (n.bend.size()); ++i)
                    if (near (owner.projectSeconds (n.start + n.bend[static_cast<size_t> (i)].seconds), n.bend[static_cast<size_t> (i)].semitones))
                        return i;
                return -1;
            }
            const auto curve = studio::controlCurve (owner.controls, owner.lane);
            for (int i = 0; i < static_cast<int> (curve.size()); ++i)
                if (near (owner.projectSeconds (curve[static_cast<size_t> (i)].seconds), curve[static_cast<size_t> (i)].value))
                    return i;
            return -1;
        }

        void paintCurveLane (juce::Graphics& g, juce::Colour colour)
        {
            const auto area = velocityArea();
            g.setColour (ui::Colours::panel.withAlpha (0.6f));
            g.fillRect (area);

            // Escala
            g.setFont (ui::makeFont (10.0f));
            const auto mark = [&] (double value, const juce::String& text)
            {
                const float y = laneY (value);
                g.setColour (ui::Colours::outline.withAlpha (0.5f));
                g.fillRect (static_cast<float> (area.getX()), y, static_cast<float> (area.getWidth()), 1.0f);
                g.setColour (ui::Colours::textDim);
                g.drawText (text, juce::Rectangle<float> (0.0f, juce::jlimit (static_cast<float> (area.getY()), static_cast<float> (area.getBottom()) - 12.0f, y - 6.0f), static_cast<float> (keysWidth()) - 4.0f, 12.0f).toNearestInt(),
                            juce::Justification::centredRight);
            };
            if (isBendLane())
            {
                mark (bendRange, "+" + juce::String (juce::roundToInt (bendRange)));
                mark (0.0, "0");
                mark (-bendRange, juce::String (-juce::roundToInt (bendRange)));
            }
            else
            {
                mark (127.0, "127");
                mark (64.0, "64");
                mark (0.0, "0");
            }

            g.saveState();
            g.reduceClipRegion (area);
            paintTimeLines (g, area);
            const auto dot = [&] (double projectTime, double value, bool strong)
            {
                const float x = xOf (projectTime), y = laneY (value);
                g.setColour (strong ? ui::Colours::amber : colour.brighter (0.3f));
                g.fillEllipse (x - 3.5f, y - 3.5f, 7.0f, 7.0f);
                g.setColour (juce::Colours::black.withAlpha (0.6f));
                g.drawEllipse (x - 3.5f, y - 3.5f, 7.0f, 7.0f, 1.0f);
            };
            if (isBendLane())
            {
                for (const auto& n : owner.notes)
                {
                    const float a = xOf (owner.projectSeconds (n.note.start)), b = xOf (owner.projectSeconds (n.note.start + n.note.length));
                    if (b < static_cast<float> (area.getX()) || a > static_cast<float> (area.getRight()))
                        continue;
                    g.setColour (colour.withAlpha (n.selected ? 0.28f : 0.12f));
                    g.fillRect (a, static_cast<float> (area.getY()), std::max (1.0f, b - a), static_cast<float> (area.getHeight()));
                    const auto at = [&] (double seconds) { return juce::Point<float> (xOf (owner.projectSeconds (n.note.start + seconds)), laneY (studio::bendAt (n.note.bend, seconds))); };
                    juce::Path path;
                    path.startNewSubPath (at (0.0));
                    for (const auto& p : n.note.bend)
                        if (p.seconds > 0.0 && p.seconds < n.note.length)
                            path.lineTo (at (p.seconds));
                    path.lineTo (at (n.note.length));
                    g.setColour (n.selected ? ui::Colours::amber : colour.brighter (0.3f).withAlpha (n.note.bend.empty() ? 0.5f : 1.0f));
                    g.strokePath (path, juce::PathStrokeType (n.note.bend.empty() ? 1.0f : 1.8f));
                    for (const auto& p : n.note.bend)
                        dot (owner.projectSeconds (n.note.start + p.seconds), p.semitones, n.selected);
                }
            }
            else
            {
                const auto curve = studio::controlCurve (owner.controls, owner.lane);
                juce::Path path;
                float y = laneY (studio::defaultControlValue (owner.lane));
                path.startNewSubPath (static_cast<float> (area.getX()), y);
                for (size_t i = 0; i < curve.size(); ++i)
                {
                    const float x = xOf (owner.projectSeconds (curve[i].seconds));
                    if (i == 0 || ! curve[i - 1].ramp)
                        path.lineTo (x, y);
                    y = laneY (curve[i].value);
                    path.lineTo (x, y);
                }
                path.lineTo (static_cast<float> (area.getRight()), y);
                g.setColour (curve.empty() ? ui::Colours::textDim.withAlpha (0.5f) : colour.brighter (0.3f));
                g.strokePath (path, juce::PathStrokeType (1.8f));
                for (const auto& p : curve)
                    dot (owner.projectSeconds (p.seconds), p.value, false);
            }
            if (mode == Mode::curvePoint || mode == Mode::curveStroke)
            {
                // Lo que se está poniendo
                const auto text = isBendLane() ? (lastCurveValue > 0.0 ? "+" : "") + juce::String (lastCurveValue, 2).replaceCharacter ('.', ',') + " st"
                                               : juce::String (juce::roundToInt (lastCurveValue));
                g.setColour (ui::Colours::text);
                g.setFont (ui::makeFont (12.0f, true));
                g.drawText (text, juce::Rectangle<float> (xOf (lastCurveTime) + 8.0f, juce::jlimit (static_cast<float> (area.getY()), static_cast<float> (area.getBottom()) - 16.0f, laneY (lastCurveValue) - 18.0f), 80.0f, 16.0f).toNearestInt(),
                            juce::Justification::centredLeft);
            }
            g.restoreState();
        }

        void curveDown (const juce::MouseEvent& e)
        {
            const auto p = e.position;
            const double t = secondsAt (p.x);
            curveNote = isBendLane() ? bendNoteAt (t) : -1;
            curvePoint = curvePointAt (p, curveNote);
            if (e.mods.isPopupMenu())
            {
                showCurveMenu (curveNote, curvePoint);
                return;
            }
            if (isBendLane() && curveNote < 0)
                return;                                          // ahí no suena ninguna nota
            const double value = laneValueAt (p.y, e.mods.isAltDown());
            if (owner.pencil.getToggleState())
            {
                mode = Mode::curveStroke;
                strokeTo (t, laneValueAt (p.y, true), true);
                return;
            }
            mode = Mode::curvePoint;
            addedBefore = addedByClick;
            addedByClick = curvePoint < 0;
            if (addedByClick)
            {
                // En hueco: un punto nuevo, que se puede seguir arrastrando
                if (isBendLane())
                {
                    auto& n = owner.notes[static_cast<size_t> (curveNote)].note;
                    const studio::PitchPoint point { std::max (0.0, owner.sourceSeconds (t) - n.start), value };
                    const auto at = std::find_if (n.bend.begin(), n.bend.end(), [&point] (const auto& x) { return x.seconds > point.seconds; });
                    curvePoint = static_cast<int> (at - n.bend.begin());
                    n.bend.insert (at, point);
                }
                else
                {
                    auto curve = studio::controlCurve (owner.controls, owner.lane);
                    studio::ControlPoint point { std::max (0.0, owner.sourceSeconds (owner.snapProject (t, e.mods.isShiftDown() || e.mods.isAltDown()))), owner.lane, value, ! isSwitch() };
                    const auto at = std::find_if (curve.begin(), curve.end(), [&point] (const auto& x) { return x.seconds > point.seconds; });
                    if (at != curve.begin())
                        point.ramp = std::prev (at)->ramp;
                    curvePoint = static_cast<int> (at - curve.begin());
                    curve.insert (at, point);
                    studio::setControlCurve (owner.controls, owner.lane, curve);
                }
                changed = true;
            }
            lastCurveTime = t;
            lastCurveValue = value;
            repaint();
        }

        /** Pedales: o pisado o suelto, nunca en recta. */
        bool isSwitch() const { return owner.lane >= 64 && owner.lane <= 69; }

        void movePoint (const juce::MouseEvent& e)
        {
            const bool free = e.mods.isShiftDown() || e.mods.isAltDown();
            const double value = laneValueAt (e.position.y, e.mods.isAltDown());
            const double wanted = secondsAt (e.position.x);
            const auto between = [] (double t, double before, double after) { return after < before ? before : juce::jlimit (before, after, t); };
            constexpr double gap = 0.001;
            if (isBendLane())
            {
                auto& n = owner.notes[static_cast<size_t> (curveNote)].note;
                if (! juce::isPositiveAndBelow (curvePoint, static_cast<int> (n.bend.size())))
                    return;
                const auto i = static_cast<size_t> (curvePoint);
                const double low = i > 0 ? n.bend[i - 1].seconds + gap : 0.0, high = i + 1 < n.bend.size() ? n.bend[i + 1].seconds - gap : n.length;
                n.bend[i] = { between (owner.sourceSeconds (wanted) - n.start, low, high), value };
                lastCurveTime = owner.projectSeconds (n.start + n.bend[i].seconds);
            }
            else
            {
                auto curve = studio::controlCurve (owner.controls, owner.lane);
                if (! juce::isPositiveAndBelow (curvePoint, static_cast<int> (curve.size())))
                    return;
                const auto i = static_cast<size_t> (curvePoint);
                const double low = i > 0 ? curve[i - 1].seconds + gap : 0.0, high = i + 1 < curve.size() ? curve[i + 1].seconds - gap : studio::maxSequenceSeconds;
                curve[i].seconds = between (owner.sourceSeconds (owner.snapProject (wanted, free)), low, high);
                curve[i].value = value;
                lastCurveTime = owner.projectSeconds (curve[i].seconds);
                studio::setControlCurve (owner.controls, owner.lane, curve);
            }
            lastCurveValue = value;
            changed = true;
            repaint();
        }

        /** Lápiz: la curva sigue al ratón, con un punto cada pocos píxeles. */
        void strokeTo (double projectTime, double value, bool first)
        {
            if (! first && std::abs (projectTime - lastCurveTime) * pxPerSecond < 4.0)
                return;
            const double from = first ? projectTime : lastCurveTime, fromValue = first ? value : lastCurveValue;
            if (isBendLane())
            {
                auto& n = owner.notes[static_cast<size_t> (curveNote)].note;
                const auto inside = [&] (double t) { return juce::jlimit (0.0, n.length, owner.sourceSeconds (t) - n.start); };
                studio::drawStroke (n.bend, studio::PitchPoint { inside (from), fromValue }, studio::PitchPoint { inside (projectTime), value });
            }
            else
            {
                auto curve = studio::controlCurve (owner.controls, owner.lane);
                const auto inside = [&] (double t) { return std::max (0.0, owner.sourceSeconds (t)); };
                studio::drawStroke (curve, studio::ControlPoint { inside (from), owner.lane, fromValue }, studio::ControlPoint { inside (projectTime), owner.lane, value });
                if (isSwitch())
                    for (auto& c : curve)
                        c.ramp = false;
                studio::setControlCurve (owner.controls, owner.lane, curve);
            }
            lastCurveTime = projectTime;
            lastCurveValue = value;
            changed = true;
            repaint();
        }

        void removePoint (int note, int point)
        {
            if (isBendLane())
            {
                if (! juce::isPositiveAndBelow (note, static_cast<int> (owner.notes.size())))
                    return;
                auto& bend = owner.notes[static_cast<size_t> (note)].note.bend;
                if (! juce::isPositiveAndBelow (point, static_cast<int> (bend.size())))
                    return;
                bend.erase (bend.begin() + point);
                owner.commit (u ("Inflexión de las notas"));
                return;
            }
            auto curve = studio::controlCurve (owner.controls, owner.lane);
            if (! juce::isPositiveAndBelow (point, static_cast<int> (curve.size())))
                return;
            curve.erase (curve.begin() + point);
            studio::setControlCurve (owner.controls, owner.lane, curve);
            owner.commit (controlName (owner.lane));
        }

        void showCurveMenu (int note, int point)
        {
            juce::PopupMenu m;
            const auto curve = studio::controlCurve (owner.controls, isBendLane() ? -1 : owner.lane);
            m.addItem (1, u ("Quitar el punto (doble clic)"), point >= 0);
            if (isBendLane())
            {
                m.addSeparator();
                if (note >= 0 && ! owner.notes[static_cast<size_t> (note)].selected)
                    owner.selectNote (note, false);
                addBendItems (m, note >= 0 || owner.numSelected() > 0);
                m.addSeparator();
                juce::PopupMenu ranges;
                for (const int r : { 2, 5, 12, 24 })
                    ranges.addItem (100 + r, juce::String::fromUTF8 ("±") + juce::String (r) + u (" semitonos"), true, std::abs (bendRange - r) < 0.5);
                m.addSubMenu (u ("Escala"), ranges);
            }
            else
            {
                const bool ramp = point >= 0 && curve[static_cast<size_t> (point)].ramp;
                m.addItem (2, u ("Ir en recta hasta el siguiente"), point >= 0 && ! isSwitch(), ramp);
                m.addItem (3, u ("Escribir el valor..."), point >= 0);
                m.addSeparator();
                m.addItem (4, u ("Borrar toda la curva: ") + controlName (owner.lane), ! curve.empty());
            }
            juce::Component::SafePointer<Canvas> safe (this);
            const int lane = owner.lane;
            m.showMenuAsync (juce::PopupMenu::Options(), [safe, note, point, lane] (int r)
            {
                if (safe == nullptr || r <= 0 || safe->owner.lane != lane)
                    return;
                auto& o = safe->owner;
                if (r == 1)
                    safe->removePoint (note, point);
                else if (r >= 100)
                {
                    safe->bendRange = r - 100;
                    safe->repaint();
                }
                else if (r >= 50)
                    safe->applyBendItem (r);
                else if (r == 4)
                {
                    studio::setControlCurve (o.controls, lane, {});
                    o.commit (controlName (lane));
                }
                else
                {
                    auto points = studio::controlCurve (o.controls, lane);
                    if (! juce::isPositiveAndBelow (point, static_cast<int> (points.size())))
                        return;
                    if (r == 2)
                    {
                        auto& target = points[static_cast<size_t> (point)];
                        target.ramp = ! target.ramp;
                        studio::setControlCurve (o.controls, lane, points);
                        o.commit (controlName (lane));
                    }
                    else
                        safe->askValue (point);
                }
            });
        }

        void askValue (int point)
        {
            const int lane = owner.lane;
            const auto curve = studio::controlCurve (owner.controls, lane);
            auto* w = new juce::AlertWindow (controlName (lane), u ("Valor (0-127):"), juce::MessageBoxIconType::NoIcon, &owner);
            w->addTextEditor ("value", juce::String (juce::roundToInt (curve[static_cast<size_t> (point)].value)));
            w->getTextEditor ("value")->setInputRestrictions (3, "0123456789");
            w->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            juce::Component::SafePointer<Canvas> safe (this);
            const auto time = curve[static_cast<size_t> (point)].seconds;
            w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, lane, time] (int result)
            {
                if (safe == nullptr || result != 1 || w->getTextEditorContents ("value").isEmpty())
                    return;
                auto points = studio::controlCurve (safe->owner.controls, lane);
                for (auto& p : points)
                    if (std::abs (p.seconds - time) < 1.0e-9)
                        p.value = juce::jlimit (0, 127, w->getTextEditorContents ("value").getIntValue());
                studio::setControlCurve (safe->owner.controls, lane, points);
                safe->owner.commit (controlName (lane));
            }), true);
        }

        static void addBendItems (juce::PopupMenu& m, bool enabled)
        {
            m.addItem (50, u ("Inflexión: entrar desde abajo"), enabled);
            m.addItem (51, u ("Inflexión: entrar desde arriba"), enabled);
            m.addItem (52, u ("Inflexión: caída al final"), enabled);
            m.addItem (53, u ("Inflexión: vibrato"), enabled);
            m.addItem (54, u ("Quitar la inflexión"), enabled);
        }
        void applyBendItem (int r)
        {
            owner.bendSelected (r == 54 ? std::nullopt : std::optional<studio::BendShape> (static_cast<studio::BendShape> (r - 50)));
        }

        void paintTimeLines (juce::Graphics& g, juce::Rectangle<int> area)
        {
            const auto& map = owner.studio.getTempoMap();
            const double t0 = secondsAt (static_cast<float> (area.getX())), t1 = secondsAt (static_cast<float> (area.getRight()));
            // Divisiones solo si caben (y pulsos, y compases)
            const double grid = owner.gridBeats();
            auto fits = [&] (double beats) { return map.gridSecondsAt (std::max (0.0, t0), beats) * pxPerSecond >= 5.0; };
            const double step = grid > 0.0 && fits (grid) ? grid : fits (1.0) ? 1.0 : 0.0;
            auto line = [&] (double t, juce::Colour c)
            {
                g.setColour (c);
                g.fillRect (xOf (t), static_cast<float> (area.getY()), 1.0f, static_cast<float> (area.getHeight()));
            };
            // Los tresillos no pasan por los pulsos en todas las casillas: se dibujan aparte
            if (step > 0.0 && std::abs (step - 1.0) > 1.0e-9 && fits (1.0))
                map.forEachLine (t0, t1, 1.0, [&] (double t, studio::TempoMap::Line kind, std::int64_t)
                {
                    if (kind == studio::TempoMap::Line::beat)
                        line (t, ui::Colours::outline.withAlpha (0.4f));
                });
            map.forEachLine (t0, t1, step, [&] (double t, studio::TempoMap::Line kind, std::int64_t)
            {
                if (kind == studio::TempoMap::Line::bar)
                {
                    if (map.gridSecondsAt (t, 0.0) * pxPerSecond >= 5.0)
                        line (t, ui::Colours::brassDark.withAlpha (0.8f));
                }
                else
                    line (t, ui::Colours::outline.withAlpha (kind == studio::TempoMap::Line::beat ? 0.4f : 0.18f));
            });
        }

        void paintRuler (juce::Graphics& g)
        {
            const juce::Rectangle<int> r (keysWidth(), 0, getWidth() - keysWidth(), rulerHeight);
            g.setColour (ui::Colours::panel);
            g.fillRect (r);
            const auto& map = owner.studio.getTempoMap();
            g.setFont (ui::makeFont (11.5f));
            const double t0 = secondsAt (static_cast<float> (r.getX())), t1 = secondsAt (static_cast<float> (r.getRight()));
            map.forEachLine (t0, t1, 0.0, [&] (double t, studio::TempoMap::Line, std::int64_t bar)
            {
                const double barPx = map.gridSecondsAt (t, 0.0) * pxPerSecond;
                const int every = barPx < 30.0 ? 4 : barPx < 60.0 ? 2 : 1;
                if ((bar - 1) % every != 0)
                    return;
                const float x = xOf (t);
                g.setColour (ui::Colours::brass);
                g.fillRect (x, static_cast<float> (rulerHeight - 8), 1.0f, 8.0f);
                g.setColour (ui::Colours::textDim);
                g.drawText (juce::String (bar), juce::Rectangle<float> (x + 3.0f, 0.0f, 40.0f, static_cast<float> (rulerHeight)).toNearestInt(),
                            juce::Justification::centredLeft);
            });
            g.setColour (ui::Colours::panelRaised);
            g.fillRect (0, 0, keysWidth(), rulerHeight);
            g.setColour (ui::Colours::panelRaised);
            g.fillRect (0, getHeight() - velocityLane() - laneGap, keysWidth(), velocityLane() + laneGap);
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (11.0f));
            if (owner.lane == laneVelocity)
                g.drawText (u ("Fuerza"), juce::Rectangle<int> (0, getHeight() - velocityLane(), keysWidth() - 6, 18), juce::Justification::centredRight);
        }

        void paintKeys (juce::Graphics& g, bool drums)
        {
            const juce::Rectangle<int> keys (0, rulerHeight, keysWidth(), gridArea().getHeight());
            g.saveState();
            g.reduceClipRegion (keys);
            g.setFont (ui::makeFont (std::min (11.0f, rowHeight - 1.5f)));
            const int shown = shownPitch();
            for (int p = 0; p < 128; ++p)
            {
                const float y = yOf (p);
                if (y > static_cast<float> (keys.getBottom()) || y + rowHeight < static_cast<float> (keys.getY()))
                    continue;
                const bool black = isBlackKey (p);
                const bool down = p == shown;
                auto r = juce::Rectangle<float> (0.0f, y, static_cast<float> (keysWidth()), rowHeight);
                g.setColour (down ? ui::Colours::amber : (black && ! drums) ? juce::Colour (0xff1a1612) : juce::Colour (0xffe9e1d0));
                g.fillRect (drums || ! black ? r : r.withWidth (r.getWidth() * 0.62f));
                if (black && ! drums)
                {
                    g.setColour (juce::Colour (0xffe9e1d0));
                    g.fillRect (r.withTrimmedLeft (r.getWidth() * 0.62f));
                }
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.fillRect (r.getX(), r.getBottom() - 1.0f, r.getWidth(), 1.0f);
                juce::String label;
                if (drums)
                    label = drumName (p).isNotEmpty() ? drumName (p) + " (" + juce::String (p) + ")" : juce::String (p);
                else if (p % 12 == 0)
                    label = noteName (p);
                if (label.isNotEmpty() && rowHeight >= 8.0f && ! down)
                {
                    g.setColour (juce::Colour (0xff3a2f24));
                    g.drawText (label, r.reduced (4.0f, 0.0f).toNearestInt(), drums ? juce::Justification::centredLeft : juce::Justification::centredRight, true);
                }
            }
            // La marcada, siempre con su nombre y a un tamaño que se lea, aunque las filas sean bajas
            if (shown >= 0)
            {
                const auto font = ui::makeFont (12.5f, true);
                const auto plate = juce::Rectangle<float> (0.0f, yOf (shown), static_cast<float> (keysWidth()), rowHeight)
                                       .withSizeKeepingCentre (static_cast<float> (keysWidth()), std::max (rowHeight, font.getHeight() + 2.0f))
                                       .constrainedWithin (keys.toFloat());
                g.setColour (ui::Colours::amber);
                g.fillRect (plate);
                g.setColour (juce::Colours::black);
                g.setFont (font);
                g.drawText (pitchText (shown), plate.reduced (4.0f, 0.0f).toNearestInt(), drums ? juce::Justification::centredLeft : juce::Justification::centredRight, true);
            }
            g.restoreState();
        }

        void paintVelocity (juce::Graphics& g, juce::Colour colour)
        {
            const auto area = velocityArea();
            g.setColour (ui::Colours::panel.withAlpha (0.6f));
            g.fillRect (area);
            g.saveState();
            g.reduceClipRegion (area);
            for (const auto& n : owner.notes)
            {
                const float x = xOf (owner.projectSeconds (n.note.start));
                if (x < static_cast<float> (area.getX()) - 4.0f || x > static_cast<float> (area.getRight()))
                    continue;
                const float h = (static_cast<float> (area.getHeight()) - 6.0f) * static_cast<float> (n.note.velocity) / 127.0f;
                g.setColour (n.selected ? ui::Colours::amber : colour.brighter (0.3f));
                g.fillRect (x - 1.5f, static_cast<float> (area.getBottom()) - h, 3.0f, h);
                g.fillEllipse (x - 3.5f, static_cast<float> (area.getBottom()) - h - 3.5f, 7.0f, 7.0f);
            }
            g.restoreState();
        }

        // --- Ratón -----------------------------------------------------------------------------
        int noteAt (juce::Point<float> p) const
        {
            for (int i = static_cast<int> (owner.notes.size()) - 1; i >= 0; --i)
                if (noteRect (owner.notes[static_cast<size_t> (i)].note).contains (p))
                    return i;
            return -1;
        }

        void mouseExit (const juce::MouseEvent&) override
        {
            if (mode == Mode::none && hoverPitch >= 0)
            {
                hoverPitch = -1;
                repaint();
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto p = e.position;
            pointAt (p);
            if (onLaneEdge (p))
            {
                setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
                return;
            }
            if (owner.lane != laneVelocity && velocityArea().toFloat().contains (p))
            {
                const int note = isBendLane() ? bendNoteAt (secondsAt (p.x)) : -1;
                setMouseCursor (curvePointAt (p, note) >= 0 ? juce::MouseCursor::DraggingHandCursor
                                : isBendLane() && note < 0  ? juce::MouseCursor::NormalCursor : juce::MouseCursor::CrosshairCursor);
                return;
            }
            if (! gridArea().toFloat().contains (p))
            {
                setMouseCursor (juce::MouseCursor::NormalCursor);
                return;
            }
            const int i = noteAt (p);
            if (i >= 0)
            {
                const auto r = noteRect (owner.notes[static_cast<size_t> (i)].note);
                setMouseCursor (r.getWidth() > 10.0f && p.x > r.getRight() - 6.0f ? juce::MouseCursor::LeftRightResizeCursor
                                                                                 : juce::MouseCursor::DraggingHandCursor);
            }
            else
            {
                setMouseCursor (owner.pencil.getToggleState() ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            owner.grabKeyboardFocus();
            const auto p = e.position;
            pointer = p;
            changed = false;
            dragged = false;
            unselectOnUp = -1;
            copying = false;
            dragTime = secondsAt (p.x);
            dragRow = rowAt (p.y);
            pencilledBefore = std::exchange (pencilled, false);

            // Teclado: suena la nota
            if (p.x < static_cast<float> (keysWidth()) && p.y >= static_cast<float> (rulerHeight) && p.y < static_cast<float> (gridArea().getBottom()))
            {
                heldKey = pitchAt (p.y);
                owner.studio.playTrackNote (owner.track, heldKey, 100);
                mode = Mode::keys;
                repaint();
                return;
            }
            if (onLaneEdge (p))
            {
                mode = Mode::laneEdge;
                return;
            }
            if (owner.lane != laneVelocity && velocityArea().toFloat().contains (p))
            {
                curveDown (e);
                return;
            }
            // Fuerza
            if (velocityArea().toFloat().contains (p))
            {
                mode = Mode::velocity;
                velocityDrag (p);
                return;
            }
            // Regla: mover el cursor del estudio
            if (p.y < static_cast<float> (rulerHeight))
            {
                if (! owner.studio.isRecording())
                    owner.studio.locate (static_cast<std::int64_t> (std::max (0.0, secondsAt (p.x)) * owner.sampleRate));
                repaint();
                return;
            }
            if (! gridArea().toFloat().contains (p))
                return;

            const int i = noteAt (p);
            if (e.mods.isPopupMenu())
            {
                if (i >= 0 && ! owner.notes[static_cast<size_t> (i)].selected)
                    owner.selectNote (i, false);
                showMenu();
                return;
            }
            if (i >= 0)
            {
                auto& n = owner.notes[static_cast<size_t> (i)];
                if (e.mods.isShiftDown() || e.mods.isCommandDown())
                {
                    // Una ya elegida solo se suelta si no se arrastra: con Ctrl se copia y con Mayús va sin rejilla
                    if (n.selected)
                        unselectOnUp = i;
                    n.selected = true;
                    copying = e.mods.isCommandDown();
                    repaint();
                    owner.updateControls();
                }
                else if (! n.selected)
                {
                    owner.selectNote (i, false);
                }
                anchor = i;
                origin = owner.notes;
                const auto r = noteRect (n.note);
                mode = r.getWidth() > 10.0f && p.x > r.getRight() - 6.0f && ! copying ? Mode::resize : Mode::move;
                lastPreviewPitch = n.note.pitch;
                owner.studio.playTrackNote (owner.track, n.note.pitch, n.note.velocity);
                return;
            }

            // Hueco
            if (owner.pencil.getToggleState())
            {
                const double t = secondsAt (p.x);
                const double start = e.mods.isAltDown() ? t : owner.floorProject (t);
                const double length = owner.stepSeconds (start);
                if (owner.sourceSeconds (start) < 0.0)
                    return;
                for (auto& n : owner.notes)
                    n.selected = false;
                owner.notes.push_back ({ { owner.sourceSeconds (start), length, pitchAt (p.y), lastVelocity }, true });
                anchor = static_cast<int> (owner.notes.size()) - 1;
                origin = owner.notes;
                mode = Mode::resize;
                changed = true;
                pencilled = true;
                lastPreviewPitch = pitchAt (p.y);
                owner.studio.playTrackNote (owner.track, lastPreviewPitch, lastVelocity);
                description = u ("Añadir nota");
                repaint();
                return;
            }
            if (! e.mods.isShiftDown())
                owner.clearSelection();
            origin = owner.notes;            // lo que ya estaba elegido (con Mayús) se conserva; el resto, según el recuadro
            mode = Mode::rubberBand;
        }

        /** En qué fila cae una altura, con decimales: no cambia al desplazar la vista. */
        float rowAt (float y) const { return topPitch - (y - static_cast<float> (rulerHeight)) / rowHeight; }

        /** El recuadro, desde donde se empezó (en tiempo y nota) hasta el puntero. */
        juce::Rectangle<float> rubberRect() const
        {
            return { juce::Point<float> (xOf (dragTime), static_cast<float> (rulerHeight) + (topPitch - dragRow) * rowHeight), pointer };
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            const auto p = e.position;
            pointer = p;
            switch (mode)
            {
                case Mode::keys:
                {
                    const int pitch = pitchAt (juce::jlimit (static_cast<float> (rulerHeight), static_cast<float> (gridArea().getBottom() - 1), p.y));
                    if (pitch != heldKey)
                    {
                        owner.studio.playTrackNote (owner.track, heldKey, 0);
                        heldKey = pitch;
                        owner.studio.playTrackNote (owner.track, heldKey, 100);
                        repaint();
                    }
                    return;
                }
                case Mode::velocity:
                    velocityDrag (p);
                    return;
                case Mode::laneEdge:
                    laneHeight = std::max (minLaneHeight, getHeight() - static_cast<int> (p.y) - laneGap / 2);
                    laneHeight = std::min (laneHeight, std::max (minLaneHeight, getHeight() / 2));
                    clampView();
                    repaint();
                    return;
                case Mode::curvePoint:
                    if (changed || e.getDistanceFromDragStart() >= 3)
                        movePoint (e);
                    return;
                case Mode::curveStroke:
                    strokeTo (secondsAt (juce::jlimit (static_cast<float> (keysWidth()), static_cast<float> (getWidth()), p.x)), laneValueAt (p.y, true), false);       // a mano alzada, sin escalones
                    return;
                case Mode::rubberBand:
                case Mode::move:
                case Mode::resize:
                    if (dragged || e.getDistanceFromDragStart() >= 3)
                        dragTo (p, e.mods);
                    return;
                case Mode::none:
                    return;
            }
        }

        /** Copias de las elegidas para llevarlas: las de antes se quedan donde estaban. */
        void startCopying()
        {
            std::vector<EditNote> copies;
            int newAnchor = anchor;
            for (size_t i = 0; i < origin.size(); ++i)
                if (origin[i].selected)
                {
                    if (static_cast<int> (i) == anchor)
                        newAnchor = static_cast<int> (origin.size() + copies.size());
                    copies.push_back (origin[i]);
                    origin[i].selected = false;
                }
            origin.insert (origin.end(), copies.begin(), copies.end());
            anchor = newAnchor;
        }

        void dragTo (juce::Point<float> p, const juce::ModifierKeys& mods)
        {
            if (! std::exchange (dragged, true) && copying && mode == Mode::move)
                startCopying();
            switch (mode)
            {
                case Mode::rubberBand:
                {
                    const auto rubber = rubberRect();
                    // Se mira entero cada vez: al encoger el recuadro, lo que queda fuera se suelta
                    for (size_t i = 0; i < owner.notes.size(); ++i)
                        owner.notes[i].selected = (i < origin.size() && origin[i].selected) || noteRect (owner.notes[i].note).intersects (rubber);
                    owner.updateControls();
                    repaint();
                    return;
                }
                case Mode::move:
                case Mode::resize:
                {
                    const bool free = mods.isShiftDown() || mods.isAltDown();
                    const double dx = secondsAt (p.x) - dragTime;
                    const auto& a = origin[static_cast<size_t> (anchor)].note;
                    owner.notes = origin;
                    if (mode == Mode::move)
                    {
                        const double target = owner.snapProject (owner.projectSeconds (a.start) + dx, free);
                        const double dt = target - owner.projectSeconds (a.start);
                        const int dp = static_cast<int> (std::lround (rowAt (p.y) - dragRow));
                        // Que ninguna nota se salga por delante de la toma ni del teclado
                        double minStart = 1.0e9;
                        int minPitch = 127, maxPitch = 0;
                        for (const auto& n : origin)
                            if (n.selected)
                            {
                                minStart = std::min (minStart, n.note.start);
                                minPitch = std::min (minPitch, n.note.pitch);
                                maxPitch = std::max (maxPitch, n.note.pitch);
                            }
                        const double safeDt = std::max (dt, -minStart);
                        const int safeDp = juce::jlimit (-minPitch, 127 - maxPitch, dp);
                        for (auto& n : owner.notes)
                            if (n.selected)
                            {
                                n.note.start += safeDt;
                                n.note.pitch += safeDp;
                            }
                        const int pitch = a.pitch + safeDp;
                        if (pitch != lastPreviewPitch)
                        {
                            owner.studio.playTrackNote (owner.track, lastPreviewPitch, 0);
                            owner.studio.playTrackNote (owner.track, pitch, a.velocity);
                            lastPreviewPitch = pitch;
                        }
                        if (description.isEmpty())
                            description = copying ? u ("Copiar notas") : u ("Mover notas");
                    }
                    else
                    {
                        const double end = owner.projectSeconds (a.start + a.length);
                        const double target = owner.snapProject (end + dx, free);
                        const double delta = target - end;
                        const double minimum = owner.gridBeats() >= 0.0 && ! free ? owner.stepSeconds (owner.projectSeconds (a.start)) : studio::minNoteLength;
                        for (auto& n : owner.notes)
                            if (n.selected)
                                n.note.length = std::max (std::min (minimum, n.note.length), n.note.length + delta);
                        if (description.isEmpty())
                            description = u ("Alargar notas");
                    }
                    changed = true;
                    repaint();
                    return;
                }
                case Mode::none:
                case Mode::keys:
                case Mode::velocity:
                case Mode::laneEdge:
                case Mode::curvePoint:
                case Mode::curveStroke:
                    return;
            }
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            const auto finished = mode;
            releasePreview();
            mode = Mode::none;
            pointAt (e.position);
            if (finished == Mode::keys)
            {
                repaint();
                return;
            }
            if (finished == Mode::move && ! dragged && juce::isPositiveAndBelow (unselectOnUp, static_cast<int> (owner.notes.size())))
                owner.notes[static_cast<size_t> (unselectOnUp)].selected = false;
            if (finished == Mode::resize && anchor >= 0 && anchor < static_cast<int> (owner.notes.size()))
                lastLength = owner.notes[static_cast<size_t> (anchor)].note.length;
            if (changed && description.isNotEmpty())
                owner.commit (description);
            else if (finished == Mode::velocity && changed)
                owner.commit (u ("Fuerza de las notas"));
            else if ((finished == Mode::curvePoint || finished == Mode::curveStroke) && changed)
                owner.commit (isBendLane() ? u ("Inflexión de las notas") : controlName (owner.lane));
            changed = false;
            description.clear();
            repaint();
            owner.updateControls();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (owner.lane != laneVelocity && velocityArea().toFloat().contains (e.position))
            {
                // El primer clic pudo poner el punto: el doble clic en hueco lo deja puesto y en uno que ya estaba lo quita
                const int note = isBendLane() ? bendNoteAt (secondsAt (e.position.x)) : -1;
                if (const int point = curvePointAt (e.position, note); point >= 0 && ! addedBefore && ! owner.pencil.getToggleState())
                    removePoint (note, point);
                return;
            }
            if (! gridArea().toFloat().contains (e.position))
                return;
            const int i = noteAt (e.position);
            // Con el lápiz, el primer clic ya la ha puesto: el doble clic solo borra las que estaban
            if (owner.pencil.getToggleState() && (i < 0 || pencilled || pencilledBefore))
                return;
            if (i >= 0)
            {
                owner.clearSelection();
                owner.selectNote (i, false);
                owner.deleteSelected();
                return;
            }
            const double start = owner.floorProject (secondsAt (e.position.x));
            if (owner.addNote (start, pitchAt (e.position.y), lastLength > 0.0 ? lastLength : owner.stepSeconds (start), lastVelocity))
                owner.blip (pitchAt (e.position.y), lastVelocity);
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            moved = true;
            const float delta = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
            const bool sideways = e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY);
            // Encima de la regla de compases, la rueda sola también acerca y aleja
            if (e.mods.isCommandDown() || (e.position.y < static_cast<float> (rulerHeight) && ! e.mods.isAltDown() && ! sideways))
            {
                const double anchorTime = secondsAt (std::max (e.position.x, static_cast<float> (keysWidth())));
                pxPerSecond *= std::pow (2.0, static_cast<double> (delta) * 1.6);
                clampView();
                viewStart = anchorTime - std::max (0.0f, e.position.x - static_cast<float> (keysWidth())) / pxPerSecond;
            }
            else if (e.mods.isAltDown())
            {
                rowHeight = juce::jlimit (6.0f, 28.0f, rowHeight + (delta > 0.0f ? 1.0f : -1.0f));
            }
            else if (sideways)
            {
                viewStart -= static_cast<double> (delta) * (getWidth() - keysWidth()) / pxPerSecond * 0.3;
            }
            else
            {
                topPitch += delta * 8.0f;
            }
            clampView();
            pointAt (e.position);            // bajo el puntero ha quedado otra nota
            repaint();
        }

        int lastVelocity = 100;
        double lastLength = 0.0;

    private:
        enum class Mode { none, keys, velocity, rubberBand, move, resize, laneEdge, curvePoint, curveStroke };

        /** El borde de arriba del carril, que se arrastra para darle más o menos sitio. */
        bool onLaneEdge (juce::Point<float> p) const
        {
            const float edge = static_cast<float> (getHeight() - velocityLane());
            return p.y >= edge - static_cast<float> (laneGap) && p.y < edge;
        }

        /** Apaga la nota que suena mientras se pulsa (tecla del piano roll o nota que se arrastra o se dibuja). */
        void releasePreview()
        {
            if (mode == Mode::keys && heldKey >= 0)
                owner.studio.playTrackNote (owner.track, heldKey, 0);
            else if ((mode == Mode::move || mode == Mode::resize) && lastPreviewPitch >= 0)
                owner.studio.playTrackNote (owner.track, lastPreviewPitch, 0);
            heldKey = -1;
            lastPreviewPitch = -1;
        }

        void velocityDrag (juce::Point<float> p)
        {
            const auto area = velocityArea().toFloat();
            const int velocity = juce::jlimit (1, 127, static_cast<int> (std::lround ((area.getBottom() - p.y) / (area.getHeight() - 6.0f) * 127.0f)));
            // La nota más cercana en horizontal (y, si está seleccionada, todas las seleccionadas)
            int best = -1;
            float bestDistance = 6.0f;
            for (int i = 0; i < static_cast<int> (owner.notes.size()); ++i)
            {
                const float d = std::abs (xOf (owner.projectSeconds (owner.notes[static_cast<size_t> (i)].note.start)) - p.x);
                if (d < bestDistance)
                {
                    bestDistance = d;
                    best = i;
                }
            }
            if (best < 0)
                return;
            const bool group = owner.notes[static_cast<size_t> (best)].selected;
            for (int i = 0; i < static_cast<int> (owner.notes.size()); ++i)
                if (i == best || (group && owner.notes[static_cast<size_t> (i)].selected))
                    owner.notes[static_cast<size_t> (i)].note.velocity = velocity;
            lastVelocity = velocity;
            changed = true;
            repaint();
        }

        void showMenu()
        {
            juce::PopupMenu m;
            const bool any = owner.numSelected() > 0;
            m.addItem (1, u ("Borrar (Supr)"), any);
            m.addItem (2, u ("Duplicar detrás (Ctrl+D)"), any);
            m.addItem (3, u ("Copiar (Ctrl+C)"), any);
            m.addItem (4, u ("Pegar en el cursor (Ctrl+V)"), ! owner.clipboard.empty());
            m.addSeparator();
            m.addItem (5, u ("Cuantizar a la rejilla (Q)"), any);
            m.addItem (6, u ("Subir una octava"), any);
            m.addItem (7, u ("Bajar una octava"), any);
            m.addItem (8, u ("Seleccionar todo (Ctrl+A)"));
            m.addSeparator();
            juce::PopupMenu bends;
            addBendItems (bends, any);
            m.addSubMenu (u ("Inflexión"), bends, any);
            juce::Component::SafePointer<Canvas> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options(), [safe] (int r)
            {
                if (safe == nullptr)
                    return;
                if (r >= 50)
                {
                    safe->applyBendItem (r);
                    return;
                }
                auto& o = safe->owner;
                switch (r)
                {
                    case 1: o.deleteSelected(); break;
                    case 2: o.duplicateSelected(); break;
                    case 3: o.copySelected(); break;
                    case 4: o.pasteAt (static_cast<double> (o.studio.getPosition()) / o.sampleRate); break;
                    case 5: o.quantizeSelected (1.0, false); break;
                    case 6: o.transposeSelected (12); break;
                    case 7: o.transposeSelected (-12); break;
                    case 8: o.selectAll(); break;
                    default: break;
                }
            });
        }

        PianoRoll& owner;
        Mode mode = Mode::none;
        int anchor = -1;
        int heldKey = -1;
        int lastPreviewPitch = -1;
        int hoverPitch = -1;                         // la nota bajo el puntero, sin pulsar
        juce::Point<float> pointer;
        bool changed = false;
        bool addedByClick = false, addedBefore = false;     // el último clic en la curva, y el anterior, pusieron un punto
        int curveNote = -1, curvePoint = -1;         // lo que se arrastra en el carril de curvas
        double lastCurveTime = 0.0, lastCurveValue = 0.0;
        juce::String description;
        std::vector<EditNote> origin;
        double dragTime = 0.0;                       // dónde se pulsó, en segundos y en notas
        float dragRow = 0.0f;
        bool dragged = false, copying = false;       // con Ctrl, se llevan copias
        int unselectOnUp = -1;
        bool pencilled = false, pencilledBefore = false;     // el último clic, y el anterior, pusieron una nota con el lápiz
    };

    // =====================================================================================
    class PianoRoll::Bars final : public juce::ScrollBar::Listener
    {
    public:
        explicit Bars (PianoRoll& o) : owner (o) {}
        void scrollBarMoved (juce::ScrollBar* bar, double start) override
        {
            auto& c = *owner.canvas;
            if (bar == &owner.horizontalBar)
                c.viewStart = start;
            else
                c.topPitch = static_cast<float> (127.0 - start);
            c.moved = true;
            c.clampView();
            c.repaint();
        }

    private:
        PianoRoll& owner;
    };

    void PianoRoll::syncBars()
    {
        if (canvas == nullptr || canvas->getWidth() <= canvas->keysWidth())
            return;
        // Un poco más allá de la toma, para poder escribir detrás
        const auto* tc = placement();
        const double start = tc != nullptr ? static_cast<double> (tc->start) / sampleRate : 0.0, end = tc != nullptr ? static_cast<double> (tc->end()) / sampleRate : 1.0;
        const double shown = canvas->visibleSeconds(), margin = std::max (shown * 0.5, 4.0 * studio.getTempoMap().gridSecondsAt (std::max (0.0, end), 0.0));
        horizontalBar.setRangeLimits (std::min (std::max (-1.0, start - margin), canvas->viewStart), std::max (end + margin, canvas->viewStart + shown), juce::dontSendNotification);
        horizontalBar.setCurrentRange (canvas->viewStart, shown, juce::dontSendNotification);
        verticalBar.setRangeLimits (0.0, 128.0, juce::dontSendNotification);
        verticalBar.setCurrentRange (127.0 - canvas->topPitch, std::min (128.0f, canvas->visibleRows()), juce::dontSendNotification);
    }

    void PianoRoll::blip (int pitch, int velocity)
    {
        studio.playTrackNote (track, pitch, velocity);
        juce::Timer::callAfterDelay (220, [safe = juce::Component::SafePointer<PianoRoll> (this), pitch, id = studio.getTrack (track).id]
        {
            // Aunque se haya cerrado, el estudio la apaga al parar; si la pista ya es otra, no se toca
            if (safe != nullptr && juce::isPositiveAndBelow (safe->track, safe->studio.getNumTracks()) && safe->studio.getTrack (safe->track).id == id)
                safe->studio.playTrackNote (safe->track, pitch, 0);
        });
    }

    PianoRoll::PianoRoll (studio::StudioEngine& s, int trackIndex, int clipIdx)
        : studio (s), track (trackIndex), clipIndex (clipIdx)
    {
        setWantsKeyboardFocus (true);
        if (! juce::isPositiveAndBelow (track, studio.getNumTracks()) || ! studio.getTrack (track).isMidi()
            || ! juce::isPositiveAndBelow (clipIndex, static_cast<int> (studio.getTrack (track).clips.size())))
        {
            error = u ("No es una toma MIDI.");
            return;
        }
        clipId = studio.getTrack (track).clips[static_cast<size_t> (clipIndex)].clipId;
        clipUid = studio.getTrack (track).clips[static_cast<size_t> (clipIndex)].uid;
        if (! resync (false))
        {
            error = u ("No es una toma MIDI.");
            return;
        }

        lane = habits.lane;
        canvas = std::make_unique<Canvas> (*this);
        addAndMakeVisible (*canvas);
        bars = std::make_unique<Bars> (*this);
        for (auto* b : { &horizontalBar, &verticalBar })
        {
            b->setAutoHide (false);
            b->addListener (bars.get());
            addAndMakeVisible (*b);
        }

        title.setFont (ui::makeFont (17.0f, true));
        title.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        hint.setFont (ui::makeFont (12.0f));
        hint.setColour (juce::Label::textColourId, ui::Colours::textDim);
        keyTexts.watch ([this]
        {
            hint.setText (keys::shortcuts().fill ("pianoroll", u ("Doble clic: añadir o borrar nota · arrastrar: mover (Ctrl: copiar · Mayús: sin rejilla) · borde derecho: alargar · abajo: fuerza o curvas · "
                                                                 "{pencil}: lápiz · {quantize}: cuantizar · {up} {down}: semitono · {octave.up} {octave.down}: octava · "
                                                                 "Ctrl+rueda: zoom · Alt+rueda: alto · {zoom.fit}: toda la toma")), juce::dontSendNotification);
        });
        ui::styleCaption (gridCaption, u ("Rejilla"));
        ui::styleCaption (velocityCaption, u ("Fuerza"));
        for (auto* l : { &title, &hint, &gridCaption, &velocityCaption })
            addAndMakeVisible (*l);

        for (int i = 0; i < static_cast<int> (std::size (gridChoices)); ++i)
            gridBox.addItem (u (gridChoices[i].name), i + 1);
        gridBox.setSelectedId (habits.grid, juce::dontSendNotification);
        gridBox.onChange = [this] { habits.grid = gridBox.getSelectedId(); canvas->repaint(); };
        gridBox.setTooltip (u ("Rejilla para colocar, mover y cuantizar las notas (Mayús al arrastrar: sin rejilla)"));
        addAndMakeVisible (gridBox);

        pencil.setButtonText (u ("Lápiz"));
        pencil.setTooltip (u ("Con el lápiz, un clic en un hueco pone una nota y arrastrando se alarga"));
        pencil.setWantsKeyboardFocus (false);
        pencil.setToggleState (habits.pencil, juce::dontSendNotification);
        pencil.onClick = [this] { habits.pencil = pencil.getToggleState(); canvas->repaint(); };
        addAndMakeVisible (pencil);

        struct Tool { juce::Button* b; const char* text; const char* tip; std::function<void()> action; };
        const std::vector<Tool> tools = {
            { &quantizeButton, "Cuantizar...", "Llevar las notas a la rejilla (las seleccionadas, o todas)", [this] { showQuantizeMenu(); } },
            { &transposeButton, "Transponer...", "Subir o bajar las notas seleccionadas (o todas)", [this] { showTransposeMenu(); } },
            { &playButton, "Escuchar", "Reproducir el estudio desde el principio de la toma (Espacio)", [this]
              {
                  if (studio.isPlaying())
                      studio.stop();
                  else if (const auto* tc = placement())
                  {
                      studio.locate (tc->start);
                      studio.play();
                  }
              } },
            { &undoButton, "Deshacer", "Deshacer en el estudio (Ctrl+Z)", [this] { studio.undo(); } },
            { &redoButton, "Rehacer", "Rehacer (Ctrl+Y)", [this] { studio.redo(); } },
            { &closeButton, "Cerrar", "Cerrar el piano roll (los cambios ya están en la toma)", [this] { if (onClose) onClose(); } },
        };
        for (const auto& t : tools)
        {
            t.b->setButtonText (u (t.text));
            t.b->setTooltip (u (t.tip));
            t.b->onClick = t.action;
            t.b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*t.b);
        }
        ui::setPrimary (playButton);

        velocitySlider.setRange (1.0, 127.0, 1.0);
        velocitySlider.setValue (habits.velocity, juce::dontSendNotification);
        velocitySlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 22);
        velocitySlider.setTooltip (u ("Fuerza (velocidad MIDI) de las notas seleccionadas y de las nuevas"));
        velocitySlider.onDragEnd = [this] { setVelocitySelected (static_cast<int> (velocitySlider.getValue())); };
        velocitySlider.onValueChange = [this]
        {
            if (! velocitySlider.isMouseButtonDown())
                setVelocitySelected (static_cast<int> (velocitySlider.getValue()));
        };
        addAndMakeVisible (velocitySlider);

        ui::styleCaption (laneCaption, u ("Debajo"));
        addAndMakeVisible (laneCaption);
        ui::setHelp (laneBox, u ("Debajo de las notas\nQué se ve y se dibuja en el carril de abajo: la fuerza, la inflexión del tono de cada nota o un controlador MIDI "
                                 "(modulación, expresión, pedal...). Los que ya tienen puntos en esta toma llevan un punto delante."));
        laneBox.setWantsKeyboardFocus (false);
        laneBox.onChange = [this]
        {
            const int id = laneBox.getSelectedId();
            if (id == 3)
                askControlNumber();
            else if (id > 0)
                setLane (id == 1 ? laneVelocity : id == 2 ? laneBend : id - 10);
        };
        addAndMakeVisible (laneBox);
        fillLaneBox();

        ui::setHelp (*canvas, u ("Piano roll\nCada fila es una nota (a la izquierda, el teclado: haz clic para oírla). La nota que señalas, pones o mueves se marca en el teclado con su nombre. Doble clic en un hueco pone una nota; "
                                 "doble clic en una nota la borra. Arrastra una nota para moverla (con Ctrl, se copia) y su borde derecho para alargarla. Si pones una nota fuera de la toma, la toma se alarga. "
                                 "Abajo, la fuerza de cada nota: arrástrala arriba o abajo. Lo sombreado queda fuera del trozo que suena.\n"
                                 "Con «Debajo» se cambia la fuerza por la inflexión o un controlador: clic para poner un punto, arrastrar para moverlo, "
                                 "doble clic para quitarlo y, con el lápiz, dibujar a mano alzada (Alt al arrastrar un punto: valor sin redondear). El borde de arriba del carril se arrastra."));

        studio.addChangeListener (this);
        setSize (1100, 640);
        updateControls();
        startTimerHz (30);
    }

    PianoRoll::~PianoRoll()
    {
        stopTimer();
        studio.removeChangeListener (this);
        habits.lane = lane;
        horizontalBar.removeListener (bars.get());
        verticalBar.removeListener (bars.get());
    }

    // =====================================================================================
    const studio::TrackClip* PianoRoll::placement() const
    {
        if (! juce::isPositiveAndBelow (track, studio.getNumTracks()))
            return nullptr;
        const auto& clips = studio.getTrack (track).clips;
        if (! juce::isPositiveAndBelow (clipIndex, static_cast<int> (clips.size())))
            return nullptr;
        return &clips[static_cast<size_t> (clipIndex)];
    }

    double PianoRoll::clipShift() const
    {
        const auto* tc = placement();
        if (tc == nullptr)
            return 0.0;
        return static_cast<double> (tc->start - tc->offset) / sampleRate;
    }

    bool PianoRoll::resync (bool keepSelection)
    {
        if (! juce::isPositiveAndBelow (track, studio.getNumTracks()) || ! studio.getTrack (track).isMidi())
            return false;
        const auto& clips = studio.getTrack (track).clips;
        // La misma toma (aunque haya cambiado de sitio en la lista) o, si ya no está (deshacer), la de la misma posición
        int found = -1;
        for (int k = 0; k < static_cast<int> (clips.size()); ++k)
            if (clipUid != 0 ? clips[static_cast<size_t> (k)].uid == clipUid : clips[static_cast<size_t> (k)].clipId == clipId)
                found = k;
        if (found < 0)
            found = juce::isPositiveAndBelow (clipIndex, static_cast<int> (clips.size())) ? clipIndex : -1;
        if (found < 0)
            return false;
        const auto data = studio.getClip (clips[static_cast<size_t> (found)].clipId);
        if (data == nullptr || ! data->isMidi())
            return false;

        std::set<std::pair<long long, int>> previouslySelected;
        if (keepSelection)
            for (const auto& n : notes)
                if (n.selected)
                    previouslySelected.insert ({ std::llround (n.note.start * 1.0e6), n.note.pitch });

        clipIndex = found;
        clipId = clips[static_cast<size_t> (found)].clipId;
        clipUid = clips[static_cast<size_t> (found)].uid;
        sampleRate = data->sampleRate > 0.0 ? data->sampleRate : 48000.0;
        sourceLength = data->midi->length;
        controls = data->midi->controls;
        notes.clear();
        for (const auto& n : data->midi->notes)
            notes.push_back ({ n, previouslySelected.count ({ std::llround (n.start * 1.0e6), n.pitch }) > 0 });
        return true;
    }

    bool PianoRoll::commit (const juce::String& description)
    {
        studio::MidiSequence seq;
        seq.length = sourceLength;
        seq.controls = controls;
        for (const auto& n : notes)
            seq.notes.push_back (n.note);
        seq.normalise();
        int newId = clipId;

        // Lo que se pone fuera de lo que suena de la toma la alarga, en compases enteros: si no, no se oiría
        std::optional<juce::Range<double>> show;
        if (const auto* tc = placement(); tc != nullptr)
            if (const auto before = studio.getClip (clipId); before != nullptr && before->isMidi())
            {
                const auto& map = studio.getTempoMap();
                const auto barAt = [&] (double t, bool up)
                {
                    const double beat = map.floorBeat (map.beatAtSeconds (std::max (0.0, projectSeconds (t))), 0.0);
                    const double line = map.secondsAtBeat (beat);
                    return sourceSeconds (up && projectSeconds (t) - line > 1.0e-4 ? line + map.gridSecondsAt (line + 1.0e-6, 0.0) : line);
                };
                const double from = static_cast<double> (tc->offset) / sampleRate, to = static_cast<double> (tc->offset + tc->length) / sampleRate;
                for (const auto& n : seq.notes)
                {
                    const bool wasThere = std::any_of (before->midi->notes.begin(), before->midi->notes.end(), [&n] (const auto& b) { return std::abs (b.start - n.start) < 1.0e-6; });
                    if (wasThere || (n.start >= from - 1.0e-6 && n.start < to - 1.0e-6))
                        continue;
                    const juce::Range<double> bar (std::max (0.0, std::min (from, barAt (n.start + 1.0e-6, false))), std::max (to, barAt (n.start + n.length, true)));
                    show = show ? show->getUnionWith (bar) : bar;
                }
                if (show)
                    seq.length = std::max (seq.length, show->getEnd());
            }
        committing = true;
        const auto result = studio.replaceClipMidi (track, clipId, seq, description, &newId, show, clipUid);
        committing = false;
        if (result.isNotEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Piano roll"), result);
            resync (false);
            if (canvas != nullptr)
                canvas->repaint();
            return false;
        }
        clipId = newId;
        resync (true);
        if (canvas != nullptr)
            canvas->repaint();
        updateControls();
        return true;
    }

    void PianoRoll::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        if (committing || canvas == nullptr)
            return;
        if (canvas->isDragging())
            return;          // al soltar se guarda y se vuelve a leer
        const auto* tc = placement();
        const bool same = tc != nullptr && tc->uid == clipUid;
        if (! resync (same))
        {
            if (onClose)
                onClose();
            return;
        }
        updateControls();
        canvas->repaint();
    }

    void PianoRoll::timerCallback()
    {
        if (canvas != nullptr)
            canvas->scrollWhileDragging();
        if (canvas != nullptr && ! canvas->isDragging() && (studio.isPlaying() || studio.isRecording()))
        {
            // La vista sigue a la reproducción
            const double t = static_cast<double> (studio.getPosition()) / sampleRate;
            const double width = (canvas->getWidth() - canvas->keysWidth()) / canvas->pxPerSecond;
            if (t > canvas->viewStart + width * 0.95 || t < canvas->viewStart)
                canvas->viewStart = t - width * 0.05;
            syncBars();
            canvas->repaint();
        }
        const bool playing = studio.isPlaying();
        if (playButton.getToggleState() != playing)
        {
            playButton.setToggleState (playing, juce::dontSendNotification);
            playButton.setButtonText (playing ? u ("Parar") : u ("Escuchar"));
        }
    }

    // =====================================================================================
    double PianoRoll::gridBeats() const
    {
        const int index = gridBox.getSelectedId() - 1;
        if (index <= 0 || index >= static_cast<int> (std::size (gridChoices)))
            return -1.0;
        return std::max (0.0, gridChoices[index].beats);
    }

    double PianoRoll::stepSeconds (double at) const
    {
        const double grid = gridBeats();
        return studio.getTempoMap().gridSecondsAt (std::max (0.0, at), grid < 0.0 ? 0.25 : grid);
    }

    double PianoRoll::floorProject (double t) const
    {
        const auto& map = studio.getTempoMap();
        const double grid = gridBeats();
        return grid < 0.0 ? t : map.secondsAtBeat (map.floorBeat (map.beatAtSeconds (t), grid));
    }

    void PianoRoll::setGridIndex (int index)
    {
        gridBox.setSelectedId (juce::jlimit (0, static_cast<int> (std::size (gridChoices)) - 1, index) + 1, juce::sendNotificationSync);
    }

    void PianoRoll::fitToClip()
    {
        if (canvas != nullptr)
        {
            canvas->fitToClip();
            canvas->repaint();
        }
    }

    double PianoRoll::snapProject (double t, bool free) const
    {
        const double grid = gridBeats();
        if (free || grid < 0.0)
            return t;
        const auto& map = studio.getTempoMap();
        return map.secondsAtBeat (map.snapBeat (map.beatAtSeconds (t), grid));
    }

    std::vector<std::size_t> PianoRoll::selectedIndices() const
    {
        std::vector<std::size_t> out;
        for (std::size_t i = 0; i < notes.size(); ++i)
            if (notes[i].selected)
                out.push_back (i);
        return out;
    }

    int PianoRoll::numSelected() const
    {
        return static_cast<int> (selectedIndices().size());
    }

    void PianoRoll::selectNote (int index, bool add)
    {
        if (! add)
            for (auto& n : notes)
                n.selected = false;
        if (juce::isPositiveAndBelow (index, static_cast<int> (notes.size())))
            notes[static_cast<size_t> (index)].selected = true;
        updateControls();
        if (canvas != nullptr)
            canvas->repaint();
    }

    void PianoRoll::selectAll()
    {
        for (auto& n : notes)
            n.selected = true;
        updateControls();
        if (canvas != nullptr)
            canvas->repaint();
    }

    void PianoRoll::clearSelection()
    {
        for (auto& n : notes)
            n.selected = false;
        updateControls();
        if (canvas != nullptr)
            canvas->repaint();
    }

    // =====================================================================================
    bool PianoRoll::addNote (double projectTime, int pitch, double lengthSeconds, int velocity)
    {
        const double start = sourceSeconds (projectTime);
        if (start < 0.0 || ! (lengthSeconds > 0.0) || ! juce::isPositiveAndBelow (pitch, 128))
            return false;
        for (auto& n : notes)
            n.selected = false;
        notes.push_back ({ { start, std::max (studio::minNoteLength, lengthSeconds), pitch, juce::jlimit (1, 127, velocity) }, true });
        return commit (u ("Añadir nota"));
    }

    bool PianoRoll::deleteSelected()
    {
        const auto before = notes.size();
        notes.erase (std::remove_if (notes.begin(), notes.end(), [] (const EditNote& n) { return n.selected; }), notes.end());
        if (notes.size() == before)
            return false;
        return commit (u ("Borrar notas"));
    }

    bool PianoRoll::moveSelected (double deltaSeconds, int deltaPitch)
    {
        if (numSelected() == 0)
            return false;
        double minStart = 1.0e9;
        int minPitch = 127, maxPitch = 0;
        for (const auto& n : notes)
            if (n.selected)
            {
                minStart = std::min (minStart, n.note.start);
                minPitch = std::min (minPitch, n.note.pitch);
                maxPitch = std::max (maxPitch, n.note.pitch);
            }
        deltaSeconds = std::max (deltaSeconds, -minStart);
        deltaPitch = juce::jlimit (-minPitch, 127 - maxPitch, deltaPitch);
        if (std::abs (deltaSeconds) < 1.0e-9 && deltaPitch == 0)
            return false;
        for (auto& n : notes)
            if (n.selected)
            {
                n.note.start += deltaSeconds;
                n.note.pitch += deltaPitch;
            }
        return commit (deltaPitch != 0 && std::abs (deltaSeconds) < 1.0e-9 ? u ("Transponer notas") : u ("Mover notas"));
    }

    bool PianoRoll::resizeSelected (double deltaSeconds)
    {
        if (numSelected() == 0)
            return false;
        for (auto& n : notes)
            if (n.selected)
                n.note.length = std::max (studio::minNoteLength, n.note.length + deltaSeconds);
        return commit (u ("Alargar notas"));
    }

    bool PianoRoll::quantizeSelected (double strength, bool ends)
    {
        if (gridBeats() < 0.0)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Cuantizar"),
                                                    u ("Elige una rejilla (por ejemplo 1/16) para cuantizar."));
            return false;
        }
        studio::MidiSequence seq;
        seq.length = sourceLength;
        std::vector<std::size_t> indices;
        for (std::size_t i = 0; i < notes.size(); ++i)
        {
            seq.notes.push_back (notes[i].note);
            if (notes[i].selected)
                indices.push_back (i);
        }
        // La rejilla de la canción (con sus cambios de tempo), vista desde la toma
        studio::quantize (seq, indices, [this] (double t) { return sourceSeconds (snapProject (projectSeconds (t), false)); },
                          [this] (double t) { return stepSeconds (projectSeconds (t)); }, strength, ends);
        const auto selectedBefore = indices;
        notes.clear();
        for (const auto& n : seq.notes)
            notes.push_back ({ n, false });
        // Tras cuantizar se pierde el orden: se vuelven a marcar todas si estaban todas o se deja sin selección
        if (selectedBefore.empty() || selectedBefore.size() == seq.notes.size())
            for (auto& n : notes)
                n.selected = ! selectedBefore.empty();
        return commit (u ("Cuantizar notas"));
    }

    bool PianoRoll::transposeSelected (int semitones)
    {
        if (notes.empty())
            return false;
        if (numSelected() == 0)
            for (auto& n : notes)
                n.selected = true;
        return moveSelected (0.0, semitones);
    }

    bool PianoRoll::setVelocitySelected (int velocity)
    {
        if (canvas != nullptr)
            canvas->lastVelocity = juce::jlimit (1, 127, velocity);
        bool changed = false;
        for (auto& n : notes)
            if (n.selected && n.note.velocity != velocity)
            {
                n.note.velocity = juce::jlimit (1, 127, velocity);
                changed = true;
            }
        return changed && commit (u ("Fuerza de las notas"));
    }

    bool PianoRoll::bendSelected (std::optional<studio::BendShape> shape)
    {
        bool any = false;
        for (auto& n : notes)
            if (n.selected)
            {
                n.note.bend = shape ? studio::bendShape (*shape, n.note.length) : std::vector<studio::PitchPoint> {};
                any = true;
            }
        return any && commit (u ("Inflexión de las notas"));
    }

    juce::String PianoRoll::controlName (int number)
    {
        const auto name = [number]() -> juce::String
        {
            switch (number)
            {
                case 1:  return u ("Modulación");
                case 2:  return u ("Soplido");
                case 7:  return u ("Volumen");
                case 10: return u ("Panorama");
                case 11: return u ("Expresión");
                case 64: return u ("Pedal de sostenido");
                case 71: return u ("Resonancia");
                case 74: return u ("Brillo del filtro");
                default: return u ("Controlador");
            }
        }();
        return name + " (CC " + juce::String (number) + ")";
    }

    void PianoRoll::setLane (int newLane)
    {
        lane = newLane == laneBend || newLane == laneVelocity ? newLane : juce::jlimit (0, 119, newLane);
        if (canvas != nullptr)
        {
            if (lane == laneBend)
            {
                // Que quepa lo que ya hay
                double most = canvas->bendRange;
                for (const auto& n : notes)
                    for (const auto& p : n.note.bend)
                        most = std::max (most, std::abs (p.semitones));
                canvas->bendRange = most <= 2.0 ? 2.0 : most <= 5.0 ? 5.0 : most <= 12.0 ? 12.0 : 24.0;
            }
            if (lane != laneVelocity)
                canvas->laneHeight = std::max (canvas->laneHeight, 110);
            canvas->clampView();
            canvas->repaint();
        }
        fillLaneBox();
    }

    void PianoRoll::fillLaneBox()
    {
        std::set<int> used, numbers { 1, 11, 7, 10, 64, 74, 71, 2 };
        for (const auto& c : controls)
            used.insert (c.number);
        numbers.insert (used.begin(), used.end());
        if (lane >= 0)
            numbers.insert (lane);
        const bool bends = std::any_of (notes.begin(), notes.end(), [] (const EditNote& n) { return ! n.note.bend.empty(); });
        const auto mark = [] (bool on) { return on ? juce::String::fromUTF8 ("\xe2\x97\x8f ") : juce::String(); };
        juce::StringArray names { u ("Fuerza"), mark (bends) + u ("Inflexión del tono") };
        juce::Array<int> ids { 1, 2 };
        for (const int n : numbers)
        {
            names.add (mark (used.count (n) > 0) + controlName (n));
            ids.add (10 + n);
        }
        names.add (u ("Otro controlador..."));
        ids.add (3);
        bool same = laneBox.getNumItems() == names.size();
        for (int i = 0; same && i < names.size(); ++i)
            same = laneBox.getItemText (i) == names[i] && laneBox.getItemId (i) == ids[i];
        if (! same)
        {
            laneBox.clear (juce::dontSendNotification);
            for (int i = 0; i < names.size(); ++i)
                laneBox.addItem (names[i], ids[i]);
        }
        laneBox.setSelectedId (lane == laneVelocity ? 1 : lane == laneBend ? 2 : 10 + lane, juce::dontSendNotification);
    }

    void PianoRoll::askControlNumber()
    {
        fillLaneBox();                      // la lista vuelve a lo que se está viendo
        auto* w = new juce::AlertWindow (u ("Otro controlador"), u ("Número del controlador MIDI (0-119). Los instrumentos SFZ y los plugins dicen cuáles usan."),
                                         juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("number", {});
        w->getTextEditor ("number")->setInputRestrictions (3, "0123456789");
        w->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<PianoRoll> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
        {
            const auto text = w->getTextEditorContents ("number");
            if (safe != nullptr && result == 1 && text.isNotEmpty())
                safe->setLane (text.getIntValue());
        }), true);
    }

    bool PianoRoll::copySelected()
    {
        double first = 1.0e9;
        for (const auto& n : notes)
            if (n.selected)
                first = std::min (first, n.note.start);
        if (first > 1.0e8)
            return false;
        clipboard.clear();
        for (const auto& n : notes)
            if (n.selected)
            {
                auto c = n.note;
                c.start -= first;
                clipboard.push_back (c);
            }
        updateControls();
        return true;
    }

    bool PianoRoll::pasteAt (double projectTime)
    {
        if (clipboard.empty())
            return false;
        double at = sourceSeconds (projectTime);
        const auto* tc = placement();
        // Fuera de la toma: al principio de lo que suena
        if (tc != nullptr && (at < static_cast<double> (tc->offset) / sampleRate || at > static_cast<double> (tc->offset + tc->length) / sampleRate))
            at = static_cast<double> (tc->offset) / sampleRate;
        at = std::max (0.0, at);
        for (auto& n : notes)
            n.selected = false;
        for (auto c : clipboard)
        {
            c.start += at;
            notes.push_back ({ c, true });
        }
        return commit (u ("Pegar notas"));
    }

    bool PianoRoll::duplicateSelected()
    {
        double from = 1.0e9, to = 0.0;
        for (const auto& n : notes)
            if (n.selected)
            {
                from = std::min (from, n.note.start);
                to = std::max (to, n.note.start + n.note.length);
            }
        if (from > 1.0e8)
            return false;
        double span = to - from;
        if (gridBeats() >= 0.0)
        {
            const double g = stepSeconds (projectSeconds (from));
            span = std::ceil (span / g - 1.0e-9) * g;       // que la copia caiga en la rejilla
        }
        std::vector<EditNote> copies;
        for (auto& n : notes)
            if (n.selected)
            {
                auto c = n;
                c.note.start += span;
                copies.push_back (c);
                n.selected = false;
            }
        notes.insert (notes.end(), copies.begin(), copies.end());
        return commit (u ("Duplicar notas"));
    }

    // =====================================================================================
    void PianoRoll::showQuantizeMenu()
    {
        juce::PopupMenu m;
        const auto scope = numSelected() > 0 ? u (" (seleccionadas)") : u (" (todas)");
        m.addItem (1, u ("Cuantizar el inicio") + scope);
        m.addItem (2, u ("Cuantizar inicio y final") + scope);
        m.addItem (3, u ("Acercar a la rejilla al 50 % (más natural)") + scope);
        juce::Component::SafePointer<PianoRoll> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&quantizeButton), [safe] (int r)
        {
            if (safe == nullptr || r <= 0)
                return;
            safe->quantizeSelected (r == 3 ? 0.5 : 1.0, r == 2);
        });
    }

    void PianoRoll::showTransposeMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, u ("Subir una octava (Mayús+↑)"));
        m.addItem (2, u ("Subir un semitono (↑)"));
        m.addItem (3, u ("Bajar un semitono (↓)"));
        m.addItem (4, u ("Bajar una octava (Mayús+↓)"));
        juce::Component::SafePointer<PianoRoll> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&transposeButton), [safe] (int r)
        {
            if (safe == nullptr || r <= 0)
                return;
            const int steps[] = { 0, 12, 1, -1, -12 };
            safe->transposeSelected (steps[r]);
        });
    }

    void PianoRoll::updateControls()
    {
        if (canvas == nullptr)
            return;
        const auto& t = studio.getTrack (track);
        title.setText (u ("Piano roll · ") + t.name + u (" · ") + juce::String (static_cast<int> (notes.size())) + u (" notas")
                           + (numSelected() > 0 ? u (" (") + juce::String (numSelected()) + u (" seleccionadas)") : juce::String()),
                       juce::dontSendNotification);
        int sum = 0, count = 0;
        for (const auto& n : notes)
            if (n.selected)
            {
                sum += n.note.velocity;
                ++count;
            }
        if (count > 0 && ! velocitySlider.isMouseButtonDown())
            velocitySlider.setValue (std::round (static_cast<double> (sum) / count), juce::dontSendNotification);
        fillLaneBox();
        syncBars();
        undoButton.setEnabled (studio.canUndo());
        redoButton.setEnabled (studio.canRedo());
        undoButton.setTooltip (studio.canUndo() ? u ("Deshacer: ") + studio.getUndoDescription() + " (" + keys::shortcuts().text ("pianoroll", "undo") + ")" : u ("Deshacer"));
    }

    bool PianoRoll::keyPressed (const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::escapeKey)
        {
            if (numSelected() > 0)
                clearSelection();
            else if (onClose)
                onClose();
            return true;
        }
        const auto command = keys::find ("pianoroll", key);
        if (command == "undo")        { studio.undo(); return true; }
        if (command == "redo")        { studio.redo(); return true; }
        if (command == "select.all")  { selectAll(); return true; }
        if (command == "copy")        { copySelected(); return true; }
        if (command == "cut")         { if (copySelected()) deleteSelected(); return true; }
        if (command == "paste")       { pasteAt (static_cast<double> (studio.getPosition()) / sampleRate); return true; }
        if (command == "duplicate")   { duplicateSelected(); return true; }
        if (command == "delete")      { deleteSelected(); return true; }
        if (command == "play")        { playButton.triggerClick(); return true; }
        if (const int steps = command == "up" ? 1 : command == "down" ? -1 : command == "octave.up" ? 12 : command == "octave.down" ? -12 : 0; steps != 0)
        {
            if (moveSelected (0.0, steps))
                if (const auto chosen = selectedIndices(); chosen.size() == 1)
                    blip (notes[chosen.front()].note.pitch, notes[chosen.front()].note.velocity);
            return true;
        }
        if (command == "left" || command == "right")
        {
            double at = 0.0;
            for (const auto& n : notes)
                if (n.selected)
                {
                    at = projectSeconds (n.note.start);
                    break;
                }
            const double g = stepSeconds (at);
            moveSelected (command == "left" ? -g : g, 0);
            return true;
        }
        if (command == "quantize")    { quantizeSelected (1.0, false); return true; }
        if (command == "zoom.fit")    { fitToClip(); return true; }
        if (command == "pencil")      { pencil.setToggleState (! pencil.getToggleState(), juce::sendNotificationSync); return true; }
        if (command == "zoom.in" || command == "zoom.out")
        {
            canvas->pxPerSecond *= command == "zoom.in" ? 1.25 : 0.8;
            canvas->clampView();
            canvas->repaint();
            return true;
        }
        return false;
    }

    // =====================================================================================
    void PianoRoll::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
    }

    void PianoRoll::resized()
    {
        if (canvas == nullptr)
            return;
        auto r = getLocalBounds().reduced (12, 10);
        auto top = r.removeFromTop (30);
        closeButton.setBounds (top.removeFromRight (80));
        top.removeFromRight (6);
        redoButton.setBounds (top.removeFromRight (80));
        top.removeFromRight (4);
        undoButton.setBounds (top.removeFromRight (86));
        top.removeFromRight (10);
        playButton.setBounds (top.removeFromRight (90));
        title.setBounds (top);
        r.removeFromTop (6);

        auto tools = r.removeFromTop (30);
        gridCaption.setBounds (tools.removeFromLeft (56));
        gridBox.setBounds (tools.removeFromLeft (170));
        tools.removeFromLeft (10);
        pencil.setBounds (tools.removeFromLeft (80));
        tools.removeFromLeft (6);
        quantizeButton.setBounds (tools.removeFromLeft (110));
        tools.removeFromLeft (6);
        transposeButton.setBounds (tools.removeFromLeft (110));
        tools.removeFromLeft (14);
        const auto laneCell = tools.removeFromRight (juce::jlimit (0, 250, tools.getWidth() - 190));
        velocityCaption.setBounds (tools.removeFromLeft (56));
        velocitySlider.setBounds (tools.removeFromLeft (juce::jlimit (0, 260, tools.getWidth() - 14)));
        laneCaption.setBounds (laneCell.withWidth (60));
        laneBox.setBounds (laneCell.withTrimmedLeft (64));
        r.removeFromTop (6);

        hint.setBounds (r.removeFromBottom (20));
        r.removeFromBottom (4);
        horizontalBar.setBounds (r.removeFromBottom (12).withTrimmedLeft (canvas->keysWidth()).withTrimmedRight (12));
        r.removeFromBottom (2);
        verticalBar.setBounds (r.removeFromRight (12).withTrimmedTop (rulerHeight).withTrimmedBottom (canvas->velocityLane()));
        r.removeFromRight (2);
        canvas->setBounds (r);
        if (! canvas->moved)
            canvas->fitToClip();
        canvas->clampView();
    }
}
