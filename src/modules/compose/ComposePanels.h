#pragma once

// Pestañas de la página de composición (en una cabecera para las pruebas de la interfaz).

#include "modules/compose/ComposeComponent.h"
#include "core/DataFolder.h"
#include "i18n/I18n.h"
#include "modules/compose/TheoryViews.h"
#include "score/Score.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <random>
#include <string_view>
#include <utility>

namespace amt::modules
{
    namespace th = theory;

    namespace compose_detail
    {
        inline juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        inline juce::String u (const std::string& text) { return juce::String::fromUTF8 (amt::i18n::tr (text).c_str()); }

        namespace Keys
        {
            inline constexpr const char* naming = "compose.naming";
            inline constexpr const char* tab = "compose.tab";
            inline constexpr const char* progression = "compose.progression";
            inline constexpr const char* tuning = "compose.tuning";
        }

        /** Sostenidos o bemoles para una nota suelta (como su tonalidad mayor). */
        inline bool flatsFor (int pitchClass) { return th::Key { pitchClass, false }.usesFlats(); }

        inline void fillRootBox (juce::ComboBox& box, th::NoteNaming naming)
        {
            const int selected = box.getSelectedId();
            box.clear (juce::dontSendNotification);
            for (int pc = 0; pc < 12; ++pc)
            {
                auto name = u (th::pitchName (pc, naming, false));
                if (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10)
                    name << " / " << u (th::pitchName (pc, naming, true));
                box.addItem (name, pc + 1);
            }
            box.setSelectedId (selected > 0 ? selected : 1, juce::dontSendNotification);
        }

        inline std::vector<int> tuningFromPreset (int index)
        {
            const auto& presets = score::tuningPresets();
            if (index < 0 || index >= static_cast<int> (presets.size()))
                return th::standardGuitar();
            auto t = presets[static_cast<size_t> (index)].strings;   // de la más aguda a la más grave
            std::reverse (t.begin(), t.end());
            return t;
        }

        inline void fillTuningBox (juce::ComboBox& box)
        {
            const auto& presets = score::tuningPresets();
            for (size_t i = 0; i < presets.size(); ++i)
                box.addItem (u (presets[i].name), static_cast<int> (i) + 1);
        }

        inline std::vector<int> voicingNotes (const th::GuitarVoicing& v, const std::vector<int>& tuning)
        {
            std::vector<int> notes;
            for (size_t s = 0; s < v.frets.size() && s < tuning.size(); ++s)
                if (v.frets[s] >= 0)
                    notes.push_back (tuning[s] + v.frets[s]);
            return notes;
        }

        inline void styleChip (juce::TextButton& b, juce::Colour accent)
        {
            b.setColour (juce::TextButton::buttonColourId, ui::Colours::panelRaised);
            b.setColour (juce::TextButton::textColourOffId, accent.brighter (0.3f));
            b.setWantsKeyboardFocus (false);
        }
    }

    using namespace compose_detail;

    /** Lleva a la progresión el acorde que se está viendo u oyendo, y dice que lo ha hecho. */
    class ComposeComponent::AddButton final : public juce::TextButton,
                                              private juce::Timer
    {
    public:
        AddButton (ComposeComponent& o, std::function<std::optional<th::Chord>()> which) : owner (o), chord (std::move (which))
        {
            setButtonText (u ("Añadir a la progresión"));
            setTooltip (u ("Pone este acorde al final de la pestaña Progresiones"));
            setWantsKeyboardFocus (false);
            onClick = [this]
            {
                const auto c = chord();
                if (! c)
                    return;
                const bool added = owner.addToProgression (*c);
                setButtonText (added ? u ("Añadido: ") + u (th::chordName (*c, owner.naming(), flatsFor (c->root))) : u ("Ya no caben más acordes"));
                startTimer (1600);
            };
        }

    private:
        void timerCallback() override
        {
            stopTimer();
            setButtonText (u ("Añadir a la progresión"));
        }

        ComposeComponent& owner;
        std::function<std::optional<th::Chord>()> chord;
    };

    // =====================================================================================
    // Progresiones
    // =====================================================================================
    class ComposeComponent::ProgressionPanel final : public juce::Component
    {
    public:
        explicit ProgressionPanel (ComposeComponent& o) : owner (o), cards (*this)
        {
            ui::styleCaption (keyCaption, u ("Tonalidad"));
            ui::styleCaption (styleCaption, u ("Estilo"));
            ui::styleCaption (lengthCaption, u ("Acordes"));
            ui::styleCaption (patternCaption, u ("Toque"));
            ui::styleCaption (tempoCaption, u ("Tempo"));
            for (auto* l : { &keyCaption, &styleCaption, &lengthCaption, &patternCaption, &tempoCaption })
                addAndMakeVisible (*l);

            modeBox.addItem (u ("Mayor"), 1);
            modeBox.addItem (u ("Menor"), 2);
            styleBox.addItem (u ("Nueva (reglas de armonía)"), 1);
            const auto& styles = th::progressionStyles();
            for (size_t i = 0; i < styles.size(); ++i)
                styleBox.addItem (u (styles[i].name), static_cast<int> (i) + 2);
            for (int n : { 4, 6, 8, 12, 16 })
                lengthBox.addItem (juce::String (n), n);
            patternBox.addItem (u ("Acordes enteros"), 1);
            patternBox.addItem (u ("Pulso (cada tiempo)"), 2);
            patternBox.addItem (u ("Arpegio"), 3);
            tempo.setRange (40.0, 220.0, 1.0);
            tempo.setTextValueSuffix (" BPM");
            tempo.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
            sevenths.setButtonText (u ("Con séptimas"));
            withBass.setButtonText (u ("Con bajo"));
            for (auto* c : std::initializer_list<juce::Component*> { &keyBox, &modeBox, &styleBox, &lengthBox, &patternBox, &tempo, &sevenths, &withBass })
            {
                c->setWantsKeyboardFocus (false);
                addAndMakeVisible (*c);
            }

            keyBox.onChange = [this] { keyChanged(); };
            modeBox.onChange = [this] { keyChanged(); };
            styleBox.onChange = [this] { edited = false; regenerate (false); };
            lengthBox.onChange = [this] { if (styleBox.getSelectedId() == 1) regenerate (false); };
            sevenths.onClick = [this] { edited = false; regenerate (false); };
            patternBox.onChange = [this] { restartIfPlaying(); save(); };
            withBass.onClick = [this] { restartIfPlaying(); save(); };
            tempo.onValueChange = [this] { save(); };        // lo que suena lo sigue: followTempo()

            struct Tool { juce::Button* b; const char* text; const char* tip; std::function<void()> action; };
            const std::vector<Tool> tools = {
                { &undoButton, "Deshacer", "Deshacer el último cambio de la progresión (Ctrl+Z)", [this] { undo(); } },
                { &redoButton, "Rehacer", "Rehacer lo deshecho (Ctrl+Y)", [this] { redo(); } },
                { &newButton, "Otra", "Otra progresión nueva con las mismas reglas (o el siguiente estilo)", [this] { another(); } },
                { &playButton, "Escuchar", "Escuchar la progresión en bucle (Espacio)", [this] { togglePlay(); } },
                { &studioButton, "Al estudio", "Pista MIDI nueva en el estudio con la progresión, en el compás del cursor y al tempo de la canción. Si no hay ninguna abierta, crea una", [this] { toStudio(); } },
                { &scoreButton, "A partitura", "Partitura con piano, bajo y el cifrado", [this] { toScore(); } },
                { &midiButton, "Exportar MIDI...", "Guardar la progresión como archivo .mid", [this] { exportMidi(); } },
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

            hint.setFont (ui::makeFont (12.5f));
            hint.setColour (juce::Label::textColourId, ui::Colours::textDim);
            hint.setText (u ("Clic en un acorde: suena · arrástralo para cambiarlo de sitio · los tres puntos o el botón derecho: cambiarlo, alargarlo o quitarlo · "
                             "verde = tónica (reposo), ámbar = subdominante (se aleja), rojo = dominante (pide volver)"),
                          juce::dontSendNotification);
            addAndMakeVisible (hint);
            viewport.setViewedComponent (&cards, false);
            viewport.setScrollBarsShown (true, false);
            addAndMakeVisible (viewport);

            ui::setHelp (styleBox, u ("Estilo\nProgresiones conocidas (pop, años 50, blues, jazz, cadencia andaluza...) o una nueva generada con reglas de armonía funcional: "
                                      "empieza en la tónica y acaba preparando la vuelta. «Otra» da una nueva."));
            ui::setHelp (cards, u ("Acordes\nCada tarjeta es un acorde con su grado (I, ii, V7...) y cómo se toca en la guitarra. Clic para oírlo (con la progresión sonando, "
                                   "salta a él); arrástralo para cambiarlo de sitio. Los tres puntos (o el botón derecho) lo cambian por otro de la tonalidad, lo alargan, lo duplican o lo quitan. "
                                   "Con el teclado: flechas para elegir, Mayús+flechas para moverlo, + y - para los compases, Supr para quitarlo."));
            load();
        }

        // --- Estado ---------------------------------------------------------------------------
        th::Key key() const { return { keyBox.getSelectedId() - 1, modeBox.getSelectedId() == 2 }; }

        void setKey (th::Key k)
        {
            keyBox.setSelectedId (k.tonic + 1, juce::dontSendNotification);
            modeBox.setSelectedId (k.minor ? 2 : 1, juce::dontSendNotification);
            if (styleBox.getSelectedId() > 1 && th::progressionStyles()[static_cast<size_t> (styleBox.getSelectedId() - 2)].minor != k.minor)
                styleBox.setSelectedId (1, juce::dontSendNotification);    // el estilo era del otro modo
            edited = false;
            regenerate (false);
        }

        void keyChanged()
        {
            const auto k = key();
            if (edited && k.minor == lastKey.minor)
            {
                // Progresión cambiada a mano: se transporta tal cual
                const int delta = k.tonic - lastKey.tonic;
                for (auto& c : progression)
                {
                    c.chord.root = th::wrap12 (c.chord.root + delta);
                    if (c.chord.bass >= 0)
                        c.chord.bass = th::wrap12 (c.chord.bass + delta);
                }
                lastKey = k;
                refreshRomans();
                changed();
                return;
            }
            if (styleBox.getSelectedId() > 1 && th::progressionStyles()[static_cast<size_t> (styleBox.getSelectedId() - 2)].minor != k.minor)
                styleBox.setSelectedId (1, juce::dontSendNotification);
            edited = false;
            regenerate (false);
        }

        void regenerate (bool newSeed)
        {
            if (newSeed)
                seed = std::random_device{}();
            const int style = styleBox.getSelectedId() - 2;
            if (style >= 0)
            {
                const bool minor = th::progressionStyles()[static_cast<size_t> (style)].minor;
                modeBox.setSelectedId (minor ? 2 : 1, juce::dontSendNotification);
                progression = th::progressionFromStyle (style, key().tonic, sevenths.getToggleState());
            }
            else
            {
                progression = th::generateProgression (key(), lengthBox.getSelectedId(), sevenths.getToggleState(), seed);
            }
            lastKey = key();
            lengthBox.setEnabled (style < 0);
            changed();
        }

        void another()
        {
            const int style = styleBox.getSelectedId() - 2;
            if (style >= 0)
            {
                // Siguiente estilo del mismo modo
                const auto& styles = th::progressionStyles();
                for (size_t step = 1; step <= styles.size(); ++step)
                {
                    const auto next = (static_cast<size_t> (style) + step) % styles.size();
                    if (styles[next].minor == styles[static_cast<size_t> (style)].minor)
                    {
                        styleBox.setSelectedId (static_cast<int> (next) + 2, juce::dontSendNotification);
                        break;
                    }
                }
                edited = false;
                regenerate (false);
                return;
            }
            edited = false;
            regenerate (true);
        }

        void refreshRomans()
        {
            for (auto& c : progression)
                c.roman = th::romanFor (c.chord, key(), &c.diatonic, &c.function);
        }

        /** Todo lo que se deshace: los acordes y los mandos que los hacen. El toque y el tempo, no. */
        struct State
        {
            std::vector<th::ProgressionChord> chords;
            int key = 1, mode = 1, style = 2, length = 4;
            bool sevenths = false, edited = false;
            std::uint32_t seed = 1;
        };

        State capture() const
        {
            return { progression, keyBox.getSelectedId(), modeBox.getSelectedId(), styleBox.getSelectedId(), lengthBox.getSelectedId(), sevenths.getToggleState(), edited, seed };
        }

        void restore (const State& s)
        {
            progression = s.chords;
            keyBox.setSelectedId (s.key, juce::dontSendNotification);
            modeBox.setSelectedId (s.mode, juce::dontSendNotification);
            styleBox.setSelectedId (s.style, juce::dontSendNotification);
            lengthBox.setSelectedId (s.length, juce::dontSendNotification);
            lengthBox.setEnabled (s.style == 1);
            sevenths.setToggleState (s.sevenths, juce::dontSendNotification);
            edited = s.edited;
            seed = s.seed;
            lastKey = key();
            refreshRomans();
            shown = s;
            refreshAfterChange();
        }

        void undo() { step (undoStack, redoStack); }
        void redo() { step (redoStack, undoStack); }

        void step (std::vector<State>& from, std::vector<State>& to)
        {
            if (from.empty())
                return;
            to.push_back (capture());
            const auto wanted = std::move (from.back());
            from.pop_back();
            restore (wanted);
        }

        /** Los acordes han cambiado: lo de antes se puede deshacer. */
        void changed()
        {
            if (! loading)
            {
                undoStack.push_back (std::move (shown));
                if (undoStack.size() > 100)
                    undoStack.erase (undoStack.begin());
                redoStack.clear();
            }
            shown = capture();
            refreshAfterChange();
        }

        void refreshAfterChange()
        {
            undoButton.setEnabled (! undoStack.empty());
            redoButton.setEnabled (! redoStack.empty());
            if (selected >= static_cast<int> (progression.size()))
                selected = -1;
            cards.update();
            resized();
            restartIfPlaying();
            save();
        }

        // --- Edición de un acorde ---------------------------------------------------------------
        void replaceChord (int i, th::Chord c)
        {
            if (! juce::isPositiveAndBelow (i, static_cast<int> (progression.size())))
                return;
            progression[static_cast<size_t> (i)].chord = c;
            edited = true;
            selected = i;
            refreshRomans();
            changed();
            hear (i);
        }
        void insertChord (int at, th::Chord c, int bars = 1)
        {
            if (progression.size() >= 64)
                return;
            th::ProgressionChord pc;
            pc.chord = c;
            pc.bars = juce::jlimit (1, 8, bars);
            at = juce::jlimit (0, static_cast<int> (progression.size()), at);
            progression.insert (progression.begin() + at, pc);
            edited = true;
            selected = at;
            refreshRomans();
            changed();
            hear (at);
            cards.reveal (at);
        }
        /** Lleva el acorde i al sitio 'to' (contando sin él). */
        void moveChord (int i, int to)
        {
            const int count = static_cast<int> (progression.size());
            if (! juce::isPositiveAndBelow (i, count) || ! juce::isPositiveAndBelow (to, count) || i == to)
                return;
            const auto moved = progression[static_cast<size_t> (i)];
            progression.erase (progression.begin() + i);
            progression.insert (progression.begin() + to, moved);
            edited = true;
            selected = to;
            changed();
            cards.reveal (to);
        }
        void removeChord (int i)
        {
            if (! juce::isPositiveAndBelow (i, static_cast<int> (progression.size())) || progression.size() <= 1)
                return;
            progression.erase (progression.begin() + i);
            edited = true;
            if (selected >= i)
                selected = std::min (std::max (0, selected - (selected > i ? 1 : 0)), static_cast<int> (progression.size()) - 1);
            changed();
        }
        /** Una orden de teclado de keys::areas(), «compose». */
        bool perform (std::string_view command)
        {
            const int count = static_cast<int> (progression.size());
            const bool any = juce::isPositiveAndBelow (selected, count);
            if (command == "undo") { undo(); return true; }
            if (command == "redo") { redo(); return true; }
            if (command == "previous" || command == "next")
            {
                const int step = command == "next" ? 1 : -1;
                select (any ? juce::jlimit (0, count - 1, selected + step) : step > 0 ? 0 : count - 1);
                hear (selected);
                return true;
            }
            if (! any)
                return false;
            if (command == "earlier")        moveChord (selected, selected - 1);
            else if (command == "later")     moveChord (selected, selected + 1);
            else if (command == "longer")    setBars (selected, progression[static_cast<size_t> (selected)].bars + 1);
            else if (command == "shorter")   setBars (selected, progression[static_cast<size_t> (selected)].bars - 1);
            else if (command == "duplicate") insertChord (selected + 1, progression[static_cast<size_t> (selected)].chord, progression[static_cast<size_t> (selected)].bars);
            else if (command == "delete")    removeChord (selected);
            else return false;
            return true;
        }

        void select (int i)
        {
            selected = i;
            cards.repaint();
            cards.reveal (i);
        }

        void setBars (int i, int bars)
        {
            if (! juce::isPositiveAndBelow (i, static_cast<int> (progression.size())) || juce::jlimit (1, 8, bars) == progression[static_cast<size_t> (i)].bars)
                return;
            progression[static_cast<size_t> (i)].bars = juce::jlimit (1, 8, bars);
            edited = true;
            selected = i;
            changed();
        }

        // --- Sonido y salidas -------------------------------------------------------------------
        th::Pattern pattern() const
        {
            return patternBox.getSelectedId() == 2 ? th::Pattern::pulse : patternBox.getSelectedId() == 3 ? th::Pattern::arpeggio : th::Pattern::block;
        }

        studio::MidiSequence sequence (double bpm) const
        {
            return th::progressionSequence (progression, bpm, 4, pattern(), withBass.getToggleState());
        }

        void playChord (int i)
        {
            if (! juce::isPositiveAndBelow (i, static_cast<int> (progression.size())))
                return;
            playingLoop = false;
            owner.player.playNotes (th::pianoVoicing (progression[static_cast<size_t> (i)].chord, 60, true), 1.6, 0.0, 88);
            updatePlayButton();
        }

        /** Para oír un cambio: si suena la progresión, ya se oye en ella. */
        void hear (int i)
        {
            if (! (playingLoop && owner.player.isPlaying()))
                playChord (i);
        }

        /** Clic en una tarjeta: suena o, con la progresión en marcha, salta a ese acorde. */
        void clicked (int i)
        {
            if (! (playingLoop && owner.player.isPlaying()))
            {
                playChord (i);
                return;
            }
            int bars = 0;
            for (int k = 0; k < i; ++k)
                bars += progression[static_cast<size_t> (k)].bars;
            playFrom (static_cast<double> (bars * 4));
        }

        /** En bucle, desde ese pulso. */
        void playFrom (double beat)
        {
            playingBpm = tempo.getValue();
            const auto seq = sequence (playingBpm);
            const double length = std::max (seq.length, seq.endOfNotes()), at = beat * 60.0 / playingBpm;
            owner.player.play (seq, true, 0, length > 0.0 ? std::fmod (at, length) : 0.0);
            playingLoop = true;
        }

        /** El tempo se mueve con la progresión sonando: sigue por donde iba. */
        void followTempo()
        {
            if (playingLoop && owner.player.isPlaying() && std::abs (playingBpm - tempo.getValue()) > 1.0e-6)
                restartIfPlaying();
        }

        void togglePlay()
        {
            if (playingLoop && owner.player.isPlaying())
            {
                owner.player.stop();
                playingLoop = false;
            }
            else
            {
                playFrom (0.0);
            }
            updatePlayButton();
        }

        void restartIfPlaying()
        {
            if (playingLoop && owner.player.isPlaying())
                playFrom (owner.player.getPosition() * playingBpm / 60.0);
        }

        void updatePlayButton()
        {
            const bool on = playingLoop && owner.player.isPlaying();
            playButton.setButtonText (on ? u ("Parar") : u ("Escuchar"));
            playButton.setToggleState (on, juce::dontSendNotification);
        }

        int playingIndex() const
        {
            if (! playingLoop || ! owner.player.isPlaying())
                return -1;
            const double bar = 60.0 / playingBpm * 4.0;
            double t = owner.player.getPosition();
            for (size_t i = 0; i < progression.size(); ++i)
            {
                t -= bar * progression[i].bars;
                if (t < 0.0)
                    return static_cast<int> (i);
            }
            return -1;
        }

        juce::String title() const
        {
            return u ("Progresión en ") + u (th::keyName (key(), owner.naming()));
        }

        juce::String toStudio()
        {
            auto& st = owner.engine.getStudio();
            if (! st.hasProject() && owner.onNewSong)
                owner.onNewSong (tempo.getValue());
            if (! st.hasProject())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Al estudio"),
                                                        u ("Primero crea o abre un proyecto en el Estudio."));
                return u ("sin proyecto");
            }
            // Al tempo y en el compás del proyecto, desde el compás donde está el cursor
            const double sr = st.getSampleRate() > 0.0 ? st.getSampleRate() : 48000.0;
            // Una canción en la que aún no hay nada: al tempo con el que se ha compuesto
            bool blank = st.getTempoMap().isConstant();
            for (int i = 0; blank && i < st.getNumTracks(); ++i)
                blank = st.getTrack (i).clips.empty();
            if (blank && std::abs (st.getTempo() - tempo.getValue()) > 1.0e-6)
                st.setTempo (tempo.getValue());
            const auto& map = st.getTempoMap();
            const double cursorBeat = map.beatAt (st.getPosition(), sr);
            double startBeat = map.floorBeat (cursorBeat, 0.0);
            if (cursorBeat - startBeat > 0.01)
                startBeat = map.beatOfBar (map.positionAtBeat (cursorBeat).bar + 1);
            const double start = map.secondsAtBeat (startBeat);
            const double bpm = map.bpmAtSeconds (start);
            const auto seq = studio::atSongTempo (th::progressionSequence (progression, bpm, map.beatsPerBarAtSeconds (start), pattern(), withBass.getToggleState()),
                                                  bpm, map, startBeat);
            const auto error = st.addMidiSequence (u ("Acordes ") + u (th::pitchName (key().tonic, owner.naming(), key().usesFlats())) + (key().minor ? "m" : ""),
                                                   seq, static_cast<std::int64_t> (std::llround (start * sr)));
            if (error.isNotEmpty())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Al estudio"), error);
                return error;
            }
            if (owner.onShowStudio)
                owner.onShowStudio();
            return {};
        }

        void toScore()
        {
            if (owner.onScore)
                owner.onScore (th::progressionScore (progression, tempo.getValue(), 4, key(), owner.naming(), title().toStdString()));
        }

        void exportMidi()
        {
            auto folder = amt::folders::root();
            folder.createDirectory();
            const auto suggested = folder.getChildFile (juce::File::createLegalFileName (title()) + ".mid");
            owner.chooser = std::make_unique<juce::FileChooser> (u ("Exportar la progresión a MIDI"), suggested, "*.mid");
            std::weak_ptr<bool> weak = owner.alive;
            owner.chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                            | juce::FileBrowserComponent::warnAboutOverwriting,
                [this, weak] (const juce::FileChooser& fc)
                {
                    if (weak.lock() == nullptr || fc.getResult() == juce::File())
                        return;
                    const auto file = fc.getResult().withFileExtension ("mid");
                    const auto bytes = studio::writeSequenceMidi (sequence (tempo.getValue()), tempo.getValue(), 4, 0);
                    if (! file.replaceWithData (bytes.data(), bytes.size()))
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Exportar MIDI"),
                                                                u ("No se puede escribir ") + file.getFullPathName());
                });
        }

        // --- Guardar el estado ----------------------------------------------------------------
        void save()
        {
            if (loading)
                return;
            auto* obj = new juce::DynamicObject();
            obj->setProperty ("tonic", key().tonic);
            obj->setProperty ("minor", key().minor);
            obj->setProperty ("style", styleBox.getSelectedId());
            obj->setProperty ("length", lengthBox.getSelectedId());
            obj->setProperty ("sevenths", sevenths.getToggleState());
            obj->setProperty ("bass", withBass.getToggleState());
            obj->setProperty ("pattern", patternBox.getSelectedId());
            obj->setProperty ("tempo", tempo.getValue());
            obj->setProperty ("seed", static_cast<juce::int64> (seed));
            obj->setProperty ("edited", edited);
            juce::Array<juce::var> list;
            for (const auto& c : progression)
            {
                juce::Array<juce::var> one { c.chord.root, juce::String (th::chordTypes()[static_cast<size_t> (c.chord.type)].id), c.chord.bass, c.bars };
                list.add (one);
            }
            obj->setProperty ("chords", list);
            owner.settings.setValue (Keys::progression, juce::JSON::toString (juce::var (obj), true));
        }

        void load()
        {
            loading = true;
            const auto v = juce::JSON::parse (owner.settings.getValue (Keys::progression));
            fillRootBox (keyBox, owner.naming());
            keyBox.setSelectedId (juce::jlimit (0, 11, static_cast<int> (v.getProperty ("tonic", 0))) + 1, juce::dontSendNotification);
            modeBox.setSelectedId (static_cast<bool> (v.getProperty ("minor", false)) ? 2 : 1, juce::dontSendNotification);
            const int style = static_cast<int> (v.getProperty ("style", 2));
            styleBox.setSelectedId (styleBox.indexOfItemId (style) >= 0 ? style : 2, juce::dontSendNotification);
            const int length = static_cast<int> (v.getProperty ("length", 4));
            lengthBox.setSelectedId (lengthBox.indexOfItemId (length) >= 0 ? length : 4, juce::dontSendNotification);
            sevenths.setToggleState (static_cast<bool> (v.getProperty ("sevenths", false)), juce::dontSendNotification);
            withBass.setToggleState (static_cast<bool> (v.getProperty ("bass", true)), juce::dontSendNotification);
            const int pat = static_cast<int> (v.getProperty ("pattern", 2));
            patternBox.setSelectedId (pat >= 1 && pat <= 3 ? pat : 2, juce::dontSendNotification);
            tempo.setValue (juce::jlimit (40.0, 220.0, static_cast<double> (v.getProperty ("tempo", 96.0))), juce::dontSendNotification);
            seed = static_cast<std::uint32_t> (static_cast<juce::int64> (v.getProperty ("seed", 1)));
            edited = static_cast<bool> (v.getProperty ("edited", false));
            lastKey = key();
            progression.clear();
            if (edited)
                if (auto* list = v.getProperty ("chords", {}).getArray())
                    for (const auto& item : *list)
                        if (auto* a = item.getArray(); a != nullptr && a->size() == 4)
                        {
                            const int type = th::chordTypeIndex ((*a)[1].toString().toStdString());
                            if (type < 0 || progression.size() >= 64)
                                continue;
                            th::ProgressionChord pc;
                            pc.chord = { th::wrap12 (static_cast<int> ((*a)[0])), type, static_cast<int> ((*a)[2]) < 0 ? -1 : th::wrap12 (static_cast<int> ((*a)[2])) };
                            pc.bars = juce::jlimit (1, 8, static_cast<int> ((*a)[3]));
                            progression.push_back (pc);
                        }
            if (progression.empty())
            {
                edited = false;
                regenerate (false);
            }
            else
            {
                refreshRomans();
                cards.update();
            }
            lengthBox.setEnabled (styleBox.getSelectedId() == 1);
            loading = false;
            shown = capture();
            undoButton.setEnabled (false);
            redoButton.setEnabled (false);
        }

        void namingChanged()
        {
            fillRootBox (keyBox, owner.naming());
            cards.update();
            repaint();
        }

        // --- Tarjetas de acordes ------------------------------------------------------------------
        class Cards final : public juce::Component
        {
        public:
            explicit Cards (ProgressionPanel& p) : panel (p) {}
            static constexpr int cardW = 150, cardH = 196, gap = 10;

            void update()
            {
                voicings.clear();
                for (const auto& c : panel.progression)
                {
                    auto v = th::guitarVoicings (c.chord, th::standardGuitar(), 12, 1);
                    voicings.push_back (v.empty() ? th::GuitarVoicing {} : v.front());
                }
                layout();
                repaint();
            }

            void layout()
            {
                const int columns = std::max (1, (getParentWidth() + gap) / (cardW + gap));
                const int count = static_cast<int> (panel.progression.size()) + 1;      // + la de añadir
                const int rows = (count + columns - 1) / columns;
                setSize (std::max (1, getParentWidth()), rows * (cardH + gap));
            }

            juce::Rectangle<int> cardRect (int i) const
            {
                const int columns = std::max (1, (getWidth() + gap) / (cardW + gap));
                return { (i % columns) * (cardW + gap), (i / columns) * (cardH + gap), cardW, cardH };
            }

            int cardAt (juce::Point<int> p) const
            {
                for (int i = 0; i <= static_cast<int> (panel.progression.size()); ++i)
                    if (cardRect (i).contains (p))
                        return i;
                return -1;
            }

            /** Los tres puntos de una tarjeta: su menú. */
            juce::Rectangle<int> menuRect (int i) const { return cardRect (i).removeFromTop (34).removeFromRight (30); }

            void reveal (int i)
            {
                if (auto* v = findParentComponentOfClass<juce::Viewport>(); v != nullptr && i >= 0)
                {
                    const auto r = cardRect (i);
                    if (r.getY() < v->getViewPositionY())
                        v->setViewPosition (0, r.getY());
                    else if (r.getBottom() > v->getViewPositionY() + v->getMaximumVisibleHeight())
                        v->setViewPosition (0, r.getBottom() - v->getMaximumVisibleHeight());
                }
            }

            void paint (juce::Graphics& g) override
            {
                const auto naming = panel.owner.naming();
                const bool flats = panel.key().usesFlats();
                const int playing = panel.playingIndex();
                for (int i = 0; i < static_cast<int> (panel.progression.size()); ++i)
                {
                    const auto& c = panel.progression[static_cast<size_t> (i)];
                    auto r = cardRect (i).toFloat();
                    g.setColour (i == playing ? ui::Colours::panelRaised.brighter (0.25f) : ui::Colours::panelRaised);
                    g.fillRoundedRectangle (r, 8.0f);
                    const auto accent = functionColour (c.function);
                    const bool chosen = i == panel.selected;
                    if (i == dragging)
                        g.setOpacity (0.5f);
                    g.setColour (i == playing ? ui::Colours::amber : chosen ? ui::Colours::brassLight : accent.withAlpha (0.8f));
                    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, i == playing || chosen ? 2.5f : 1.2f);
                    g.fillRoundedRectangle (r.removeFromTop (5.0f).reduced (8.0f, 0.0f), 2.0f);
                    auto inner = r.reduced (8.0f, 4.0f);
                    g.setColour (ui::Colours::text);
                    g.setFont (ui::displayFont (24.0f));
                    g.drawFittedText (u (th::chordName (c.chord, naming, flats)), inner.removeFromTop (30.0f).reduced (20.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
                    const auto dots = menuRect (i).toFloat();
                    g.setColour (i == overMenu ? ui::Colours::text : ui::Colours::textDim);
                    for (int d = -1; d <= 1; ++d)
                        g.fillEllipse (juce::Rectangle<float> (3.6f, 3.6f).withCentre ({ dots.getCentreX(), dots.getCentreY() + 2.0f + 6.0f * static_cast<float> (d) }));
                    g.setColour (c.diatonic ? accent.brighter (0.3f) : ui::Colours::textDim);
                    g.setFont (ui::makeFont (14.0f, true));
                    auto info = inner.removeFromTop (20.0f);
                    g.drawText (u (c.roman), info.toNearestInt(), juce::Justification::centredLeft);
                    g.setFont (ui::makeFont (11.5f));
                    g.setColour (ui::Colours::textDim);
                    g.drawText (c.bars > 1 ? juce::String (c.bars) + u (" compases") : u ("1 compás"), info.toNearestInt(), juce::Justification::centredRight);
                    g.drawText (c.diatonic ? u (th::functionName (c.function)) : u ("Prestado"), inner.removeFromTop (16.0f).toNearestInt(),
                                juce::Justification::centredLeft);
                    if (static_cast<size_t> (i) < voicings.size() && ! voicings[static_cast<size_t> (i)].frets.empty())
                        paintChordDiagram (g, inner.reduced (2.0f, 4.0f), voicings[static_cast<size_t> (i)], {}, true);
                }
                // Añadir
                auto add = cardRect (static_cast<int> (panel.progression.size())).toFloat();
                g.setColour (ui::Colours::outline);
                g.drawRoundedRectangle (add.reduced (0.5f), 8.0f, 1.2f);
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (34.0f));
                g.drawText ("+", add.toNearestInt(), juce::Justification::centred);
                if (dragging >= 0 && dropAt >= 0)
                {
                    // Dónde caerá: una raya entre dos tarjetas
                    const auto before = cardRect (dropAt);
                    g.setColour (ui::Colours::verdigris);
                    g.fillRoundedRectangle (juce::Rectangle<int> (std::max (0, before.getX() - gap / 2 - 2), before.getY(), 4, cardH).toFloat(), 2.0f);
                }
            }

            void mouseMove (const juce::MouseEvent& e) override
            {
                const int i = cardAt (e.getPosition());
                const int over = i >= 0 && i < static_cast<int> (panel.progression.size()) && menuRect (i).contains (e.getPosition()) ? i : -1;
                if (std::exchange (overMenu, over) != over)
                    repaint();
            }
            void mouseExit (const juce::MouseEvent&) override
            {
                if (std::exchange (overMenu, -1) >= 0)
                    repaint();
            }

            void mouseDrag (const juce::MouseEvent& e) override
            {
                if (pressed < 0 || e.getDistanceFromDragStart() < 6)
                    return;
                dragging = pressed;
                const int count = static_cast<int> (panel.progression.size());
                const int over = cardAt (e.getPosition());
                if (over >= 0)
                    dropAt = over >= count ? count : over + (e.x > cardRect (over).getCentreX() ? 1 : 0);
                setMouseCursor (juce::MouseCursor::DraggingHandCursor);
                if (auto* v = findParentComponentOfClass<juce::Viewport>())
                {
                    const auto p = e.getEventRelativeTo (v).getPosition();
                    v->autoScroll (p.x, p.y, 24, 10);
                }
                repaint();
            }

            void mouseUp (const juce::MouseEvent&) override
            {
                const int from = std::exchange (dragging, -1), to = std::exchange (dropAt, -1);
                pressed = -1;
                setMouseCursor (juce::MouseCursor::NormalCursor);
                if (from >= 0 && to >= 0)
                    panel.moveChord (from, to > from ? to - 1 : to);
                repaint();
            }

            void mouseDown (const juce::MouseEvent& e) override
            {
                const int i = cardAt (e.getPosition());
                pressed = -1;
                if (i < 0)
                    return;
                const int count = static_cast<int> (panel.progression.size());
                if (i == count)
                {
                    showChordMenu (-1, true);
                    return;
                }
                panel.select (i);
                if (e.mods.isPopupMenu() || menuRect (i).contains (e.getPosition()))
                    showChordMenu (i, false);
                else
                {
                    pressed = i;
                    panel.clicked (i);
                }
            }

            /** Acordes de la tonalidad para elegir (tríadas, séptimas y algunos prestados). */
            void showChordMenu (int index, bool append)
            {
                const auto key = panel.key();
                const auto naming = panel.owner.naming();
                const bool flats = key.usesFlats();
                std::vector<th::Chord> options;
                juce::PopupMenu triads, seventhMenu, borrowed, suspended;
                for (const auto& d : th::diatonicChords (key, key.minor))
                {
                    options.push_back (d.triad);
                    triads.addItem (static_cast<int> (options.size()), u (d.roman) + "   " + u (th::chordName (d.triad, naming, flats)));
                    options.push_back (d.seventh);
                    seventhMenu.addItem (static_cast<int> (options.size()), u (d.romanSeventh) + "   " + u (th::chordName (d.seventh, naming, flats)));
                    const bool plain = d.triad.type == th::chordTypeIndex ("maj") || d.triad.type == th::chordTypeIndex ("m");
                    for (const char* t : { "sus2", "sus4", "add9" })
                        if (plain)
                        {
                            const th::Chord sc { d.triad.root, th::chordTypeIndex (t), -1 };
                            options.push_back (sc);
                            suspended.addItem (static_cast<int> (options.size()), u (th::romanFor (sc, key)) + "   " + u (th::chordName (sc, naming, flats)));
                        }
                }
                // Prestados habituales del modo paralelo
                const std::vector<std::pair<int, const char*>> borrow = key.minor
                    ? std::vector<std::pair<int, const char*>> { { 5, "maj" }, { 2, "m" }, { 0, "maj" }, { 7, "7" } }
                    : std::vector<std::pair<int, const char*>> { { 10, "maj" }, { 8, "maj" }, { 5, "m" }, { 3, "maj" }, { 2, "7" }, { 9, "7" }, { 4, "7" } };
                for (const auto& [offset, type] : borrow)
                {
                    const th::Chord bc { th::wrap12 (key.tonic + offset), th::chordTypeIndex (type), -1 };
                    options.push_back (bc);
                    borrowed.addItem (static_cast<int> (options.size()), u (th::romanFor (bc, key)) + "   " + u (th::chordName (bc, naming, flats)));
                }

                juce::PopupMenu m;
                m.addSectionHeader (append ? u ("Añadir al final") : (index >= 0 ? u ("Cambiar por") : juce::String()));
                m.addSubMenu (u ("Acordes de la tonalidad"), triads);
                m.addSubMenu (u ("Con séptima"), seventhMenu);
                m.addSubMenu (u ("Suspendidos y novena añadida"), suspended);
                m.addSubMenu (u ("Prestados y dominantes secundarias"), borrowed);
                if (! append && index >= 0)
                {
                    const int bars = panel.progression[static_cast<size_t> (index)].bars;
                    m.addSeparator();
                    m.addItem (900, u ("Un compás más"), bars < 8);
                    m.addItem (901, u ("Un compás menos"), bars > 1);
                    m.addItem (902, u ("Duplicar"));
                    m.addItem (903, u ("Quitar"), panel.progression.size() > 1);
                }
                juce::Component::SafePointer<Cards> safe (this);
                m.showMenuAsync (juce::PopupMenu::Options(), [safe, options, index, append] (int r)
                {
                    if (safe == nullptr || r <= 0)
                        return;
                    auto& p = safe->panel;
                    if (! append && ! juce::isPositiveAndBelow (index, static_cast<int> (p.progression.size())))
                        return;             // ha cambiado mientras el menú estaba abierto
                    if (r == 900 || r == 901)
                        p.setBars (index, p.progression[static_cast<size_t> (index)].bars + (r == 900 ? 1 : -1));
                    else if (r == 902)
                        p.insertChord (index + 1, p.progression[static_cast<size_t> (index)].chord, p.progression[static_cast<size_t> (index)].bars);
                    else if (r == 903)
                        p.removeChord (index);
                    else if (r >= 1 && r <= static_cast<int> (options.size()))
                    {
                        if (append)
                            p.insertChord (static_cast<int> (p.progression.size()), options[static_cast<size_t> (r - 1)]);
                        else
                            p.replaceChord (index, options[static_cast<size_t> (r - 1)]);
                    }
                });
            }

        private:
            ProgressionPanel& panel;
            std::vector<th::GuitarVoicing> voicings;
            int pressed = -1, dragging = -1, dropAt = -1, overMenu = -1;
        };

        void resized() override
        {
            auto r = getLocalBounds();
            const int width = r.getWidth();
            // Controles con su título, en filas que se parten si no caben
            struct Item { juce::Label* caption; std::vector<std::pair<juce::Component*, int>> parts; };
            const int styleWidth = juce::jlimit (200, 290, width / 3);
            const std::vector<Item> items = {
                { &keyCaption, { { &keyBox, 110 }, { &modeBox, 76 } } },
                { &styleCaption, { { &styleBox, styleWidth } } },
                { &lengthCaption, { { &lengthBox, 64 } } },
                { &patternCaption, { { &patternBox, 170 } } },
                { &tempoCaption, { { &tempo, 210 } } },
            };
            int x = 0, y = 0;
            for (const auto& item : items)
            {
                int w = 0;
                for (const auto& part : item.parts)
                    w += part.second + 4;
                w -= 4;
                if (x > 0 && x + w > width)
                {
                    x = 0;
                    y += 56;
                }
                item.caption->setBounds (r.getX() + x, r.getY() + y, w, 20);
                int px = x;
                for (const auto& [c, cw] : item.parts)
                {
                    c->setBounds (r.getX() + px, r.getY() + y + 20, cw, 30);
                    px += cw + 4;
                }
                x += w + 10;
            }
            y += 58;
            // Opciones y botones, también en filas
            const std::vector<std::pair<juce::Component*, int>> buttons = {
                { &sevenths, 130 }, { &withBass, 110 }, { &newButton, 80 }, { &undoButton, 90 }, { &redoButton, 84 }, { &playButton, 100 },
                { &studioButton, 100 }, { &scoreButton, 110 }, { &midiButton, 130 },
            };
            x = 0;
            for (const auto& [c, w] : buttons)
            {
                if (x > 0 && x + w > width)
                {
                    x = 0;
                    y += 36;
                }
                c->setBounds (r.getX() + x, r.getY() + y, w, 30);
                x += w + (c == &playButton ? 24 : 6);
            }
            r.removeFromTop (y + 38);
            hint.setBounds (r.removeFromBottom (20));
            r.removeFromBottom (4);
            viewport.setBounds (r);
            cards.setSize (std::max (1, r.getWidth() - viewport.getScrollBarThickness()), cards.getHeight());
            cards.layout();
        }

        ComposeComponent& owner;
        std::vector<th::ProgressionChord> progression;
        th::Key lastKey;
        std::uint32_t seed = 1;
        bool edited = false, loading = false, playingLoop = false;
        double playingBpm = 96.0;            // al que se calculó lo que suena
        int selected = -1;                   // tarjeta elegida
        State shown;
        std::vector<State> undoStack, redoStack;

        juce::Label keyCaption, styleCaption, lengthCaption, patternCaption, tempoCaption, hint;
        juce::ComboBox keyBox, modeBox, styleBox, lengthBox, patternBox;
        juce::Slider tempo { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::ToggleButton sevenths, withBass;
        juce::TextButton newButton, undoButton, redoButton, playButton, studioButton, scoreButton, midiButton;
        Cards cards;
        juce::Viewport viewport;
    };

    // =====================================================================================
    // Círculo de quintas
    // =====================================================================================
    class ComposeComponent::CirclePanel final : public juce::Component
    {
    public:
        explicit CirclePanel (ComposeComponent& o) : owner (o), wheel (*this)
        {
            addAndMakeVisible (wheel);
            title.setFont (ui::makeFont (22.0f, true));
            title.setColour (juce::Label::textColourId, ui::Colours::brassLight);
            for (auto* l : { &signature, &scaleNotes, &relative })
            {
                l->setFont (ui::makeFont (14.0f));
                l->setColour (juce::Label::textColourId, ui::Colours::text);
            }
            ui::styleSectionHeader (triadsHeader, u ("ACORDES DE LA TONALIDAD"));
            ui::styleSectionHeader (seventhsHeader, u ("CON SÉPTIMA"));
            hint.setFont (ui::makeFont (12.5f));
            hint.setColour (juce::Label::textColourId, ui::Colours::textDim);
            hint.setText (u ("Fuera, las tonalidades mayores; dentro, sus relativas menores. Las vecinas (a cada lado) comparten casi todas las notas: "
                             "por eso suenan bien juntas y sirven para modular."),
                          juce::dontSendNotification);
            hint.setJustificationType (juce::Justification::topLeft);
            for (auto* l : { &title, &signature, &scaleNotes, &relative, &triadsHeader, &seventhsHeader, &hint })
                addAndMakeVisible (*l);
            for (int i = 0; i < 7; ++i)
            {
                for (auto* b : { &triadButtons[i], &seventhButtons[i] })
                {
                    b->setWantsKeyboardFocus (false);
                    addAndMakeVisible (*b);
                }
                triadButtons[i].onClick = [this, i] { play (i, false); };
                seventhButtons[i].onClick = [this, i] { play (i, true); };
            }
            addAndMakeVisible (addButton);
            useButton.setButtonText (u ("Usar en progresiones"));
            useButton.setTooltip (u ("Llevar esta tonalidad a la pestaña de progresiones"));
            scaleButton.setButtonText (u ("Ver su escala"));
            useButton.onClick = [this] { owner.progressions->setKey (key); owner.showTab (progressionsTab); };
            scaleButton.onClick = [this] { owner.showScale (key.tonic, key.minor ? "minor" : "major"); };
            for (auto* b : { &useButton, &scaleButton })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }
            ui::setPrimary (useButton);
            ui::setHelp (wheel, u ("Círculo de quintas\nCada paso en el sentido del reloj sube una quinta y añade un sostenido (o quita un bemol). "
                                   "Clic en una tonalidad para ver sus notas y sus acordes; los de alrededor (IV y V) son los que más se usan con ella."));
            select ({ 0, false });
        }

        void select (th::Key k)
        {
            key = k;
            refresh();
        }

        void refresh()
        {
            const auto naming = owner.naming();
            title.setText (u (th::keyName (key, naming)), juce::dontSendNotification);
            signature.setText (u ("Armadura: ") + u (th::keySignatureText (key, naming)), juce::dontSendNotification);
            const auto notes = th::scaleNoteNames (key.tonic, th::scaleTypeIndex (key.minor ? "minor" : "major"), naming, key.usesFlats());
            juce::String list;
            for (const auto& n : notes)
                list << (list.isEmpty() ? "" : "  ") << u (n);
            scaleNotes.setText (u ("Escala: ") + list, juce::dontSendNotification);
            relative.setText (u ("Relativa: ") + u (th::keyName (key.relative(), naming)) + u (" (mismas notas)"), juce::dontSendNotification);
            diatonic = th::diatonicChords (key, key.minor);
            heard = diatonic.front().triad;
            const bool flats = key.usesFlats();
            for (size_t i = 0; i < 7; ++i)
            {
                const auto& d = diatonic[i];
                triadButtons[i].setButtonText (u (d.roman) + "\n" + u (th::chordName (d.triad, naming, flats)));
                seventhButtons[i].setButtonText (u (d.romanSeventh) + "\n" + u (th::chordName (d.seventh, naming, flats)));
                styleChip (triadButtons[i], functionColour (d.function));
                styleChip (seventhButtons[i], functionColour (d.function));
                triadButtons[i].setTooltip (u (th::functionName (d.function)));
            }
            wheel.repaint();
        }

        void play (int degree, bool seventh)
        {
            if (! juce::isPositiveAndBelow (degree, static_cast<int> (diatonic.size())))
                return;
            const auto& d = diatonic[static_cast<size_t> (degree)];
            heard = seventh ? d.seventh : d.triad;
            addButton.setEnabled (true);
            owner.player.playNotes (th::pianoVoicing (seventh ? d.seventh : d.triad, 60, true), 1.4, 0.0, 88);
        }

        class Wheel final : public juce::Component
        {
        public:
            explicit Wheel (CirclePanel& p) : panel (p) {}

            juce::Point<float> centre() const { return getLocalBounds().toFloat().getCentre(); }
            float radius() const { return std::min (getWidth(), getHeight()) * 0.5f - 6.0f; }

            void paint (juce::Graphics& g) override
            {
                const auto c = centre();
                const float r = radius();
                const auto naming = panel.owner.naming();
                const auto keys = th::circleOfFifths();
                int selected = -1;
                for (int i = 0; i < 12; ++i)
                    if (keys[static_cast<size_t> (i)].tonic == (panel.key.minor ? panel.key.relative().tonic : panel.key.tonic))
                        selected = i;
                for (int ring = 0; ring < 2; ++ring)
                {
                    const float outer = ring == 0 ? r : r * 0.64f;
                    const float inner = ring == 0 ? r * 0.64f : r * 0.36f;
                    for (int i = 0; i < 12; ++i)
                    {
                        const float a0 = juce::MathConstants<float>::twoPi * (static_cast<float> (i) - 0.5f) / 12.0f;
                        const float a1 = a0 + juce::MathConstants<float>::twoPi / 12.0f;
                        juce::Path seg;
                        seg.addPieSegment (c.x - outer, c.y - outer, outer * 2.0f, outer * 2.0f, a0, a1, inner / outer);
                        const int distance = selected < 0 ? 99 : std::min ((i - selected + 12) % 12, (selected - i + 12) % 12);
                        const bool isSel = distance == 0 && (ring == 1) == panel.key.minor;
                        juce::Colour fill = ring == 0 ? ui::Colours::panelRaised : ui::Colours::panel;
                        if (distance == 1)
                            fill = fill.interpolatedWith (ui::Colours::verdigris, 0.25f);
                        if (distance == 0)
                            fill = fill.interpolatedWith (ui::Colours::amber, isSel ? 0.75f : 0.3f);
                        g.setColour (fill);
                        g.fillPath (seg);
                        g.setColour (ui::Colours::outline);
                        g.strokePath (seg, juce::PathStrokeType (1.2f));
                        const auto ringKey = ring == 0 ? keys[static_cast<size_t> (i)] : keys[static_cast<size_t> (i)].relative();
                        const float mid = (a0 + a1) * 0.5f;
                        const float textR = (outer + inner) * 0.5f;
                        const juce::Point<float> at (c.x + std::sin (mid) * textR, c.y - std::cos (mid) * textR);
                        auto name = u (th::pitchName (ringKey.tonic, naming, ringKey.usesFlats())) + (ringKey.minor ? "m" : "");
                        if (ring == 0 && i == 6)
                            name = u (th::pitchName (6, naming, false)) + "/" + u (th::pitchName (6, naming, true));
                        g.setColour (isSel ? juce::Colour (0xff1b140c) : ui::Colours::text);
                        g.setFont (ui::makeFont (ring == 0 ? std::max (12.0f, r * 0.085f) : std::max (10.0f, r * 0.065f), ring == 0));
                        g.drawFittedText (name, juce::Rectangle<float> (r * 0.36f, r * 0.14f).withCentre (at).toNearestInt(), juce::Justification::centred, 1, 0.5f);
                        if (ring == 0)
                        {
                            const int f = ringKey.fifths();
                            g.setFont (ui::makeFont (std::max (9.0f, r * 0.05f)));
                            g.setColour (ui::Colours::textDim);
                            const juce::Point<float> sigAt (c.x + std::sin (mid) * (outer - r * 0.07f), c.y - std::cos (mid) * (outer - r * 0.07f));
                            g.drawText (f == 0 ? juce::String ("0") : juce::String (std::abs (f)) + (f > 0 ? "#" : "b"),
                                        juce::Rectangle<float> (r * 0.2f, r * 0.08f).withCentre (sigAt).toNearestInt(), juce::Justification::centred);
                        }
                    }
                }
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (std::max (10.0f, r * 0.055f)));
                g.drawFittedText (u ("Quintas"), juce::Rectangle<float> (r * 0.6f, r * 0.3f).withCentre (c).toNearestInt(), juce::Justification::centred, 2);
            }

            void mouseDown (const juce::MouseEvent& e) override
            {
                const auto c = centre();
                const float r = radius();
                const float d = e.position.getDistanceFrom (c);
                if (d > r || d < r * 0.36f)
                    return;
                float angle = std::atan2 (e.position.x - c.x, -(e.position.y - c.y));
                if (angle < 0.0f)
                    angle += juce::MathConstants<float>::twoPi;
                const int i = static_cast<int> (std::floor (angle / juce::MathConstants<float>::twoPi * 12.0f + 0.5f)) % 12;
                const auto fifthKey = th::circleOfFifths()[static_cast<size_t> (i)];
                panel.select (d >= r * 0.64f ? fifthKey : fifthKey.relative());
                panel.play (0, false);
            }

        private:
            CirclePanel& panel;
        };

        void resized() override
        {
            auto r = getLocalBounds();
            const int side = std::min (r.getHeight(), r.getWidth() / 2);
            wheel.setBounds (r.removeFromLeft (side).withSizeKeepingCentre (side, side));
            r.removeFromLeft (20);
            title.setBounds (r.removeFromTop (32));
            signature.setBounds (r.removeFromTop (22));
            scaleNotes.setBounds (r.removeFromTop (22));
            relative.setBounds (r.removeFromTop (22));
            r.removeFromTop (8);
            triadsHeader.setBounds (r.removeFromTop (20));
            auto row = r.removeFromTop (48);
            const int w = std::max (40, (row.getWidth() - 6 * 6) / 7);
            for (int i = 0; i < 7; ++i)
            {
                triadButtons[i].setBounds (row.removeFromLeft (w));
                row.removeFromLeft (6);
            }
            r.removeFromTop (6);
            seventhsHeader.setBounds (r.removeFromTop (20));
            row = r.removeFromTop (48);
            for (int i = 0; i < 7; ++i)
            {
                seventhButtons[i].setBounds (row.removeFromLeft (w));
                row.removeFromLeft (6);
            }
            r.removeFromTop (12);
            auto buttons = r.removeFromTop (32);
            useButton.setBounds (buttons.removeFromLeft (190));
            buttons.removeFromLeft (8);
            scaleButton.setBounds (buttons.removeFromLeft (130));
            buttons.removeFromLeft (8);
            addButton.setBounds (buttons.removeFromLeft (210));
            r.removeFromTop (10);
            hint.setBounds (r.removeFromTop (60));
        }

        ComposeComponent& owner;
        th::Key key;
        std::vector<th::DiatonicChord> diatonic;
        Wheel wheel;
        juce::Label title, signature, scaleNotes, relative, triadsHeader, seventhsHeader, hint;
        juce::TextButton triadButtons[7], seventhButtons[7], useButton, scaleButton;
        th::Chord heard;                     // el último que se ha oído (o la tónica)
        AddButton addButton { owner, [this] { return std::optional (heard); } };
    };

    // =====================================================================================
    // Diccionario de acordes
    // =====================================================================================
    class ComposeComponent::ChordPanel final : public juce::Component
    {
    public:
        explicit ChordPanel (ComposeComponent& o) : owner (o), diagrams (*this)
        {
            ui::styleCaption (rootCaption, u ("Nota"));
            ui::styleCaption (typeCaption, u ("Tipo"));
            ui::styleCaption (bassCaption, u ("Bajo"));
            ui::styleCaption (tuningCaption, u ("Afinación"));
            for (auto* l : { &rootCaption, &typeCaption, &bassCaption, &tuningCaption })
                addAndMakeVisible (*l);
            const auto& types = th::chordTypes();
            for (size_t i = 0; i < types.size(); ++i)
                typeBox.addItem (u (types[i].name) + "  (" + (std::string (types[i].symbol).empty() ? juce::String ("C") : "C" + u (types[i].symbol)) + ")",
                                 static_cast<int> (i) + 1);
            typeBox.setSelectedId (1, juce::dontSendNotification);
            fillTuningBox (tuningBox);
            tuningBox.setSelectedId (juce::jlimit (1, tuningBox.getNumItems(), owner.settings.getIntValue (Keys::tuning, 1)), juce::dontSendNotification);
            identify.setButtonText (u ("¿Qué acorde es? (toca las notas en el piano)"));
            identify.setTooltip (u ("Pulsa teclas del piano para marcar notas y te dice qué acorde forman (la más grave es el bajo)"));
            playButton.setButtonText (u ("Escuchar"));
            ui::setPrimary (playButton);
            for (auto* c : std::initializer_list<juce::Component*> { &rootBox, &typeBox, &bassBox, &tuningBox, &identify, &playButton })
            {
                c->setWantsKeyboardFocus (false);
                addAndMakeVisible (*c);
            }
            rootBox.onChange = [this] { refresh(); play(); };
            typeBox.onChange = [this] { refresh(); play(); };
            bassBox.onChange = [this] { refresh(); play(); };
            tuningBox.onChange = [this] { owner.settings.setValue (Keys::tuning, tuningBox.getSelectedId()); refresh(); };
            identify.onClick = [this]
            {
                picked.clear();
                keyboard.setGlide (! identify.getToggleState());     // marcando, cada clic es una nota
                refresh();
            };
            addAndMakeVisible (addButton);
            playButton.onClick = [this] { play(); };

            name.setFont (ui::displayFont (40.0f));
            name.setColour (juce::Label::textColourId, ui::Colours::amber);
            info.setFont (ui::makeFont (15.0f));
            info.setColour (juce::Label::textColourId, ui::Colours::text);
            info.setJustificationType (juce::Justification::topLeft);
            hint.setFont (ui::makeFont (12.5f));
            hint.setColour (juce::Label::textColourId, ui::Colours::textDim);
            for (auto* l : { &name, &info, &hint })
                addAndMakeVisible (*l);
            keyboard.setRange (48, 83);
            keyboard.onNoteDown = [this] (int note) { noteClicked (note); };
            addAndMakeVisible (keyboard);
            addAndMakeVisible (diagrams);
            ui::setHelp (diagrams, u ("Cómo se toca en la guitarra\nCalculado para la afinación elegida: como mucho 4 dedos (la cejilla cuenta como uno), 4 trastes de abertura "
                                      "y todas las notas del acorde. El número es el dedo (1 índice ... 4 meñique); X = esa cuerda no suena, O = al aire. Clic para oírlo."));
            fillBoxes();
            refresh();
        }

        void fillBoxes()
        {
            fillRootBox (rootBox, owner.naming());
            const int bass = bassBox.getSelectedId();
            bassBox.clear (juce::dontSendNotification);
            bassBox.addItem (u ("La fundamental"), 100);
            for (int pc = 0; pc < 12; ++pc)
                bassBox.addItem (u (th::pitchName (pc, owner.naming(), flatsFor (pc))), pc + 1);
            bassBox.setSelectedId (bass > 0 ? bass : 100, juce::dontSendNotification);
        }

        th::Chord chord() const
        {
            const int bass = bassBox.getSelectedId();
            return { rootBox.getSelectedId() - 1, typeBox.getSelectedId() - 1, bass == 100 ? -1 : bass - 1 };
        }

        void setChord (th::Chord c)
        {
            rootBox.setSelectedId (c.root + 1, juce::dontSendNotification);
            typeBox.setSelectedId (c.type + 1, juce::dontSendNotification);
            bassBox.setSelectedId (c.bass < 0 ? 100 : c.bass + 1, juce::dontSendNotification);
            refresh();
        }

        /** El del diccionario o, reconociendo, el que forman las notas marcadas. */
        std::optional<th::Chord> shownChord() const
        {
            if (! identify.getToggleState())
                return chord();
            std::vector<int> pcs;
            for (const int n : picked)
                pcs.push_back (n % 12);
            if (picked.size() < 2)
                return std::nullopt;
            const auto found = th::identifyChords (pcs, *std::min_element (picked.begin(), picked.end()) % 12);
            return found.empty() ? std::nullopt : std::optional (found.front());
        }

        std::vector<int> tuning() const { return tuningFromPreset (tuningBox.getSelectedId() - 1); }

        void refresh()
        {
            const auto naming = owner.naming();
            addButton.setEnabled (shownChord().has_value());
            if (identify.getToggleState())
            {
                voicings.clear();
                std::vector<int> pcs;
                int lowest = 200;
                for (int n : picked)
                {
                    pcs.push_back (n % 12);
                    lowest = std::min (lowest, n);
                }
                const auto found = th::identifyChords (pcs, lowest < 200 ? lowest % 12 : -1);
                keyboard.setHighlighted (picked, false, lowest < 200 ? lowest % 12 : -1);
                keyboard.setLabels (true, naming, false);
                if (picked.size() < 2)
                {
                    name.setText ("?", juce::dontSendNotification);
                    info.setText (u ("Marca al menos dos notas en el piano."), juce::dontSendNotification);
                }
                else if (found.empty())
                {
                    name.setText ("?", juce::dontSendNotification);
                    info.setText (u ("Esas notas no forman un acorde de la lista (tríadas, séptimas, sus, sextas y novenas)."), juce::dontSendNotification);
                }
                else
                {
                    const auto best = found.front();
                    name.setText (u (th::chordName (best, naming, flatsFor (best.root))), juce::dontSendNotification);
                    juce::String others;
                    for (size_t i = 1; i < found.size() && i < 5; ++i)
                        others << (others.isEmpty() ? "" : ", ") << u (th::chordName (found[i], naming, flatsFor (found[i].root)));
                    info.setText (u (th::chordTypes()[static_cast<size_t> (best.type)].name)
                                      + (others.isNotEmpty() ? u ("\nTambién se puede leer como: ") + others : juce::String()),
                                  juce::dontSendNotification);
                    voicings = th::guitarVoicings (best, tuning(), 15, 8);
                }
                hint.setText (u ("Clic en una tecla para marcarla o desmarcarla. Desactiva la casilla para volver al diccionario."), juce::dontSendNotification);
                diagrams.repaint();
                return;
            }
            const auto c = chord();
            const bool flats = flatsFor (c.root);
            name.setText (u (th::chordName (c, naming, flats)), juce::dontSendNotification);
            const auto notes = th::chordNoteNames (c, naming, flats);
            const auto intervals = th::chordIntervalLabels (c);
            juce::String n, i;
            for (size_t k = 0; k < notes.size(); ++k)
            {
                n << (k > 0 ? "  " : "") << u (notes[k]);
                i << (k > 0 ? "  " : "") << u (intervals[k]);
            }
            info.setText (u (th::chordTypes()[static_cast<size_t> (c.type)].name) + "\n" + u ("Notas: ") + n + "\n" + u ("Intervalos: ") + i,
                          juce::dontSendNotification);
            keyboard.setHighlighted (th::pianoVoicing (c, 60, false), false, c.root);
            keyboard.setLabels (true, naming, flats);
            voicings = th::guitarVoicings (c, tuning(), 15, 8);
            hint.setText (voicings.empty() ? u ("Con esta afinación no hay una forma cómoda (4 dedos, 4 trastes) con todas las notas.")
                                           : u ("Formas ordenadas de más fácil a más difícil. Clic en una para oírla."),
                          juce::dontSendNotification);
            diagrams.repaint();
        }

        void play()
        {
            if (identify.getToggleState())
            {
                owner.player.playNotes (picked, 1.6, 0.0, 88);
                return;
            }
            owner.player.playNotes (th::pianoVoicing (chord(), 60, true), 1.6, 0.0, 88);
        }

        void noteClicked (int note)
        {
            if (identify.getToggleState())
            {
                auto it = std::find (picked.begin(), picked.end(), note);
                if (it != picked.end())
                    picked.erase (it);
                else if (picked.size() < 8)
                    picked.push_back (note);
                refresh();
            }
            owner.player.playNotes ({ note }, 0.8, 0.0, 90);
        }

        class Diagrams final : public juce::Component
        {
        public:
            explicit Diagrams (ChordPanel& p) : panel (p) {}
            juce::Rectangle<float> cell (int i) const
            {
                const int columns = 4;
                const float w = static_cast<float> (getWidth()) / columns;
                const float h = std::min (static_cast<float> (getHeight()) / 2.0f, w * 1.25f);
                return { w * static_cast<float> (i % columns), h * static_cast<float> (i / columns), w, h };
            }
            void paint (juce::Graphics& g) override
            {
                const auto& v = panel.voicings;
                for (size_t i = 0; i < v.size() && i < 8; ++i)
                {
                    auto r = cell (static_cast<int> (i)).reduced (6.0f);
                    g.setColour (ui::Colours::panelRaised);
                    g.fillRoundedRectangle (r, 6.0f);
                    juce::String label = juce::String (static_cast<int> (i) + 1);
                    if (v[i].barreFret > 0)
                        label << u (" · cejilla ") << v[i].barreFret;
                    if (v[i].omitsFifth)
                        label << u (" · sin 5.ª");
                    paintChordDiagram (g, r.reduced (8.0f, 6.0f), v[i], label, true);
                }
            }
            void mouseDown (const juce::MouseEvent& e) override
            {
                for (size_t i = 0; i < panel.voicings.size() && i < 8; ++i)
                    if (cell (static_cast<int> (i)).contains (e.position))
                        panel.owner.player.playNotes (voicingNotes (panel.voicings[i], panel.tuning()), 2.0, 0.035, 88);
            }

        private:
            ChordPanel& panel;
        };

        void resized() override
        {
            auto r = getLocalBounds();
            auto row1 = r.removeFromTop (20);
            auto row2 = r.removeFromTop (30);
            auto put = [&] (juce::Label& caption, juce::Component& c, int w)
            {
                caption.setBounds (row1.removeFromLeft (w));
                row1.removeFromLeft (8);
                c.setBounds (row2.removeFromLeft (w));
                row2.removeFromLeft (8);
            };
            put (rootCaption, rootBox, 110);
            put (typeCaption, typeBox, 300);
            put (bassCaption, bassBox, 130);
            put (tuningCaption, tuningBox, 260);
            playButton.setBounds (row2.removeFromLeft (100));
            r.removeFromTop (8);
            auto third = r.removeFromTop (28);
            addButton.setBounds (third.removeFromRight (210));
            identify.setBounds (third);
            r.removeFromTop (6);
            auto left = r.removeFromLeft (std::max (320, r.getWidth() * 2 / 5));
            name.setBounds (left.removeFromTop (54));
            info.setBounds (left.removeFromTop (78));
            left.removeFromTop (8);
            keyboard.setBounds (left.removeFromTop (std::min (130, left.getHeight())));
            left.removeFromTop (8);
            hint.setBounds (left.removeFromTop (40));
            r.removeFromLeft (16);
            diagrams.setBounds (r);
        }

        ComposeComponent& owner;
        std::vector<th::GuitarVoicing> voicings;
        std::vector<int> picked;
        juce::Label rootCaption, typeCaption, bassCaption, tuningCaption, name, info, hint;
        juce::ComboBox rootBox, typeBox, bassBox, tuningBox;
        juce::ToggleButton identify;
        juce::TextButton playButton;
        AddButton addButton { owner, [this] { return shownChord(); } };
        KeyboardView keyboard;
        Diagrams diagrams;
    };

    // =====================================================================================
    // Escalas
    // =====================================================================================
    class ComposeComponent::ScalePanel final : public juce::Component
    {
    public:
        explicit ScalePanel (ComposeComponent& o) : owner (o)
        {
            ui::styleCaption (rootCaption, u ("Nota"));
            ui::styleCaption (scaleCaption, u ("Escala"));
            ui::styleCaption (tuningCaption, u ("Afinación del mástil"));
            ui::styleSectionHeader (chordsHeader, u ("ACORDES DE LA ESCALA"));
            for (auto* l : { &rootCaption, &scaleCaption, &tuningCaption, &chordsHeader })
                addAndMakeVisible (*l);
            const auto& scaleList = th::scaleTypes();
            for (size_t i = 0; i < scaleList.size(); ++i)
                scaleBox.addItem (u (scaleList[i].name), static_cast<int> (i) + 1);
            scaleBox.setSelectedId (1, juce::dontSendNotification);
            fillTuningBox (tuningBox);
            tuningBox.setSelectedId (juce::jlimit (1, tuningBox.getNumItems(), owner.settings.getIntValue (Keys::tuning, 1)), juce::dontSendNotification);
            playButton.setButtonText (u ("Escuchar"));
            ui::setPrimary (playButton);
            for (auto* c : std::initializer_list<juce::Component*> { &rootBox, &scaleBox, &tuningBox, &playButton })
            {
                c->setWantsKeyboardFocus (false);
                addAndMakeVisible (*c);
            }
            rootBox.onChange = [this] { refresh(); };
            scaleBox.onChange = [this] { refresh(); };
            tuningBox.onChange = [this] { owner.settings.setValue (Keys::tuning, tuningBox.getSelectedId()); refresh(); };
            playButton.onClick = [this] { play(); };
            for (int i = 0; i < 7; ++i)
            {
                chordButtons[i].setWantsKeyboardFocus (false);
                chordButtons[i].onClick = [this, i] { playTriad (i); };
                addAndMakeVisible (chordButtons[i]);
            }
            name.setFont (ui::makeFont (22.0f, true));
            name.setColour (juce::Label::textColourId, ui::Colours::brassLight);
            notes.setFont (ui::displayFont (22.0f));
            notes.setColour (juce::Label::textColourId, ui::Colours::amber);
            degrees.setFont (ui::makeFont (14.0f));
            degrees.setColour (juce::Label::textColourId, ui::Colours::textDim);
            for (auto* l : { &name, &notes, &degrees })
                addAndMakeVisible (*l);
            keyboard.setRange (48, 83);
            keyboard.onNoteDown = [this] (int n) { owner.player.playNotes ({ n }, 0.8, 0.0, 90); };
            fretboard.onNoteClick = [this] (int n) { owner.player.playNotes ({ n }, 0.8, 0.0, 90); };
            addAndMakeVisible (keyboard);
            addAndMakeVisible (fretboard);
            addAndMakeVisible (addButton);
            ui::setHelp (fretboard, u ("Mástil\nTodas las notas de la escala hasta el traste 15, con la tónica resaltada. Clic en una para oírla."));
            fillRootBox (rootBox, owner.naming());
            refresh();
        }

        void setScale (int root, const char* id)
        {
            rootBox.setSelectedId (th::wrap12 (root) + 1, juce::dontSendNotification);
            const int index = th::scaleTypeIndex (id);
            if (index >= 0)
                scaleBox.setSelectedId (index + 1, juce::dontSendNotification);
            refresh();
        }

        int root() const { return rootBox.getSelectedId() - 1; }
        int scale() const { return scaleBox.getSelectedId() - 1; }

        bool flats() const
        {
            const auto& id = std::string (th::scaleTypes()[static_cast<size_t> (scale())].id);
            const bool minorLike = id == "minor" || id == "harmonicMinor" || id == "melodicMinor" || id == "minorPentatonic" || id == "blues"
                                   || id == "dorian" || id == "phrygian" || id == "locrian" || id == "phrygianDominant";
            // La armadura de la tonalidad (o de su relativa) decide los sostenidos o bemoles
            return th::Key { root(), minorLike }.usesFlats();
        }

        void refresh()
        {
            const auto naming = owner.naming();
            const auto& type = th::scaleTypes()[static_cast<size_t> (scale())];
            const auto names = th::scaleNoteNames (root(), scale(), naming, flats());
            const auto labels = th::scaleDegreeLabels (scale());
            name.setText (u (th::pitchName (root(), naming, flats())) + " " + u (type.name).toLowerCase(), juce::dontSendNotification);
            juce::String n, d;
            for (size_t k = 0; k < names.size(); ++k)
            {
                n << (k > 0 ? "  " : "") << u (names[k]);
                d << (k > 0 ? "   " : "") << u (labels[k]);
            }
            notes.setText (n, juce::dontSendNotification);
            degrees.setText (u ("Grados: ") + d, juce::dontSendNotification);
            std::vector<int> pcs;
            for (int i : type.intervals)
                pcs.push_back (th::wrap12 (root() + i));
            keyboard.setHighlighted (pcs, true, root());
            keyboard.setLabels (true, naming, flats());
            fretboard.setTuning (tuningFromPreset (tuningBox.getSelectedId() - 1));
            fretboard.setNotes (pcs, root(), names);
            triads = th::scaleTriads (root(), scale());
            heard = triads.empty() ? std::nullopt : std::optional (triads.front());
            addButton.setVisible (heard.has_value());
            chordsHeader.setVisible (! triads.empty());
            for (size_t i = 0; i < 7; ++i)
            {
                chordButtons[i].setVisible (i < triads.size());
                if (i < triads.size())
                {
                    chordButtons[i].setButtonText (u (th::chordName (triads[i], naming, flats())));
                    styleChip (chordButtons[i], ui::Colours::brassLight);
                }
            }
        }

        void play()
        {
            const auto& intervals = th::scaleTypes()[static_cast<size_t> (scale())].intervals;
            studio::MidiSequence seq;
            const int base = 60 + root() - (root() > 6 ? 12 : 0);
            const double step = 0.28;
            double t = 0.0;
            std::vector<int> up;
            for (int i : intervals)
                up.push_back (base + i);
            up.push_back (base + 12);
            for (int n : up)
            {
                seq.notes.push_back ({ t, step * 0.92, n, 86 });
                t += step;
            }
            for (auto it = up.rbegin() + 1; it != up.rend(); ++it)
            {
                seq.notes.push_back ({ t, step * 0.92, *it, 80 });
                t += step;
            }
            seq.length = t + 0.3;
            seq.normalise();
            owner.player.play (seq, false);
        }

        void playTriad (int i)
        {
            if (! juce::isPositiveAndBelow (i, static_cast<int> (triads.size())))
                return;
            heard = triads[static_cast<size_t> (i)];
            owner.player.playNotes (th::pianoVoicing (triads[static_cast<size_t> (i)], 60, true), 1.4, 0.0, 88);
        }

        void namingChanged()
        {
            fillRootBox (rootBox, owner.naming());
            refresh();
        }

        void resized() override
        {
            auto r = getLocalBounds();
            auto row1 = r.removeFromTop (20);
            auto row2 = r.removeFromTop (30);
            auto put = [&] (juce::Label& caption, juce::Component& c, int w)
            {
                caption.setBounds (row1.removeFromLeft (w));
                row1.removeFromLeft (8);
                c.setBounds (row2.removeFromLeft (w));
                row2.removeFromLeft (8);
            };
            put (rootCaption, rootBox, 110);
            put (scaleCaption, scaleBox, 260);
            put (tuningCaption, tuningBox, 260);
            playButton.setBounds (row2.removeFromLeft (100));
            r.removeFromTop (10);
            name.setBounds (r.removeFromTop (30));
            notes.setBounds (r.removeFromTop (30));
            degrees.setBounds (r.removeFromTop (22));
            r.removeFromTop (6);
            chordsHeader.setBounds (r.removeFromTop (20));
            auto chips = r.removeFromTop (30);
            addButton.setBounds (chips.removeFromRight (210));
            const int w = std::min (110, (chips.getWidth() - 42) / 7);
            for (auto& b : chordButtons)
            {
                b.setBounds (chips.removeFromLeft (w));
                chips.removeFromLeft (6);
            }
            r.removeFromTop (10);
            keyboard.setBounds (r.removeFromTop (std::min (110, r.getHeight() / 3)));
            r.removeFromTop (10);
            fretboard.setBounds (r);
        }

        ComposeComponent& owner;
        std::vector<th::Chord> triads;
        juce::Label rootCaption, scaleCaption, tuningCaption, chordsHeader, name, notes, degrees;
        juce::ComboBox rootBox, scaleBox, tuningBox;
        juce::TextButton playButton, chordButtons[7];
        std::optional<th::Chord> heard;      // el último que se ha oído (o el primero)
        AddButton addButton { owner, [this] { return heard; } };
        KeyboardView keyboard;
        FretboardView fretboard;
    };

}
