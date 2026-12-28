#include "modules/studio/PianoRoll.h"
#include "keys/Shortcuts.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        constexpr int rulerHeight = 22;
        constexpr int velocityHeight = 70;
        constexpr int laneGap = 6;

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
        explicit Canvas (PianoRoll& o) : owner (o) { setWantsKeyboardFocus (false); }

        // Si el piano roll se cierra o se oculta con el botón del ratón pulsado, la nota de
        // prueba se apaga (el soltar del ratón ya no llegaría).
        ~Canvas() override { releasePreview(); }

        void visibilityChanged() override
        {
            if (! isShowing())
            {
                releasePreview();
                mode = Mode::none;
            }
        }

        double viewStart = 0.0;          // segundos del proyecto
        double pxPerSecond = 120.0;
        float rowHeight = 12.0f;
        float topPitch = 84.0f;          // nota de la fila de arriba

        bool moved = false;              // ya la ha movido el usuario: al cambiar de tamaño no se vuelve a centrar
        int velocityLane() const { return getHeight() < 260 ? velocityHeight / 2 + 8 : velocityHeight; }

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
            return juce::jlimit (0, 127, static_cast<int> (std::floor (topPitch - (y - static_cast<float> (rulerHeight)) / rowHeight + 1.0f)));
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

            // Selección con recuadro
            if (mode == Mode::rubberBand)
            {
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
            paintVelocity (g, colour);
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
            g.drawText (u ("Fuerza"), juce::Rectangle<int> (0, getHeight() - velocityLane(), keysWidth() - 6, 18), juce::Justification::centredRight);
        }

        void paintKeys (juce::Graphics& g, bool drums)
        {
            const juce::Rectangle<int> keys (0, rulerHeight, keysWidth(), gridArea().getHeight());
            g.saveState();
            g.reduceClipRegion (keys);
            g.setFont (ui::makeFont (std::min (11.0f, rowHeight - 1.5f)));
            for (int p = 0; p < 128; ++p)
            {
                const float y = yOf (p);
                if (y > static_cast<float> (keys.getBottom()) || y + rowHeight < static_cast<float> (keys.getY()))
                    continue;
                const bool black = isBlackKey (p);
                const bool down = p == heldKey;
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
                if (label.isNotEmpty() && rowHeight >= 8.0f)
                {
                    g.setColour (down ? juce::Colours::black : juce::Colour (0xff3a2f24));
                    g.drawText (label, r.reduced (4.0f, 0.0f).toNearestInt(), drums ? juce::Justification::centredLeft : juce::Justification::centredRight, true);
                }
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

        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto p = e.position;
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
            changed = false;

            // Teclado: suena la nota
            if (p.x < static_cast<float> (keysWidth()) && p.y >= static_cast<float> (rulerHeight) && p.y < static_cast<float> (gridArea().getBottom()))
            {
                heldKey = pitchAt (p.y);
                owner.studio.playTrackNote (owner.track, heldKey, 100);
                mode = Mode::keys;
                repaint();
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
                    n.selected = ! n.selected;
                    repaint();
                    owner.updateControls();
                    if (! n.selected)
                        return;
                }
                else if (! n.selected)
                {
                    owner.selectNote (i, false);
                }
                anchor = i;
                origin = owner.notes;
                const auto r = noteRect (n.note);
                mode = r.getWidth() > 10.0f && p.x > r.getRight() - 6.0f ? Mode::resize : Mode::move;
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
                lastPreviewPitch = pitchAt (p.y);
                owner.studio.playTrackNote (owner.track, lastPreviewPitch, lastVelocity);
                description = u ("Añadir nota");
                repaint();
                return;
            }
            if (! e.mods.isShiftDown())
                owner.clearSelection();
            mode = Mode::rubberBand;
            rubberStart = p;
            rubber = { p, p };
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            const auto p = e.position;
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
                case Mode::rubberBand:
                {
                    rubber = juce::Rectangle<float> (rubberStart, p);
                    const auto selectionRect = rubber;
                    for (auto& n : owner.notes)
                        if (noteRect (n.note).intersects (selectionRect))
                            n.selected = true;
                    repaint();
                    return;
                }
                case Mode::move:
                case Mode::resize:
                {
                    if (e.getDistanceFromDragStart() < 3 && description.isEmpty())
                        return;
                    const bool free = e.mods.isShiftDown() || e.mods.isAltDown();
                    const double dx = e.getDistanceFromDragStartX() / pxPerSecond;
                    const auto& a = origin[static_cast<size_t> (anchor)].note;
                    owner.notes = origin;
                    if (mode == Mode::move)
                    {
                        const double target = owner.snapProject (owner.projectSeconds (a.start) + dx, free);
                        const double dt = target - owner.projectSeconds (a.start);
                        const int dp = static_cast<int> (std::lround (-e.getDistanceFromDragStartY() / rowHeight));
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
                            description = u ("Mover notas");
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
                    return;
            }
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            const auto finished = mode;
            releasePreview();
            mode = Mode::none;
            if (finished == Mode::keys)
            {
                repaint();
                return;
            }
            if (finished == Mode::resize && anchor >= 0 && anchor < static_cast<int> (owner.notes.size()))
                lastLength = owner.notes[static_cast<size_t> (anchor)].note.length;
            if (changed && description.isNotEmpty())
                owner.commit (description);
            else if (finished == Mode::velocity && changed)
                owner.commit (u ("Fuerza de las notas"));
            changed = false;
            description.clear();
            repaint();
            owner.updateControls();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (! gridArea().toFloat().contains (e.position) || owner.pencil.getToggleState())
                return;
            const int i = noteAt (e.position);
            if (i >= 0)
            {
                owner.clearSelection();
                owner.selectNote (i, false);
                owner.deleteSelected();
                return;
            }
            const double start = owner.floorProject (secondsAt (e.position.x));
            owner.addNote (start, pitchAt (e.position.y), lastLength > 0.0 ? lastLength : owner.stepSeconds (start),
                           lastVelocity);
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            moved = true;
            const float delta = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
            if (e.mods.isCommandDown())
            {
                const double anchorTime = secondsAt (e.position.x);
                pxPerSecond *= delta > 0.0f ? 1.25 : 0.8;
                clampView();
                viewStart = anchorTime - (e.position.x - static_cast<float> (keysWidth())) / pxPerSecond;
            }
            else if (e.mods.isAltDown())
            {
                rowHeight = juce::jlimit (6.0f, 28.0f, rowHeight + (delta > 0.0f ? 1.0f : -1.0f));
            }
            else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
            {
                viewStart -= static_cast<double> (delta) * (getWidth() - keysWidth()) / pxPerSecond * 0.3;
            }
            else
            {
                topPitch += delta * 8.0f;
            }
            clampView();
            repaint();
        }

        int lastVelocity = 100;
        double lastLength = 0.0;

    private:
        enum class Mode { none, keys, velocity, rubberBand, move, resize };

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
            juce::Component::SafePointer<Canvas> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options(), [safe] (int r)
            {
                if (safe == nullptr)
                    return;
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
        bool changed = false;
        juce::String description;
        std::vector<EditNote> origin;
        juce::Point<float> rubberStart;
        juce::Rectangle<float> rubber;
    };

    // =====================================================================================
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
        if (! resync (false))
        {
            error = u ("No es una toma MIDI.");
            return;
        }

        canvas = std::make_unique<Canvas> (*this);
        addAndMakeVisible (*canvas);

        title.setFont (ui::makeFont (17.0f, true));
        title.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        hint.setFont (ui::makeFont (12.0f));
        hint.setColour (juce::Label::textColourId, ui::Colours::textDim);
        keyTexts.watch ([this]
        {
            hint.setText (keys::shortcuts().fill ("pianoroll", u ("Doble clic: añadir o borrar nota · arrastrar: mover (Mayús: sin rejilla) · borde derecho: alargar · abajo: fuerza · "
                                                                 "{pencil}: lápiz · {quantize}: cuantizar · {up} {down}: semitono · {octave.up} {octave.down}: octava · "
                                                                 "Ctrl+rueda: zoom · Alt+rueda: alto · {zoom.fit}: toda la toma")), juce::dontSendNotification);
        });
        ui::styleCaption (gridCaption, u ("Rejilla"));
        ui::styleCaption (velocityCaption, u ("Fuerza"));
        for (auto* l : { &title, &hint, &gridCaption, &velocityCaption })
            addAndMakeVisible (*l);

        for (int i = 0; i < static_cast<int> (std::size (gridChoices)); ++i)
            gridBox.addItem (u (gridChoices[i].name), i + 1);
        gridBox.setSelectedId (defaultGrid + 1, juce::dontSendNotification);
        gridBox.onChange = [this] { canvas->repaint(); };
        gridBox.setTooltip (u ("Rejilla para colocar, mover y cuantizar las notas (Mayús al arrastrar: sin rejilla)"));
        addAndMakeVisible (gridBox);

        pencil.setButtonText (u ("Lápiz"));
        pencil.setTooltip (u ("Con el lápiz, un clic en un hueco pone una nota y arrastrando se alarga"));
        pencil.setWantsKeyboardFocus (false);
        pencil.onClick = [this] { canvas->repaint(); };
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
        velocitySlider.setValue (100.0, juce::dontSendNotification);
        velocitySlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 40, 22);
        velocitySlider.setTooltip (u ("Fuerza (velocidad MIDI) de las notas seleccionadas y de las nuevas"));
        velocitySlider.onDragEnd = [this] { setVelocitySelected (static_cast<int> (velocitySlider.getValue())); };
        velocitySlider.onValueChange = [this]
        {
            if (! velocitySlider.isMouseButtonDown())
                setVelocitySelected (static_cast<int> (velocitySlider.getValue()));
        };
        addAndMakeVisible (velocitySlider);

        ui::setHelp (*canvas, u ("Piano roll\nCada fila es una nota (a la izquierda, el teclado: haz clic para oírla). Doble clic en un hueco pone una nota; "
                                 "doble clic en una nota la borra. Arrastra una nota para moverla y su borde derecho para alargarla. "
                                 "Abajo, la fuerza de cada nota: arrástrala arriba o abajo. Lo sombreado queda fuera del trozo que suena."));

        studio.addChangeListener (this);
        setSize (1100, 640);
        updateControls();
        startTimerHz (30);
    }

    PianoRoll::~PianoRoll()
    {
        stopTimer();
        studio.removeChangeListener (this);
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
            if (clips[static_cast<size_t> (k)].clipId == clipId)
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
        committing = true;
        const auto result = studio.replaceClipMidi (track, clipId, seq, description, &newId);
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
        const bool same = tc != nullptr && tc->clipId == clipId;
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
        if (canvas != nullptr && (studio.isPlaying() || studio.isRecording()))
        {
            // La vista sigue a la reproducción
            const double t = static_cast<double> (studio.getPosition()) / sampleRate;
            const double width = (canvas->getWidth() - canvas->keysWidth()) / canvas->pxPerSecond;
            if (t > canvas->viewStart + width * 0.95 || t < canvas->viewStart)
                canvas->viewStart = t - width * 0.05;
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
        if (command == "up")          { moveSelected (0.0, 1); return true; }
        if (command == "down")        { moveSelected (0.0, -1); return true; }
        if (command == "octave.up")   { moveSelected (0.0, 12); return true; }
        if (command == "octave.down") { moveSelected (0.0, -12); return true; }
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
        velocityCaption.setBounds (tools.removeFromLeft (56));
        velocitySlider.setBounds (tools.removeFromLeft (std::min (260, tools.getWidth())));
        r.removeFromTop (6);

        hint.setBounds (r.removeFromBottom (20));
        r.removeFromBottom (4);
        canvas->setBounds (r);
        if (! canvas->moved)
            canvas->fitToClip();
        canvas->clampView();
    }
}
