#include "modules/drums/DrumMachineComponent.h"
#include "keys/Shortcuts.h"
#include "modules/instruments/InstrumentControlsPanel.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "drums/DrumPattern.h"
#include "dsp/DrumSynth.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <cmath>
#include <map>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String u (const std::string& text) { return juce::String::fromUTF8 (amt::i18n::tr (text).c_str()); }

        constexpr int headerWidth = 230;
        constexpr int rowHeight = 30;
        constexpr int transportHeight = 118;
        constexpr int patternHeight = 130;
        constexpr int sequenceHeight = 64;
        const char* patternLetters[] = { "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M", "N", "O", "P" };

        juce::String stepsLabel (int stepsPerBeat)
        {
            switch (stepsPerBeat)
            {
                case 1: return u ("1 por pulso");
                case 2: return u ("2 por pulso");
                case 3: return u ("3 (tresillos)");
                case 4: return u ("4 por pulso");
                case 6: return u ("6 (seisillos)");
                case 8: return u ("8 por pulso");
                default: return juce::String (stepsPerBeat);
            }
        }

        juce::String noteName (int note)
        {
            static const char* names[] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
            return juce::String (names[note % 12]) + juce::String (note / 12 - 1) + " (" + juce::String (note) + ")";
        }
    }

    // =====================================================================================
    class DrumMachineComponent::PluginWindow final : public juce::DocumentWindow
    {
    public:
        PluginWindow (juce::Component* editor, const juce::String& name, std::function<void()> onCloseRequest)
            : juce::DocumentWindow (name, ui::Colours::background, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
              onClose (std::move (onCloseRequest))
        {
            setUsingNativeTitleBar (true);
            setContentOwned (editor, true);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { if (onClose) onClose(); }

    private:
        std::function<void()> onClose;
    };

    // =====================================================================================
    /** Rejilla de pasos: una fila por carril con su cabecera. */
    class DrumMachineComponent::Grid final : public juce::Component,
                                             public juce::FileDragAndDropTarget
    {
    public:
        explicit Grid (DrumMachineComponent& o) : owner (o) {}

        int numSteps() const
        {
            const auto& song = owner.drums.getSong();
            return song.patterns[static_cast<size_t> (song.currentPattern)].shape.numSteps();
        }

        void updateSize (int visibleWidth)
        {
            const int steps = std::max (1, numSteps());
            cellWidth = juce::jlimit (16, 46, (visibleWidth - headerWidth - 4) / steps);
            const int lanes = static_cast<int> (owner.drums.getSong().lanes.size());
            setSize (std::max (visibleWidth, headerWidth + steps * cellWidth + 4), lanes * rowHeight + 2);
            repaint();
        }

        void setPlayStep (int step)
        {
            if (step == playStep)
                return;
            repaintColumn (playStep);
            playStep = step;
            repaintColumn (playStep);
        }

        void paint (juce::Graphics& g) override
        {
            const auto& song = owner.drums.getSong();
            const auto& pattern = song.patterns[static_cast<size_t> (song.currentPattern)];
            const auto& shape = pattern.shape;
            const int steps = shape.numSteps();
            const int stepsPerBar = shape.beatsPerBar * shape.stepsPerBeat;
            const bool anySolo = std::any_of (song.lanes.begin(), song.lanes.end(), [] (const drums::Lane& l) { return l.solo; });
            const auto missing = owner.drums.getLanesWithoutSample();

            for (int lane = 0; lane < static_cast<int> (song.lanes.size()); ++lane)
            {
                const auto& l = song.lanes[static_cast<size_t> (lane)];
                const int y = lane * rowHeight;
                const bool audible = ! l.mute && (! anySolo || l.solo);

                // Cabecera
                auto header = juce::Rectangle<int> (0, y, headerWidth, rowHeight).reduced (2, 2);
                g.setColour (ui::Colours::panelRaised);
                g.fillRoundedRectangle (header.toFloat(), 4.0f);

                ui::drawIcon (g, ui::Icon::play, auditionArea (lane).toFloat().reduced (6.0f), ui::Colours::brass);
                auto nameBox = nameArea (lane);
                if (! l.sample.empty())
                {
                    // Muestra propia: una onda detrás del nombre (en rojo si falta el archivo)
                    const auto icon = nameBox.removeFromRight (16).toFloat().withSizeKeepingCentre (12.0f, 12.0f);
                    const float heights[] { 0.35f, 0.9f, 0.55f, 1.0f, 0.4f };
                    g.setColour (missing.contains (lane) ? ui::Colours::bad : ui::Colours::verdigris);
                    for (int i = 0; i < 5; ++i)
                        g.fillRect (juce::Rectangle<float> (icon.getX() + 2.5f * static_cast<float> (i), icon.getCentreY() - 6.0f * heights[i], 1.5f, 12.0f * heights[i]));
                }
                g.setColour (audible ? ui::Colours::text : ui::Colours::textDim);
                g.setFont (ui::makeFont (13.5f, true));
                g.drawFittedText (u (l.name), nameBox, juce::Justification::centredLeft, 1, 0.7f);

                drawToggle (g, muteArea (lane), "M", l.mute, ui::Colours::bad);
                drawToggle (g, soloArea (lane), "S", l.solo, ui::Colours::amber);

                auto vol = volumeArea (lane).toFloat();
                ui::drawRecess (g, vol, 3.0f);
                g.setColour (ui::Colours::amber.withAlpha (audible ? 0.9f : 0.4f));
                g.fillRoundedRectangle (vol.reduced (1.5f).withWidth ((vol.getWidth() - 3.0f) * l.volume / 1.5f), 2.0f);

                // Pasos
                for (int s = 0; s < steps; ++s)
                {
                    auto cell = cellArea (lane, s).toFloat();
                    const int beat = s / shape.stepsPerBeat;
                    g.setColour ((beat % 2 == 0) ? ui::Colours::recess.brighter (0.08f) : ui::Colours::recess.brighter (0.02f));
                    if (s == playStep)
                        g.setColour (ui::Colours::brass.withAlpha (0.28f));
                    g.fillRoundedRectangle (cell, 3.0f);

                    const int v = pattern.get (lane, s);
                    if (v > 0)
                    {
                        const auto colour = v >= drums::velocityAccent ? ui::Colours::amber
                                          : v >= drums::velocityNormal ? ui::Colours::amberDeep
                                                                       : ui::Colours::amberDeep.withAlpha (0.45f);
                        auto pad = cell.reduced (2.0f);
                        g.setColour (audible ? colour : colour.withSaturation (0.1f));
                        g.fillRoundedRectangle (pad, 3.0f);
                        if (v >= drums::velocityAccent)
                        {
                            g.setColour (juce::Colours::white.withAlpha (0.55f));
                            g.fillRoundedRectangle (pad.removeFromTop (3.0f), 1.5f);
                        }
                    }
                }
            }

            if (dropLane >= 0)
            {
                g.setColour (ui::Colours::amber);
                const int row = std::min (dropLane, static_cast<int> (song.lanes.size()) - 1);
                const bool added = dropLane >= static_cast<int> (song.lanes.size());
                g.drawRoundedRectangle (juce::Rectangle<int> (1, row * rowHeight + (added ? rowHeight - 3 : 1), getWidth() - 2, added ? 3 : rowHeight - 2).toFloat(), 4.0f, 2.0f);
            }

            // Líneas de compás
            for (int s = stepsPerBar; s < steps; s += stepsPerBar)
            {
                const auto x = static_cast<float> (headerWidth + s * cellWidth) - 1.0f;
                g.setColour (ui::Colours::brass.withAlpha (0.7f));
                g.fillRect (x, 0.0f, 2.0f, static_cast<float> (getHeight()));
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            owner.grabKeyboardFocus();
            const int lane = e.y / rowHeight;
            const auto& song = owner.drums.getSong();
            if (! juce::isPositiveAndBelow (lane, static_cast<int> (song.lanes.size())))
                return;

            if (e.x < headerWidth)
            {
                auto l = song.lanes[static_cast<size_t> (lane)];
                if (auditionArea (lane).contains (e.getPosition()))
                    owner.drums.audition (lane);
                else if (muteArea (lane).contains (e.getPosition()))
                    { l.mute = ! l.mute; owner.drums.setLane (lane, l); repaint(); }
                else if (soloArea (lane).contains (e.getPosition()))
                    { l.solo = ! l.solo; owner.drums.setLane (lane, l); repaint(); }
                else if (volumeArea (lane).contains (e.getPosition()))
                    { draggingVolume = lane; setVolumeFrom (e.x); }
                else
                    owner.showLaneMenu (lane);
                return;
            }

            const int step = stepAt (e.x);
            if (step < 0)
                return;
            const auto& pattern = song.patterns[static_cast<size_t> (song.currentPattern)];
            paintValue = (e.mods.isPopupMenu() || e.mods.isCtrlDown()) ? std::uint8_t { 0 }
                                                                         : drums::nextVelocity (pattern.get (lane, step));
            owner.drums.setStep (song.currentPattern, lane, step, paintValue);
            painting = true;
            lastLane = lane;
            lastStep = step;
            if (paintValue > 0 && ! owner.drums.isRunning())
                owner.drums.audition (lane, paintValue);
            repaintCell (lane, step);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (draggingVolume >= 0)
            {
                setVolumeFrom (e.x);
                return;
            }
            if (! painting)
                return;
            const int lane = juce::jlimit (0, static_cast<int> (owner.drums.getSong().lanes.size()) - 1, e.y / rowHeight);
            const int step = stepAt (e.x);
            if (step < 0 || (lane == lastLane && step == lastStep))
                return;
            const int current = owner.drums.getSong().currentPattern;
            // Al arrastrar, los golpes que se pintan van con la velocidad normal (no se ciclan).
            const auto value = paintValue == 0 ? std::uint8_t { 0 } : std::max<std::uint8_t> (paintValue, drums::velocityNormal);
            owner.drums.setStep (current, lane, step, value);
            lastLane = lane;
            lastStep = step;
            repaintCell (lane, step);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            painting = false;
            draggingVolume = -1;
        }

        // Arrastrar archivos de audio: a un carril o, debajo del último, a uno nuevo
        bool isInterestedInFileDrag (const juce::StringArray& files) override
        {
            return std::any_of (files.begin(), files.end(), [] (const juce::String& f) { return isSample (f); });
        }
        void fileDragEnter (const juce::StringArray& files, int x, int y) override { fileDragMove (files, x, y); }
        void fileDragMove (const juce::StringArray&, int, int y) override
        {
            const int lane = juce::jlimit (0, static_cast<int> (owner.drums.getSong().lanes.size()), y / rowHeight);
            if (std::exchange (dropLane, lane) != lane)
                repaint();
        }
        void fileDragExit (const juce::StringArray&) override
        {
            dropLane = -1;
            repaint();
        }
        void filesDropped (const juce::StringArray& files, int x, int y) override
        {
            fileDragMove (files, x, y);
            const int lane = std::exchange (dropLane, -1);
            repaint();
            owner.loadSamplesFrom (lane, files);
        }
        static bool isSample (const juce::String& path)
        {
            const juce::WildcardFileFilter filter (drums::DrumEngine::samplePatterns(), {}, {});
            return filter.isFileSuitable (juce::File (path));
        }

    private:
        juce::Rectangle<int> auditionArea (int lane) const { return { 4, lane * rowHeight + 2, 26, rowHeight - 4 }; }
        juce::Rectangle<int> nameArea (int lane) const     { return { 32, lane * rowHeight, headerWidth - 32 - 108, rowHeight }; }
        juce::Rectangle<int> muteArea (int lane) const     { return { headerWidth - 106, lane * rowHeight + 5, 22, rowHeight - 10 }; }
        juce::Rectangle<int> soloArea (int lane) const     { return { headerWidth - 82, lane * rowHeight + 5, 22, rowHeight - 10 }; }
        juce::Rectangle<int> volumeArea (int lane) const   { return { headerWidth - 56, lane * rowHeight + 10, 50, rowHeight - 20 }; }
        juce::Rectangle<int> cellArea (int lane, int step) const
        {
            return { headerWidth + step * cellWidth + 1, lane * rowHeight + 2, cellWidth - 2, rowHeight - 4 };
        }

        int stepAt (int x) const
        {
            if (x < headerWidth)
                return -1;
            const int s = (x - headerWidth) / std::max (1, cellWidth);
            return s < numSteps() ? s : -1;
        }

        void setVolumeFrom (int x)
        {
            const auto area = volumeArea (draggingVolume);
            auto l = owner.drums.getSong().lanes[static_cast<size_t> (draggingVolume)];
            l.volume = juce::jlimit (0.0f, 1.5f, 1.5f * static_cast<float> (x - area.getX()) / static_cast<float> (area.getWidth()));
            owner.drums.setLane (draggingVolume, l);
            repaint (area.expanded (2));
        }

        static void drawToggle (juce::Graphics& g, juce::Rectangle<int> r, const char* text, bool on, juce::Colour colour)
        {
            g.setColour (on ? colour : ui::Colours::recess);
            g.fillRoundedRectangle (r.toFloat(), 3.0f);
            g.setColour (on ? ui::Colours::textOnBrass : ui::Colours::textDim);
            g.setFont (ui::makeFont (12.0f, true));
            g.drawText (text, r, juce::Justification::centred);
        }

        void repaintCell (int lane, int step) { repaint (cellArea (lane, step).expanded (2)); }
        void repaintColumn (int step)
        {
            if (step >= 0)
                repaint (headerWidth + step * cellWidth, 0, cellWidth, getHeight());
        }

        DrumMachineComponent& owner;
        int cellWidth = 30;
        int playStep = -1;
        bool painting = false;
        std::uint8_t paintValue = 0;
        int lastLane = -1, lastStep = -1;
        int draggingVolume = -1;
        int dropLane = -1;
    };

    // =====================================================================================
    /** Secuencia del modo canción: fichas "A ×2", "B ×1"... */
    class DrumMachineComponent::SequenceStrip final : public juce::Component
    {
    public:
        explicit SequenceStrip (DrumMachineComponent& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            const auto& song = owner.drums.getSong();
            const int playing = owner.drums.isRunning() && song.songMode ? owner.drums.getActivePattern() : -1;
            int x = 0;
            for (size_t i = 0; i < song.sequence.size(); ++i)
            {
                const auto& e = song.sequence[i];
                auto r = chip (static_cast<int> (i));
                const bool active = e.pattern == playing;
                g.setColour (active ? ui::Colours::brass : ui::Colours::panelRaised);
                g.fillRoundedRectangle (r.toFloat(), 5.0f);
                g.setColour (ui::Colours::brassDark);
                g.drawRoundedRectangle (r.toFloat(), 5.0f, 1.0f);
                g.setColour (active ? ui::Colours::textOnBrass : ui::Colours::text);
                g.setFont (ui::makeFont (14.0f, true));
                g.drawText (juce::String (patternLetters[e.pattern]) + u (" ×") + juce::String (e.repeats), r, juce::Justification::centred);
                x = r.getRight();
            }
            auto plus = addChip();
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (plus.toFloat(), 5.0f);
            ui::drawIcon (g, ui::Icon::plus, plus.toFloat().reduced (8.0f), ui::Colours::brass);
            juce::ignoreUnused (x);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            auto seq = owner.drums.getSong().sequence;
            if (addChip().contains (e.getPosition()))
            {
                if (seq.size() < static_cast<size_t> (drums::maxSequenceEntries))
                {
                    seq.push_back ({ owner.drums.getSong().currentPattern, 1 });
                    owner.drums.setSequence (seq);
                }
                return;
            }

            for (int i = 0; i < static_cast<int> (seq.size()); ++i)
            {
                if (! chip (i).contains (e.getPosition()))
                    continue;

                juce::PopupMenu patterns, repeats;
                for (int p = 0; p < drums::maxPatterns; ++p)
                    patterns.addItem (100 + p, juce::String (u ("Patrón ")) + patternLetters[p], true, seq[static_cast<size_t> (i)].pattern == p);
                for (int r = 1; r <= 16; ++r)
                    repeats.addItem (200 + r, juce::String (r) + (r == 1 ? u (" vez") : u (" veces")), true, seq[static_cast<size_t> (i)].repeats == r);
                juce::PopupMenu m;
                m.addSubMenu (u ("Patrón"), patterns);
                m.addSubMenu (u ("Repeticiones"), repeats);
                m.addItem (1, u ("Mover a la izquierda"), i > 0);
                m.addItem (2, u ("Mover a la derecha"), i < static_cast<int> (seq.size()) - 1);
                m.addItem (3, u ("Duplicar"), seq.size() < static_cast<size_t> (drums::maxSequenceEntries));
                m.addSeparator();
                m.addItem (4, u ("Quitar"));
                m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<SequenceStrip> (this), i] (int r)
                {
                    if (safe == nullptr || r <= 0)
                        return;
                    auto s = safe->owner.drums.getSong().sequence;
                    if (! juce::isPositiveAndBelow (i, static_cast<int> (s.size())))
                        return;
                    auto& entry = s[static_cast<size_t> (i)];
                    if (r >= 100 && r < 100 + drums::maxPatterns) entry.pattern = r - 100;
                    else if (r > 200 && r <= 216)                 entry.repeats = r - 200;
                    else if (r == 1) std::swap (s[static_cast<size_t> (i)], s[static_cast<size_t> (i - 1)]);
                    else if (r == 2) std::swap (s[static_cast<size_t> (i)], s[static_cast<size_t> (i + 1)]);
                    else if (r == 3) s.insert (s.begin() + i + 1, entry);
                    else if (r == 4) s.erase (s.begin() + i);
                    safe->owner.drums.setSequence (s);
                });
                return;
            }
        }

        int preferredWidth() const { return addChip().getRight() + 4; }

    private:
        juce::Rectangle<int> chip (int i) const { return { i * 76, 4, 70, getHeight() - 8 }; }
        juce::Rectangle<int> addChip() const
        {
            return { static_cast<int> (owner.drums.getSong().sequence.size()) * 76, 4, 40, getHeight() - 8 };
        }

        DrumMachineComponent& owner;
    };

    // =====================================================================================
    DrumMachineComponent::DrumMachineComponent (AudioEngine& e, library::LibraryManager& lib, juce::PropertiesFile& s)
        : engine (e), drums (e.getDrums()), libraryManager (lib), settings (s)
    {
        setWantsKeyboardFocus (true);

        // --- Transporte
        keyTexts.watch ([this] { playButton.setTooltip (keys::shortcuts().withKey (u ("Reproducir / parar (Espacio)"), "drums", "play")); });
        playButton.onClick = [this] { drums.isPlaying() ? drums.stop() : drums.play(); refreshControls(); };
        ui::setPrimary (playButton);

        ui::styleCaption (tempoCaption, u ("TEMPO"));
        ui::styleCaption (modeCaption, u ("REPRODUCCIÓN"));
        ui::styleCaption (soundCaption, u ("SONIDO"));
        ui::styleCaption (volumeCaption, u ("VOLUMEN"));

        tempoSlider.setRange (20.0, 400.0, 1.0);
        tempoSlider.setSkewFactorFromMidPoint (120.0);
        tempoSlider.setTextValueSuffix (" BPM");
        tempoSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 78, 22);
        tempoSlider.setTooltip (u ("Tempo en negras por minuto. Es el de la caja: el del Estudio va aparte"));
        tempoSlider.onValueChange = [this] { drums.setTempo (tempoSlider.getValue()); };

        modeBox.addItem (u ("Repetir el patrón"), 1);
        modeBox.addItem (u ("Canción (secuencia)"), 2);
        modeBox.onChange = [this] { drums.setSongMode (modeBox.getSelectedId() == 2); };

        loopToggle.setButtonText (u ("Repetir canción"));
        loopToggle.onClick = [this] { drums.setLoop (loopToggle.getToggleState()); };

        soundButton.setTooltip (u ("Kit sintetizado incluido o un instrumento de la biblioteca (kits SFZ, SoundFont General MIDI, VST3)"));
        soundButton.onClick = [this] { showSoundMenu(); };
        editorButton.setTooltip (u ("Abrir la ventana del plugin"));
        editorButton.onClick = [this] { openPluginEditor(); };

        volumeKnob.setRange (0.0, 1.5, 0.0);
        volumeKnob.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        volumeKnob.setDoubleClickReturnValue (true, 0.9);
        volumeKnob.onValueChange = [this] { drums.setVolume (static_cast<float> (volumeKnob.getValue())); };

        fileButton.onClick = [this] { showFileMenu(); };
        exportButton.setTooltip (u ("Guardar el ritmo como audio (WAV) o como MIDI"));
        exportButton.onClick = [this] { showExportMenu(); };
        studioButton.setTooltip (u ("Añadir el ritmo como pista nueva en el proyecto abierto del estudio"));
        studioButton.onClick = [this] { sendToStudio(); };

        for (auto* c : std::initializer_list<juce::Component*> { &playButton, &tempoSlider, &modeBox, &loopToggle,
                                                                 &soundButton, &editorButton, &volumeKnob, &fileButton, &exportButton,
                                                                 &studioButton, &tempoCaption, &modeCaption, &soundCaption, &volumeCaption })
            addAndMakeVisible (*c);

        // --- Patrones
        ui::styleCaption (patternCaption, u ("PATRÓN"));
        ui::styleCaption (beatsCaption, u ("COMPÁS"));
        ui::styleCaption (stepsCaption, u ("PASOS"));
        ui::styleCaption (barsCaption, u ("COMPASES"));
        ui::styleCaption (swingCaption, u ("SWING"));
        for (int p = 0; p < drums::maxPatterns; ++p)
        {
            auto b = std::make_unique<juce::TextButton> (patternLetters[p]);
            b->setClickingTogglesState (false);
            b->setWantsKeyboardFocus (false);
            b->setTooltip (u ("Patrón ") + patternLetters[p] + u (". Si está sonando, cambia al terminar el patrón actual"));
            b->onClick = [this, p] { selectPattern (p); };
            addAndMakeVisible (*b);
            patternButtons.push_back (std::move (b));
        }

        for (int b = 1; b <= drums::maxBeatsPerBar; ++b)
            beatsBox.addItem (juce::String (b), b);
        for (int unit : { 2, 4, 8, 16 })
            unitBox.addItem ("/" + juce::String (unit), unit);
        for (int st : { 1, 2, 3, 4, 6, 8 })
            stepsBox.addItem (stepsLabel (st), st);
        for (int b = 1; b <= drums::maxBars; ++b)
            barsBox.addItem (juce::String (b), b);
        beatsBox.setTooltip (u ("Tiempos por compás (numerador)"));
        unitBox.setTooltip (u ("Figura del pulso (denominador): /4 negra, /8 corchea..."));
        stepsBox.setTooltip (u ("Pasos por pulso: la figura más corta de la rejilla. En 4/4: 2 = corcheas, 4 = semicorcheas, 8 = fusas"));
        for (auto* box : { &beatsBox, &unitBox, &stepsBox, &barsBox })
            box->onChange = [this] { applyShapeControls(); };

        swingSlider.setRange (50.0, 75.0, 1.0);
        swingSlider.setTextValueSuffix (" %");
        swingSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 22);
        swingSlider.setTooltip (u ("50 % = recto, 66 % ≈ tresillo (shuffle). Solo con 2, 4, 6 u 8 pasos por pulso"));
        swingSlider.onDragEnd = [this] { applyShapeControls(); };
        swingSlider.onValueChange = [this] { if (! swingSlider.isMouseButtonDown()) applyShapeControls(); };

        presetButton.setTooltip (u ("Cargar un ritmo de fábrica en este patrón (también pone su tempo habitual)"));
        presetButton.onClick = [this] { showPresetMenu(); };
        copyButton.setTooltip (u ("Copiar este patrón a otro"));
        copyButton.onClick = [this] { showCopyMenu(); };
        clearButton.setTooltip (u ("Borrar todos los golpes de este patrón"));
        clearButton.onClick = [this] { drums.clearPattern (drums.getSong().currentPattern); grid->repaint(); };
        addLaneButton.setTooltip (u ("Añadir un carril (máximo 16)"));
        addLaneButton.onClick = [this]
        {
            drums::Lane lane;
            lane.name = dsp::drumSoundName (dsp::DrumSound::cowbell);
            lane.sound = static_cast<int> (dsp::DrumSound::cowbell);
            lane.note = dsp::generalMidiNote (dsp::DrumSound::cowbell);
            if (! drums.addLane (lane))
                showMessage (u ("Carriles"), u ("Ya hay 16 carriles, el máximo."), false);
        };

        for (auto* c : std::initializer_list<juce::Component*> { &beatsBox, &unitBox, &stepsBox, &barsBox, &swingSlider,
                                                                 &beatsCaption, &stepsCaption, &barsCaption, &swingCaption,
                                                                 &patternCaption, &presetButton, &copyButton, &clearButton, &addLaneButton })
            addAndMakeVisible (*c);

        // --- Rejilla y secuencia
        grid = std::make_unique<Grid> (*this);
        gridViewport.setViewedComponent (grid.get(), false);
        gridViewport.setScrollBarsShown (true, true);
        addAndMakeVisible (gridViewport);

        ui::styleCaption (sequenceCaption, u ("CANCIÓN"));
        addAndMakeVisible (sequenceCaption);
        sequence = std::make_unique<SequenceStrip> (*this);
        addAndMakeVisible (*sequence);

        // --- Sesión anterior
        if (auto xml = juce::XmlDocument::parse (sessionFile()))
        {
            const auto error = drums.restoreFromXml (*xml);
            if (error.isNotEmpty())
                drums.resetSong();
        }
        restoreInstrument();

        drums.addChangeListener (this);
        refreshControls();
        startTimerHz (30);
    }

    DrumMachineComponent::~DrumMachineComponent()
    {
        *alive = false;
        stopTimer();
        drums.removeChangeListener (this);
        pluginWindow.reset();   // el editor antes que el plugin
    }

    juce::File DrumMachineComponent::sessionFile() const
    {
        return settings.getFile().getParentDirectory().getChildFile ("caja-de-ritmos.xml");
    }

    juce::File DrumMachineComponent::rhythmsFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("AudioMasterTool").getChildFile ("Ritmos");
    }

    void DrumMachineComponent::saveSessionFile() const
    {
        if (auto xml = drums.createXml())
            xml->writeTo (sessionFile());
    }

    void DrumMachineComponent::saveOnExit()
    {
        pluginWindow.reset();
        saveSessionFile();
    }

    void DrumMachineComponent::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon, title, text);
    }

    // =====================================================================================
    void DrumMachineComponent::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        refreshControls();
    }

    void DrumMachineComponent::refreshControls()
    {
        const auto& song = drums.getSong();
        const auto& shape = song.patterns[static_cast<size_t> (song.currentPattern)].shape;

        tempoSlider.setValue (song.tempo, juce::dontSendNotification);
        modeBox.setSelectedId (song.songMode ? 2 : 1, juce::dontSendNotification);
        loopToggle.setToggleState (song.loop, juce::dontSendNotification);
        loopToggle.setEnabled (song.songMode);
        volumeKnob.setValue (drums.getVolume(), juce::dontSendNotification);

        beatsBox.setSelectedId (shape.beatsPerBar, juce::dontSendNotification);
        unitBox.setSelectedId (shape.beatUnit, juce::dontSendNotification);
        stepsBox.setSelectedId (shape.stepsPerBeat, juce::dontSendNotification);
        barsBox.setSelectedId (shape.bars, juce::dontSendNotification);
        swingSlider.setValue (shape.swing, juce::dontSendNotification);
        swingSlider.setEnabled (shape.stepsPerBeat % 2 == 0);

        for (int p = 0; p < drums::maxPatterns; ++p)
        {
            auto& b = *patternButtons[static_cast<size_t> (p)];
            ui::setPrimary (b, p == song.currentPattern);
            b.setColour (juce::TextButton::textColourOffId,
                         song.patterns[static_cast<size_t> (p)].isEmpty() ? ui::Colours::textDim : ui::Colours::text);
        }

        // Sonido
        if (drums.getSource() == drums::DrumEngine::Source::instrument && drums.getInstrument() != nullptr)
            soundName = drums.getInstrument()->name();
        else
            soundName = u (dsp::kitStyleName (drums.getKitStyle()));
        if (loadingInstrument)
            soundName = u ("Cargando...");
        soundButton.setButtonText (soundName);
        auto* inst = drums.getInstrument();
        const bool sfz = inst != nullptr && inst->kind() == instruments::Instrument::Kind::sfz;
        editorButton.setButtonText (sfz ? u ("Mandos") : u ("Interfaz"));
        editorButton.setTooltip (sfz ? u ("Los mandos que trae el instrumento: micrófonos, sala, vibrato...") : u ("Abrir la ventana del plugin"));
        const bool wasVisible = editorButton.isVisible();
        editorButton.setVisible (drums.getSource() == drums::DrumEngine::Source::instrument && inst != nullptr
                                 && (inst->hasEditor() || (sfz && ! inst->parameters().empty())));
        if (wasVisible != editorButton.isVisible())
            resized();

        playButton.setIcon (drums.isPlaying() ? ui::Icon::stop : ui::Icon::play);
        for (auto* c : std::initializer_list<juce::Component*> { &fileButton, &exportButton, &studioButton, &soundButton })
            c->setEnabled (! busy);

        grid->updateSize (gridViewport.getMaximumVisibleWidth());
        sequence->setSize (std::max (sequence->preferredWidth(), sequenceArea.getWidth()), sequence->getHeight());
        sequence->repaint();
        repaint (patternArea);
    }

    void DrumMachineComponent::selectPattern (int index)
    {
        drums.setCurrentPattern (index);
        refreshControls();
    }

    void DrumMachineComponent::applyShapeControls()
    {
        drums::PatternShape shape;
        shape.beatsPerBar = beatsBox.getSelectedId();
        shape.beatUnit = unitBox.getSelectedId();
        shape.stepsPerBeat = stepsBox.getSelectedId();
        shape.bars = barsBox.getSelectedId();
        shape.swing = juce::roundToInt (swingSlider.getValue());
        shape.clamp();
        drums.setShape (drums.getSong().currentPattern, shape);
    }

    void DrumMachineComponent::timerCallback()
    {
        level = std::max (level * 0.82f, drums.consumePeak());
        repaint (meterArea.expanded (2));

        const auto& song = drums.getSong();
        int step = -1;
        if (drums.isRunning() && drums.getActivePattern() == song.currentPattern)
        {
            const auto& shape = song.patterns[static_cast<size_t> (song.currentPattern)].shape;
            step = juce::jlimit (0, shape.numSteps() - 1, static_cast<int> (drums.getPatternPosition() / shape.stepQuarters()));
        }
        grid->setPlayStep (step);
        playButton.setIcon (drums.isPlaying() ? ui::Icon::stop : ui::Icon::play);

        // Piloto del patrón que suena
        const int active = drums.isRunning() ? drums.getActivePattern() : -1;
        if (active != lastActivePattern)
        {
            lastActivePattern = active;
            repaint (patternArea);
            sequence->repaint();
        }
    }

    bool DrumMachineComponent::keyPressed (const juce::KeyPress& key)
    {
        if (keys::find ("drums", key) != "play")
            return false;
        drums.isPlaying() ? drums.stop() : drums.play();
        return true;
    }

    // =====================================================================================
    void DrumMachineComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, transportArea.toFloat(), true, 10.0f);
        ui::drawPlate (g, patternArea.toFloat(), true, 10.0f);
        ui::drawRecess (g, gridViewport.getBounds().toFloat().expanded (4.0f), 8.0f);
        ui::drawPlate (g, sequenceArea.toFloat(), false, 8.0f);

        // Medidor
        auto m = meterArea.toFloat();
        ui::drawRecess (g, m, 3.0f);
        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        auto fill = m.reduced (1.5f);
        fill = fill.removeFromBottom (fill.getHeight() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f));
        g.setColour (level >= 0.99f ? ui::Colours::bad : ui::Colours::good);
        g.fillRect (fill);

        // Piloto sobre el patrón que suena
        if (drums.isRunning())
        {
            const int active = drums.getActivePattern();
            if (juce::isPositiveAndBelow (active, static_cast<int> (patternButtons.size())))
            {
                const auto b = patternButtons[static_cast<size_t> (active)]->getBounds().toFloat();
                ui::drawLamp (g, juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ b.getCentreX(), b.getY() - 6.0f }), ui::Colours::good, 1.0f);
            }
        }

        if (drums.getSong().songMode)
            return;
        g.setColour (ui::Colours::textDim);
        g.setFont (ui::makeFont (12.0f));
        g.drawText (u ("Modo patrón: la secuencia solo suena en modo canción"),
                    sequenceArea.reduced (14, 4).removeFromBottom (14), juce::Justification::centredRight);
    }

    void DrumMachineComponent::resized()
    {
        auto area = getLocalBounds().reduced (16, 10);

        transportArea = area.removeFromTop (transportHeight - 10);
        {
            auto r = transportArea.reduced (14, 10);
            auto line1 = r.removeFromTop (42);
            playButton.setBounds (line1.removeFromLeft (56).reduced (2, 2));
            line1.removeFromLeft (10);
            meterArea = line1.removeFromRight (10).reduced (0, 2);
            line1.removeFromRight (4);
            volumeKnob.setBounds (line1.removeFromRight (42));
            line1.removeFromRight (10);
            studioButton.setBounds (line1.removeFromRight (128).reduced (2, 4));
            exportButton.setBounds (line1.removeFromRight (118).reduced (2, 4));
            fileButton.setBounds (line1.removeFromRight (112).reduced (2, 4));
            line1.removeFromRight (10);
            auto sound = line1;
            editorButton.setBounds (sound.removeFromRight (editorButton.isVisible() ? 110 : 0).reduced (2, 4));
            soundButton.setBounds (sound.reduced (2, 4));

            r.removeFromTop (6);
            auto captions = r.removeFromTop (15);
            auto line2 = r;
            const int tempoW = juce::jlimit (180, 320, line2.getWidth() / 3);
            tempoCaption.setBounds (captions.removeFromLeft (tempoW));
            tempoSlider.setBounds (line2.removeFromLeft (tempoW).reduced (2, 0));
            captions.removeFromLeft (14); line2.removeFromLeft (14);
            modeCaption.setBounds (captions.removeFromLeft (190));
            modeBox.setBounds (line2.removeFromLeft (190).reduced (2, 0));
            line2.removeFromLeft (14);
            loopToggle.setBounds (line2.removeFromLeft (std::min (170, line2.getWidth())));
            volumeCaption.setVisible (false);
            soundCaption.setVisible (false);
            volumeKnob.setTooltip (u ("Volumen de la caja de ritmos (doble clic: valor inicial)"));
        }

        area.removeFromTop (8);
        patternArea = area.removeFromTop (patternHeight);
        {
            auto r = patternArea.reduced (14, 10);
            auto top = r.removeFromTop (24);
            patternCaption.setBounds (top.removeFromLeft (80).withTrimmedBottom (8));
            addLaneButton.setBounds (top.removeFromRight (96).reduced (2, 0));
            clearButton.setBounds (top.removeFromRight (96).reduced (2, 0));
            copyButton.setBounds (top.removeFromRight (96).reduced (2, 0));
            presetButton.setBounds (top.removeFromRight (104).reduced (2, 0));
            auto buttons = r.removeFromTop (34).withTrimmedTop (4);
            const int w = buttons.getWidth() / drums::maxPatterns;
            for (auto& b : patternButtons)
                b->setBounds (buttons.removeFromLeft (w).reduced (2, 0));

            r.removeFromTop (6);
            auto captions = r.removeFromTop (15);
            auto line = r;
            auto place = [&] (juce::Component& c, juce::Label* caption, int width)
            {
                if (caption != nullptr)
                    caption->setBounds (captions.removeFromLeft (width));
                else
                    captions.removeFromLeft (width);
                c.setBounds (line.removeFromLeft (width).reduced (2, 0));
                captions.removeFromLeft (6);
                line.removeFromLeft (6);
            };
            place (beatsBox, &beatsCaption, 62);
            place (unitBox, nullptr, 62);
            place (stepsBox, &stepsCaption, 140);
            place (barsBox, &barsCaption, 62);
            place (swingSlider, &swingCaption, juce::jlimit (140, 260, line.getWidth() / 4));
        }

        area.removeFromTop (8);
        sequenceArea = area.removeFromBottom (sequenceHeight);
        {
            auto r = sequenceArea.reduced (14, 6);
            sequenceCaption.setBounds (r.removeFromTop (14));
            sequence->setBounds (r.getX(), r.getY(), std::max (sequence->preferredWidth(), r.getWidth()), r.getHeight());
        }
        area.removeFromBottom (8);
        gridViewport.setBounds (area.reduced (4));
        grid->updateSize (gridViewport.getMaximumVisibleWidth());
    }

    // =====================================================================================
    // Menús
    // =====================================================================================
    void DrumMachineComponent::showPresetMenu()
    {
        juce::PopupMenu menu;
        std::map<juce::String, juce::PopupMenu> byStyle;
        std::vector<juce::String> order;
        const auto& presets = drums::rhythmPresets();
        for (size_t i = 0; i < presets.size(); ++i)
        {
            const auto style = u (presets[i].style);
            if (byStyle.find (style) == byStyle.end())
                order.push_back (style);
            byStyle[style].addItem (static_cast<int> (i + 1), u (presets[i].name) + "  (" + juce::String (juce::roundToInt (presets[i].tempo)) + " BPM)");
        }
        for (const auto& s : order)
            menu.addSubMenu (s, byStyle[s]);

        std::weak_ptr<bool> weak = alive;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            const auto& list = drums::rhythmPresets();
            const int pattern = drums.getSong().currentPattern;
            drums.applyPreset (pattern, list[static_cast<size_t> (r - 1)]);
        });
    }

    void DrumMachineComponent::showCopyMenu()
    {
        juce::PopupMenu menu;
        const int current = drums.getSong().currentPattern;
        for (int p = 0; p < drums::maxPatterns; ++p)
            menu.addItem (p + 1, u ("Copiar a ") + patternLetters[p]
                                     + (drums.getSong().patterns[static_cast<size_t> (p)].isEmpty() ? juce::String() : u (" (se sustituye)")),
                          p != current);
        std::weak_ptr<bool> weak = alive;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&copyButton), [this, weak, current] (int r)
        {
            if (weak.lock() != nullptr && r > 0)
                drums.copyPattern (current, r - 1);
        });
    }

    void DrumMachineComponent::showLaneMenu (int lane)
    {
        const auto& lanes = drums.getSong().lanes;
        if (! juce::isPositiveAndBelow (lane, static_cast<int> (lanes.size())))
            return;
        const auto current = lanes[static_cast<size_t> (lane)];

        juce::PopupMenu sounds;
        for (int s = 0; s < static_cast<int> (dsp::DrumSound::count); ++s)
            sounds.addItem (100 + s, u (dsp::drumSoundName (static_cast<dsp::DrumSound> (s))), true, current.sample.empty() && current.sound == s);

        juce::PopupMenu notes;
        for (int n = 27; n <= 87; ++n)
            notes.addItem (300 + n, noteName (n), true, current.note == n);

        juce::PopupMenu pans;
        const int panValues[] = { -100, -60, -30, 0, 30, 60, 100 };
        for (int i = 0; i < 7; ++i)
            pans.addItem (500 + i, panValues[i] == 0 ? u ("Centro") : (panValues[i] < 0 ? u ("Izquierda ") : u ("Derecha "))
                                       + (panValues[i] == 0 ? juce::String() : juce::String (std::abs (panValues[i])) + " %"),
                          true, std::abs (current.pan * 100.0f - static_cast<float> (panValues[i])) < 1.0f);

        juce::PopupMenu m;
        m.addSectionHeader (u (current.name));
        m.addSubMenu (u ("Sonido del kit incluido"), sounds);
        m.addItem (3, u ("Cargar una muestra propia..."));
        if (! current.sample.empty())
            m.addItem (4, u ("Quitar la muestra: ") + juce::String::fromUTF8 (current.sample.c_str()).replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false));
        m.addSubMenu (u ("Nota MIDI (instrumentos y exportación)"), notes);
        m.addSubMenu (u ("Panorama (kit incluido y muestras propias)"), pans);
        m.addItem (1, u ("Cambiar el nombre..."));
        m.addSeparator();
        m.addItem (2, u ("Quitar el carril"), lanes.size() > 1);

        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options(), [this, weak, lane, panValues] (int r)
        {
            if (weak.lock() == nullptr || r <= 0 || ! juce::isPositiveAndBelow (lane, static_cast<int> (drums.getSong().lanes.size())))
                return;
            auto l = drums.getSong().lanes[static_cast<size_t> (lane)];

            if (r >= 100 && r < 100 + static_cast<int> (dsp::DrumSound::count))
            {
                const auto sound = static_cast<dsp::DrumSound> (r - 100);
                const bool defaultName = l.name == dsp::drumSoundName (static_cast<dsp::DrumSound> (l.sound));
                l.sound = r - 100;
                l.sample.clear();
                l.note = dsp::generalMidiNote (sound);
                if (defaultName)
                    l.name = dsp::drumSoundName (sound);
                drums.setLane (lane, l);
            }
            else if (r >= 300 && r <= 387)
            {
                l.note = r - 300;
                drums.setLane (lane, l);
            }
            else if (r >= 500 && r < 507)
            {
                l.pan = static_cast<float> (panValues[r - 500]) / 100.0f;
                drums.setLane (lane, l);
            }
            else if (r == 1)
            {
                auto* dialog = new juce::AlertWindow (u ("Nombre del carril"), {}, juce::MessageBoxIconType::NoIcon, this);
                dialog->addTextEditor ("name", u (l.name));
                dialog->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
                dialog->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
                dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, dialog, lane] (int ok)
                {
                    const auto name = dialog->getTextEditorContents ("name").trim().substring (0, 40);
                    if (weak.lock() == nullptr || ok != 1 || name.isEmpty()
                        || ! juce::isPositiveAndBelow (lane, static_cast<int> (drums.getSong().lanes.size())))
                        return;
                    auto renamed = drums.getSong().lanes[static_cast<size_t> (lane)];
                    renamed.name = name.toStdString();
                    drums.setLane (lane, renamed);
                    grid->repaint();
                }), true);
                return;
            }
            else if (r == 2)
            {
                drums.removeLane (lane);
            }
            else if (r == 3)
            {
                chooseSample (lane);
            }
            else if (r == 4)
            {
                drums.setLaneSample (lane, {});
            }
            grid->repaint();
        });
    }

    void DrumMachineComponent::chooseSample (int lane)
    {
        constexpr const char* folderKey = "drums.sampleFolder";
        auto folder = fileFromPath (settings.getValue (folderKey));
        if (! folder.isDirectory())
            folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> (u ("Muestra para el carril"), folder, drums::DrumEngine::samplePatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak, lane] (const juce::FileChooser& fc)
            {
                const auto file = fc.getResult();
                if (weak.lock() == nullptr || file == juce::File())
                    return;
                settings.setValue (folderKey, file.getParentDirectory().getFullPathName());
                loadSamplesFrom (lane, { file.getFullPathName() });
            });
    }

    void DrumMachineComponent::loadSamplesFrom (int lane, const juce::StringArray& files)
    {
        juce::StringArray problems;
        int loaded = 0;
        for (const auto& path : files)
        {
            if (! Grid::isSample (path))
                continue;
            const juce::File file (path);
            const bool isNew = lane >= static_cast<int> (drums.getSong().lanes.size());
            if (isNew)
            {
                drums::Lane added;
                added.name = dsp::drumSoundName (dsp::DrumSound::cowbell);
                added.sound = static_cast<int> (dsp::DrumSound::cowbell);
                added.note = dsp::generalMidiNote (dsp::DrumSound::cowbell);
                if (! drums.addLane (added))
                {
                    problems.add (u ("Ya hay 16 carriles, el máximo."));
                    break;
                }
                lane = static_cast<int> (drums.getSong().lanes.size()) - 1;
            }
            const auto before = drums.getSong().lanes[static_cast<size_t> (lane)];
            if (const auto error = drums.setLaneSample (lane, file); error.isNotEmpty())
            {
                problems.add (file.getFileName() + ": " + error);
                if (isNew)
                    drums.removeLane (lane);
                continue;
            }
            // El nombre de fábrica (o el de la muestra anterior) deja paso al del archivo; uno puesto a mano, no
            const auto oldFile = juce::String::fromUTF8 (before.sample.c_str()).replaceCharacter ('\\', '/')
                                     .fromLastOccurrenceOf ("/", false, false).upToLastOccurrenceOf (".", false, false).substring (0, 40);
            if (before.name == dsp::drumSoundName (static_cast<dsp::DrumSound> (before.sound)) || before.name == oldFile.toStdString())
            {
                auto renamed = drums.getSong().lanes[static_cast<size_t> (lane)];
                renamed.name = file.getFileNameWithoutExtension().substring (0, 40).toStdString();
                drums.setLane (lane, renamed);
            }
            if (loaded++ == 0 && ! drums.isRunning())
                drums.audition (lane);
            ++lane;
        }
        refreshControls();
        if (! problems.isEmpty())
            showMessage (u ("Muestra para el carril"), problems.joinIntoString ("\n"));
    }

    void DrumMachineComponent::warnMissingSamples()
    {
        if (const auto missing = drums.getMissingSamples(); ! missing.isEmpty())
            showMessage (u ("Abrir ritmo"), u ("No se encuentran estas muestras (mientras tanto suena el kit incluido):\n") + missing.joinIntoString ("\n"));
    }

    void DrumMachineComponent::showSoundMenu()
    {
        juce::PopupMenu m;
        const bool builtin = drums.getSource() == drums::DrumEngine::Source::builtinKit;
        for (int k = 0; k < static_cast<int> (dsp::KitStyle::count); ++k)
            m.addItem (1 + k, u (dsp::kitStyleName (static_cast<dsp::KitStyle> (k))), true,
                       builtin && static_cast<int> (drums.getKitStyle()) == k);
        m.addSeparator();

        // Instrumentos de la biblioteca, por tipo (los favoritos primero, ya vienen ordenados)
        std::vector<library::LibraryEntry> entries;
        juce::PopupMenu sfz, sf2, vst;
        for (const auto& e : libraryManager.index().entries())
        {
            if (! library::isPlayable (e.kind))
                continue;
            entries.push_back (e);
            const int id = 1000 + static_cast<int> (entries.size()) - 1;
            const auto name = u (e.name) + (e.favourite ? u (" ★") : juce::String());
            if (e.kind == library::EntryKind::sfz)                   sfz.addItem (id, name);
            else if (e.kind == library::EntryKind::sf2)              sf2.addItem (id, name);
            else if (e.kind == library::EntryKind::pluginInstrument) vst.addItem (id, name);
        }
        if (entries.empty())
        {
            m.addItem (999, u ("No hay instrumentos: descarga kits en Biblioteca o escanea en Instrumentos"), false);
        }
        else
        {
            m.addSectionHeader (u ("Instrumentos de la biblioteca (se tocan por el canal 10, notas General MIDI)"));
            if (sfz.getNumItems() > 0) m.addSubMenu (u ("SFZ (baterías: Muldjord, Virtuosity...)"), sfz);
            if (sf2.getNumItems() > 0) m.addSubMenu (u ("SoundFont (kit General MIDI)"), sf2);
            if (vst.getNumItems() > 0) m.addSubMenu (u ("Plugins VST3"), vst);
        }

        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&soundButton), [this, weak, entries] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            if (r <= static_cast<int> (dsp::KitStyle::count))
            {
                pluginWindow.reset();
                auto old = drums.setInstrument (nullptr);
                drums.setKitStyle (static_cast<dsp::KitStyle> (r - 1));
                old.reset();
                refreshControls();
                return;
            }
            if (r >= 1000 && r - 1000 < static_cast<int> (entries.size()))
                loadInstrument (entries[static_cast<size_t> (r - 1000)], -1);
        });
    }

    void DrumMachineComponent::loadInstrument (const library::LibraryEntry& entry, int program, const juce::String& state)
    {
        const double sr = engine.getStudio().getSampleRate() > 0.0 ? engine.getStudio().getSampleRate() : 48000.0;
        loadingInstrument = true;
        refreshControls();

        std::weak_ptr<bool> weak = alive;
        const auto kind = static_cast<int> (entry.kind);
        const auto location = u (entry.location);
        const auto name = u (entry.name);
        libraryManager.loadInstrument (entry, sr, 512,
            [this, weak, kind, location, name, program, state] (std::unique_ptr<instruments::Instrument> instrument, const juce::String& error)
            {
                if (weak.lock() == nullptr)
                    return;
                loadingInstrument = false;
                if (instrument == nullptr)
                {
                    showMessage (u ("Caja de ritmos"), u ("No se pudo cargar ") + name + ": " + error);
                    refreshControls();
                    return;
                }
                if (program >= 0)
                    instrument->selectProgram (program);
                juce::MemoryBlock data;
                if (instrument->kind() == instruments::Instrument::Kind::sfz && state.isNotEmpty() && data.fromBase64Encoding (state))
                    instrument->restoreState (data);
                pluginWindow.reset();
                auto old = drums.setInstrument (std::move (instrument));
                drums.setInstrumentRef ({ juce::String (kind), location, name, program, state });
                old.reset();
                refreshControls();
            });
    }

    void DrumMachineComponent::restoreInstrument()
    {
        const auto ref = drums.getInstrumentRef();
        if (ref.location.isEmpty())
            return;
        const auto kind = static_cast<library::EntryKind> (ref.kind.getIntValue());
        if (const auto* entry = libraryManager.find (kind, ref.location.toStdString()))
            loadInstrument (*entry, ref.program, ref.state);
        else
            drums.setInstrumentRef ({});
    }

    void DrumMachineComponent::openPluginEditor()
    {
        auto* inst = drums.getInstrument();
        const bool controls = inst != nullptr && inst->kind() == instruments::Instrument::Kind::sfz && ! inst->parameters().empty();
        if (inst == nullptr || ! (controls || inst->hasEditor()))
            return;
        if (pluginWindow != nullptr)
        {
            pluginWindow->toFront (true);
            return;
        }
        const auto createControls = [this, inst]
        {
            // El instrumento puede haber cambiado con la ventana todavía cerrándose
            InstrumentControlsPanel::Access access;
            access.get = [this, inst] (int index) { return drums.getInstrument() == inst ? inst->getParameter (index) : 0.0f; };
            access.set = [this, inst] (int index, float value) { if (drums.getInstrument() == inst) inst->setParameter (index, value); };
            return new InstrumentControlsPanel (inst->parameters(), std::move (access));
        };
        if (juce::Component* editor = controls ? static_cast<juce::Component*> (createControls()) : static_cast<juce::Component*> (inst->createEditor()))
        {
            pluginWindow = std::make_unique<PluginWindow> (editor, inst->name(), [this]
            {
                juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<DrumMachineComponent> (this)]
                {
                    if (safe != nullptr)
                        safe->pluginWindow.reset();
                });
            });
        }
    }

    // =====================================================================================
    // Archivos
    // =====================================================================================
    void DrumMachineComponent::showFileMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, u ("Nuevo ritmo"));
        m.addItem (2, u ("Abrir ritmo..."));
        m.addItem (3, u ("Guardar ritmo como..."));
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&fileButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            const auto folder = rhythmsFolder();
            folder.createDirectory();

            if (r == 1)
            {
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Nuevo ritmo"),
                    u ("Se borrarán todos los patrones actuales (guárdalos antes si los quieres conservar)."),
                    u ("Empezar de cero"), u ("Cancelar"), this,
                    juce::ModalCallbackFunction::create ([this, weak] (int ok)
                    {
                        if (weak.lock() != nullptr && ok != 0)
                            drums.resetSong();
                    }));
            }
            else if (r == 2)
            {
                chooser = std::make_unique<juce::FileChooser> (u ("Abrir ritmo"), folder, "*.amtritmo");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                    [this, weak] (const juce::FileChooser& fc)
                    {
                        if (weak.lock() == nullptr || ! fc.getResult().existsAsFile())
                            return;
                        auto xml = juce::XmlDocument::parse (fc.getResult());
                        const auto error = xml != nullptr ? drums.restoreFromXml (*xml) : u ("El archivo no es válido.");
                        if (error.isNotEmpty())
                            showMessage (u ("Abrir ritmo"), error);
                        else
                        {
                            restoreInstrument();
                            warnMissingSamples();
                        }
                    });
            }
            else if (r == 3)
            {
                chooser = std::make_unique<juce::FileChooser> (u ("Guardar ritmo"), folder.getChildFile (u ("Ritmo.amtritmo")), "*.amtritmo");
                chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                          | juce::FileBrowserComponent::warnAboutOverwriting,
                    [this, weak] (const juce::FileChooser& fc)
                    {
                        auto file = fc.getResult();
                        if (weak.lock() == nullptr || file == juce::File())
                            return;
                        file = file.withFileExtension (".amtritmo");
                        juce::TemporaryFile temp (file);
                        if (! drums.createXml()->writeTo (temp.getFile()) || ! temp.overwriteTargetFileWithTemporary())
                            showMessage (u ("Guardar ritmo"), u ("No se pudo guardar en ") + file.getFullPathName());
                    });
            }
        });
    }

    void DrumMachineComponent::showExportMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, u ("Audio WAV (24 bits)..."));
        m.addItem (2, u ("MIDI (para otros programas)..."));
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr)
                return;
            if (r == 1) exportWav();
            if (r == 2) exportMidi();
        });
    }

    namespace
    {
        class RenderJob final : public juce::ThreadWithProgressWindow
        {
        public:
            RenderJob (drums::DrumEngine& d, double sr, int r, double bpm, std::function<void (juce::AudioBuffer<float>&, juce::String)> f)
                : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Generando el ritmo...")), true, true),
                  drumEngine (d), sampleRate (sr), repeats (r), tempo (bpm), done (std::move (f)) {}

            void run() override
            {
                error = drumEngine.renderOffline (buffer, sampleRate, repeats, [this] (double p)
                {
                    setProgress (p);
                    return ! threadShouldExit();
                }, tempo);
            }

            void threadComplete (bool cancelled) override
            {
                if (cancelled && error.isEmpty())
                    error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
                if (done)
                    done (buffer, error);
                delete this;
            }

        private:
            drums::DrumEngine& drumEngine;
            double sampleRate;
            int repeats;
            double tempo;
            std::function<void (juce::AudioBuffer<float>&, juce::String)> done;
            juce::AudioBuffer<float> buffer;
            juce::String error;
        };
    }

    void DrumMachineComponent::render (int repeats, std::function<void (juce::AudioBuffer<float>&, juce::String)> done, double tempo)
    {
        const double sr = engine.getStudio().getSampleRate();
        if (sr <= 0.0 || busy)
        {
            showMessage (u ("Caja de ritmos"), u ("Hace falta un dispositivo de audio activo para generar el sonido."));
            return;
        }
        busy = true;
        drums.stop();
        refreshControls();
        std::weak_ptr<bool> weak = alive;
        auto* job = new RenderJob (drums, sr, repeats, tempo, [this, weak, done] (juce::AudioBuffer<float>& buffer, juce::String error)
        {
            if (weak.lock() == nullptr)
                return;
            busy = false;
            refreshControls();
            done (buffer, error);
        });
        job->launchThread();
    }

    /** Menú de duración: canción completa, o cuántas veces se repite el patrón. */
    static void askRepeats (const drums::Song& song, juce::Component* target, std::function<void (int)> chosen)
    {
        if (song.songMode)
        {
            chosen (1);
            return;
        }
        juce::PopupMenu m;
        m.addSectionHeader (u ("¿Cuántas veces se repite el patrón?"));
        for (int r : { 1, 2, 4, 8, 16, 32, 64 })
            m.addItem (r, juce::String (r) + (r == 1 ? u (" vez") : u (" veces")));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [chosen] (int r)
        {
            if (r > 0)
                chosen (r);
        });
    }

    void DrumMachineComponent::exportWav()
    {
        std::weak_ptr<bool> weak = alive;
        askRepeats (drums.getSong(), &exportButton, [this, weak] (int repeats)
        {
            if (weak.lock() == nullptr)
                return;
            const auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                    .getChildFile ("AudioMasterTool").getChildFile ("Exportaciones");
            folder.createDirectory();
            chooser = std::make_unique<juce::FileChooser> (u ("Exportar el ritmo"), folder.getChildFile (u ("Ritmo.wav")), "*.wav");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                [this, weak, repeats] (const juce::FileChooser& fc)
                {
                    auto file = fc.getResult();
                    if (weak.lock() == nullptr || file == juce::File())
                        return;
                    file = file.withFileExtension (".wav");
                    const double sr = engine.getStudio().getSampleRate();
                    render (repeats, [this, file, sr] (juce::AudioBuffer<float>& buffer, juce::String error)
                    {
                        if (error.isEmpty())
                            error = studio::writeWav (file, buffer, sr);
                        if (error.isNotEmpty())
                            showMessage (u ("Exportar"), error);
                        else
                            showMessage (u ("Exportar"), u ("Ritmo guardado en:\n") + file.getFullPathName(), false);
                    });
                });
        });
    }

    void DrumMachineComponent::exportMidi()
    {
        std::weak_ptr<bool> weak = alive;
        askRepeats (drums.getSong(), &exportButton, [this, weak] (int repeats)
        {
            if (weak.lock() == nullptr)
                return;
            const auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                    .getChildFile ("AudioMasterTool").getChildFile ("Exportaciones");
            folder.createDirectory();
            chooser = std::make_unique<juce::FileChooser> (u ("Exportar MIDI"), folder.getChildFile (u ("Ritmo.mid")), "*.mid");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                [this, weak, repeats] (const juce::FileChooser& fc)
                {
                    auto file = fc.getResult();
                    if (weak.lock() == nullptr || file == juce::File())
                        return;
                    file = file.withFileExtension (".mid");
                    const auto bytes = drums::writeMidiFile (drums.getSong(), repeats);
                    juce::TemporaryFile temp (file);
                    bool ok = false;
                    {
                        juce::FileOutputStream out (temp.getFile());
                        ok = out.openedOk() && out.write (bytes.data(), bytes.size());
                        out.flush();
                        ok = ok && ! out.getStatus().failed();
                    }
                    if (! ok || ! temp.overwriteTargetFileWithTemporary())
                        showMessage (u ("Exportar MIDI"), u ("No se pudo guardar en ") + file.getFullPathName());
                    else
                        showMessage (u ("Exportar MIDI"), u ("MIDI guardado en:\n") + file.getFullPathName(), false);
                });
        });
    }

    void DrumMachineComponent::sendToStudio()
    {
        auto& studio = engine.getStudio();
        if (! studio.hasProject())
        {
            showMessage (u ("Al estudio"), u ("Abre o crea primero un proyecto en la página Estudio."), false);
            return;
        }
        if (studio.isRecording() || studio.isExporting())
        {
            showMessage (u ("Al estudio"), u ("El estudio está grabando o exportando; espera a que termine."));
            return;
        }

        std::weak_ptr<bool> weak = alive;
        askRepeats (drums.getSong(), &studioButton, [this, weak] (int repeats)
        {
            if (weak.lock() == nullptr)
                return;
            // En una canción con algo dentro, el ritmo se calcula ya con el tempo de la canción
            const bool emptyProject = engine.getStudio().getProjectLength() <= 0;
            const double tempo = emptyProject ? drums.getSong().tempo : engine.getStudio().getTempo();
            render (repeats, [this, emptyProject, tempo] (juce::AudioBuffer<float>& buffer, juce::String error)
            {
                auto& studioEngine = engine.getStudio();
                if (error.isEmpty())
                    error = studioEngine.addRenderedClip (u ("Batería"), buffer, 0);
                if (error.isNotEmpty())
                {
                    showMessage (u ("Al estudio"), error);
                    return;
                }

                // Si el proyecto estaba vacío, el estudio adopta el tempo y el compás del ritmo.
                const auto& song = drums.getSong();
                const auto& shape = song.patterns[static_cast<size_t> (song.currentPattern)].shape;
                const bool sameTempo = std::abs (tempo - song.tempo) < 0.01;
                if (emptyProject)
                {
                    studioEngine.setTempo (song.tempo);
                    if (shape.beatUnit == 4)
                        studioEngine.setBeatsPerBar (shape.beatsPerBar);
                    studioEngine.saveProject();
                }
                showMessage (u ("Al estudio"),
                             u ("Añadida la pista \"Batería\" al proyecto, desde el compás 1.")
                                 + (emptyProject || sameTempo ? juce::String()
                                                              : u ("\nVa al tempo de la canción: ") + juce::String (tempo, 0) + " BPM."),
                             false);
            }, tempo);
        });
    }
}
