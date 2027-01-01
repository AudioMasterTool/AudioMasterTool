#include "modules/studio/StudioComponent.h"
#include "core/DataFolder.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "instruments/LevelMatch.h"
#include "library/PortablePath.h"
#include "modules/converter/FfmpegTools.h"
#include "modules/mastering/MasteringComponent.h"
#include "app/RecentSongs.h"
#include "app/SongTemplates.h"
#include "keys/ShortcutsPanel.h"
#include "modules/studio/MasterMeters.h"
#include "modules/studio/PianoRoll.h"
#include "modules/studio/PitchEditor.h"
#include "modules/studio/MusicPanel.h"
#include "modules/studio/SingPanel.h"
#include "modules/studio/RoutePanel.h"
#include "modules/instruments/InstrumentControlsPanel.h"
#include "modules/studio/StretchPanel.h"
#include "modules/studio/ElasticEditor.h"
#include "modules/studio/StripPanel.h"
#include "modules/studio/StudioControls.h"
#include "modules/studio/MidiEffectsPanel.h"
#include "modules/studio/SynthPanel.h"
#include "studio/ClipCache.h"
#include "studio/ClipStretch.h"
#include "studio/ProjectPackage.h"
#include "exchange/Aaf.h"
#include "exchange/DawProject.h"
#include "plugins/Vst3Preset.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <cmath>
#include <limits>
#include <utility>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        constexpr const char* zoomKey = "studio.zoom";
        constexpr const char* streamKey = "studio.streamFromDisk";
        constexpr int firstMoveItem = 10000;               // «Mover a la pista»: una entrada por pista, lejos de las demás
        constexpr int markerLane = 15;                     // franja de los marcadores, arriba de la regla
        constexpr int rulerHeight = 26 + markerLane;
        constexpr int toolbarHeight = 44, transportHeight = 62, dockBarHeight = 30;

        /** true si la carpeta existe y tiene un proyecto (nunca llama a getChildFile sobre un File vacío). */
        bool isProjectFolder (const juce::File& folder)
        {
            return folder != juce::File() && folder.getChildFile ("project.xml").existsAsFile();
        }

        juce::File documentsFolder (const char* name)
        {
            return amt::folders::root().getChildFile (juce::String::fromUTF8 (name));
        }

        /** Los .xml de una carpeta, por orden alfabético natural. */
        juce::Array<juce::File> listOf (const juce::File& folder)
        {
            auto files = folder.findChildFiles (juce::File::findFiles, false, "*.xml");
            std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
            return files;
        }

        bool isDownloadable (const juce::String& location)
        {
            const auto package = library::portable::packageOf (location);
            return package.isNotEmpty() && library::findContentForFolder (package.toStdString()) != nullptr;
        }

        juce::String meterText (int beats) { return juce::String (beats) + (beats >= 6 && beats % 3 == 0 ? "/8" : "/4"); }
    }

    // =====================================================================================
    // Fila de pista: cabecera con controles y carril con las tomas
    // =====================================================================================
    /** Ventana del plugin de instrumento de una pista MIDI. */
    class StudioComponent::PluginWindow final : public juce::DocumentWindow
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

    /** El instrumento de una pista, a la vista en su cabecera: al pulsarlo se cambia. */
    class InstrumentButton final : public juce::Button
    {
    public:
        InstrumentButton() : juce::Button ({}) { setWantsKeyboardFocus (false); }

        void setInstrument (const juce::String& newName, const juce::String& tip)
        {
            if (getButtonText() != newName)
                setButtonText (newName);
            if (getTooltip() != tip)
                setTooltip (tip);
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), over, down);
            const float alpha = isEnabled() ? 1.0f : 0.5f;
            auto area = getLocalBounds().toFloat().reduced (6.0f, 3.0f);
            ui::drawIcon (g, ui::Icon::piano, area.removeFromLeft (14.0f).withSizeKeepingCentre (14.0f, 14.0f), ui::Colours::verdigris.withMultipliedAlpha (alpha), 1.5f);
            area.removeFromLeft (4.0f);
            const auto spot = area.removeFromRight (8.0f).withSizeKeepingCentre (7.0f, 4.5f);
            juce::Path arrow;
            arrow.addTriangle (spot.getX(), spot.getY(), spot.getRight(), spot.getY(), spot.getCentreX(), spot.getBottom());
            g.setColour (ui::Colours::brass.withMultipliedAlpha (alpha));
            g.fillPath (arrow);
            area.removeFromRight (3.0f);
            g.setColour (ui::Colours::text.withMultipliedAlpha (alpha));
            g.setFont (ui::makeFont (12.5f));
            g.drawText (getButtonText(), area, juce::Justification::centredLeft, true);
        }
    };

    // =====================================================================================
    class StudioComponent::TrackRow final : public juce::Component,
                                            public juce::FileDragAndDropTarget,
                                            public juce::DragAndDropTarget
    {
    public:
        TrackRow (StudioComponent& o, int i) : owner (o), index (i)
        {
            const auto& track = owner.studio.getTrack (index);
            auto& c = owner.studio.getControls (index);

            name.setText (track.name, juce::dontSendNotification);
            name.setFont (ui::makeFont (15.0f, true));
            name.setColour (juce::Label::textColourId, ui::Colours::text);
            name.setEditable (false, true, false);
            name.setTooltip (u ("Doble clic para cambiar el nombre"));
            name.onTextChange = [this] { owner.studio.setTrackName (index, name.getText()); };
            name.addMouseListener (this, false);        // pulsar en el nombre también elige la pista
            addAndMakeVisible (name);

            fillSourceBox();
            source.onChange = [this] { applySource(); };
            source.setTooltip (u ("Qué graba la pista: una entrada de audio (micrófono, guitarra...), el instrumento cargado en Instrumentos (como audio), "
                                  "la caja de ritmos, MIDI (notas que se editan en el piano roll, con el sonido propio de la pista) o el audio del ordenador "
                                  "(un vídeo, el navegador...), sin lo que suena en este programa"));
            addAndMakeVisible (source);

            styleToggleButton (arm, u ("Armar para grabar"));
            styleToggleButton (monitor, u ("Escuchar la entrada (con los efectos) mientras está armada. Usa auriculares para evitar acoples"));
            styleToggleButton (mute, u ("Silenciar"));
            styleToggleButton (solo, u ("Solo: escuchar solo las pistas en solo"));
            fx.setTooltip (u ("Mostrar la pedalera de esta pista"));
            fx.setWantsKeyboardFocus (false);

            arm.setToggleState (c.armed.load(), juce::dontSendNotification);
            monitor.setToggleState (c.monitor.load(), juce::dontSendNotification);
            mute.setToggleState (c.mute.load(), juce::dontSendNotification);
            solo.setToggleState (c.solo.load(), juce::dontSendNotification);

            arm.onClick = [this] { owner.studio.getControls (index).armed.store (arm.getToggleState()); repaint(); };
            monitor.onClick = [this] { owner.studio.getControls (index).monitor.store (monitor.getToggleState()); owner.studio.markDirty(); };
            mute.onClick = [this] { owner.studio.moveControl (index, muteId, mute.getToggleState() ? 1.0f : 0.0f); };
            solo.onClick = [this]
            {
                owner.studio.setSolo (index, solo.getToggleState());
            };
            automation.setTooltip (u ("Automatización: que los mandos se muevan solos. Elige qué curvas ver y dibujar debajo de la pista"));
            automation.setWantsKeyboardFocus (false);
            automation.onClick = [this] { owner.showCurveMenu (index, &automation); };
            route.setTooltip (u ("Por dónde sale la pista y qué manda a los buses (una reverb para varias pistas, grupos...)"));
            route.setWantsKeyboardFocus (false);
            route.onClick = [this] { owner.showRoutePanel (index, route); };
            fx.onClick = [this]
            {
                const bool shown = owner.dockOpen && owner.dock == Dock::effects && owner.selectedTrack == index;
                owner.selectTrack (index);
                if (shown)
                    owner.closeDock();
                else
                    owner.showDock (Dock::effects);
            };

            instrument.onClick = [this] { owner.showInstrumentMenu (index, &instrument); };
            for (auto* b : std::initializer_list<juce::Button*> { &arm, &monitor, &mute, &solo, &fx, &automation, &route, &instrument, &menuButton })
                addAndMakeVisible (*b);
            menuButton.setTooltip (u ("Más opciones de la pista"));
            menuButton.setWantsKeyboardFocus (false);
            menuButton.onClick = [this] { owner.showTrackMenu (index); };

            setUpVolume (volume, &owner);
            volume.setValue (c.volume.load(), juce::dontSendNotification);
            connectSlider (volume, owner.studio, [this] { return index; }, volumeId);
            volume.onMenu = [this] { owner.showKnobMenu (index, volumeId); };
            addAndMakeVisible (volume);

            setUpPan (pan, &owner);
            pan.setValue (c.pan.load(), juce::dontSendNotification);
            connectSlider (pan, owner.studio, [this] { return index; }, panId);
            pan.onMenu = [this] { owner.showKnobMenu (index, panId); };
            addAndMakeVisible (pan);
        }

        void fillSourceBox()
        {
            const auto& track = owner.studio.getTrack (index);
            source.clear (juce::dontSendNotification);
            source.addItem (u ("Solo reproducción"), 1);
            source.addItem (u ("Instrumento virtual"), 2);
            source.addItem (u ("Caja de ritmos"), 3);
            source.addItem (u ("MIDI (notas)"), 4);
            source.addItem (u ("Audio del ordenador"), 5);
            source.setItemEnabled (5, SystemAudio::isSupported());
            source.addSeparator();

            const int inputs = std::max (1, owner.engine.getNumActiveInputs());
            for (int ch = 0; ch < inputs; ++ch)
                source.addItem (u ("Entrada ") + juce::String (ch + 1), 100 + ch);
            for (int ch = 0; ch + 1 < inputs; ch += 2)
                source.addItem (u ("Entradas ") + juce::String (ch + 1) + "-" + juce::String (ch + 2) + u (" (estéreo)"), 200 + ch);

            int id = 1;
            if (track.source == studio::TrackSource::instrument)
                id = 2;
            else if (track.source == studio::TrackSource::drums)
                id = 3;
            else if (track.source == studio::TrackSource::midi)
                id = 4;
            else if (track.source == studio::TrackSource::system)
                id = 5;
            else if (track.source == studio::TrackSource::input)
            {
                id = (track.stereoInput ? 200 : 100) + track.inputChannel;
                if (source.indexOfItemId (id) < 0)
                    source.addItem (u ("Entrada ") + juce::String (track.inputChannel + 1) + u (" (no disponible)"), id);
            }
            source.setSelectedId (id, juce::dontSendNotification);
        }

        void applySource()
        {
            const int id = source.getSelectedId();
            if (owner.studio.isRecording())
            {
                fillSourceBox();
                return;
            }
            // Una pista con tomas no cambia entre audio y MIDI
            const auto& track = owner.studio.getTrack (index);
            if ((id == 4) != track.isMidi() && ! track.clips.empty())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Entrada de la pista"),
                    track.isMidi() ? u ("Esta pista tiene tomas MIDI: no puede pasar a audio. Añade otra pista para el audio.")
                                   : u ("Esta pista tiene tomas de audio: no puede pasar a MIDI. Añade una pista MIDI (botón Pista)."));
                fillSourceBox();
                return;
            }
            if (id == 1)        owner.studio.setTrackSource (index, studio::TrackSource::none, 0, false);
            else if (id == 4)   owner.studio.setTrackSource (index, studio::TrackSource::midi, 0, false);
            else if (id == 2)   owner.studio.setTrackSource (index, studio::TrackSource::instrument, 0, false);
            else if (id == 3)   owner.studio.setTrackSource (index, studio::TrackSource::drums, 0, false);
            else if (id == 5)   owner.studio.setTrackSource (index, studio::TrackSource::system, 0, true);
            else if (id >= 200) owner.studio.setTrackSource (index, studio::TrackSource::input, id - 200, true);
            else if (id >= 100) owner.studio.setTrackSource (index, studio::TrackSource::input, id - 100, false);
        }

        void syncFromModel()
        {
            const auto& track = owner.studio.getTrack (index);
            auto& c = owner.studio.getControls (index);
            if (! name.isBeingEdited())
                name.setText (track.name, juce::dontSendNotification);
            arm.setToggleState (c.armed.load(), juce::dontSendNotification);
            const bool plain = track.takesClips(), frozen = track.isFrozen();
            const bool canRecord = owner.canRecordTrack (index);
            if (layoutNow() != shownLayout)
                resized();
            const auto* group = owner.studio.findGroup (track.group);
            name.setTooltip (u ("Doble clic para cambiar el nombre") + (group != nullptr ? "\n" + u ("Grupo: ") + group->name : juce::String()));
            arm.setEnabled (canRecord && ! owner.studio.isRecording());
            monitor.setEnabled (canRecord && track.source != studio::TrackSource::system);      // lo del ordenador ya se oye
            source.setEnabled (! owner.studio.isRecording() && ! frozen);
            if (plain)
                fillSourceBox();
            if (track.isMidi())
            {
                const auto ref = owner.studio.getTrackInstrumentRef (index);
                const auto sound = ref.name.isNotEmpty() ? ref.name : u ("Sintetizador incluido");
                instrument.setInstrument (sound, u ("Instrumento de la pista: ") + sound + "\n" + u ("Pulsa para cambiarlo por otro de tu biblioteca (SFZ, SoundFont o plugin)"));
            }
            else
                instrument.setInstrument (u ("Elegir..."), u ("Esta pista graba como audio lo que suena en Instrumentos. Pulsa para ponerle un instrumento propio"));
            instrument.setEnabled (! frozen && ! owner.studio.isRecording());
            automation.setToggleState (std::any_of (track.automation.begin(), track.automation.end(), [] (const auto& l) { return l.active(); }), juce::dontSendNotification);
            route.setToggleState (track.outputBus != 0 || std::any_of (track.sends.begin(), track.sends.end(), [] (const auto& s) { return s.output == 0; }), juce::dontSendNotification);
            syncMixer();
            fx.setToggleState (owner.studio.getChain (index).size() > 0, juce::dontSendNotification);
            repaint();
        }

        /** Los mandos, donde están de verdad (los mueven también la automatización y deshacer). */
        void syncMixer()
        {
            syncSlider (volume, owner.studio, index, volumeId);
            syncSlider (pan, owner.studio, index, panId);
            auto& c = owner.studio.getControls (index);
            mute.setToggleState (c.mute.load(), juce::dontSendNotification);
            solo.setToggleState (c.solo.load(), juce::dontSendNotification);
        }

        void updateMeter()
        {
            syncMixer();
            auto& c = owner.studio.getControls (index);
            const float l = c.peakLeft.exchange (0.0f), r = c.peakRight.exchange (0.0f);
            const float in = c.inputPeak.exchange (0.0f);
            // Armada: el medidor enseña la entrada (lo que se graba), que es lo que hay que vigilar;
            // si llega a 0 dBFS se queda una marca roja unos segundos (la toma estará recortada)
            const bool armed = c.armed.load();
            const float before = level;
            const int holdBefore = clipHold;
            sides[0] = std::max (sides[0] * 0.82f, armed ? in : l);
            sides[1] = std::max (sides[1] * 0.82f, armed ? in : r);
            for (auto& side : sides)
                if (side < silentLevel)
                    side = 0.0f;
            level = std::max (level * 0.82f, armed ? in : std::max (l, r));
            if (level < silentLevel)
                level = 0.0f;
            if (armed && in >= 0.995f)
                clipHold = 90;
            else if (clipHold > 0)
                --clipHold;
            if (! juce::exactlyEqual (level, before) || (clipHold > 0) != (holdBefore > 0))
                repaint (meterArea().toNearestInt().expanded (2));
        }

        std::pair<float, float> levels() const noexcept { return { sides[0], sides[1] }; }

        juce::Rectangle<float> meterArea() const
        {
            return { static_cast<float> (headerWidth - 16), 8.0f, 8.0f, static_cast<float> (getHeight() - 16) };
        }

        void paint (juce::Graphics& g) override
        {
            const auto& track = owner.studio.getTrack (index);
            const bool selected = owner.isTrackSelected (index);

            // Cabecera, más adentro si está en una carpeta
            auto header = getLocalBounds().removeFromLeft (headerWidth).withTrimmedLeft (indent()).toFloat().reduced (2.0f, 2.0f);
            const auto wholeHeader = header;
            g.setColour (selected ? ui::Colours::panelRaised.brighter (0.08f) : ui::Colours::panelRaised);
            g.fillRoundedRectangle (header, 6.0f);
            g.setColour (track.colour);
            g.fillRoundedRectangle (header.removeFromLeft (6.0f), 3.0f);
            if (track.group != 0)
            {
                g.setColour (groupColour (track.group).withAlpha (owner.studio.areGroupsActive() ? 1.0f : 0.35f));
                g.fillRect (header.removeFromLeft (5.0f).withTrimmedLeft (2.0f).reduced (0.0f, 5.0f));
            }
            if (selected && owner.selectedTracks.size() > 1)
            {
                g.setColour (ui::Colours::amber.withAlpha (0.8f));
                g.drawRoundedRectangle (wholeHeader.reduced (0.5f), 6.0f, 1.2f);
            }
            if (owner.studio.isParent (index))
            {
                const auto spot = foldArea().toFloat().withSizeKeepingCentre (10.0f, 10.0f);
                juce::Path arrow;
                if (owner.studio.getControls (index).viewCollapsed.load())
                    arrow.addTriangle (spot.getX() + 1.0f, spot.getY(), spot.getX() + 1.0f, spot.getBottom(), spot.getRight() - 1.0f, spot.getCentreY());
                else
                    arrow.addTriangle (spot.getX(), spot.getY() + 1.0f, spot.getRight(), spot.getY() + 1.0f, spot.getCentreX(), spot.getBottom() - 1.0f);
                g.setColour (ui::Colours::text);
                g.fillPath (arrow);
            }
            if (owner.studio.getControls (index).armed.load())
            {
                g.setColour (ui::Colours::bad.withAlpha (0.8f));
                g.drawRoundedRectangle (wholeHeader.reduced (0.5f), 6.0f, 1.5f);
            }
            drawMeter (g, meterArea(), level);        // en una carpeta o un VCA, lo más fuerte de sus pistas
            if (clipHold > 0)
            {
                g.setColour (ui::Colours::bad);
                g.fillRoundedRectangle (meterArea().withHeight (5.0f).translated (0.0f, -6.0f), 1.5f);
            }

            // Carril
            auto lane = getLocalBounds().withTrimmedLeft (headerWidth).toFloat();
            g.setColour (ui::Colours::recess.brighter (selected ? 0.06f : 0.02f));
            g.fillRect (lane);
            g.setColour (ui::Colours::outline.withAlpha (0.5f));
            g.fillRect (lane.removeFromBottom (1.0f));

            owner.paintGrid (g, getWidth(), getHeight());
            if (track.isBus())
                paintBus (g);
            else if (track.isFolder())
                paintFolder (g);
            else if (track.isVca())
                paintVca (g);
            else
                paintClips (g);
            paintIncoming (g);
            paintSelection (g);
            if (painting)
            {
                const auto x1 = static_cast<float> (headerWidth + owner.secondsToX (owner.samplesToSeconds (paintFrom)));
                const auto x2 = static_cast<float> (headerWidth + owner.secondsToX (owner.samplesToSeconds (paintTo)));
                g.setColour (track.colour.withAlpha (0.45f));
                g.fillRoundedRectangle (juce::Rectangle<float> (x1, 5.0f, x2 - x1, static_cast<float> (getHeight() - 10)), 5.0f);
            }
            if (dropping && plan.valid())
                paintDrop (g);
        }

        /** Dónde caerá lo que se arrastra y qué hará. */
        void paintDrop (juce::Graphics& g)
        {
            using Where = DropPlan::Where;
            const auto lane = getLocalBounds().withTrimmedLeft (headerWidth);
            auto textArea = lane.reduced (8, 3);
            g.setColour (ui::Colours::verdigris);
            switch (plan.where)
            {
                case Where::before:
                case Where::after:
                    g.fillRect (getLocalBounds().withTrimmedLeft (indent()).withHeight (4).withY (plan.where == Where::before ? 0 : getHeight() - 4));
                    textArea = plan.where == Where::before ? textArea.removeFromTop (26) : textArea.removeFromBottom (26);
                    break;
                case Where::newTrack:
                    g.setColour (ui::Colours::verdigris.withAlpha (0.35f));
                    g.fillRoundedRectangle (lane.toFloat().reduced (6.0f, 0.0f).removeFromBottom (24.0f), 4.0f);
                    g.setColour (ui::Colours::verdigris);
                    textArea = textArea.removeFromBottom (24);
                    break;
                case Where::clip:
                    if (juce::isPositiveAndBelow (plan.clip, static_cast<int> (visibleClips().size())))
                        g.drawRoundedRectangle (clipRect (shownClip (plan.clip)).reduced (1.0f), 5.0f, 3.0f);
                    break;
                case Where::track:
                case Where::inside:
                    g.drawRoundedRectangle (getLocalBounds().withTrimmedLeft (indent()).toFloat().reduced (1.5f), 5.0f, 2.5f);
                    break;
                case Where::nowhere:
                    return;
            }
            if (plan.position >= 0)
                g.fillRect (static_cast<float> (headerWidth + owner.secondsToX (owner.samplesToSeconds (plan.position))) - 1.0f, 2.0f, 2.0f, static_cast<float> (getHeight() - 4));
            drawDropText (g, textArea, plan.text);
        }

        /** Tramo seleccionado (para copiar, cortar, pegar...). */
        void paintSelection (juce::Graphics& g)
        {
            const auto& sel = owner.selection;
            if (! sel.active || index < sel.firstTrack || index > sel.lastTrack)
                return;
            const double sr = owner.sampleRate();
            const auto x1 = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (sel.from) / sr));
            const auto x2 = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (sel.to) / sr));
            const auto left = std::max (static_cast<float> (headerWidth), x1);
            if (x2 <= left)
                return;
            const juce::Rectangle<float> r (left, 0.0f, x2 - left, static_cast<float> (getHeight()));
            g.setColour (ui::Colours::verdigris.withAlpha (0.18f));
            g.fillRect (r);
            g.setColour (ui::Colours::verdigris.withAlpha (0.8f));
            if (x1 >= headerWidth)
                g.fillRect (x1, 0.0f, 1.5f, r.getHeight());
            g.fillRect (x2 - 1.5f, 0.0f, 1.5f, r.getHeight());
        }

        /** Un bus no tiene tomas: dice qué le llega. */
        void paintBus (juce::Graphics& g)
        {
            const int id = owner.studio.getTrack (index).id;
            juce::StringArray from;
            for (int i = 0; i < owner.studio.getNumTracks(); ++i)
            {
                const auto& t = owner.studio.getTrack (i);
                if (t.outputBus == id)
                    from.add (t.name);
                else if (owner.studio.findSend (i, id) != nullptr)
                    from.add (t.name + u (" (envío)"));
            }
            paintNote (g, from.isEmpty() ? u ("Bus sin nada: en otra pista, pulsa BUS para mandarla aquí") : u ("Suma: ") + from.joinIntoString (", "));
        }

        /** Una carpeta enseña en pequeño lo que lleva dentro. */
        void paintFolder (juce::Graphics& g)
        {
            auto& st = owner.studio;
            std::vector<int> inside;
            for (int i = index + 1; i < st.endOfFolder (index); ++i)
                if (st.getTrack (i).takesClips())
                    inside.push_back (i);
            if (inside.empty())
            {
                paintNote (g, u ("Carpeta vacía: en el menú de otra pista, Carpeta > Dentro de ") + st.getTrack (index).name);
                return;
            }
            const auto area = getLocalBounds().withTrimmedLeft (headerWidth).toFloat().reduced (0.0f, 6.0f);
            const float line = area.getHeight() / static_cast<float> (inside.size());
            g.saveState();
            g.reduceClipRegion (area.toNearestInt());
            for (size_t k = 0; k < inside.size(); ++k)
            {
                const auto& t = st.getTrack (inside[k]);
                g.setColour (t.colour.withAlpha (0.65f));
                for (const auto& c : t.isFrozen() ? t.frozenClips : t.clips)
                {
                    const auto clip = clipRect (c);
                    if (clip.getRight() >= headerWidth && clip.getX() <= static_cast<float> (getWidth()))
                        g.fillRect (clip.getX(), area.getY() + static_cast<float> (k) * line, clip.getWidth(), std::max (1.0f, std::min (line - 1.0f, 14.0f)));
                }
            }
            g.restoreState();
        }

        void paintVca (juce::Graphics& g)
        {
            const int id = owner.studio.getTrack (index).id;
            juce::StringArray led;
            for (int i = 0; i < owner.studio.getNumTracks(); ++i)
                if (owner.studio.getTrack (i).vca == id)
                    led.add (owner.studio.getTrack (i).name);
            paintNote (g, led.isEmpty() ? u ("VCA sin pistas: en el menú de otra pista, VCA > Que mande ") + owner.studio.getTrack (index).name
                                        : u ("Manda en: ") + led.joinIntoString (", "));
        }

        void paintNote (juce::Graphics& g, const juce::String& text)
        {
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (13.0f));
            g.drawFittedText (text, getLocalBounds().withTrimmedLeft (headerWidth).reduced (14, 8), juce::Justification::centredLeft, 2, 0.9f);
        }

        /** Qué se puede hacer con una pista vacía: es lo primero que se ve al crearla. */
        juce::String emptyHint (const studio::Track& track) const
        {
            if (! owner.canRecordTrack (index))
                return u ("Vacía: arrastra aquí un archivo de audio");
            const bool armed = owner.studio.getControls (index).armed.load();
            switch (track.source)
            {
                case studio::TrackSource::midi:
                    return armed ? u ("Lista: pulsa Grabar y toca, o doble clic aquí para escribir notas") : u ("Vacía: doble clic aquí para escribir notas, o arrastra un ritmo o un archivo MIDI");
                case studio::TrackSource::system:
                    return armed ? u ("Lista: pulsa Grabar y pon en marcha el vídeo o la canción") : u ("Vacía: pulsa Grabar para recoger lo que suene en el ordenador, sin las demás pistas");
                case studio::TrackSource::input:
                case studio::TrackSource::instrument:
                case studio::TrackSource::drums:
                case studio::TrackSource::none:
                case studio::TrackSource::bus:
                case studio::TrackSource::folder:
                case studio::TrackSource::vca:
                    break;
            }
            return armed ? u ("Lista: pulsa Grabar y toca") : u ("Vacía: pulsa Grabar, o arrastra aquí un archivo de audio");
        }

        /** Las tomas que se ven: si está congelada, el audio ya calculado. */
        const std::vector<studio::TrackClip>& visibleClips() const
        {
            const auto& track = owner.studio.getTrack (index);
            return track.isFrozen() ? track.frozenClips : track.clips;
        }

        /** La toma k tal como se dibuja (la que se está arrastrando, con los cambios en curso). */
        studio::TrackClip shownClip (int k) const
        {
            const auto& track = owner.studio.getTrack (index);
            if (dragging && k == dragClip && ! track.isFrozen() && ! owner.clipDrag.copy)
                return preview;
            auto clip = visibleClips()[static_cast<size_t> (k)];
            if (owner.clipDrag.active && ! owner.clipDrag.copy && owner.clipDrag.trackDelta == 0 && ! track.isFrozen() && owner.isClipSelected (clip.uid))
                clip.start += owner.clipDrag.delta;
            return clip;
        }

        juce::Rectangle<float> clipRect (const studio::TrackClip& c) const
        {
            const double sr = owner.sampleRate();
            const auto x1 = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (c.start) / sr));
            const auto x2 = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (c.end()) / sr));
            return { x1, 5.0f, std::max (2.0f, x2 - x1), static_cast<float> (getHeight() - 10) };
        }

        float samplesToPixels (std::int64_t samples) const
        {
            return static_cast<float> (static_cast<double> (samples) / owner.sampleRate() * owner.pxPerSecond);
        }

        void paintClips (juce::Graphics& g)
        {
            const auto& track = owner.studio.getTrack (index);
            if (owner.isEmptyTrack (index) && ! owner.studio.isRecording())
                paintNote (g, emptyHint (track));
            g.saveState();
            g.reduceClipRegion (getLocalBounds().withTrimmedLeft (headerWidth));

            // Tomas que hay debajo de cada trozo que suena (para avisar de que se puede elegir otra)
            std::vector<studio::TrackClip> shown;
            for (int k = 0; k < static_cast<int> (visibleClips().size()); ++k)
                shown.push_back (shownClip (k));
            const bool frozen = track.isFrozen();
            const auto trackColour = frozen ? track.colour.interpolatedWith (juce::Colour (0xff8fc4dc), 0.6f) : track.colour;

            for (size_t k = 0; k < shown.size(); ++k)
            {
                const auto& tc = shown[k];
                const auto clip = owner.studio.getClip (tc.clipId);
                if (clip == nullptr)
                    continue;

                const auto r = clipRect (tc);
                if (r.getRight() < headerWidth || r.getX() > getWidth())
                    continue;

                // Elegida; la principal es la que enseña las asas de los fundidos
                const bool primary = ! frozen && owner.selectedTrack == index && owner.selectedClip == static_cast<int> (k);
                const bool selected = primary || (! frozen && owner.isClipSelected (tc.uid));
                g.setColour (ui::Colours::recess);
                g.fillRoundedRectangle (r, 5.0f);
                g.setColour (trackColour.withAlpha (0.30f));
                g.fillRoundedRectangle (r, 5.0f);

                if (clip->isMidi())
                {
                    g.setColour (trackColour.brighter (0.6f).withAlpha (0.95f));
                    owner.paintNotes (g, tc, *clip, r.reduced (3.0f, std::min (16.0f, r.getHeight() * 0.25f)), getWidth());
                    paintBadges (g, tc, r);
                    g.setColour (selected ? ui::Colours::amber : trackColour.brighter (0.2f));
                    g.drawRoundedRectangle (r, 5.0f, selected ? 2.0f : 1.0f);
                    g.setColour (ui::Colours::text.withAlpha (0.85f));
                    g.setFont (ui::makeFont (11.5f));
                    auto label = u ("MIDI · ") + juce::String (static_cast<int> (clip->midi->notes.size())) + u (" notas");
                    if (std::abs (tc.gainDb) > 0.05f)
                        label << u ("   fuerza ") << (tc.gainDb > 0.0f ? "+" : "") << juce::String (tc.gainDb, 1).replaceCharacter ('.', ',') << " dB";
                    g.drawText (label, r.reduced (8.0f, 2.0f).removeFromTop (14.0f).toNearestInt(), juce::Justification::centredLeft, true);
                    continue;
                }

                // Forma de onda (desde 'offset' del audio, con la ganancia de la toma)
                const auto wave = r.reduced (2.0f, std::min (16.0f, r.getHeight() * 0.25f));
                g.setColour (trackColour.brighter (0.5f).withAlpha (0.9f));
                const double stretch = dragging && dragMode == DragMode::stretch && static_cast<int> (k) == dragClip
                                           ? static_cast<double> (preview.length) / static_cast<double> (std::max<std::int64_t> (1, original.length)) : 1.0;
                owner.paintWave (g, tc, *clip, wave, getWidth(), stretch);

                // Fundidos: sombra y asa en la parte de arriba
                auto drawFade = [&] (bool in)
                {
                    const auto length = in ? tc.fadeIn : tc.fadeOut;
                    const float w = std::min (samplesToPixels (length), r.getWidth());
                    const float handleX = in ? r.getX() + w : r.getRight() - w;
                    if (length > 0)
                    {
                        juce::Path shade;
                        if (in)
                        {
                            shade.startNewSubPath (r.getX(), r.getY());
                            shade.lineTo (handleX, r.getY());
                            shade.lineTo (r.getX(), r.getBottom());
                        }
                        else
                        {
                            shade.startNewSubPath (r.getRight(), r.getY());
                            shade.lineTo (handleX, r.getY());
                            shade.lineTo (r.getRight(), r.getBottom());
                        }
                        shade.closeSubPath();
                        g.setColour (juce::Colours::black.withAlpha (0.35f));
                        g.fillPath (shade);
                        g.setColour (ui::Colours::text.withAlpha (0.6f));
                        g.strokePath (shade, juce::PathStrokeType (1.0f));
                    }
                    if (primary)
                    {
                        g.setColour (ui::Colours::amber);
                        g.fillRect (juce::Rectangle<float> (7.0f, 7.0f).withCentre ({ juce::jlimit (r.getX() + 4.0f, r.getRight() - 4.0f, handleX), r.getY() + 4.0f }));
                    }
                };
                drawFade (true);
                drawFade (false);

                g.setColour (selected ? ui::Colours::amber : trackColour.brighter (0.2f));
                g.drawRoundedRectangle (r, 5.0f, selected ? 2.0f : 1.0f);

                g.setColour (ui::Colours::text.withAlpha (0.85f));
                g.setFont (ui::makeFont (11.5f));
                auto label = track.isMastered() ? u ("Masterizada (menú de la pista > Descongelar: vuelve a sus tomas y pedales)")
                           : frozen ? u ("Congelada: suena ya calculada (menú de la pista: descongelar)") : clip->file.getFileNameWithoutExtension();
                if (std::abs (tc.gainDb) > 0.05f)
                    label << "   " << (tc.gainDb > 0.0f ? "+" : "") << juce::String (tc.gainDb, 1).replaceCharacter ('.', ',') << " dB";
                g.drawText (label, r.reduced (8.0f, 2.0f).removeFromTop (14.0f).toNearestInt(), juce::Justification::centredLeft, true);
                if (! frozen)
                    paintBadges (g, tc, r);

                // Otras tomas debajo de este trozo: se pueden elegir con el botón derecho
                const auto under = studio::clipsAt (shown, tc.start + tc.length / 2);
                if (under.size() > 1 && under.front() == static_cast<int> (k))
                {
                    const auto badge = r.reduced (6.0f, 4.0f).removeFromBottom (14.0f).removeFromRight (70.0f);
                    g.setColour (ui::Colours::brass.withAlpha (0.85f));
                    g.setFont (ui::makeFont (11.0f, true));
                    g.drawText (juce::String (static_cast<int> (under.size())) + u (" tomas"), badge.toNearestInt(), juce::Justification::centredRight);
                }
            }
            g.restoreState();
        }

        /** Abajo a la izquierda: si va en un grupo y si lleva pedales propios. */
        void paintBadges (juce::Graphics& g, const studio::TrackClip& tc, juce::Rectangle<float> r)
        {
            auto line = r.reduced (6.0f, 4.0f).removeFromBottom (13.0f);
            if (tc.group != 0 && line.getWidth() > 14.0f)
            {
                const auto mark = line.removeFromLeft (13.0f).withSizeKeepingCentre (12.0f, 7.0f);
                g.setColour (groupColour (tc.group));
                g.drawRoundedRectangle (mark.withWidth (7.5f), 3.0f, 1.4f);
                g.drawRoundedRectangle (mark.withTrimmedLeft (4.5f), 3.0f, 1.4f);
                line.removeFromLeft (4.0f);
            }
            if (const auto at = owner.studio.findClip (tc.uid); tc.fx != 0 && at.track >= 0 && line.getWidth() > 20.0f)
                if (const auto* chain = owner.studio.getClipChain (at.track, at.clip); chain != nullptr && chain->size() > 0)
                {
                    const auto mark = line.removeFromLeft (20.0f);
                    g.setColour (ui::Colours::brass);
                    g.fillRoundedRectangle (mark, 3.0f);
                    g.setColour (ui::Colours::textOnBrass);
                    g.setFont (ui::makeFont (10.0f, true));
                    g.drawText ("FX", mark, juce::Justification::centred);
                }
        }

        /** Si se están llevando tomas a otra pista, dónde caerían en esta. */
        void paintIncoming (juce::Graphics& g)
        {
            const auto& drag = owner.clipDrag;
            const int from = index - drag.trackDelta;
            if (! drag.active || (drag.trackDelta == 0 && ! drag.copy) || ! juce::isPositiveAndBelow (from, owner.studio.getNumTracks()))
                return;
            g.saveState();
            g.reduceClipRegion (getLocalBounds().withTrimmedLeft (headerWidth));
            for (auto c : owner.studio.getTrack (from).clips)
                if (owner.isClipSelected (c.uid))
                {
                    c.start += drag.delta;
                    g.setColour (ui::Colours::amber.withAlpha (0.25f));
                    g.fillRoundedRectangle (clipRect (c), 5.0f);
                    g.setColour (ui::Colours::amber);
                    g.drawRoundedRectangle (clipRect (c), 5.0f, 1.5f);
                }
            g.restoreState();
        }

        int indent() const { return std::min (4, owner.studio.folderDepth (index)) * 12; }
        /** El triángulo que abre y cierra una carpeta. */
        juce::Rectangle<int> foldArea() const { return { indent() + 10, 8, 18, 24 }; }
        /** Suena con un instrumento: el suyo (MIDI) o el de la página Instrumentos. */
        bool hasInstrument() const
        {
            const auto& t = owner.studio.getTrack (index);
            return t.isMidi() || t.source == studio::TrackSource::instrument;
        }
        /** Lo que decide qué controles hay y dónde. */
        int layoutNow() const
        {
            const auto& t = owner.studio.getTrack (index);
            return indent() * 16 + (hasInstrument() ? 8 : 0) + (owner.studio.isParent (index) ? 4 : 0) + (t.isControl() ? 2 : t.isBus() ? 1 : 0);
        }

        void resized() override
        {
            const bool known = index < owner.studio.getNumTracks();
            const bool bus = known && ! owner.studio.getTrack (index).takesClips(), control = known && owner.studio.getTrack (index).isControl();
            const bool compact = isCompact();
            shownLayout = known ? layoutNow() : -1;
            arm.setVisible (! bus);
            for (auto* c : std::initializer_list<juce::Component*> { &monitor, &source })
                c->setVisible (! bus && ! compact);
            instrument.setVisible (known && hasInstrument() && ! compact);
            for (auto* c : std::initializer_list<juce::Component*> { &automation, &volume })
                c->setVisible (! compact);
            for (auto* c : std::initializer_list<juce::Component*> { &fx, &route, &pan })       // por una carpeta o un VCA no pasa sonido
                c->setVisible (! compact && ! control);

            auto area = getLocalBounds().removeFromLeft (headerWidth).withTrimmedLeft (known ? indent() : 0).reduced (14, 8).withTrimmedRight (14);
            auto line1 = area.removeFromTop (24);
            if (known && owner.studio.isParent (index))
                line1.removeFromLeft (16);
            menuButton.setBounds (line1.removeFromRight (26));
            line1.removeFromRight (4);
            if (compact)
            {
                // En una línea: nombre, grabar, silencio y solo. El resto, en el menú o con la pista más alta
                for (auto* b : { &solo, &mute })
                    b->setBounds (line1.removeFromRight (32).reduced (1, 0));
                if (! bus)
                    arm.setBounds (line1.removeFromRight (32).reduced (1, 0));
                name.setBounds (line1);
                return;
            }
            if (! bus)
            {
                source.setBounds (line1.removeFromRight (124));
                line1.removeFromRight (4);
            }
            name.setBounds (line1);

            area.removeFromTop (5);
            auto line2 = area.removeFromTop (24);
            std::vector<juce::Button*> buttons { &mute, &solo, &automation };
            if (! control)
                buttons = { &mute, &solo, &fx, &automation, &route };
            if (! bus)
                buttons.insert (buttons.begin(), { &arm, &monitor });
            const int count = static_cast<int> (buttons.size());
            for (int i = 0; i < count; ++i)
                buttons[static_cast<size_t> (i)]->setBounds (line2.removeFromLeft (line2.getWidth() / (count - i)).reduced (1, 0));

            area.removeFromTop (3);
            auto line3 = area.removeFromTop (28);
            if (! control)
                pan.setBounds (line3.removeFromRight (30));
            if (instrument.isVisible())
            {
                instrument.setBounds (line3.removeFromLeft (line3.getWidth() * 11 / 20).reduced (1, 2));
                line3.removeFromLeft (4);
            }
            volume.setBounds (line3.reduced (0, 2));
        }

        bool isCompact() const { return getHeight() < 84; }
        /** Borde de abajo de la cabecera: se arrastra para cambiar la altura. */
        bool onHeightEdge (juce::Point<int> p) const { return p.x < headerWidth && p.y >= getHeight() - 7; }

        // --- Ratón -----------------------------------------------------------------------------
        enum class DragMode { none, move, trimStart, trimEnd, stretch, fadeIn, fadeOut };

        int clipAt (juce::Point<int> p) const
        {
            const auto& track = owner.studio.getTrack (index);
            if (track.isFrozen())
                return -1;              // no se edita: el menú es el del hueco
            for (int k = static_cast<int> (track.clips.size()) - 1; k >= 0; --k)
            {
                const auto r = clipRect (shownClip (k));
                if (p.x >= r.getX() - 3.0f && p.x <= r.getRight() + 3.0f)
                    return k;
            }
            return -1;
        }

        DragMode modeAt (int k, juce::Point<int> p) const
        {
            if (k < 0)
                return DragMode::none;
            const auto tc = shownClip (k);
            const auto r = clipRect (tc);
            const bool selected = owner.selectedTrack == index && owner.selectedClip == k;      // la principal
            const float x = static_cast<float> (p.x);
            const auto clip = owner.studio.getClip (tc.clipId);
            const bool midiClip = clip != nullptr && clip->isMidi();
            // Asas de fundido (arriba), solo en la toma seleccionada (las tomas MIDI no tienen fundidos)
            if (selected && ! midiClip && p.y < r.getY() + 14.0f)
            {
                const float inX = r.getX() + std::min (samplesToPixels (tc.fadeIn), r.getWidth());
                const float outX = r.getRight() - std::min (samplesToPixels (tc.fadeOut), r.getWidth());
                if (std::abs (x - inX) <= 7.0f)
                    return DragMode::fadeIn;
                if (std::abs (x - outX) <= 7.0f)
                    return DragMode::fadeOut;
            }
            if (r.getWidth() > 20.0f && x <= r.getX() + 6.0f)
                return DragMode::trimStart;
            if (r.getWidth() > 20.0f && x >= r.getRight() - 6.0f)
                return DragMode::trimEnd;
            return DragMode::move;
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            if (e.eventComponent != this)
                return;                 // el nombre: ya lo hace él
            if (onHeightEdge (e.getPosition()))
            {
                setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
                return;
            }
            if (e.x < headerWidth || owner.studio.isRecording())
            {
                setMouseCursor (juce::MouseCursor::NormalCursor);
                return;
            }
            switch (owner.tool)
            {
                case Tool::range: setMouseCursor (juce::MouseCursor::IBeamCursor); return;
                case Tool::split:
                case Tool::erase: setMouseCursor (clipAt (e.getPosition()) >= 0 ? juce::MouseCursor::CrosshairCursor : juce::MouseCursor::NormalCursor); return;
                case Tool::paint: setMouseCursor (juce::MouseCursor::CrosshairCursor); return;
                case Tool::arrow: break;
            }
            switch (modeAt (clipAt (e.getPosition()), e.getPosition()))
            {
                case DragMode::trimStart:
                case DragMode::stretch:
                case DragMode::trimEnd:   setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); break;
                case DragMode::fadeIn:
                case DragMode::fadeOut:   setMouseCursor (juce::MouseCursor::PointingHandCursor); break;
                case DragMode::move:      setMouseCursor (juce::MouseCursor::DraggingHandCursor); break;
                case DragMode::none:      setMouseCursor (juce::MouseCursor::NormalCursor); break;
            }
        }

        void pressHeader (const juce::MouseEvent& e)
        {
            owner.grabKeyboardFocus();
            headerPressed = selectOnUp = false;
            if (owner.studio.isParent (index) && foldArea().contains (e.getPosition()) && ! e.mods.isPopupMenu())
                owner.toggleFolder (index);
            else if (! e.mods.isPopupMenu())
            {
                headerPressed = true;           // si se arrastra, se mueve la pista
                // Pulsar una de varias elegidas no las suelta hasta saber que no se van a arrastrar
                if (owner.selectedTracks.size() > 1 && owner.isTrackSelected (index) && ! e.mods.isCommandDown() && ! e.mods.isShiftDown())
                    selectOnUp = true;
                else
                    owner.selectTracksWith (index, e.mods);
            }
            else
            {
                if (! owner.isTrackSelected (index))
                    owner.selectTrack (index);
                owner.showTrackMenu (index);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.eventComponent != this)
            {
                if (! name.isBeingEdited())
                    pressHeader (e.getEventRelativeTo (this));
                return;
            }
            owner.grabKeyboardFocus();
            if (onHeightEdge (e.getPosition()) && ! e.mods.isPopupMenu())
            {
                resizingFrom = getHeight();
                return;
            }
            if (e.x < headerWidth)
            {
                pressHeader (e);
                return;
            }

            const int k = clipAt (e.getPosition());
            const auto clickPosition = owner.secondsToSamples (std::max (0.0, owner.xToSeconds (e.x - headerWidth)));
            // Botón derecho dentro de un tramo seleccionado: el menú de edición del tramo
            const auto& sel = owner.selection;
            if (e.mods.isPopupMenu() && sel.active && index >= sel.firstTrack && index <= sel.lastTrack
                && clickPosition >= sel.from && clickPosition < sel.to)
            {
                owner.showEditMenu (clickPosition);
                return;
            }
            if (! e.mods.isPopupMenu() && ! owner.studio.isRecording() && useTool (e, k, clickPosition))
                return;
            // El modo se decide antes de seleccionar (las asas de fundido son de la toma ya seleccionada)
            const auto mode = modeAt (k, e.getPosition());
            const bool already = k >= 0 && owner.isClipSelected (owner.studio.getTrack (index).clips[static_cast<size_t> (k)].uid);
            const bool free = ! e.mods.isPopupMenu() && ! e.mods.isAltDown() && owner.tool != Tool::range;
            onClick = OnClick::nothing;
            justAdded = false;
            anchor = owner.primaryClip;
            if (free && k >= 0 && e.mods.isCommandDown())
            {
                if (already)
                {
                    owner.focusClip (index, k);
                    onClick = OnClick::remove;      // al soltar, si no se arrastra
                }
                else
                {
                    owner.toggleClip (index, k);
                    justAdded = true;
                }
            }
            else if (already && (owner.selectedClips.size() > 1 || e.mods.isPopupMenu()))
            {
                owner.focusClip (index, k);
                if (free)
                    onClick = e.mods.isShiftDown() ? OnClick::extend : OnClick::onlyThis;
            }
            else
            {
                owner.selectClip (index, k);
                if (free && k >= 0 && e.mods.isShiftDown() && anchor != 0)
                    onClick = OnClick::extend;
            }

            if (e.mods.isPopupMenu())
            {
                if (k >= 0 && owner.selectedClips.size() > 1)
                {
                    juce::Component::SafePointer<TrackRow> safe (this);
                    owner.showClipsMenu (clickPosition, [safe, clickPosition, uid = owner.primaryClip]
                    {
                        if (safe != nullptr)
                            if (const auto at = safe->owner.studio.findClip (uid); at.track == safe->index)
                                safe->showClipMenu (at.clip, clickPosition);
                    });
                }
                else if (k >= 0)
                    showClipMenu (k, clickPosition);
                else
                    owner.showEditMenu (clickPosition);
                return;
            }

            // Arrastrar en un hueco (o con Alt encima de una toma): seleccionar un tramo
            if ((k < 0 || e.mods.isAltDown() || owner.tool == Tool::range) && ! owner.studio.isRecording())
            {
                selectingRange = true;
                rangeAnchor = owner.snapSamples (owner.xToSeconds (e.x - headerWidth), e.mods.isShiftDown());
                owner.clearSelection();
                if (k >= 0)
                    owner.selectClip (index, -1);
                return;
            }
            owner.clearSelection();

            if (k >= 0 && ! owner.studio.isRecording())
            {
                dragClip = k;
                dragMode = mode;
                original = owner.studio.getTrack (index).clips[static_cast<size_t> (k)];
                preview = original;
                // Con Ctrl, el borde derecho estira el audio en vez de recortarlo
                if (const auto data = owner.studio.getClip (original.clipId); mode == DragMode::trimEnd && e.mods.isCommandDown() && data != nullptr && ! data->isMidi())
                    dragMode = DragMode::stretch;
            }
        }

        /** Tijera, goma y lápiz. false: que siga como la flecha (o el tramo). */
        bool useTool (const juce::MouseEvent& e, int k, std::int64_t at)
        {
            auto& st = owner.studio;
            switch (owner.tool)
            {
                case Tool::arrow:
                case Tool::range:
                    return false;
                case Tool::split:
                    owner.clearSelection();
                    if (k >= 0)
                    {
                        owner.selectClip (index, k);
                        const auto cut = owner.snapSamples (owner.samplesToSeconds (at), e.mods.isShiftDown());
                        if (! st.splitClip (index, k, cut))
                            st.splitClip (index, k, at);         // la rejilla cae fuera de la toma: justo donde se ha pulsado
                    }
                    return true;
                case Tool::erase:
                    owner.clearSelection();
                    if (k >= 0)
                    {
                        owner.selectClip (index, k);
                        owner.deleteSelection();
                    }
                    return true;
                case Tool::paint:
                {
                    const auto& track = st.getTrack (index);
                    if (k >= 0 || ! track.isMidi() || track.isFrozen())
                        return false;
                    owner.clearSelection();
                    owner.selectTrack (index);
                    const auto& map = st.getTempoMap();
                    paintFrom = map.sampleAtBeat (map.floorBeat (map.beatAtSeconds (owner.samplesToSeconds (at)), 0.0), owner.sampleRate());
                    paintTo = paintFrom;
                    paintTowards (at);
                    painting = true;
                    repaint();
                    return true;
                }
            }
            return false;
        }

        /** El lápiz pinta compases enteros. */
        void paintTowards (std::int64_t at)
        {
            const auto& map = owner.studio.getTempoMap();
            const double bar = std::ceil (map.fractionalBar (map.beatAt (std::max (at, paintFrom + 1), owner.sampleRate())) - 1.0e-6);
            const double first = map.fractionalBar (map.beatAt (paintFrom, owner.sampleRate()));
            paintTo = map.sampleAtBeat (map.beatOfFractionalBar (std::max (bar, std::round (first) + 1.0)), owner.sampleRate());
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            // Ctrl + rueda: acercar donde está el ratón. Mayús + rueda: a los lados. Sola: arriba y abajo
            if (e.mods.isCommandDown())
                owner.zoomAround (owner.xToSeconds (std::max (headerWidth, e.x) - headerWidth), owner.pxPerSecond * std::pow (2.0, w.deltaY * 1.6));
            else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
                owner.scrollBarMoved (nullptr, std::max (0.0, owner.viewStart - (w.deltaY + w.deltaX) * 200.0 / owner.pxPerSecond));
            else
                juce::Component::mouseWheelMove (e, w);
        }

        /** Hasta dónde puede llegar la toma que se recorta: una MIDI se alarga lo que haga falta. */
        std::int64_t sourceLength() const
        {
            const auto data = owner.studio.getClip (original.clipId);
            return data != nullptr && data->isMidi() ? std::int64_t { 1 } << 50 : owner.studio.getClipSourceLength (original.clipId);
        }

        std::int64_t snapped (double seconds, bool free) const
        {
            return owner.snapSamples (seconds, free);
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (e.eventComponent != this)
                return;                 // el nombre: ya lo hace él
            if (onHeightEdge (e.getPosition()))
            {
                resizingFrom = 0;
                owner.setTrackHeight (index, 0, e.mods.isAltDown());
                return;
            }
            if (e.x < headerWidth || owner.studio.isRecording() || ! owner.studio.getTrack (index).isMidi() || owner.studio.getTrack (index).isFrozen())
                return;
            const int k = clipAt (e.getPosition());
            if (k >= 0)
            {
                owner.openPianoRoll (index, k);
                return;
            }
            // Hueco de una pista MIDI: toma vacía para escribir notas
            const auto& map = owner.studio.getTempoMap();
            const double beat = map.beatAtSeconds (std::max (0.0, owner.xToSeconds (e.x - headerWidth)));
            owner.newMidiClip (index, map.sampleAtBeat (map.floorBeat (beat, 0.0), owner.sampleRate()));
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (headerPressed && e.getDistanceFromDragStart() > 6)
            {
                headerPressed = selectOnUp = false;
                owner.dragTracks (index, *this);
                return;
            }
            if (e.eventComponent != this)
                return;                 // el nombre: ya lo hace él
            if (resizingFrom > 0)
            {
                // Desde la pantalla: con Alt (todas a la vez), la propia fila se va moviendo
                owner.setTrackHeight (index, resizingFrom + e.getScreenY() - e.getMouseDownScreenY(), e.mods.isAltDown());
                return;
            }
            if (painting)
            {
                paintTowards (owner.secondsToSamples (std::max (0.0, owner.xToSeconds (e.x - headerWidth))));
                repaint();
                return;
            }
            if (selectingRange)
            {
                if (e.getDistanceFromDragStart() < 3)
                    return;
                const auto at = owner.snapSamples (owner.xToSeconds (e.x - headerWidth), e.mods.isShiftDown());
                int other = owner.trackIndexAtScreen (e.getScreenPosition());
                if (other < 0)
                    other = index;
                owner.setSelection (std::min (index, other), std::max (index, other), std::min (rangeAnchor, at), std::max (rangeAnchor, at));
                return;
            }
            if (dragClip < 0 || dragMode == DragMode::none || e.getDistanceFromDragStart() < 3)
                return;
            // Ctrl y arrastrar una que no estaba elegida: se copia esa, no también las de antes
            if (! dragging && dragMode == DragMode::move && std::exchange (justAdded, false))
                owner.selectClip (index, dragClip);
            dragging = true;
            const double sr = owner.sampleRate();
            const double dx = e.getDistanceFromDragStartX() / owner.pxPerSecond;
            const auto deltaSamples = static_cast<std::int64_t> (std::llround (dx * sr));
            const bool free = e.mods.isShiftDown();

            switch (dragMode)
            {
                case DragMode::move:
                    preview = original;
                    preview.start = snapped (static_cast<double> (original.start) / sr + dx, free);
                    owner.dragClips (preview.start - original.start, owner.trackIndexAtScreen (e.getScreenPosition()) - index, e.mods.isCommandDown());
                    preview.start = original.start + (owner.clipDrag.trackDelta == 0 ? owner.clipDrag.delta : 0);
                    break;
                case DragMode::trimStart:
                    preview = studio::trimStart (original, snapped (static_cast<double> (original.start) / sr + dx, free));
                    break;
                case DragMode::trimEnd:
                    preview = studio::trimEnd (original, snapped (static_cast<double> (original.end()) / sr + dx, free),
                                               sourceLength());
                    break;
                case DragMode::stretch:
                {
                    const auto length = static_cast<double> (original.length);
                    const auto wanted = static_cast<double> (snapped (static_cast<double> (original.end()) / sr + dx, free) - original.start);
                    preview = original;
                    preview.length = static_cast<std::int64_t> (std::clamp (wanted, length * studio::minStretchRatio, length * studio::maxStretchRatio));
                    break;
                }
                case DragMode::fadeIn:
                    preview = original;
                    preview.fadeIn = std::max<std::int64_t> (0, original.fadeIn + deltaSamples);
                    preview = studio::clampFades (preview);
                    break;
                case DragMode::fadeOut:
                    preview = original;
                    preview.fadeOut = std::max<std::int64_t> (0, original.fadeOut - deltaSamples);
                    preview = studio::clampFades (preview);
                    break;
                case DragMode::none:
                    break;
            }
            repaint();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            headerPressed = false;
            if (std::exchange (selectOnUp, false))
                owner.selectTrack (index);
            if (e.eventComponent != this)
                return;                 // el nombre: ya lo hace él
            if (std::exchange (resizingFrom, 0) > 0)
                return;
            if (std::exchange (painting, false))
            {
                if (const int made = owner.studio.addMidiClip (index, paintFrom, paintTo - paintFrom); made >= 0)
                    owner.selectClip (index, made);
                repaint();
                return;
            }
            if (selectingRange)
            {
                selectingRange = false;
                // Un clic sin arrastrar: cursor a ese punto
                if (e.getDistanceFromDragStart() < 3 && ! owner.studio.isRecording())
                    owner.studio.locate (owner.snapSamples (owner.xToSeconds (e.x - headerWidth), e.mods.isShiftDown()));
                return;
            }
            if (! dragging && dragClip >= 0)
            {
                switch (std::exchange (onClick, OnClick::nothing))
                {
                    case OnClick::remove:   owner.toggleClip (index, dragClip); break;
                    case OnClick::extend:   owner.extendClips (anchor, index, dragClip); break;
                    case OnClick::onlyThis: owner.selectClip (index, dragClip); break;
                    case OnClick::nothing:  break;
                }
                if (! e.mods.isAnyModifierKeyDown())
                    owner.followInEditor (index, dragClip);
            }
            if (dragging && dragMode == DragMode::move)
            {
                const auto drag = std::exchange (owner.clipDrag, {});
                if (drag.active && drag.copy)
                    owner.dropCopies (drag);
                else if (drag.active)
                    owner.studio.moveClips (owner.selectedClips, drag.delta, drag.trackDelta, owner.ripple);
                owner.syncClipSelection();
            }
            else if (dragging && dragClip >= 0 && ! (preview == original))
            {
                if (dragMode == DragMode::stretch)
                {
                    owner.stretchClip (index, dragClip, static_cast<double> (preview.length) / static_cast<double> (original.length), 0.0);
                }
                else
                {
                    const auto description = dragMode == DragMode::trimStart || dragMode == DragMode::trimEnd ? u ("Recortar toma")
                                                                                                             : u ("Fundido");
                    if (owner.ripple != Ripple::off && (dragMode == DragMode::trimStart || dragMode == DragMode::trimEnd))
                        owner.studio.rippleTrim (index, dragClip, preview, owner.ripple, description);
                    else
                        owner.studio.setClipEdit (index, dragClip, preview, description);
                    owner.syncClipSelection();
                }
            }
            dragging = false;
            dragClip = -1;
            dragMode = DragMode::none;
            repaint();
        }

        /** Menú de una toma: dividir, borrar, ganancia, fundidos y elegir otra toma para este trozo. */
        void showClipMenu (int k, std::int64_t clickPosition)
        {
            auto& st = owner.studio;
            if (st.isRecording())
                return;
            const auto& track = st.getTrack (index);
            const auto tc = track.clips[static_cast<size_t> (k)];
            const double sr = owner.sampleRate();
            const auto cursorPos = st.getPosition();
            if (const auto data = st.getClip (tc.clipId); data != nullptr && data->isMidi())
            {
                showMidiClipMenu (k, clickPosition);
                return;
            }

            juce::PopupMenu m;
            m.addItem (1, u ("Dividir aquí"), clickPosition - tc.start >= studio::minClipLength && tc.end() - clickPosition >= studio::minClipLength);
            m.addItem (2, owner.withKey ("Dividir en el cursor (S)", StudioCommand::split), cursorPos - tc.start >= studio::minClipLength && tc.end() - cursorPos >= studio::minClipLength);
            m.addItem (3, owner.withKey ("Eliminar toma (Supr)", StudioCommand::remove));
            m.addSeparator();
            m.addItem (40, owner.withKey ("Copiar (Ctrl+C)", StudioCommand::copy));
            m.addItem (41, owner.withKey ("Cortar (Ctrl+X)", StudioCommand::cut));
            m.addItem (42, owner.withKey ("Duplicar detrás (Ctrl+D)", StudioCommand::duplicate));
            m.addItem (43, owner.withKey ("Pegar en el cursor (Ctrl+V)", StudioCommand::paste), ! st.getClipboard().isEmpty());
            juce::PopupMenu moveTo;
            for (int t = 0; t < st.getNumTracks(); ++t)
                if (st.getTrack (t).takesClips())
                    moveTo.addItem (firstMoveItem + t, st.getTrack (t).name, t != index && ! st.getTrack (t).isMidi());
            m.addSubMenu (u ("Mover a la pista"), moveTo, st.getNumTracks() > 1);
            m.addSeparator();
            m.addItem (44, u ("Normalizar (pico a -1 dB)"));
            m.addItem (45, u ("Dar la vuelta (al revés)"));
            m.addItem (47, u ("Estirar o transponer..."));
            m.addItem (51, u ("Audio elástico y cuantizar..."));
            m.addItem (48, u ("Quitar silencios..."));
            m.addItem (4, u ("Afinar a mano..."));
            m.addItem (50, u ("Rehacer un trozo con IA..."), tc.length >= static_cast<std::int64_t> (generation::shortestMusic * sr));
            if (const auto data = st.getClip (tc.clipId); data != nullptr && singing::vocalSidecar (data->file).existsAsFile())
                m.addItem (46, u ("Cambiar la letra y volver a cantar..."));

            juce::PopupMenu gainMenu;
            const float gains[] { 6.0f, 3.0f, 0.0f, -3.0f, -6.0f, -12.0f };
            for (int i = 0; i < 6; ++i)
                gainMenu.addItem (10 + i, (gains[i] > 0.0f ? "+" : "") + juce::String (static_cast<int> (gains[i])) + " dB", true,
                                  std::abs (tc.gainDb - gains[i]) < 0.05f);
            m.addSubMenu (u ("Volumen de la toma"), gainMenu);

            juce::PopupMenu fades;
            fades.addItem (20, u ("Fundido de entrada suave (0,5 s)"));
            fades.addItem (21, u ("Fundido de salida suave (1 s)"));
            fades.addItem (22, u ("Fundidos cortos, sin chasquidos (10 ms)"));
            fades.addItem (23, u ("Quitar fundidos"), tc.fadeIn > 0 || tc.fadeOut > 0);
            m.addSubMenu (u ("Fundidos"), fades);

            // Comping: otras tomas que tienen audio en este punto
            const auto segments = studio::resolveOverlaps (studio::placementsOf (track.clips));
            std::int64_t segFrom = tc.start, segTo = tc.end();
            for (const auto& seg : segments)
                if (clickPosition >= seg.start && clickPosition < seg.start + seg.length)
                {
                    segFrom = seg.start;
                    segTo = seg.start + seg.length;
                }
            const auto under = studio::clipsAt (track.clips, clickPosition);
            const bool loopHere = st.isLoopEnabled() && st.getLoopEnd() > st.getLoopStart()
                                  && clickPosition >= st.getLoopStart() && clickPosition < st.getLoopEnd();
            juce::PopupMenu takes;
            int takeNumber = 0;
            for (auto it = under.rbegin(); it != under.rend(); ++it)
            {
                ++takeNumber;
                const int i = *it;
                const auto clip = st.getClip (track.clips[static_cast<size_t> (i)].clipId);
                const auto takeName = (clip != nullptr ? clip->file.getFileNameWithoutExtension() : juce::String ("?"));
                const bool sounding = ! under.empty() && i == under.front();
                juce::PopupMenu one;
                one.addItem (100 + i, u ("Que suene en este trozo (") + juce::String (static_cast<double> (segTo - segFrom) / sr, 1).replaceCharacter ('.', ',') + " s)", ! sounding);
                if (loopHere)
                    one.addItem (300 + i, u ("Que suene en todo el bucle"));
                one.addItem (500 + i, u ("Que suene entera"));
                takes.addSubMenu (u ("Toma ") + juce::String (takeNumber) + ": " + takeName + (sounding ? u ("  (suena)") : juce::String()), one);
            }
            if (under.size() > 1)
                m.addSubMenu (u ("Elegir toma para este trozo"), takes);
            else
                m.addItem (99, u ("Elegir toma: aquí solo hay una (graba otra pasada encima)"), false);
            juce::PopupMenu laneMenu;
            owner.addLaneItems (laneMenu, index);
            m.addSubMenu (u ("Carriles de tomas"), laneMenu);
            m.addSeparator();
            owner.addClipEffectItems (m, index, k);
            if (tc.group != 0)
                m.addItem (49, owner.withKey ("Desagrupar tomas (Ctrl+Mayús+G)", StudioCommand::ungroup));

            juce::Component::SafePointer<TrackRow> safe (this);
            const int trackIndex = index;
            m.showMenuAsync (juce::PopupMenu::Options(), [safe, trackIndex, k, tc, clickPosition, cursorPos, segFrom, segTo, sr] (int r)
            {
                if (safe == nullptr || r <= 0)
                    return;
                auto& s = safe->owner.studio;
                auto edited = tc;
                if (r == 1)        s.splitClip (trackIndex, k, clickPosition);
                else if (r == 2)   s.splitClip (trackIndex, k, cursorPos);
                else if (r == 3)   s.deleteClips ({ tc.uid }, safe->owner.ripple);
                else if (r == 49)  { s.ungroupClips ({ tc.uid }); safe->owner.selectClip (trackIndex, k); }
                else if (r == 4)   safe->owner.openPitchEditor (trackIndex, k);
                else if (r == 46)  safe->owner.openSingPanel (trackIndex, k);
                else if (r == 47)  safe->owner.openStretchPanel (trackIndex, k);
                else if (r == 48)  safe->owner.openStripPanel (trackIndex, k);
                else if (r == 51)  safe->owner.openElasticEditor (trackIndex, k);
                else if (r == 50)  safe->owner.openMusicPanel (trackIndex, k, true);
                else if (r == 40)  safe->owner.copySelection();
                else if (r == 41)  safe->owner.cutSelection();
                else if (r == 42)  safe->owner.duplicateSelection();
                else if (r == 43)  safe->owner.pasteAtCursor();
                else if (r == 44)  s.normalizeClip (trackIndex, k);
                else if (r == 45)
                {
                    if (const auto error = s.reverseClip (trackIndex, k); error.isNotEmpty())
                        safe->owner.showWarnings ({ error });
                }
                else if (r >= firstMoveItem && r < firstMoveItem + studio::StudioEngine::maxTracks)
                {
                    const int target = r - firstMoveItem;
                    const int newIndex = static_cast<int> (s.getTrack (target).clips.size());
                    if (s.moveClipToTrack (trackIndex, k, target, tc.start))
                        safe->owner.selectClip (target, newIndex);
                }
                else if (r >= 10 && r < 16)
                {
                    const float choices[] { 6.0f, 3.0f, 0.0f, -3.0f, -6.0f, -12.0f };
                    edited.gainDb = choices[r - 10];
                    s.setClipEdit (trackIndex, k, edited, u ("Volumen de la toma"));
                }
                else if (r >= 20 && r <= 23)
                {
                    if (r == 20)      edited.fadeIn = static_cast<std::int64_t> (0.5 * sr);
                    else if (r == 21) edited.fadeOut = static_cast<std::int64_t> (1.0 * sr);
                    else if (r == 22) edited.fadeIn = edited.fadeOut = static_cast<std::int64_t> (0.01 * sr);
                    else              edited.fadeIn = edited.fadeOut = 0;
                    s.setClipEdit (trackIndex, k, edited, u ("Fundido"));
                }
                else if (r >= 100 && r < 300)  s.useTakeForRange (trackIndex, r - 100, segFrom, segTo);
                else if (r >= 300 && r < 500)  s.useTakeForRange (trackIndex, r - 300, s.getLoopStart(), s.getLoopEnd());
                else if (r >= 500)             s.useTakeForRange (trackIndex, r - 500, 0, std::numeric_limits<std::int64_t>::max() / 4);
            });
        }

        /** Menú de una toma MIDI. */
        void showMidiClipMenu (int k, std::int64_t clickPosition)
        {
            auto& st = owner.studio;
            const auto tc = st.getTrack (index).clips[static_cast<size_t> (k)];
            const auto cursorPos = st.getPosition();
            juce::PopupMenu m;
            m.addItem (1, u ("Editar notas (piano roll)..."));
            m.addItem (6, u ("Cantar con letra..."), ! st.isDrumTrack (index));
            m.addSeparator();
            m.addItem (2, u ("Dividir aquí"), clickPosition - tc.start >= studio::minClipLength && tc.end() - clickPosition >= studio::minClipLength);
            m.addItem (3, owner.withKey ("Dividir en el cursor (S)", StudioCommand::split), cursorPos - tc.start >= studio::minClipLength && tc.end() - cursorPos >= studio::minClipLength);
            m.addItem (4, owner.withKey ("Eliminar toma (Supr)", StudioCommand::remove));
            m.addSeparator();
            m.addItem (40, owner.withKey ("Copiar (Ctrl+C)", StudioCommand::copy));
            m.addItem (41, owner.withKey ("Cortar (Ctrl+X)", StudioCommand::cut));
            m.addItem (42, owner.withKey ("Duplicar detrás (Ctrl+D)", StudioCommand::duplicate));
            m.addItem (43, owner.withKey ("Pegar en el cursor (Ctrl+V)", StudioCommand::paste), ! st.getClipboard().isEmpty());
            juce::PopupMenu moveTo;
            for (int t = 0; t < st.getNumTracks(); ++t)
                moveTo.addItem (firstMoveItem + t, st.getTrack (t).name, t != index && st.getTrack (t).isMidi());
            m.addSubMenu (u ("Mover a la pista MIDI"), moveTo, st.getNumTracks() > 1);
            m.addSeparator();
            juce::PopupMenu strength;
            const float gains[] { 6.0f, 3.0f, 0.0f, -3.0f, -6.0f, -12.0f };
            for (int i = 0; i < 6; ++i)
                strength.addItem (10 + i, (gains[i] > 0.0f ? "+" : "") + juce::String (static_cast<int> (gains[i])) + " dB", true,
                                  std::abs (tc.gainDb - gains[i]) < 0.05f);
            m.addSubMenu (u ("Fuerza de las notas"), strength);
            juce::PopupMenu laneMenu;
            owner.addLaneItems (laneMenu, index);
            m.addSubMenu (u ("Carriles de tomas"), laneMenu);
            if (tc.group != 0)
                m.addItem (49, owner.withKey ("Desagrupar tomas (Ctrl+Mayús+G)", StudioCommand::ungroup));
            m.addItem (5, u ("Exportar a MIDI (.mid)..."));

            juce::Component::SafePointer<TrackRow> safe (this);
            const int trackIndex = index;
            m.showMenuAsync (juce::PopupMenu::Options(), [safe, trackIndex, k, tc, clickPosition, cursorPos] (int r)
            {
                if (safe == nullptr || r <= 0)
                    return;
                auto& s = safe->owner.studio;
                if (r == 1)        safe->owner.openPianoRoll (trackIndex, k);
                else if (r == 2)   s.splitClip (trackIndex, k, clickPosition);
                else if (r == 3)   s.splitClip (trackIndex, k, cursorPos);
                else if (r == 4)   s.deleteClips ({ tc.uid }, safe->owner.ripple);
                else if (r == 49)  { s.ungroupClips ({ tc.uid }); safe->owner.selectClip (trackIndex, k); }
                else if (r == 5)   safe->owner.exportClipMidi (trackIndex, k);
                else if (r == 6)   safe->owner.openSingPanel (trackIndex, k);
                else if (r == 40)  safe->owner.copySelection();
                else if (r == 41)  safe->owner.cutSelection();
                else if (r == 42)  safe->owner.duplicateSelection();
                else if (r == 43)  safe->owner.pasteAtCursor();
                else if (r >= 10 && r < 16)
                {
                    const float choices[] { 6.0f, 3.0f, 0.0f, -3.0f, -6.0f, -12.0f };
                    auto edited = tc;
                    edited.gainDb = choices[r - 10];
                    s.setClipEdit (trackIndex, k, edited, u ("Fuerza de la toma"));
                }
                else if (r >= firstMoveItem && r < firstMoveItem + studio::StudioEngine::maxTracks)
                {
                    const int target = r - firstMoveItem;
                    const int newIndex = static_cast<int> (s.getTrack (target).clips.size());
                    if (s.moveClipToTrack (trackIndex, k, target, tc.start))
                        safe->owner.selectClip (target, newIndex);
                }
            });
        }

        // --- Arrastrar archivos ----------------------------------------------------------------
        bool isInterestedInFileDrag (const juce::StringArray& files) override
        {
            return owner.studio.hasProject() && ! owner.studio.isRecording() && ! owner.studio.isExporting()
                   && std::any_of (files.begin(), files.end(), [] (const juce::String& f) { return BrowserPanel::isMediaFile (fileFromPath (f)); });
        }
        void fileDragMove (const juce::StringArray& files, int x, int) override
        {
            BrowserItem item;
            item.id = files[0];
            const bool here = files.size() == 1 && owner.canUseItem (item, index);
            dropping = true;
            plan = {};
            plan.where = here ? DropPlan::Where::track : DropPlan::Where::newTrack;
            plan.text = here ? u ("Poner aquí") : files.size() > 1 ? u ("Cada archivo, en una pista nueva") : u ("Pista nueva");
            plan.position = owner.dropPositionAt (item, x);
            repaint();
        }
        void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }
        void filesDropped (const juce::StringArray& files, int x, int y) override
        {
            fileDragMove (files, x, y);
            dropping = false;
            repaint();
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<StudioComponent> (&owner), files, track = index, at = plan.position]
            {
                if (safe != nullptr)
                    safe->dropFiles (files, track, at);
            });
        }

        // --- Del explorador, otras pistas y pedales -------------------------------------------
        bool isInterestedInDragSource (const SourceDetails& details) override { return owner.knowsDrag (details.description); }
        void itemDragMove (const SourceDetails& details) override
        {
            const auto p = details.localPosition;
            const auto item = BrowserItem::fromVar (details.description);
            dropping = true;
            plan = owner.planDrop (details.description, index, static_cast<double> (p.y) / std::max (1, getHeight()),
                                   item ? owner.dropPositionAt (*item, p.x) : 0, p.x >= headerWidth ? clipAt (p) : -1);
            repaint();
        }
        void itemDragExit (const SourceDetails&) override { dropping = false; repaint(); }
        void itemDropped (const SourceDetails& details) override
        {
            itemDragMove (details);
            dropping = false;
            repaint();
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<StudioComponent> (&owner), what = details.description, track = index, now = plan]
            {
                if (safe != nullptr)
                    safe->drop (what, track, now);
            });
        }

    private:
        StudioComponent& owner;
        int index;
        juce::Label name;
        juce::ComboBox source;
        ui::IconTextButton arm { {}, ui::Icon::record };
        ui::IconTextButton monitor { {}, ui::Icon::headphones };
        juce::TextButton mute { "M" }, solo { "S" }, fx { "FX" }, automation { "A" }, route { "BUS" };
        InstrumentButton instrument;
        ui::IconTextButton menuButton { {}, ui::Icon::gear };
        MixSlider volume { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
        MixSlider pan { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        float level = 0.0f, sides[2] {};
        bool dropping = false;            // se está arrastrando algo encima: 'plan' dice qué hará
        DropPlan plan;
        bool headerPressed = false, selectOnUp = false;
        int clipHold = 0;                 // marca de saturación de la entrada (en refrescos del medidor)

        int shownLayout = -1;
        /** Qué pasa al soltar si no se ha arrastrado. */
        enum class OnClick { nothing, onlyThis, remove, extend } onClick = OnClick::nothing;
        bool justAdded = false;           // este clic (con Ctrl) la ha sumado a las elegidas
        int anchor = 0;                   // la toma principal antes de pulsar (para elegir hasta aquí)
        int dragClip = -1;
        bool dragging = false;
        bool selectingRange = false;
        bool painting = false;            // el lápiz: toma MIDI nueva, de paintFrom a paintTo
        std::int64_t paintFrom = 0, paintTo = 0;
        int resizingFrom = 0;             // altura al empezar a arrastrar el borde (0: no se está cambiando)
        std::int64_t rangeAnchor = 0;
        DragMode dragMode = DragMode::none;
        studio::TrackClip original, preview;
    };

    // =====================================================================================
    /** Carril de una curva de automatización: va debajo de su pista (los del máster, al final). */
    class StudioComponent::CurveRow final : public juce::Component
    {
    public:
        CurveRow (StudioComponent& o, int trackKey, const studio::AutomationId& target)
            : key (trackKey), id (target), owner (o), curve (o.studio, o.automationView())
        {
            name.setJustificationType (juce::Justification::centredLeft);
            name.setFont (ui::makeFont (13.0f, true));
            name.setMinimumHorizontalScale (0.8f);
            name.setInterceptsMouseClicks (false, false);
            value.setJustificationType (juce::Justification::centredLeft);
            value.setFont (ui::makeFont (12.0f));
            value.setColour (juce::Label::textColourId, ui::Colours::textDim);
            value.setInterceptsMouseClicks (false, false);
            addAndMakeVisible (name);
            addAndMakeVisible (value);
            on.setButtonText (u ("Activa"));
            on.setTooltip (u ("Encender o apagar la curva: apagada, el mando vuelve a ser manual"));
            on.setClickingTogglesState (true);
            on.onClick = [this] { owner.studio.setAutomationEnabled (index(), id, on.getToggleState()); };
            choose.setButtonText (u ("Curvas..."));
            choose.setTooltip (u ("Ver más curvas de esta pista o quitar alguna de la vista"));
            choose.onClick = [this] { owner.showCurveMenu (index(), &choose); };
            hide.setButtonText (u ("Ocultar"));
            hide.setTooltip (u ("Dejar de ver este carril (la curva sigue sonando)"));
            hide.onClick = [this] { owner.hideCurve (index(), id); };
            curve.onHide = [this] { owner.hideCurve (index(), id); };
            curve.onSelect = [this]
            {
                owner.grabKeyboardFocus();
                if (const int track = index(); track >= 0 && owner.selectedTrack != track)
                    owner.selectTrack (track);
            };
            for (auto* b : { &on, &choose, &hide })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }
            addAndMakeVisible (curve);
            sync();
        }

        const int key;                          // Track::id, o 0 en el máster
        const studio::AutomationId id;

        int index() const { return key == 0 ? studio::StudioEngine::masterIndex : owner.studio.trackIndexForId (key); }

        void sync()
        {
            const auto info = owner.studio.describeAutomation (index(), id);
            if (! info)
                return;
            curve.setTarget (index(), id);
            name.setText (key == 0 ? u ("Máster") + juce::String::fromUTF8 (" · ") + info->name : info->name, juce::dontSendNotification);
            const auto* lane = owner.studio.findAutomation (index(), id);
            on.setEnabled (lane != nullptr);
            on.setToggleState (lane != nullptr && lane->enabled, juce::dontSendNotification);
            syncValue();
            curve.repaint();
        }

        /** Lo que vale el mando ahora (cambia mientras suena). */
        void syncValue()
        {
            if (const auto info = owner.studio.describeAutomation (index(), id))
                value.setText (studio::StudioEngine::formatAutomation (*info, owner.studio.getControlValue (index(), id)), juce::dontSendNotification);
        }

        void paint (juce::Graphics& g) override
        {
            auto header = getLocalBounds().removeFromLeft (headerWidth).toFloat().reduced (2.0f, 1.0f).withTrimmedLeft (18.0f);
            g.setColour (ui::Colours::panelRaised.withMultipliedBrightness (0.92f));
            g.fillRoundedRectangle (header, 5.0f);
            g.setColour (key == 0 ? ui::Colours::brass : ui::Colours::amber.withAlpha (0.7f));
            g.fillRoundedRectangle (header.withWidth (4.0f), 2.0f);
            auto lane = getLocalBounds().withTrimmedLeft (headerWidth).toFloat();
            g.setColour (ui::Colours::recess);
            g.fillRect (lane);
            owner.paintGrid (g, getWidth(), getHeight());
            g.setColour (ui::Colours::outline.withAlpha (0.5f));
            g.fillRect (lane.removeFromBottom (1.0f));
        }

        void resized() override
        {
            auto area = getLocalBounds();
            auto header = area.removeFromLeft (headerWidth).withTrimmedLeft (30).withTrimmedRight (10).reduced (0, 6);
            auto top = header.removeFromTop (22);
            value.setBounds (top.removeFromRight (84));
            name.setBounds (top);
            auto buttons = header.removeFromBottom (24);
            on.setBounds (buttons.removeFromLeft (buttons.getWidth() / 3).reduced (1, 0));
            choose.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (1, 0));
            hide.setBounds (buttons.reduced (1, 0));
            curve.setBounds (area.withTrimmedBottom (1));
        }

    private:
        StudioComponent& owner;
        AutomationEditor curve;
        juce::Label name, value;
        juce::TextButton on, choose, hide;
    };

    // =====================================================================================
    /** Una pasada de una pista, debajo de ella: se arrastra encima para que suene ese trozo. */
    class StudioComponent::LaneRow final : public juce::Component,
                                           public juce::SettableTooltipClient
    {
    public:
        LaneRow (StudioComponent& o, int track, int lane) : trackId (track), laneId (lane), owner (o)
        {
            name.setFont (ui::makeFont (13.0f, true));
            name.setMinimumHorizontalScale (0.8f);
            name.setEditable (false, true, false);
            name.setTooltip (u ("Doble clic para cambiar el nombre"));
            name.onTextChange = [this] { owner.studio.renameTakeLane (index(), laneId, name.getText()); };
            addAndMakeVisible (name);
            listen.setClickingTogglesState (true);
            listen.setTooltip (u ("Oír esta pasada entera, sin cambiar lo elegido. Vuelve a pulsar para oír lo elegido"));
            listen.setColour (juce::TextButton::buttonOnColourId, ui::Colours::amberDeep);
            listen.onClick = [this] { owner.studio.auditionTakeLane (index(), listen.getToggleState() ? laneId : 0); };
            menu.setTooltip (u ("Más opciones del carril"));
            menu.onClick = [this] { showMenu(); };
            for (auto* b : { &listen, &menu })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }
            setTooltip (u ("Arrastra para que suene ese trozo de esta pasada; un clic cambia el trozo que hay debajo"));
            sync();
        }

        const int trackId, laneId;

        int index() const { return owner.studio.trackIndexForId (trackId); }

        const studio::TakeLane* lane() const
        {
            if (const int i = index(); i >= 0)
                for (const auto& l : owner.studio.getTrack (i).lanes)
                    if (l.id == laneId)
                        return &l;
            return nullptr;
        }

        void sync()
        {
            const auto* l = lane();
            if (l == nullptr)
                return;
            if (! name.isBeingEdited())
                name.setText (l->name, juce::dontSendNotification);
            listen.setToggleState (owner.studio.getAuditionedLane (index()) == laneId, juce::dontSendNotification);
            const bool idle = ! owner.studio.isRecording();
            listen.setEnabled (idle);
            menu.setEnabled (idle);
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto* l = lane();
            if (l == nullptr)
                return;
            const auto& track = owner.studio.getTrack (index());
            const int indent = std::min (4, owner.studio.folderDepth (index())) * 12;
            const auto header = getLocalBounds().removeFromLeft (headerWidth).toFloat().reduced (2.0f, 1.0f).withTrimmedLeft (18.0f + static_cast<float> (indent));
            g.setColour (ui::Colours::panelRaised.withMultipliedBrightness (0.92f));
            g.fillRoundedRectangle (header, 5.0f);
            g.setColour (track.colour.withAlpha (0.7f));
            g.fillRoundedRectangle (header.withWidth (4.0f), 2.0f);
            const auto area = getLocalBounds().withTrimmedLeft (headerWidth);
            g.setColour (ui::Colours::recess);
            g.fillRect (area);
            owner.paintGrid (g, getWidth(), getHeight());

            g.saveState();
            g.reduceClipRegion (area);
            const auto used = usedSpans();
            for (const auto& c : l->clips)
            {
                const auto clip = owner.studio.getClip (c.clipId);
                const auto r = rectOf (c.start, c.end());
                if (clip == nullptr || r.getRight() < headerWidth || r.getX() > static_cast<float> (getWidth()))
                    continue;
                const auto inner = r.reduced (2.0f, 3.0f);
                const auto draw = [&]
                {
                    if (clip->isMidi()) owner.paintNotes (g, c, *clip, inner, getWidth());
                    else                owner.paintWave (g, c, *clip, inner, getWidth(), 1.0);
                };
                g.setColour (track.colour.withAlpha (0.12f));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (ui::Colours::textDim.withAlpha (0.55f));
                draw();
                // Lo elegido, con el color de la pista
                for (const auto& s : used)
                {
                    const auto from = std::max (s.from, c.start), to = std::min (s.to, c.end());
                    if (to <= from)
                        continue;
                    const auto part = rectOf (from, to);
                    g.saveState();
                    g.reduceClipRegion (part.getSmallestIntegerContainer());
                    g.setColour (track.colour.withAlpha (0.40f));
                    g.fillRect (part);
                    g.setColour (track.colour.brighter (0.6f));
                    draw();
                    g.restoreState();
                    g.setColour (track.colour.brighter (0.4f));
                    g.drawRect (part, 1.0f);
                }
            }
            if (selecting && selectTo != selectFrom)
            {
                const auto r = rectOf (std::min (selectFrom, selectTo), std::max (selectFrom, selectTo));
                g.setColour (ui::Colours::amber.withAlpha (0.25f));
                g.fillRect (r);
                g.setColour (ui::Colours::amber);
                g.drawRect (r, 1.5f);
            }
            g.restoreState();
            g.setColour (ui::Colours::outline.withAlpha (0.5f));
            g.fillRect (area.withTop (getHeight() - 1));
        }

        void resized() override
        {
            const int i = index();
            const int indent = i >= 0 ? std::min (4, owner.studio.folderDepth (i)) * 12 : 0;
            auto header = getLocalBounds().removeFromLeft (headerWidth).withTrimmedLeft (30 + indent).withTrimmedRight (10).withSizeKeepingCentre (headerWidth - 40 - indent, 26);
            menu.setBounds (header.removeFromRight (28).reduced (1, 0));
            listen.setBounds (header.removeFromRight (34).reduced (1, 0));
            name.setBounds (header);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            owner.grabKeyboardFocus();
            if (const int i = index(); i >= 0 && i != owner.selectedTrack)
                owner.selectTrack (i);
            if (e.mods.isPopupMenu())
            {
                showMenu();
                return;
            }
            if (e.x < headerWidth || owner.studio.isRecording())
                return;
            selecting = true;
            selectFrom = selectTo = at (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! selecting || e.getDistanceFromDragStart() < 3)
                return;
            selectTo = at (e);
            repaint();
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! std::exchange (selecting, false))
                return;
            repaint();
            if (e.getDistanceFromDragStart() >= 3)
            {
                if (selectFrom != selectTo)
                    owner.studio.useTakeLane (index(), laneId, std::min (selectFrom, selectTo), std::max (selectFrom, selectTo));
                return;
            }
            // Un clic: el trozo entre los cortes que ya hay
            const auto where = owner.secondsToSamples (std::max (0.0, owner.xToSeconds (e.x - headerWidth)));
            const auto* l = lane();
            if (l == nullptr)
                return;
            for (const auto& c : l->clips)
                if (where >= c.start && where < c.end())
                {
                    auto from = c.start, to = c.end();
                    for (const auto& s : studio::resolveOverlaps (studio::placementsOf (owner.studio.getTrack (index()).clips)))
                        if (where >= s.start && where < s.start + s.length)
                        {
                            from = std::max (from, s.start);
                            to = std::min (to, s.start + s.length);
                        }
                    owner.studio.useTakeLane (index(), laneId, from, to);
                    return;
                }
        }

    private:
        std::int64_t at (const juce::MouseEvent& e) const { return owner.snapSamples (std::max (0.0, owner.xToSeconds (e.x - headerWidth)), e.mods.isShiftDown()); }

        juce::Rectangle<float> rectOf (std::int64_t from, std::int64_t to) const
        {
            const auto x1 = static_cast<float> (headerWidth + owner.secondsToX (owner.samplesToSeconds (from)));
            const auto x2 = static_cast<float> (headerWidth + owner.secondsToX (owner.samplesToSeconds (to)));
            return { x1, 2.0f, std::max (1.0f, x2 - x1), static_cast<float> (getHeight() - 5) };
        }

        /** Los tramos de este carril que son los que suenan en la pista. */
        std::vector<studio::TimeSpan> usedSpans() const
        {
            std::vector<studio::TimeSpan> out;
            const auto* l = lane();
            const auto& clips = owner.studio.getTrack (index()).clips;
            for (const auto& s : studio::resolveOverlaps (studio::placementsOf (clips)))
            {
                const auto& c = clips[static_cast<size_t> (s.placement)];
                for (const auto& own : l->clips)
                    if (own.clipId == c.clipId && own.start - own.offset == c.start - c.offset && own.start < s.start + s.length && own.end() > s.start)
                        out.push_back ({ std::max (own.start, s.start), std::min (own.end(), s.start + s.length) });
            }
            return out;
        }

        void showMenu()
        {
            const auto* l = lane();
            if (l == nullptr || owner.studio.isRecording())
                return;
            juce::PopupMenu m;
            m.addItem (1, u ("Que suene entera"), ! l->clips.empty());
            const auto& sel = owner.selection;
            m.addItem (2, u ("Que suene en el tramo seleccionado"), sel.active);
            m.addItem (3, u ("Que suene en todo el bucle"), owner.studio.getLoopEnd() > owner.studio.getLoopStart());
            m.addSeparator();
            m.addItem (4, u ("Cambiar el nombre"));
            m.addItem (5, u ("Quitar este carril (lo que ya suena se queda)"));
            m.addSeparator();
            owner.addLaneItems (m, index());
            m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<LaneRow> (this)] (int r)
            {
                if (safe == nullptr || r <= 0 || safe->index() < 0)
                    return;
                auto& st = safe->owner.studio;
                const int track = safe->index(), id = safe->laneId;
                const auto selected = safe->owner.selection;
                if (r == 1)      st.useTakeLane (track, id, 0, std::numeric_limits<std::int64_t>::max() / 4);
                else if (r == 2) st.useTakeLane (track, id, selected.from, selected.to);
                else if (r == 3) st.useTakeLane (track, id, st.getLoopStart(), st.getLoopEnd());
                else if (r == 4) safe->name.showEditor();
                else if (r == 5) st.removeTakeLane (track, id);
            });
        }

        StudioComponent& owner;
        juce::Label name;
        ui::IconTextButton listen { {}, ui::Icon::headphones }, menu { {}, ui::Icon::gear };
        bool selecting = false;
        std::int64_t selectFrom = 0, selectTo = 0;
    };

    void StudioComponent::paintWave (juce::Graphics& g, const studio::TrackClip& tc, const studio::ClipData& clip, juce::Rectangle<float> wave, int width, double stretch) const
    {
        const double sr = sampleRate();
        const float mid = wave.getCentreY(), half = wave.getHeight() * 0.5f;
        const float gain = std::pow (10.0f, tc.gainDb / 20.0f);
        const int from = std::max (headerWidth, static_cast<int> (wave.getX() - 2.0f));
        const int to = std::min (width, static_cast<int> (wave.getRight() + 2.0f));
        const double startSeconds = static_cast<double> (tc.start) / sr;
        for (int px = from; px < to; ++px)
        {
            const double t0 = xToSeconds (px - headerWidth) - startSeconds;
            const double t1 = xToSeconds (px + 1 - headerWidth) - startSeconds;
            const double s0 = static_cast<double> (tc.offset) + std::max (0.0, t0) * sr / stretch;
            const double s1 = static_cast<double> (tc.offset) + std::max (0.0, t1) * sr / stretch;
            const auto b0 = static_cast<size_t> (s0 / studio::ClipData::samplesPerPeak);
            const auto b1 = std::min (static_cast<size_t> (s1 / studio::ClipData::samplesPerPeak) + 1, clip.peakMax.size());
            if (b0 >= b1)
                continue;
            float lo = 0.0f, hi = 0.0f;
            for (auto bi = b0; bi < b1; ++bi)
            {
                lo = std::min (lo, clip.peakMin[bi]);
                hi = std::max (hi, clip.peakMax[bi]);
            }
            const float shape = studio::clipGainAt (tc, static_cast<std::int64_t> (std::max (0.0, t0) * sr)) / std::max (gain, 1.0e-6f);
            lo = juce::jlimit (-1.0f, 1.0f, lo * gain * shape);
            hi = juce::jlimit (-1.0f, 1.0f, hi * gain * shape);
            g.fillRect (static_cast<float> (px), mid - hi * half, 1.0f, std::max (1.0f, (hi - lo) * half));
        }
    }

    /** Notas de una toma MIDI en miniatura (de la nota más grave a la más aguda), con el color puesto. */
    void StudioComponent::paintNotes (juce::Graphics& g, const studio::TrackClip& tc, const studio::ClipData& clip, juce::Rectangle<float> area, int width) const
    {
        const auto& notes = clip.midi->notes;
        if (notes.empty())
        {
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (11.5f));
            g.drawText (u ("Vacía: doble clic para escribir notas"), area.toNearestInt(), juce::Justification::centredLeft, true);
            return;
        }
        int lo = 127, hi = 0;
        for (const auto& n : notes)
        {
            lo = std::min (lo, n.pitch);
            hi = std::max (hi, n.pitch);
        }
        lo = std::min (lo, hi - 11);       // al menos una octava de alto
        const float rowH = area.getHeight() / static_cast<float> (hi - lo + 1);
        const double sr = sampleRate();
        const double from = static_cast<double> (tc.offset) / sr, to = static_cast<double> (tc.offset + tc.length) / sr;
        const double clipStart = static_cast<double> (tc.start) / sr;
        for (const auto& n : notes)
        {
            if (n.start >= to)
                break;
            if (n.start < from)
                continue;
            const double end = std::min (to, n.start + n.length);
            const auto x1 = static_cast<float> (headerWidth + secondsToX (clipStart + n.start - from));
            const auto x2 = static_cast<float> (headerWidth + secondsToX (clipStart + end - from));
            if (x2 < static_cast<float> (headerWidth) || x1 > static_cast<float> (width))
                continue;
            const float y = area.getBottom() - static_cast<float> (n.pitch - lo + 1) * rowH;
            g.fillRect (x1, y, std::max (1.5f, x2 - x1 - 0.5f), std::max (1.5f, rowH - 0.5f));
        }
    }

    void StudioComponent::paintGrid (juce::Graphics& g, int width, int height) const
    {
        const auto& map = studio.getTempoMap();
        const double end = xToSeconds (width - headerWidth);
        const double grid = map.gridSecondsAt (std::max (0.0, viewStart), 1.0) * pxPerSecond > 14.0 ? 1.0 : 0.0;
        map.forEachLine (viewStart, end, grid, [&] (double t, studio::TempoMap::Line kind, std::int64_t)
        {
            const auto x = static_cast<float> (headerWidth + secondsToX (t));
            if (x < headerWidth)
                return;
            g.setColour (ui::Colours::outline.withAlpha (kind == studio::TempoMap::Line::bar ? 0.55f : 0.22f));
            g.fillRect (x, 0.0f, 1.0f, static_cast<float> (height));
        });
    }

    AutomationEditor::View StudioComponent::automationView()
    {
        return { [this] (double seconds) { return secondsToX (seconds); },
                 [this] (double x) { return xToSeconds (x); },
                 [this] (double seconds, bool free) { return snapSamples (seconds, free); },
                 [this] { return sampleRate(); } };
    }

    // =====================================================================================
    class StudioComponent::TrackList final : public juce::Component,
                                              public juce::DragAndDropTarget,
                                              public juce::FileDragAndDropTarget
    {
    public:
        explicit TrackList (StudioComponent& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            const auto below = getLocalBounds().withTrimmedTop (owner.trackList != nullptr ? contentHeight() : 0);
            if (dropping)
            {
                const auto zone = below.reduced (4, 3).withHeight (std::min (below.getHeight() - 6, 64)).toFloat();
                g.setColour (ui::Colours::verdigris.withAlpha (0.18f));
                g.fillRoundedRectangle (zone, 6.0f);
                g.setColour (ui::Colours::verdigris);
                g.drawRoundedRectangle (zone, 6.0f, 1.5f);
                g.setFont (ui::makeFont (14.0f, true));
                g.drawText (plan.text, zone, juce::Justification::centred);
                return;
            }
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (13.0f));
            if (rows.empty())
            {
                g.drawFittedText (u ("Arrastra aquí un instrumento, un ritmo o un archivo del explorador (a la derecha)"), getLocalBounds().reduced (30), juce::Justification::centred, 2);
                return;
            }
            auto hint = u ("Arrastra en un hueco (o con Alt) para seleccionar un tramo");
            using C = StudioCommand;
            for (const auto command : { C::copy, C::cut, C::paste, C::duplicate, C::remove, C::split, C::undo })
                if (const auto keyText = owner.shortcuts.text (command); keyText.isNotEmpty())
                {
                    const auto name = u (StudioShortcuts::info (command).name);
                    hint << juce::String::fromUTF8 (" · ") << keyText << ": " << name.substring (0, 1).toLowerCase() << name.substring (1);
                }
            g.drawText (hint, getLocalBounds().removeFromBottom (30).withTrimmedLeft (12), juce::Justification::centredLeft, true);
        }

        void layout()
        {
            int y = 0;
            // Dentro de una carpeta cerrada no se ve nada, tampoco los carriles
            const auto placeCurves = [this, &y] (int key, bool hidden)
            {
                for (auto& l : lanes)
                    if (l->trackId == key)
                    {
                        l->setVisible (! hidden);
                        l->setBounds (0, y, getWidth(), laneHeight);
                        y += hidden ? 0 : laneHeight;
                    }
                for (auto& c : curves)
                    if (c->key == key)
                    {
                        c->setVisible (! hidden);
                        c->setBounds (0, y, getWidth(), curveHeight);
                        y += hidden ? 0 : curveHeight;
                    }
            };
            for (size_t i = 0; i < rows.size(); ++i)
            {
                const int height = owner.shownHeightOf (static_cast<int> (i));
                rows[i]->setVisible (height > 0);
                rows[i]->setBounds (0, y, getWidth(), height);
                y += height;
                if (static_cast<int> (i) < owner.studio.getNumTracks())
                    placeCurves (owner.studio.getTrack (static_cast<int> (i)).id, height == 0);
            }
            placeCurves (0, false);
        }

        int contentHeight() const
        {
            const auto hidden = [this] (int trackId) { const int i = trackId != 0 ? owner.studio.trackIndexForId (trackId) : -1; return i >= 0 && owner.studio.isInClosedFolder (i); };
            int total = 0;
            for (const auto& c : curves)
                total += hidden (c->key) ? 0 : curveHeight;
            for (const auto& l : lanes)
                total += hidden (l->trackId) ? 0 : laneHeight;
            for (size_t i = 0; i < rows.size(); ++i)
                total += owner.shownHeightOf (static_cast<int> (i));
            return total;
        }

        /** Los carriles de tomas de las pistas que los enseñan. Devuelve true si han cambiado. */
        bool syncLanes()
        {
            std::vector<std::pair<int, int>> wanted;
            for (int i = 0; i < owner.studio.getNumTracks(); ++i)
                if (const auto& t = owner.studio.getTrack (i); t.controls->viewLanes.load())
                    for (const auto& l : t.lanes)
                        wanted.emplace_back (t.id, l.id);
            const bool same = std::equal (wanted.begin(), wanted.end(), lanes.begin(), lanes.end(), [] (const auto& w, const auto& l) { return w.first == l->trackId && w.second == l->laneId; });
            if (! same)
            {
                lanes.clear();
                for (const auto& [track, lane] : wanted)
                    addAndMakeVisible (*lanes.emplace_back (std::make_unique<LaneRow> (owner, track, lane)));
            }
            for (auto& l : lanes)
                l->sync();
            return ! same;
        }

        /** Los carriles de las curvas elegidas, en su orden. Devuelve true si han cambiado. */
        bool syncCurves()
        {
            size_t wanted = 0;
            bool same = true;
            for (const auto& [key, ids] : owner.shownCurves)
                for (const auto& id : ids)
                {
                    same = same && wanted < curves.size() && curves[wanted]->key == key && curves[wanted]->id == id;
                    ++wanted;
                }
            same = same && wanted == curves.size();
            if (! same)
            {
                curves.clear();
                for (const auto& [key, ids] : owner.shownCurves)
                    for (const auto& id : ids)
                        addAndMakeVisible (*curves.emplace_back (std::make_unique<CurveRow> (owner, key, id)));
            }
            for (auto& c : curves)
                c->sync();
            return ! same;
        }

        void clear()
        {
            rows.clear();
            curves.clear();
            lanes.clear();
        }

        void resized() override { layout(); }

        // Soltar debajo de las pistas: una nueva, o las pistas que se arrastran al final
        bool isInterestedInDragSource (const SourceDetails& details) override { return owner.knowsDrag (details.description); }
        void itemDragMove (const SourceDetails& details) override
        {
            const auto item = BrowserItem::fromVar (details.description);
            plan = owner.planDrop (details.description, noTrack, 1.0, item ? owner.dropPositionAt (*item, details.localPosition.x) : 0, -1);
            setDropping (plan.valid());
        }
        void itemDragExit (const SourceDetails&) override  { setDropping (false); }
        void itemDropped (const SourceDetails& details) override
        {
            itemDragMove (details);
            setDropping (false);
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<StudioComponent> (&owner), what = details.description, now = plan]
            {
                if (safe != nullptr)
                    safe->drop (what, noTrack, now);
            });
        }
        bool isInterestedInFileDrag (const juce::StringArray& files) override
        {
            return ! owner.studio.isRecording() && ! owner.exporting
                   && std::any_of (files.begin(), files.end(), [] (const juce::String& f) { return BrowserPanel::isMediaFile (fileFromPath (f)); });
        }
        void fileDragEnter (const juce::StringArray&, int, int) override { plan.text = u ("Pista nueva"); setDropping (true); }
        void fileDragExit (const juce::StringArray&) override            { setDropping (false); }
        void filesDropped (const juce::StringArray& files, int x, int) override
        {
            setDropping (false);
            owner.dropFiles (files, noTrack, positionAt (x));
        }

        std::vector<std::unique_ptr<TrackRow>> rows;
        std::vector<std::unique_ptr<CurveRow>> curves;
        std::vector<std::unique_ptr<LaneRow>> lanes;

    private:
        void setDropping (bool d) { dropping = d; repaint(); }
        std::int64_t positionAt (int x) const { return owner.snapSamples (std::max (0.0, owner.xToSeconds (x - headerWidth)), false); }

        StudioComponent& owner;
        bool dropping = false;
        DropPlan plan;
    };

    // =====================================================================================
    class StudioComponent::Ruler final : public juce::Component
    {
    public:
        explicit Ruler (StudioComponent& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds().toFloat();
            g.setColour (ui::Colours::panel);
            g.fillRect (area);
            g.setColour (ui::Colours::brassDark);
            g.fillRect (area.removeFromBottom (1.0f));

            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (12.0f, true));
            g.drawText (juce::String::fromUTF8 (i18n::trc ("rejilla", "Compás")), juce::Rectangle<int> (12, markerLane, 120, getHeight() - markerLane), juce::Justification::centredLeft);

            const auto& map = owner.studio.getTempoMap();
            const double end = owner.xToSeconds (getWidth() - headerWidth);

            g.saveState();
            g.reduceClipRegion (getLocalBounds().withTrimmedLeft (headerWidth));
            float tempoTextEnd = 0.0f;
            map.forEachLine (owner.viewStart, end, 0.0, [&] (double t, studio::TempoMap::Line, std::int64_t bar)
            {
                const double barPx = map.gridSecondsAt (t, 0.0) * owner.pxPerSecond;
                const int step = barPx > 60 ? 1 : (barPx > 25 ? 2 : (barPx > 12 ? 4 : 8));
                const auto x = static_cast<float> (headerWidth + owner.secondsToX (t));
                const auto* change = changeAtBar (bar);
                if (change == nullptr && ((bar - 1) % step != 0 || x < tempoTextEnd))
                    return;
                const auto textArea = juce::Rectangle<float> (x + 3.0f, static_cast<float> (markerLane), 130.0f, static_cast<float> (getHeight() - markerLane - 6));
                g.setColour (change != nullptr ? ui::Colours::amber : ui::Colours::brass.withAlpha (0.7f));
                g.fillRect (x, change != nullptr ? static_cast<float> (markerLane) : static_cast<float> (getHeight() - 9), change != nullptr ? 1.5f : 1.0f,
                            change != nullptr ? static_cast<float> (getHeight() - markerLane) : 8.0f);
                auto text = juce::String (bar);
                if (change != nullptr)
                {
                    text << "  " << tempoText (*change);
                    tempoTextEnd = x + juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 12.0f;
                    g.setColour (ui::Colours::panel);
                    g.fillRect (textArea.withWidth (tempoTextEnd - x - 8.0f));
                    g.setColour (ui::Colours::amber);
                }
                else
                    g.setColour (ui::Colours::text);
                g.drawText (text, textArea, juce::Justification::centredLeft);
            });
            // Bucle
            auto& st = owner.studio;
            if (st.getLoopEnd() > st.getLoopStart() || selecting)
            {
                const double sr = owner.sampleRate();
                const auto from = selecting ? std::min (selectFrom, selectTo) : st.getLoopStart();
                const auto to = selecting ? std::max (selectFrom, selectTo) : st.getLoopEnd();
                const auto x1 = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (from) / sr));
                const auto x2 = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (to) / sr));
                const bool on = selecting || st.isLoopEnabled();
                const auto band = juce::Rectangle<float> (x1, markerLane + 2.0f, std::max (2.0f, x2 - x1), 7.0f);
                g.setColour ((on ? ui::Colours::amber : ui::Colours::textDim).withAlpha (on ? 0.75f : 0.35f));
                g.fillRoundedRectangle (band, 2.0f);
            }
            // Marcadores: una banderita con su nombre (hasta el siguiente)
            const auto& markers = st.getMarkers();
            g.setFont (ui::makeFont (11.5f, true));
            for (size_t i = 0; i < markers.size(); ++i)
            {
                const auto flag = flagBounds (static_cast<int> (i));
                if (flag.getRight() < headerWidth || flag.getX() > getWidth())
                    continue;
                g.setColour (ui::Colours::verdigris.withAlpha (0.85f));
                g.fillRect (static_cast<float> (flag.getX()), 0.0f, 1.5f, static_cast<float> (getHeight()));
                g.setColour (ui::Colours::verdigris.withAlpha (0.35f));
                g.fillRect (flag);
                g.setColour (ui::Colours::text);
                g.drawText (markers[i].name, flag.reduced (4, 0), juce::Justification::centredLeft, true);
            }
            g.restoreState();
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            pressedMarker = -1;
            if (e.x < headerWidth || owner.studio.isRecording())
                return;
            const int marker = markerAt (e.getPosition());
            if (e.mods.isPopupMenu())
            {
                showMenu (positionAt (e.x, e.mods.isShiftDown()), marker);
                return;
            }
            if (marker >= 0)
            {
                pressedMarker = marker;         // clic en la banderita: el cursor va justo a ella
                owner.studio.locate (owner.studio.getMarkers()[static_cast<size_t> (marker)].position);
                return;
            }
            if ((loopEdge = loopEdgeAt (e.getPosition())) != 0)
                return;
            selecting = false;
            selectFrom = positionAt (e.x, e.mods.isShiftDown());
            seek (e.x, e.mods.isShiftDown());
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            setMouseCursor (! owner.studio.isRecording() && loopEdgeAt (e.getPosition()) != 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (loopEdge != 0)
            {
                auto& st = owner.studio;
                const auto at = positionAt (std::max (headerWidth, e.x), e.mods.isShiftDown());
                const auto from = loopEdge < 0 ? at : st.getLoopStart(), to = loopEdge < 0 ? st.getLoopEnd() : at;
                if (to - from >= studio::minClipLength)
                    st.setLoopRange (from, to);
                repaint();
                owner.repaintOverlay();
                return;
            }
            if (pressedMarker >= 0 || (e.x < headerWidth && ! selecting))
                return;
            if (e.mods.isPopupMenu() || owner.studio.isRecording())
                return;
            // Arrastrar en la regla marca el bucle (a tiempos; con Mayús, libre)
            if (e.getDistanceFromDragStartX() != 0 && std::abs (e.getDistanceFromDragStartX()) >= 5)
            {
                selecting = true;
                selectTo = positionAt (std::max (headerWidth, e.x), e.mods.isShiftDown());
                repaint();
                owner.repaintOverlay();
            }
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (const int marker = markerAt (e.getPosition()); marker >= 0 && ! owner.studio.isRecording())
                owner.renameMarker (marker);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            loopEdge = 0;
            if (! selecting)
                return;
            selecting = false;
            const auto from = std::min (selectFrom, selectTo), to = std::max (selectFrom, selectTo);
            if (to - from >= studio::minClipLength)
            {
                owner.studio.setLoopRange (from, to);
                owner.studio.setLoopEnabled (true);
                owner.studio.locate (from);
            }
            repaint();
        }

        bool isSelecting() const noexcept { return selecting; }
        std::int64_t selectionStart() const noexcept { return std::min (selectFrom, selectTo); }
        std::int64_t selectionEnd() const noexcept { return std::max (selectFrom, selectTo); }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            // Aquí la rueda sola acerca y aleja, como con Ctrl; con Mayús, a los lados
            if (e.mods.isCommandDown() || ! (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY)))
            {
                owner.zoomAround (owner.xToSeconds (std::max (headerWidth, e.x) - headerWidth), owner.pxPerSecond * std::pow (2.0, w.deltaY * 1.6));
                return;
            }
            owner.viewStart = std::max (0.0, owner.viewStart - (w.deltaY + w.deltaX) * 200.0 / owner.pxPerSecond);
            owner.updateScrollRange();
        }

    private:
        void seek (int x, bool free)
        {
            if (x < headerWidth || owner.studio.isRecording())
                return;
            owner.studio.locate (owner.snapSamples (owner.xToSeconds (x - headerWidth), free));
        }

        /** Borde de la barra del bucle que hay ahí: -1 el principio, 1 el final, 0 ninguno. */
        int loopEdgeAt (juce::Point<int> p) const
        {
            const auto& st = owner.studio;
            if (st.getLoopEnd() <= st.getLoopStart() || p.x < headerWidth || p.y < markerLane || p.y > markerLane + 11)
                return 0;
            const auto distance = [&] (std::int64_t edge) { return std::abs (p.x - headerWidth - juce::roundToInt (owner.secondsToX (owner.samplesToSeconds (edge)))); };
            const int start = distance (st.getLoopStart()), end = distance (st.getLoopEnd());
            return std::min (start, end) > 5 ? 0 : end <= start ? 1 : -1;
        }

        std::int64_t positionAt (int x, bool free) const
        {
            const double seconds = std::max (0.0, owner.xToSeconds (x - headerWidth));
            if (free)
                return owner.secondsToSamples (seconds);
            const auto& map = owner.studio.getTempoMap();
            return map.sampleAtBeat (map.snapBeat (map.beatAtSeconds (seconds), 1.0), owner.sampleRate());
        }

        /** Cambio de tempo que empieza en ese compás, o nullptr. */
        const studio::TempoChange* changeAtBar (std::int64_t bar) const
        {
            for (const auto& c : owner.studio.getTempoMap().getChanges())
                if (c.bar == bar)
                    return &c;
            return nullptr;
        }

        /** «90 BPM» o, si el compás también cambia, «90 BPM 3/4». */
        juce::String tempoText (const studio::TempoChange& c) const
        {
            auto text = juce::String (c.bpm, std::abs (c.bpm - std::round (c.bpm)) < 0.005 ? 0 : 1).replaceCharacter ('.', ',') + " BPM";
            if (owner.studio.getTempoMap().beatsPerBarOfBar (c.bar - 1) != c.beatsPerBar)
                text << " " << meterText (c.beatsPerBar);
            return text;
        }

        /** Banderita de un marcador: su nombre, sin pisar la siguiente. */
        juce::Rectangle<int> flagBounds (int index) const
        {
            const auto& markers = owner.studio.getMarkers();
            const double sr = owner.sampleRate();
            const auto xOf = [&] (size_t i) { return headerWidth + juce::roundToInt (owner.secondsToX (static_cast<double> (markers[i].position) / sr)); };
            const auto i = static_cast<size_t> (index);
            const int x = xOf (i);
            int width = 14 + juce::roundToInt (juce::GlyphArrangement::getStringWidth (ui::makeFont (11.5f, true), markers[i].name));
            if (i + 1 < markers.size())
                width = std::min (width, std::max (6, xOf (i + 1) - x - 1));
            return { x, 0, width, markerLane - 1 };
        }

        int markerAt (juce::Point<int> p) const
        {
            if (p.y >= markerLane || p.x < headerWidth)
                return -1;
            for (int i = static_cast<int> (owner.studio.getMarkers().size()); --i >= 0;)
                if (flagBounds (i).contains (p))
                    return i;
            return -1;
        }

        void showMenu (std::int64_t clicked, int marker)
        {
            auto& st = owner.studio;
            juce::PopupMenu m;
            if (marker >= 0)
            {
                m.addSectionHeader (st.getMarkers()[static_cast<size_t> (marker)].name);
                m.addItem (11, u ("Cambiar el nombre..."));
                m.addItem (12, u ("Quitar el marcador"));
                m.addItem (13, u ("Bucle desde aquí hasta el siguiente marcador"), static_cast<size_t> (marker) + 1 < st.getMarkers().size());
            }
            else
            {
                m.addItem (10, owner.withKey ("Poner un marcador aquí (M: en el cursor)", StudioCommand::marker));
            }
            if (! st.getMarkers().empty())
            {
                juce::PopupMenu go;
                for (size_t i = 0; i < st.getMarkers().size(); ++i)
                    go.addItem (1000 + static_cast<int> (i), juce::String (studio::formatTime (st.getMarkers()[i].position, owner.sampleRate())) + "   " + st.getMarkers()[i].name);
                m.addSubMenu (u ("Ir al marcador"), go);
            }
            m.addSeparator();
            m.addItem (1, st.isLoopEnabled() ? owner.withKey ("Desactivar el bucle (L)", StudioCommand::loop) : owner.withKey ("Activar el bucle (L)", StudioCommand::loop));
            const bool clipSelected = owner.selectedTrack >= 0 && owner.selectedClip >= 0
                                      && owner.selectedClip < static_cast<int> (st.getTrack (owner.selectedTrack).clips.size());
            m.addItem (2, u ("Bucle en la toma seleccionada"), clipSelected);
            m.addItem (3, u ("Quitar el bucle"), st.getLoopEnd() > st.getLoopStart());
            m.addSeparator();
            m.addItem (4, u ("Arrastra sobre la regla para marcar un bucle"), false);
            m.addSeparator();
            const auto bar = static_cast<int> (std::clamp<std::int64_t> (st.getTempoMap().barBeatAt (clicked, owner.sampleRate()).bar, 1, studio::TempoMap::maxBar));
            const bool canTempo = ! st.isRecording() && ! st.isExporting();
            const bool changeHere = changeAtBar (bar) != nullptr;
            m.addItem (20, changeHere ? u ("Editar el cambio de tempo del compás ") + juce::String (bar) + "..."
                                      : bar > 1 ? u ("Cambiar el tempo o el compás desde el compás ") + juce::String (bar) + "..."
                                                : u ("Cambiar el tempo o el compás del principio..."), canTempo);
            if (changeHere)
                m.addItem (21, u ("Quitar el cambio de tempo del compás ") + juce::String (bar), canTempo);
            if (! st.getTempoMap().isConstant())
                m.addItem (22, u ("Quitar todos los cambios de tempo"), canTempo);
            m.addItem (23, u ("Las notas MIDI siguen al tempo al cambiarlo"), canTempo, st.getMidiFollowsTempo());
            m.addItem (24, u ("El audio se estira con el tempo"), canTempo, st.getAudioTempo() == studio::StudioEngine::AudioTempo::follow);
            juce::Component::SafePointer<Ruler> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options(), [safe, clicked, marker, bar] (int r)
            {
                if (safe == nullptr || r == 0)
                    return;
                auto& o = safe->owner;
                auto& s = o.studio;
                const auto& markers = s.getMarkers();
                if (r == 20)
                    o.editTempoChange (bar);
                else if (r == 21 || r == 22)
                {
                    auto changes = s.getTempoMap().getChanges();
                    std::erase_if (changes, [r, bar] (const studio::TempoChange& c) { return r == 22 || c.bar == bar; });
                    o.applyTempoMap (studio::TempoMap (s.getTempo(), s.getBeatsPerBar(), std::move (changes)), u ("Quitar cambio de tempo"));
                }
                else if (r == 23)
                    s.setMidiFollowsTempo (! s.getMidiFollowsTempo());
                else if (r == 24)
                    s.setAudioTempo (s.getAudioTempo() == studio::StudioEngine::AudioTempo::follow ? studio::StudioEngine::AudioTempo::stay : studio::StudioEngine::AudioTempo::follow);
                else if (r == 10)
                {
                    s.addMarker (clicked);
                    for (size_t i = 0; i < markers.size(); ++i)
                        if (markers[i].position == clicked)
                            o.renameMarker (static_cast<int> (i));
                }
                else if (r == 11)
                    o.renameMarker (marker);
                else if (r == 12)
                    s.removeMarker (marker);
                else if (r == 13 && juce::isPositiveAndBelow (marker + 1, static_cast<int> (markers.size())))
                {
                    s.setLoopRange (markers[static_cast<size_t> (marker)].position, markers[static_cast<size_t> (marker) + 1].position);
                    s.setLoopEnabled (true);
                }
                else if (r >= 1000 && juce::isPositiveAndBelow (r - 1000, static_cast<int> (markers.size())))
                    s.locate (markers[static_cast<size_t> (r - 1000)].position);
                else if (r == 1)
                    o.toggleLoop();
                else if (r == 2 && o.selectedTrack >= 0 && o.selectedClip >= 0)
                {
                    const auto& c = s.getTrack (o.selectedTrack).clips[static_cast<size_t> (o.selectedClip)];
                    s.setLoopRange (c.start, c.end());
                    s.setLoopEnabled (true);
                }
                else if (r == 3)
                {
                    s.setLoopEnabled (false);
                    s.setLoopRange (0, 0);
                }
                safe->repaint();
            });
        }

        StudioComponent& owner;
        bool selecting = false;
        int loopEdge = 0;
        int pressedMarker = -1;
        std::int64_t selectFrom = 0, selectTo = 0;
    };

    // =====================================================================================
    /** Cursor de reproducción y zona que se está grabando (por encima de las pistas). */
    class StudioComponent::Playhead final : public juce::Component
    {
    public:
        explicit Playhead (StudioComponent& o) : owner (o) { setInterceptsMouseClicks (false, false); }

        /** Redibuja solo la franja entre donde estaba el cursor y donde está (todo el carril, 30 veces por segundo, cansa al procesador). */
        void repaintMovement()
        {
            const double x = headerWidth + owner.secondsToX (static_cast<double> (owner.studio.getPosition()) / owner.sampleRate());
            const int now = juce::roundToInt (juce::jlimit (0.0, static_cast<double> (getWidth()), x));
            const int from = std::min (now, drawnFrom), to = std::max (now, drawnTo);
            drawnFrom = drawnTo = now;
            repaint (from - markWidth, 0, to - from + 2 * markWidth, getHeight());
        }

        void paint (juce::Graphics& g) override
        {
            const double sr = owner.sampleRate();
            const auto pos = owner.studio.getPosition();
            const auto x = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (pos) / sr));
            const int column = juce::roundToInt (juce::jlimit (0.0f, static_cast<float> (getWidth()), x));
            drawnFrom = std::min (drawnFrom, column);
            drawnTo = std::max (drawnTo, column);

            g.saveState();
            g.reduceClipRegion (getLocalBounds().withTrimmedLeft (headerWidth));

            // Bucle activo (o el que se está marcando): bandas sobre las pistas
            {
                auto& st = owner.studio;
                const bool marking = owner.ruler->isSelecting();
                const bool rangeInUse = st.isLoopEnabled() || st.getRecordMode() != studio::RecordMode::normal;
                if ((rangeInUse && st.getLoopEnd() > st.getLoopStart()) || marking)
                {
                    const auto from = marking ? owner.ruler->selectionStart() : st.getLoopStart();
                    const auto to = marking ? owner.ruler->selectionEnd() : st.getLoopEnd();
                    const auto lx1 = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (from) / sr));
                    const auto lx2 = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (to) / sr));
                    g.setColour (ui::Colours::amber.withAlpha (0.07f));
                    g.fillRect (lx1, static_cast<float> (rulerHeight), lx2 - lx1, static_cast<float> (getHeight() - rulerHeight));
                    g.setColour (ui::Colours::amber.withAlpha (0.45f));
                    g.fillRect (lx1, static_cast<float> (rulerHeight), 1.0f, static_cast<float> (getHeight() - rulerHeight));
                    g.fillRect (lx2 - 1.0f, static_cast<float> (rulerHeight), 1.0f, static_cast<float> (getHeight() - rulerHeight));
                }
            }

            if (owner.studio.isRecording() && owner.studio.isPlaying())
            {
                // Desde dónde se graba (y hasta dónde, si es solo un tramo). Por tomas, desde el principio del tramo
                const auto mode = owner.studio.getRecordMode();
                auto recordFrom = owner.studio.getPlayStart();
                auto recordTo = pos;
                if (mode == studio::RecordMode::punch)
                {
                    recordFrom = std::max (recordFrom, owner.studio.getLoopStart());
                    recordTo = std::min (recordTo, owner.studio.getLoopEnd());
                }
                else if (mode == studio::RecordMode::loopTakes && pos < recordFrom)
                {
                    recordFrom = std::min (pos, owner.studio.getLoopStart());
                }
                const auto x0 = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (recordFrom) / sr));
                const auto x1 = static_cast<float> (headerWidth + owner.secondsToX (static_cast<double> (recordTo) / sr));
                const int viewY = owner.viewport.getViewPositionY();
                for (int i = 0; i < owner.studio.getNumTracks(); ++i)
                {
                    if (! owner.studio.getControls (i).armed.load() || owner.studio.getTrack (i).source == studio::TrackSource::none)
                        continue;
                    if (i >= static_cast<int> (owner.trackList->rows.size()))
                        break;
                    const float y = static_cast<float> (rulerHeight + owner.trackList->rows[static_cast<size_t> (i)]->getY() - viewY + 5);
                    if (x1 > x0)
                    {
                        g.setColour (ui::Colours::bad.withAlpha (0.28f));
                        g.fillRoundedRectangle (x0, y, x1 - x0, static_cast<float> (owner.heightOf (i) - 10), 4.0f);
                    }
                }
            }

            g.setColour (owner.studio.isRecording() ? ui::Colours::bad : ui::Colours::amber);
            g.fillRect (x - 0.75f, 0.0f, 1.5f, static_cast<float> (getHeight()));
            juce::Path tri;
            tri.addTriangle (x - 6.0f, 0.0f, x + 6.0f, 0.0f, x, 9.0f);
            g.fillPath (tri);
            g.restoreState();
        }

    private:
        static constexpr int markWidth = 9;       // medio triángulo del cursor, con margen
        StudioComponent& owner;
        int drawnFrom = 0, drawnTo = 0;           // columnas donde se ha dibujado el cursor desde el último movimiento
    };

    void StudioComponent::repaintOverlay()
    {
        playhead->repaint();
    }

    // =====================================================================================
    StudioComponent::StudioComponent (AudioEngine& e, library::LibraryManager& lib, juce::PropertiesFile& s, bool reopenLastSong)
        : engine (e), studio (e.getStudio()), libraryManager (lib), settings (s), link (e.getLink(), e.getStudio(), s),
          pedalboard (e.getStudio(), lib), previewPlayer (e.getPreviewPlayer())
    {
        setWantsKeyboardFocus (true);

        studio.setPluginLoader ([this] (const juce::String& id, double sr, int bs,
                                        std::function<void (std::unique_ptr<juce::AudioPluginInstance>, const juce::String&)> cb)
        {
            libraryManager.loadEffectPlugin (id, sr, bs, std::move (cb));
        });
        studio.setInstrumentLoader ([this] (const studio::InstrumentRef& ref, double sr, int bs,
                                            std::function<void (std::unique_ptr<instruments::Instrument>, const juce::String&)> cb)
        {
            const auto kind = static_cast<library::EntryKind> (ref.kind.getIntValue());
            if (const auto* entry = libraryManager.find (kind, ref.location.toStdString()))
                libraryManager.loadInstrument (*entry, sr, bs, std::move (cb));
            else
            {
                // Uno que se eligió por su ruta (la IA puede usar los de sus carpetas sin que estén en la biblioteca)
                const bool sample = kind == library::EntryKind::sfz || kind == library::EntryKind::sf2;
                if (const auto file = sample ? fileFromPath (ref.location) : juce::File(); file.existsAsFile())
                {
                    library::LibraryEntry direct;
                    direct.kind = kind;
                    direct.name = ref.name.toStdString();
                    direct.location = ref.location.toStdString();
                    libraryManager.loadInstrument (direct, sr, bs, std::move (cb));
                }
                else
                    cb (nullptr, {});       // falta: lo cuenta (y ofrece descargarlo) checkMissingInstruments
            }
        });

        // --- Proyecto
        captureButton.onClick = [this] { captureMidi(); };
        ui::setHelp (captureButton, u ("Capturar lo tocado\n¿Te ha salido algo bueno y no estabas grabando? Lo último que has tocado en el teclado MIDI se convierte en una toma. "
                                       "Con la canción sonando cae en su sitio; parada, en el cursor. Va a la pista MIDI seleccionada o a una nueva."));
        metersButton.setTooltip (u ("Medidores del máster: espectro, vectorscopio, fase y sonoridad"));
        metersButton.onClick = [this] { showMeters(); };
        tapButton.setButtonText (u ("Tap"));
        tapButton.onClick = [this] { tapTempo(); };
        tapButton.setTriggeredOnMouseDown (true);       // cuenta el momento de pulsar, no el de soltar
        ui::setHelp (tapButton, u ("Tempo a golpes\nPulsa al ritmo de la canción, cuatro veces o más. El tempo se pone al dejar de pulsar."));
        saveButton.onClick = [this] { saveProject(); };
        linkButton.setClickingTogglesState (false);
        linkButton.setColour (juce::TextButton::buttonOnColourId, ui::Colours::amberDeep);
        linkButton.onClick = [this] { linkMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&linkButton)); };
        ui::setHelp (linkButton, u ("Ableton Link\nToca a la vez que otros programas y aparatos de tu red local que tengan Link: mismo tempo y mismo compás. Al reproducir, "
                                    "la canción espera a que empiece el compás de los demás."));
        link.addChangeListener (this);
        refreshLink();

        // --- Transporte
        stopButton.setTooltip (u ("Parar y volver al punto de inicio"));
        rewindButton.onClick = [this] { if (! studio.isRecording()) studio.locate (0); };
        playButton.onClick = [this] { togglePlay(); };
        stopButton.onClick = [this] { studio.stop(); };
        recordButton.onClick = [this] { toggleRecord(); };
        addTrackButton.setTooltip (u ("Añadir una pista"));
        addTrackButton.onClick = [this] { addTrack(); };
        studio.setLatencyOffsetMs (settings.getDoubleValue ("studio.latencyOffsetMs", 0.0));
        studio.setStreamFromDisk (settings.getBoolValue (streamKey, true));
        juce::Thread::launch ([] { studio::ClipCache::clean(); });
        studio.setClickOutputPair (settings.getIntValue ("studio.clickOutputs", 0));
        loopButton.setClickingTogglesState (false);
        undoButton.onClick = [this] { if (studio.undo()) syncClipSelection(); };
        redoButton.onClick = [this] { if (studio.redo()) syncClipSelection(); };
        loopButton.onClick = [this] { toggleLoop(); };
        gridBox.addItem (u ("Libre"), 1);
        gridBox.addItem (juce::String::fromUTF8 (i18n::trc ("rejilla", "Compás")), 2);
        gridBox.addItem (u ("Tiempo"), 3);
        gridBox.addItem (u ("1/2 tiempo"), 4);
        gridBox.addItem (u ("1/4 tiempo"), 5);
        gridBox.setSelectedId (juce::jlimit (1, 5, settings.getIntValue ("studio.grid", 3)), juce::dontSendNotification);
        gridBox.onChange = [this] { settings.setValue ("studio.grid", gridBox.getSelectedId()); };
        gridBox.setTooltip (u ("A qué se ajustan las tomas y los tramos al arrastrar (Mayús: libre)"));
        gridBox.setWantsKeyboardFocus (false);
        for (auto* c : std::initializer_list<juce::Component*> { &gridBox, &recordModeBox, &writeButton })
        {
            c->setWantsKeyboardFocus (false);
            addAndMakeVisible (*c);
        }
        recordModeBox.addItem (u ("Grabar: normal"), 1);
        recordModeBox.addItem (u ("Grabar: solo el tramo"), 2);
        recordModeBox.addItem (u ("Grabar: por tomas"), 3);
        recordModeBox.setTooltip (u ("Qué graba el botón rojo: desde el cursor, solo dentro del tramo marcado en la regla, o el tramo en bucle con una toma por vuelta"));
        recordModeBox.onChange = [this]
        {
            studio.setRecordMode (static_cast<studio::RecordMode> (std::max (0, recordModeBox.getSelectedId() - 1)));
            playhead->repaint();
        };
        ui::setHelp (recordModeBox, u ("Modo de grabación\n«Normal» graba desde el cursor hasta que pares. «Solo el tramo» sirve para arreglar una frase: marca el tramo en la regla, "
                                       "pon el cursor un poco antes y toca; antes y después suena lo que ya tenías. «Por tomas» repite el tramo y guarda cada vuelta como una toma: "
                                       "después eliges la mejor con el botón derecho sobre ella."));
        for (auto* b : { &monoButton, &dimButton })
        {
            b->setClickingTogglesState (true);
            b->setWantsKeyboardFocus (false);
            b->setColour (juce::TextButton::buttonOnColourId, ui::Colours::amberDeep);
            addAndMakeVisible (*b);
        }
        monoButton.setButtonText ("MONO");
        dimButton.setButtonText ("DIM");
        monoButton.setTooltip (u ("Escuchar en mono (solo los altavoces: no cambia la mezcla ni la exportación)"));
        dimButton.setTooltip (u ("Bajar la escucha 20 dB sin tocar el volumen de la mezcla"));
        ui::setHelp (monoButton, u ("Escucha en mono\nSuma los dos lados en los altavoces, como un móvil o un altavoz pequeño. Si algo desaparece o pierde cuerpo, hay fase cancelada: "
                                    "mira la correlación de la pantalla y usa «Utilidad de canal» para invertir o alinear esa pista. No afecta a la exportación."));
        ui::setHelp (dimButton, u ("Atenuar la escucha\nBaja lo que oyes 20 dB para hablar o descansar el oído, sin perder el volumen que tenías. No afecta a la exportación."));
        writeButton.setButtonText (u ("Escribir"));
        writeButton.setClickingTogglesState (true);
        writeButton.setColour (juce::TextButton::buttonOnColourId, ui::Colours::bad.darker (0.3f));
        writeButton.onClick = [this] { studio.setAutomationWrite (writeButton.getToggleState()); };
        monoButton.onClick = [this] { studio.setMonitorMono (monoButton.getToggleState()); };
        dimButton.onClick = [this] { studio.setMonitorDim (dimButton.getToggleState()); };
        ui::setHelp (gridBox, u ("Rejilla\nAl mover tomas o seleccionar tramos se ajustan a compases, tiempos o fracciones. Mantén Mayús para moverlos libremente."));

        for (auto* b : std::initializer_list<juce::Button*> { &saveButton, &rewindButton, &playButton, &stopButton, &recordButton,
                         &captureButton, &metersButton, &tapButton, &linkButton, &addTrackButton, &undoButton, &redoButton, &loopButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }

        // --- Tempo, compás, metrónomo
        ui::styleCaption (tempoCaption, u ("TEMPO"));
        ui::styleCaption (meterCaption, u ("COMPÁS"));
        ui::styleCaption (countCaption, u ("CUENTA PREVIA"));
        ui::styleCaption (clickCaption, u ("CLIC"));
        ui::styleCaption (masterCaption, u ("GENERAL"));
        ui::styleCaption (zoomCaption, u ("ZOOM"));
        addAndMakeVisible (zoomCaption);
        for (auto* l : { &tempoCaption, &meterCaption, &countCaption, &clickCaption, &masterCaption })
            addAndMakeVisible (*l);

        tempoBox.setValue (studio.getTempo());
        tempoBox.setTooltip (u ("Tempo del principio de la canción: haz clic y escríbelo, o arrástralo arriba o abajo (con Mayús, décimas). Para cambiarlo a mitad: botón derecho en la regla de compases"));
        tempoBox.onChange = [this] (double bpm) { applyTempoMap (studio.getTempoMap().withInitial (bpm, studio.getBeatsPerBar()), u ("Cambiar el tempo")); };
        addAndMakeVisible (tempoBox);

        for (int beats : { 2, 3, 4, 5, 6, 7, 9, 12 })
            meterBox.addItem (meterText (beats), beats);
        meterBox.setTooltip (u ("Tiempos por compás"));
        meterBox.onChange = [this] { applyTempoMap (studio.getTempoMap().withInitial (studio.getTempo(), meterBox.getSelectedId()), u ("Cambiar el compás")); };
        addAndMakeVisible (meterBox);

        countInBox.addItem (u ("Sin cuenta"), 1);
        countInBox.addItem (u ("1 compás"), 2);
        countInBox.addItem (u ("2 compases"), 3);
        countInBox.setTooltip (u ("Compases de metrónomo antes de empezar a grabar"));
        countInBox.onChange = [this] { studio.setCountInBars (countInBox.getSelectedId() - 1); studio.markDirty(); };
        addAndMakeVisible (countInBox);

        styleToggleButton (clickToggle, u ("Metrónomo: se oye mientras tocas, pero nunca se graba ni se exporta"));
        clickToggle.setColour (juce::TextButton::buttonOnColourId, ui::Colours::amberDeep);
        clickToggle.onClick = [this] { studio.setClickEnabled (clickToggle.getToggleState()); studio.markDirty(); };
        addAndMakeVisible (clickToggle);

        clickVolume.setRange (0.0, 1.0, 0.0);
        clickVolume.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        clickVolume.setTooltip (u ("Volumen del metrónomo"));
        clickVolume.onValueChange = [this] { studio.setClickVolume (static_cast<float> (clickVolume.getValue())); studio.markDirty(); };
        addAndMakeVisible (clickVolume);

        masterVolume.setRange (0.0, 1.5, 0.0);
        masterVolume.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
        masterVolume.setDoubleClickReturnValue (true, 1.0);
        masterVolume.setTooltip (u ("Volumen general del estudio. Para automatizarlo (un fundido final...): menú Edición > Automatización del máster"));
        connectSlider (masterVolume, studio, [] { return studio::StudioEngine::masterIndex; }, volumeId);
        addAndMakeVisible (masterVolume);

        // --- Pistas
        ruler = std::make_unique<Ruler> (*this);
        trackList = std::make_unique<TrackList> (*this);
        playhead = std::make_unique<Playhead> (*this);
        addAndMakeVisible (*ruler);
        viewport.setViewedComponent (trackList.get(), false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
        addAndMakeVisible (*playhead);

        hScroll.setAutoHide (false);
        hScroll.addListener (this);
        addAndMakeVisible (hScroll);

        zoomSlider.setRange (5.0, 400.0, 0.0);
        zoomSlider.setSkewFactorFromMidPoint (50.0);
        zoomSlider.setTooltip (u ("Zoom horizontal"));
        zoomSlider.setValue (settings.getDoubleValue (zoomKey, 40.0), juce::dontSendNotification);
        pxPerSecond = zoomSlider.getValue();
        zoomSlider.onValueChange = [this]
        {
            pxPerSecond = zoomSlider.getValue();
            settings.setValue (zoomKey, pxPerSecond);
            updateScrollRange();
        };
        addAndMakeVisible (zoomSlider);

        pedalboard.setCollapsible (false);           // la abre y la cierra su pestaña
        pedalboard.onShowAutomation = [this] (int track, const studio::AutomationId& id) { showCurve (track, id); };
        addAndMakeVisible (pedalboard);

        // --- Sin proyecto
        emptyTitle.setText (u ("Estudio de grabación"), juce::dontSendNotification);
        emptyTitle.setFont (ui::titleFont (30.0f));
        emptyTitle.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        emptyTitle.setJustificationType (juce::Justification::centred);
        emptyText.setText (u ("Graba por capas: la batería o el teclado primero y después la guitarra, el bajo o la voz encima.\n"
                              "Cada pista tiene su pedalera de efectos y el metrónomo se oye pero nunca se graba.\n"
                              "Consejo: usa auriculares al grabar con micrófono para que no se cuele lo que suena."),
                           juce::dontSendNotification);
        emptyText.setFont (ui::makeFont (15.0f));
        emptyText.setColour (juce::Label::textColourId, ui::Colours::textDim);
        emptyText.setJustificationType (juce::Justification::centred);
        emptyLast.setButtonText (u ("Abrir el último"));
        emptyNew.onClick = [this] { newProject(); };
        emptyOpen.onClick = [this] { openProject(); };
        emptyLast.onClick = [this] { openProjectFolder (app::lastSong (settings)); };
        ui::setPrimary (emptyNew);
        for (auto* c : std::initializer_list<juce::Component*> { &emptyTitle, &emptyText, &emptyNew, &emptyOpen, &emptyLast })
            addChildComponent (*c);

        setUpWorkspace();
        playhead->toFront (false);
        studio.addChangeListener (this);

        // Reabrir el último proyecto
        if (const auto last = app::lastSong (settings); reopenLastSong && ! studio.hasProject() && last != juce::File())
        {
            const auto error = studio.openProject (last);
            if (error.isNotEmpty())
                showWarnings (juce::StringArray::fromLines (error));
            studio.recoverInterruptedTakes();     // sus avisos salen con los de la grabación
            offerAutosave();
        }

        rebuildRows();
        keyTexts.watch ([this]
        {
            updateShortcutTexts();
            resized();          // al elegir otro programa cambia también el sitio de los paneles
        });
        updateControls();
        startTimerHz (30);
    }

    void StudioComponent::scrollBarMoved (juce::ScrollBar*, double start)
    {
        viewStart = start;
        updateScrollRange();
        ruler->repaint();
        trackList->repaint();
        playhead->repaint();
    }

    StudioComponent::~StudioComponent()
    {
        *alive = false;
        hScroll.removeListener (this);
        stopTimer();
        studio.removeChangeListener (this);
        link.removeChangeListener (this);
        studio.setPluginLoader (nullptr);
        studio.setInstrumentLoader (nullptr);
        pluginWindow.reset();
        midiEffectsWindow.reset();
        metersWindow.reset();
        masteringWindow.reset();
        if (pianoRoll != nullptr)
            if (auto* dw = pianoRoll->findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);     // se borra sola (solo usa el motor, que sigue vivo)
        previewPlayer.pause();
        previewPool.removeAllJobs (true, 10000);
        dockedRoll.reset();
        mixer.reset();
        browser.reset();
        pedalboard.detach();
        trackList->clear();
    }

    void StudioComponent::saveOnExit()
    {
        if (studio.isRecording())
            studio.stop();
        studio.completeRecording (true);     // las tomas que se estaban cerrando entran antes de guardar
        if (studio.hasProject() && studio.isDirty())
            studio.saveProject();
    }

    double StudioComponent::sampleRate() const noexcept
    {
        const double sr = studio.getSampleRate();
        return sr > 0.0 ? sr : 48000.0;
    }

    std::int64_t StudioComponent::secondsToSamples (double s) const noexcept
    {
        return static_cast<std::int64_t> (std::llround (s * sampleRate()));
    }

    double StudioComponent::samplesToSeconds (std::int64_t s) const noexcept
    {
        return static_cast<double> (s) / sampleRate();
    }

    // =====================================================================================
    void StudioComponent::rebuildRows()
    {
        const bool sameProject = std::exchange (curvesProject, studio.getProjectFolder()) == studio.getProjectFolder();
        if (! sameProject)
        {
            shownCurves.clear();
            masteringWindow.reset();        // era de la otra canción
        }            // otro proyecto: sus pistas son otras aunque se numeren igual
        trackList->clear();

        for (int i = 0; i < studio.getNumTracks(); ++i)
        {
            auto row = std::make_unique<TrackRow> (*this, i);
            trackList->addAndMakeVisible (*row);
            trackList->rows.push_back (std::move (row));
        }

        if (const int now = studio.trackIndexForId (selectedTrackId); sameProject && now >= 0)
            selectedTrack = now;
        if (selectedTrack >= studio.getNumTracks())
            selectedTrack = studio.getNumTracks() - 1;
        if (selectedTrack < 0 && studio.getNumTracks() > 0)
            selectedTrack = 0;
        selectedTrackId = selectedTrack >= 0 ? studio.getTrack (selectedTrack).id : 0;
        // Una pista nueva no quita la toma elegida
        if (! sameProject)
        {
            selectedClips.clear();
            selectedTracks.clear();
            primaryClip = 0;
            closeClipEffects();
        }
        if (! sameProject || selectedTrack < 0 || selectedClip >= static_cast<int> (studio.getTrack (selectedTrack).clips.size()))
            selectedClip = -1;
        if (selection.lastTrack >= studio.getNumTracks() || ! studio.hasProject())
            selection = {};

        if (pedalboard.getTrack() != selectedTrack && ! pedalboard.isShowingMaster())
            showChainOf (selectedTrack);

        syncCurveRows();
        syncLaneRows();
        syncClipSelection();
        resized();
        for (auto& r : trackList->rows)
            r->syncFromModel();
        repaint();                      // al pasar de «sin proyecto» a uno abierto cambia todo el fondo
    }

    void StudioComponent::syncCurveRows()
    {
        // Curvas de pistas, pedales o envíos que ya no están: se deja de mostrarlas
        for (auto it = shownCurves.begin(); it != shownCurves.end();)
        {
            const int index = it->first == 0 ? studio::StudioEngine::masterIndex : studio.trackIndexForId (it->first);
            const bool exists = studio.hasProject() && (it->first == 0 || index >= 0);
            std::erase_if (it->second, [&] (const auto& id) { return ! exists || ! studio.describeAutomation (index, id); });
            it = it->second.empty() ? shownCurves.erase (it) : std::next (it);
        }
        if (trackList->syncCurves())
            resized();
    }

    // =====================================================================================
    // Automatización, buses y congelar
    // =====================================================================================
    void StudioComponent::showCurve (int trackIndex, const studio::AutomationId& id)
    {
        const bool master = trackIndex == studio::StudioEngine::masterIndex;
        if (! master && ! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()))
            return;
        const int key = master ? 0 : studio.getTrack (trackIndex).id;
        auto& ids = shownCurves[key];
        if (std::find (ids.begin(), ids.end(), id) == ids.end())
            ids.push_back (id);
        syncCurveRows();
        // Que se vea: si queda fuera, se desplaza la lista lo justo
        for (const auto& c : trackList->curves)
            if (c->key == key && c->id == id)
            {
                const int top = viewport.getViewPositionY(), height = viewport.getMaximumVisibleHeight();
                if (c->getBottom() > top + height)
                    viewport.setViewPosition (0, c->getBottom() - height);
                else if (c->getY() < top)
                    viewport.setViewPosition (0, c->getY());
            }
    }

    void StudioComponent::hideCurve (int trackIndex, const std::optional<studio::AutomationId>& id)
    {
        // Lo pide el propio carril desde uno de sus menús: se borra cuando haya terminado
        const int key = trackIndex == studio::StudioEngine::masterIndex ? 0
                      : juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()) ? studio.getTrack (trackIndex).id : -1;
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<StudioComponent> (this), key, id]
        {
            if (safe == nullptr)
                return;
            if (const auto it = safe->shownCurves.find (key); it != safe->shownCurves.end())
                std::erase_if (it->second, [&id] (const auto& shown) { return ! id || shown == *id; });
            safe->syncCurveRows();
        });
    }

    void StudioComponent::showCurveMenu (int trackIndex, juce::Component* target)
    {
        const bool master = trackIndex == studio::StudioEngine::masterIndex;
        const auto list = studio.getAutomatable (trackIndex);
        const auto found = shownCurves.find (master ? 0 : studio.getTrack (trackIndex).id);
        const auto shown = found != shownCurves.end() ? found->second : std::vector<studio::AutomationId> {};
        const auto isShown = [&shown] (const studio::AutomationId& id) { return std::find (shown.begin(), shown.end(), id) != shown.end(); };
        juce::PopupMenu m, pedal;
        m.addSectionHeader (u ("Ver y dibujar la curva de..."));
        juce::String pedalName;
        int inPedal = 0;
        const juce::String separator = juce::String::fromUTF8 (" · ");
        auto closePedal = [&]
        {
            if (inPedal > 0)
                m.addSubMenu (pedalName, pedal);
            pedal.clear();
            inPedal = 0;
        };
        for (size_t i = 0; i < list.size(); ++i)
        {
            const auto& info = list[i];
            const auto* lane = studio.findAutomation (trackIndex, info.id);
            const bool current = isShown (info.id);
            const auto mark = lane != nullptr ? juce::String::fromUTF8 (lane->enabled ? "  \u25cf" : "  \u25cb") : juce::String();    // tiene curva (apagada)
            if (info.id.target != studio::AutomationTarget::pedal)
            {
                m.addItem (100 + static_cast<int> (i), info.name + mark, true, current);
                continue;
            }
            const auto name = info.name.upToFirstOccurrenceOf (separator, false, false);
            // Un plugin puede tener cientos de mandos: de 40 en 40
            const auto group = inPedal >= 40 && pedalName.startsWith (name) ? name + " (" + juce::String (static_cast<int> (i) + 1) + "...)" : pedalName.startsWith (name) ? pedalName : name;
            if (group != pedalName)
            {
                closePedal();
                pedalName = group;
            }
            pedal.addItem (100 + static_cast<int> (i), info.name.fromFirstOccurrenceOf (separator, false, false) + mark, true, current);
            ++inPedal;
        }
        closePedal();
        m.addSeparator();
        const auto& written = studio.getAutomation (trackIndex);
        m.addItem (3, u ("Ver todas las que tienen curva"), std::any_of (written.begin(), written.end(), [&] (const auto& l) { return ! isShown (l.id); }));
        m.addItem (1, u ("Ocultar todos sus carriles"), ! shown.empty());
        m.addItem (2, u ("Escribir al mover los mandos (W)"), true, studio.isAutomationWrite());
        auto options = juce::PopupMenu::Options();
        if (target != nullptr)
            options = options.withTargetComponent (target);
        std::weak_ptr<bool> weak = alive;
        const int trackId = master ? 0 : studio.getTrack (trackIndex).id;
        m.showMenuAsync (options, [this, weak, list, trackId] (int r)
        {
            if (weak.lock() == nullptr || r == 0)
                return;
            const int index = trackId == 0 ? studio::StudioEngine::masterIndex : studio.trackIndexForId (trackId);
            if (trackId != 0 && index < 0)
                return;
            if (r == 1)
                hideCurve (index, std::nullopt);
            else if (r == 2)
                studio.setAutomationWrite (! studio.isAutomationWrite());
            else if (r == 3)
            {
                for (const auto& lane : studio.getAutomation (index))
                    showCurve (index, lane.id);
            }
            else if (r >= 100 && r - 100 < static_cast<int> (list.size()))
            {
                // Elegir una que ya se ve la quita de la vista
                const auto& id = list[static_cast<size_t> (r - 100)].id;
                const auto& now = shownCurves[trackId];
                if (std::find (now.begin(), now.end(), id) != now.end())
                    hideCurve (index, id);
                else
                    showCurve (index, id);
            }
        });
    }

    void StudioComponent::showKnobMenu (int trackIndex, const studio::AutomationId& id)
    {
        juce::PopupMenu m;
        m.addItem (1, u ("Automatizar: ver y dibujar su curva"));
        m.addItem (2, u ("Borrar su automatización"), studio.findAutomation (trackIndex, id) != nullptr);
        m.addItem (3, u ("Escribir al mover los mandos (W)"), true, studio.isAutomationWrite());
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options(), [this, weak, trackIndex, id] (int r)
        {
            if (weak.lock() == nullptr)
                return;
            if (r == 1)
                showCurve (trackIndex, id);
            else if (r == 2)
                studio.setAutomationPoints (trackIndex, id, {}, u ("Borrar la curva de automatización"));
            else if (r == 3)
                studio.setAutomationWrite (! studio.isAutomationWrite());
        });
    }

    void StudioComponent::showRoutePanel (int trackIndex, juce::Component& target)
    {
        if (! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()) || studio.getTrack (trackIndex).isControl() || studio.isRecording() || exporting)
            return;
        auto panel = std::make_unique<RoutePanel> (studio, trackIndex);
        std::weak_ptr<bool> weak = alive;
        panel->onShowAutomation = [this, weak] (int track, const studio::AutomationId& id)
        {
            if (weak.lock() != nullptr)
                showCurve (track, id);
        };
        juce::CallOutBox::launchAsynchronously (std::move (panel), target.getScreenBounds(), nullptr);
    }

    void StudioComponent::editTempoChange (int bar)
    {
        const auto& map = studio.getTempoMap();
        const double seconds = map.secondsOfBar (bar);
        auto* window = new juce::AlertWindow (bar > 1 ? u ("Tempo desde el compás ") + juce::String (bar) : u ("Tempo del principio"),
                                              u ("Vale hasta el siguiente cambio."), juce::MessageBoxIconType::NoIcon, this);
        window->addTextEditor ("bpm", juce::String (map.bpmAtSeconds (seconds), 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".").replaceCharacter ('.', ','), u ("Pulsos por minuto (30 a 300):"));
        juce::StringArray meters;
        for (int beats = 1; beats <= studio::TempoMap::maxBeatsPerBar; ++beats)
            meters.add (meterText (beats));
        window->addComboBox ("meter", meters, u ("Compás:"));
        window->getComboBoxComponent ("meter")->setSelectedItemIndex (map.beatsPerBarOfBar (bar) - 1, juce::dontSendNotification);
        window->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        window->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, window, bar] (int ok)
        {
            if (weak.lock() == nullptr || ok == 0)
                return;
            const double bpm = window->getTextEditorContents ("bpm").trim().replaceCharacter (',', '.').getDoubleValue();
            const int beats = window->getComboBoxComponent ("meter")->getSelectedItemIndex() + 1;
            if (bpm < studio::TempoMap::minBpm || bpm > studio::TempoMap::maxBpm)
            {
                showWarnings ({ u ("El tempo va de 30 a 300 pulsos por minuto.") });
                return;
            }
            const auto& now = studio.getTempoMap();
            if (bar <= 1)
            {
                applyTempoMap (now.withInitial (bpm, beats), u ("Cambiar el tempo"));
                return;
            }
            auto changes = now.getChanges();
            std::erase_if (changes, [bar] (const studio::TempoChange& c) { return c.bar == bar; });
            changes.push_back ({ bar, bpm, beats });
            applyTempoMap (studio::TempoMap (now.getInitialBpm(), now.getInitialBeatsPerBar(), std::move (changes)), u ("Cambio de tempo"));
        }), true);
        if (auto* editor = window->getTextEditor ("bpm"))
        {
            editor->selectAll();
            editor->grabKeyboardFocus();
        }
    }

    void StudioComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
    {
        if (source == &link)
        {
            refreshLink();
            return;
        }
        // La ventana del plugin se cierra si su instrumento ya no está en esa pista
        if (pluginWindow != nullptr
            && (! juce::isPositiveAndBelow (pluginWindowTrack, studio.getNumTracks()) || studio.getTrackInstrument (pluginWindowTrack) != pluginWindowInstrument))
            pluginWindow.reset();
        if (midiEffectsWindow != nullptr && studio.trackIndexForId (midiEffectsTrack) < 0)
            midiEffectsWindow.reset();
        if (static_cast<int> (trackList->rows.size()) != studio.getNumTracks())
        {
            rebuildRows();
        }
        else
        {
            followSelectedTrack();
            syncCurveRows();
            syncLaneRows();
            syncClipSelection();
            if (shownListHeight != trackList->contentHeight())      // una carpeta que se abre o se cierra, al deshacer o desde fuera
                resized();
            for (auto& r : trackList->rows)
                r->syncFromModel();
        }
        syncClipEffects();
        if (mixer != nullptr)
            mixer->refresh();
        updateControls();
        updateScrollRange();
    }

    void StudioComponent::updateControls()
    {
        const bool project = studio.hasProject();
        const bool recording = studio.isRecording();
        const bool busy = recording || exporting;

        for (auto* c : std::initializer_list<juce::Component*> { &emptyTitle, &emptyText, &emptyNew, &emptyOpen })
            c->setVisible (! project);
        emptyLast.setVisible (! project && app::lastSong (settings) != juce::File());

        for (auto* c : std::initializer_list<juce::Component*> { &saveButton, &rewindButton, &playButton, &stopButton,
                                                                 &recordButton, &captureButton, &metersButton, &addTrackButton, &undoButton, &redoButton, &loopButton,
                                                                 &tempoBox, &meterBox,
                                                                 &clickToggle, &clickVolume, &masterVolume, &tempoCaption, &meterCaption,
                                                                 &clickCaption, &masterCaption, &zoomCaption, ruler.get(), &viewport,
                                                                 playhead.get(), &hScroll, &zoomSlider, &gridBox, &monoButton, &dimButton, &writeButton })
            c->setVisible (project);
        updateWorkspace();
        saveButton.setEnabled (project && ! busy);
        captureButton.setEnabled (project && ! busy && studio.canCaptureMidi());
        tapButton.setEnabled (project && ! recording);
        addTrackButton.setEnabled (project && ! busy && studio.getNumTracks() < studio::StudioEngine::maxTracks);
        undoButton.setEnabled (project && studio.canUndo());
        redoButton.setEnabled (project && studio.canRedo());
        undoButton.setTooltip (studio.canUndo() ? u ("Deshacer: ") + studio.getUndoDescription() + withKey (" (Ctrl+Z)", StudioCommand::undo) : u ("Nada que deshacer"));
        redoButton.setTooltip (studio.canRedo() ? u ("Rehacer: ") + studio.getRedoDescription() + withKey (" (Ctrl+Y)", StudioCommand::redo) : u ("Nada que rehacer"));
        loopButton.setEnabled (project);
        loopButton.setToggleState (studio.isLoopEnabled(), juce::dontSendNotification);
        ui::setPrimary (loopButton, studio.isLoopEnabled());
        tempoBox.setEnabled (! recording);
        meterBox.setEnabled (! recording);
        recordModeBox.setEnabled (! recording);
        recordModeBox.setSelectedId (static_cast<int> (studio.getRecordMode()) + 1, juce::dontSendNotification);
        monoButton.setToggleState (studio.isMonitorMono(), juce::dontSendNotification);
        dimButton.setToggleState (studio.isMonitorDim(), juce::dontSendNotification);
        writeButton.setToggleState (studio.isAutomationWrite(), juce::dontSendNotification);

        if (tappedBpm <= 0.0)
            tempoBox.setValue (studio.getTempo());
        meterBox.setSelectedId (studio.getBeatsPerBar(), juce::dontSendNotification);
        if (meterBox.getSelectedId() == 0)
        {
            meterBox.addItem (juce::String (studio.getBeatsPerBar()) + "/4", studio.getBeatsPerBar());
            meterBox.setSelectedId (studio.getBeatsPerBar(), juce::dontSendNotification);
        }
        countInBox.setSelectedId (studio.getCountInBars() + 1, juce::dontSendNotification);
        clickToggle.setToggleState (studio.isClickEnabled(), juce::dontSendNotification);
        clickVolume.setValue (studio.getClickVolume(), juce::dontSendNotification);
        syncSlider (masterVolume, studio, studio::StudioEngine::masterIndex, volumeId);

        ui::setPrimary (playButton, studio.isPlaying());        // encendido mientras suena, como en cualquier DAW
        recordButton.setToggleState (recording, juce::dontSendNotification);
        repaint (transportBounds);
    }

    void StudioComponent::updateScrollRange()
    {
        const double visible = std::max (1.0, (viewport.getWidth() - headerWidth - viewport.getScrollBarThickness()) / pxPerSecond);
        const double total = std::max ({ 120.0, samplesToSeconds (studio.getProjectLength()) + 30.0,
                                         samplesToSeconds (studio.getPosition()) + 10.0, viewStart + visible });
        hScroll.setRangeLimits (0.0, total, juce::dontSendNotification);
        hScroll.setCurrentRange (viewStart, visible, juce::dontSendNotification);
        ruler->repaint();
        trackList->repaint();
        playhead->repaint();
    }

    std::pair<float, float> StudioComponent::trackLevels (int index) const
    {
        return juce::isPositiveAndBelow (index, static_cast<int> (trackList->rows.size())) ? trackList->rows[static_cast<size_t> (index)]->levels() : std::pair (0.0f, 0.0f);
    }

    void StudioComponent::revealTrack (int index)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int> (trackList->rows.size())))
        {
            // Recién creada: su fila llega con el aviso de cambios
            if (index < studio.getNumTracks())
                juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<StudioComponent> (this), index]
                {
                    if (safe != nullptr && index < static_cast<int> (safe->trackList->rows.size()))
                        safe->revealTrack (index);
                });
            return;
        }
        const auto b = trackList->rows[static_cast<size_t> (index)]->getBounds();
        const int top = viewport.getViewPositionY(), height = viewport.getMaximumVisibleHeight();
        if (b.getY() < top)
            viewport.setViewPosition (0, b.getY());
        else if (b.getBottom() > top + height)
            viewport.setViewPosition (0, b.getBottom() - height);
    }

    std::int64_t StudioComponent::dropPositionAt (const BrowserItem& item, int x) const
    {
        const double seconds = std::max (0.0, xToSeconds (x - headerWidth));
        if (item.kind != BrowserItem::Kind::rhythm)
            return snapSamples (seconds, false);
        const auto& map = studio.getTempoMap();         // un ritmo, siempre a principio de compás
        return map.sampleAtBeat (map.snapBeat (map.beatAtSeconds (seconds), 0.0), sampleRate());
    }

    void StudioComponent::repaintTracks()
    {
        ruler->repaint();
        trackList->repaint();
    }

    void StudioComponent::closePluginWindow (int trackIndex)
    {
        if (pluginWindowTrack == trackIndex)
            pluginWindow.reset();
    }

    void StudioComponent::syncTrackRow (int index)
    {
        if (juce::isPositiveAndBelow (index, static_cast<int> (trackList->rows.size())))
            trackList->rows[static_cast<size_t> (index)]->syncFromModel();
    }

    void StudioComponent::selectTrack (int index)
    {
        selectedTracks.clear();
        selectedClips.clear();
        primaryClip = 0;
        selectedClip = -1;
        focusTrack (index);
    }

    void StudioComponent::focusTrack (int index)
    {
        selectedTrack = index;
        selectedTrackId = juce::isPositiveAndBelow (index, studio.getNumTracks()) ? studio.getTrack (index).id : 0;
        if (browser != nullptr && selectedTrackId != soundTrackId)
            browser->stopChoosing();
        showChainOf (index);
        refreshTrackLooks();
        if (mixer != nullptr)
            mixer->reveal (index);
    }

    void StudioComponent::showChainOf (int index)
    {
        // Por una carpeta o un VCA no pasa sonido: no llevan pedales
        pedalboard.setTrack (juce::isPositiveAndBelow (index, studio.getNumTracks()) && studio.getTrack (index).isControl() ? -1 : index);
    }

    void StudioComponent::refreshTrackLooks()
    {
        for (auto& r : trackList->rows)
            r->syncFromModel();
        if (mixer != nullptr)
            mixer->repaint();
    }

    void StudioComponent::syncLaneRows()
    {
        if (trackList->syncLanes())
            resized();
    }

    void StudioComponent::dropCopies (const ClipDrag& drag)
    {
        if (drag.delta == 0 && drag.trackDelta == 0)
            return;
        const auto c = studio.copyClips (selectedClips);
        int first = studio.getNumTracks();
        std::int64_t start = std::numeric_limits<std::int64_t>::max();
        for (const int uid : selectedClips)
            if (const auto at = studio.findClip (uid); at.track >= 0)
            {
                first = std::min (first, at.track);
                start = std::min (start, studio.getTrack (at.track).clips[static_cast<size_t> (at.clip)].start);
            }
        if (c.isEmpty())
            return;
        first += drag.trackDelta;
        start += drag.delta;
        const auto before = allClips();
        if (studio.ripplePaste (c, first, start, ripple, u ("Copiar toma")))
            selectPasted (first, first + static_cast<int> (c.tracks.size()) - 1, start, start + c.length, before);
    }

    void StudioComponent::dragClips (std::int64_t delta, int trackDelta, bool copy)
    {
        for (const int uid : selectedClips)
            if (const auto at = studio.findClip (uid); at.track >= 0)
                delta = std::max (delta, -studio.getTrack (at.track).clips[static_cast<size_t> (at.clip)].start);
        clipDrag = { true, delta, trackDelta != 0 && studio.canMoveClips (selectedClips, trackDelta) ? trackDelta : 0, copy };
        trackList->repaint();
    }

    std::unique_ptr<juce::Component> StudioComponent::makeToolWindow (juce::Component* content, const juce::String& title, std::function<void()> onClose)
    {
        auto window = std::make_unique<PluginWindow> (content, title, std::move (onClose));
        window->setResizable (true, false);
        window->setResizeLimits (620, 250, 1900, 700);
        return window;
    }

    // =====================================================================================
    void StudioComponent::timerCallback()
    {
        // Grabación: aunque la página no se vea. Si el dispositivo se paró grabando (interfaz
        // desconectada, cambio de ajustes), las tomas se cierran con lo grabado hasta ese momento.
        if (studio.takeRecordingInterrupted())
        {
            studio.stop();
            studio.addWarning (u ("La grabación se ha parado porque el dispositivo de audio dejó de funcionar "
                                  "(¿se desconectó la interfaz o se cambiaron sus ajustes?). Lo grabado hasta ese momento se ha guardado."));
        }
        checkSystemAudio();
        // Las tomas que se cargaban en segundo plano entran en sus pistas
        if (studio.completeRecording (false))
            updateControls();

        // Autoguardado cada 2 minutos si hay cambios sin guardar (en project.autosave.xml)
        if (++autosaveTicks >= 30 * 120)
        {
            autosaveTicks = 0;
            if (const auto error = studio.autosave(); error.isNotEmpty())
                studio.addWarning (error);
        }

       #if ! JUCE_LINUX
        // Los medidores se miran mientras se mezcla: delante del programa, pero no de otros (en Linux, cambiarlo rehace la ventana)
        if (const bool front = juce::Process::isForegroundProcess(); metersWindow != nullptr && metersWindow->isAlwaysOnTop() != front)
            metersWindow->setAlwaysOnTop (front);
       #endif

        if (! isShowing())
            return;

        if (studio.needsSampleRateReload())
        {
            pedalboard.detach();
            trackList->clear();
            const auto error = studio.reloadForSampleRate();
            rebuildRows();
            if (error.isNotEmpty())
                showWarnings (juce::StringArray::fromLines (error));
        }

        const auto warnings = studio.takeWarnings();
        if (! warnings.isEmpty())
            showWarnings (warnings);

        if (++diskCheckTicks >= 30)    // una vez por segundo
        {
            diskCheckTicks = 0;
            // Lo mismo, una vez por minuto como mucho: un disco lento no puede llenar la pantalla de avisos
            if (const auto slow = studio.takeDiskWarning(); slow.isNotEmpty())
                if (const auto now = juce::Time::getMillisecondCounter(); lastDiskWarning == 0 || now - lastDiskWarning > 60000)
                {
                    lastDiskWarning = std::max<juce::uint32> (1, now);
                    showWarnings ({ slow });
                }
            libraryManager.refreshFromDisk();
            checkProjectOnDisk();
            checkMissingInstruments();
        }

        finishTapping();
        scrollWhileDragging();
        if (const bool can = studio.canCaptureMidi() && ! studio.isRecording() && ! exporting; captureButton.isEnabled() != can)
            captureButton.setEnabled (can);

        for (auto& r : trackList->rows)
            r->updateMeter();
        for (auto& c : trackList->curves)
            c->syncValue();
        if (mixer->isVisible())
            mixer->tick();
        if (const bool on = previewPlayer.isPlaying(); on != previewWasPlaying)
        {
            previewWasPlaying = on;
            browser->previewChanged();
        }
        syncSlider (masterVolume, studio, studio::StudioEngine::masterIndex, volumeId);
        // Con un mando recién movido ya hay algo que deshacer (moverlo no avisa a toda la interfaz)
        if (undoButton.isEnabled() != studio.canUndo() || undoShown != studio.getUndoDescription())
        {
            undoShown = studio.getUndoDescription();
            updateControls();
        }

        for (int ch = 0; ch < 2; ++ch)
        {
            masterPeak[ch] = std::max (masterPeak[ch] * 0.82f, studio.consumeMasterPeak (ch));
            if (masterPeak[ch] < silentLevel)
                masterPeak[ch] = 0.0f;
        }

        // Seguir el cursor mientras suena
        if (studio.isPlaying())
        {
            const double pos = samplesToSeconds (studio.getPosition());
            const double visible = (viewport.getWidth() - headerWidth) / pxPerSecond;
            if (pos > viewStart + visible * 0.92 || pos < viewStart)
            {
                viewStart = std::max (0.0, pos - visible * 0.1);
                updateScrollRange();
            }
        }

        studio.updateMidiPorts();       // si se enchufó algo mientras no se podía cambiar
        // Encendido mientras suena, como en cualquier DAW; esperando al compás de los demás (Link), parpadea
        ui::setPrimary (playButton, studio.isPlaying() || (studio.isWaitingToPlay() && juce::Time::getMillisecondCounter() / 250 % 2 == 0));
        recordButton.setToggleState (studio.isRecording(), juce::dontSendNotification);
        // Parado y en silencio nada se mueve: basta con repasar los textos unas veces por segundo
        const auto position = studio.getPosition();
        const bool lively = studio.isPlaying() || studio.isRecording() || position != shownPosition || masterPeak[0] > 0.0f || masterPeak[1] > 0.0f;
        shownPosition = position;
        idleRefreshTicks = lively ? 0 : idleRefreshTicks + 1;
        if (studio.isPlaying() && ! studio.isRecording() && ++playingRefreshTicks % 6 != 0)
        {
            playhead->repaintMovement();
            repaint (transportBounds);
        }
        else if (lively || idleRefreshTicks % 6 == 1)
        {
            playhead->repaint();
            repaint (transportBounds);
        }
    }

    void StudioComponent::visibilityChanged()
    {
        if (isVisible())
        {
            for (auto& r : trackList->rows)
                r->syncFromModel();   // las entradas activas pudieron cambiar
            updateScrollRange();
        }
    }

    bool StudioComponent::keyPressed (const juce::KeyPress& key)
    {
        const auto command = shortcuts.find (key);
        if (! studio.hasProject() && command != StudioCommand::newProject && command != StudioCommand::openProject)
            return false;
        if (command != StudioCommand::none)
            return perform (command);
        if (key == juce::KeyPress::escapeKey && (selection.active || ! selectedClips.empty() || selectedTracks.size() > 1))
        {
            clearSelection();
            selectTrack (selectedTrack);
            return true;
        }
        return false;
    }

    bool StudioComponent::perform (StudioCommand command)
    {
        using C = StudioCommand;
        const bool recording = studio.isRecording();
        switch (command)
        {
            case C::none:         return false;
            case C::play:         togglePlay(); break;
            case C::record:       toggleRecord(); break;
            case C::toStart:
                if (! recording)
                {
                    studio.locate (0);
                    revealTime (0, 0);
                }
                break;
            case C::cursorLeft:   moveCursor (-1); break;
            case C::cursorRight:  moveCursor (1); break;
            case C::trackUp:      moveToTrack (-1); break;
            case C::trackDown:    moveToTrack (1); break;
            case C::tapTempo:     tapTempo(); break;
            case C::capture:      captureMidi(); break;
            case C::loop:         toggleLoop(); break;
            case C::click:        studio.setClickEnabled (! studio.isClickEnabled()); studio.markDirty(); updateControls(); break;
            case C::undo:         if (studio.undo()) syncClipSelection(); break;
            case C::redo:         if (studio.redo()) syncClipSelection(); break;
            case C::cut:          cutSelection(); break;
            case C::copy:         copySelection(); break;
            case C::paste:        pasteAtCursor(); break;
            case C::duplicate:    duplicateSelection(); break;
            case C::remove:       deleteSelection(); break;
            case C::split:        splitAtPlayhead(); break;
            case C::selectAll:    selectAll (false); break;
            case C::selectTrack:  selectAll (true); break;
            case C::marker:       studio.addMarker (studio.getPosition()); break;
            case C::nextMarker:
            case C::previousMarker:
            {
                const auto now = studio.getPosition();
                // Hacia atrás sonando: con medio segundo de margen, para poder pasar del marcador que acaba de sonar
                const auto target = command == C::nextMarker ? studio.markerAfter (now) : studio.markerBefore (now - (studio.isPlaying() ? secondsToSamples (0.5) : 0));
                if (target >= 0)
                {
                    studio.locate (target);
                    revealTime (target, target);
                }
                break;
            }
            case C::write:        studio.setAutomationWrite (! studio.isAutomationWrite()); break;
            case C::taller:
            case C::shorter:
                if (juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks()))
                    setTrackHeight (selectedTrack, heightOf (selectedTrack) + (command == C::taller ? 24 : -24), false);
                break;
            case C::zoomIn:       zoomAround (samplesToSeconds (studio.getPosition()), pxPerSecond * 1.25); break;
            case C::zoomOut:      zoomAround (samplesToSeconds (studio.getPosition()), pxPerSecond / 1.25); break;
            case C::save:         if (! recording && ! exporting) saveProject(); break;
            case C::saveAs:       if (! recording && ! exporting) saveProjectAs(); break;
            case C::exportMix:    if (! recording && ! exporting) exportMix(); break;
            case C::addTrack:     if (addTrackButton.isEnabled()) addTrack(); break;
            case C::meters:       showMeters(); break;
            case C::mono:         studio.setMonitorMono (! studio.isMonitorMono()); updateControls(); break;
            case C::dim:          studio.setMonitorDim (! studio.isMonitorDim()); updateControls(); break;
            case C::newProject:   if (! recording && ! exporting) newProject(); break;
            case C::openProject:  if (! recording && ! exporting) openProject(); break;
            case C::masterMix:    openMastering (studio::StudioEngine::masterIndex); break;
            case C::masterTrack:  openMastering (selectedTrack); break;
            case C::importFile:   if (! recording && ! exporting) importFiles(); break;
            case C::showMixer:    toggleDock (Dock::mixer); break;
            case C::showEffects:  toggleDock (Dock::effects); break;
            case C::showEditor:   toggleEditor(); break;
            case C::showBrowser:  showBrowser (! browserOpen); break;
            case C::browseInstruments: showBrowserTab (BrowserPanel::Tab::instruments); break;
            case C::browseEffects:     showBrowserTab (BrowserPanel::Tab::effects); break;
            case C::browseLoops:       showBrowserTab (BrowserPanel::Tab::loops); break;
            case C::browseFiles:       showBrowserTab (BrowserPanel::Tab::files); break;
            case C::toolArrow:    setTool (Tool::arrow); break;
            case C::toolRange:    setTool (Tool::range); break;
            case C::toolSplit:    setTool (Tool::split); break;
            case C::toolErase:    setTool (Tool::erase); break;
            case C::toolPaint:    setTool (Tool::paint); break;
            case C::snap:         snapButton.triggerClick(); break;
            case C::mute:
            case C::solo:
            case C::arm:
            case C::monitor:      toggleTrackFlag (command); break;
            case C::automation:
                if (juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks()))
                {
                    const auto shown = shownCurves.find (studio.getTrack (selectedTrack).id);
                    if (shown != shownCurves.end() && ! shown->second.empty())
                        hideCurve (selectedTrack, std::nullopt);
                    else
                        showCurve (selectedTrack, volumeId);
                }
                break;
            case C::loopSelection:
                if (selection.active)
                    studio.setLoopRange (selection.from, selection.to);
                else if (selectedTrack >= 0 && selectedClip >= 0)
                {
                    const auto& clip = studio.getTrack (selectedTrack).clips[static_cast<size_t> (selectedClip)];
                    studio.setLoopRange (clip.start, clip.end());
                }
                if (studio.getLoopEnd() > studio.getLoopStart())
                    studio.setLoopEnabled (true);
                ruler->repaint();
                repaintOverlay();
                updateControls();
                break;
            case C::group:        groupChosen(); break;
            case C::ungroup:      ungroupChosen(); break;
            case C::ripple:       setRipple (ripple == Ripple::off ? Ripple::track : Ripple::off); break;
            case C::lanes:
                if (juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks()))
                    showTakeLanes (selectedTrack, ! (studio.getTrack (selectedTrack).controls->viewLanes.load() && ! studio.getTrack (selectedTrack).lanes.empty()));
                break;
            case C::zoomFull:     zoomTo (0.0, std::max (4.0, samplesToSeconds (studio.getProjectLength()))); break;
            case C::zoomSelection:
                if (selection.active)
                    zoomTo (samplesToSeconds (selection.from), samplesToSeconds (selection.to));
                else if (selectedTrack >= 0 && selectedClip >= 0)
                {
                    const auto& clip = studio.getTrack (selectedTrack).clips[static_cast<size_t> (selectedClip)];
                    zoomTo (samplesToSeconds (clip.start), samplesToSeconds (clip.end()));
                }
                break;
        }
        return true;
    }

    juce::String StudioComponent::withKey (const char* text, StudioCommand command) const { return shortcuts.withKey (u (text), command); }

    void StudioComponent::updateShortcutTexts()
    {
        using C = StudioCommand;
        rewindButton.setTooltip (withKey ("Ir al principio (Inicio)", C::toStart));
        playButton.setTooltip (withKey ("Reproducir / parar (Espacio)", C::play));
        recordButton.setTooltip (withKey ("Grabar en las pistas armadas (R)", C::record));
        captureButton.setTooltip (withKey ("Capturar lo que acabas de tocar sin grabar (Mayús+R)", C::capture));
        tapButton.setTooltip (withKey ("Pulsa al ritmo para poner el tempo (T)", C::tapTempo));
        loopButton.setTooltip (withKey ("Repetir un tramo: el que arrastres sobre la regla o, si no hay, lo que tengas elegido (L)", C::loop));
        saveButton.setTooltip (withKey ("Guardar el proyecto: las tomas se guardan solas al grabar (Ctrl+S)", C::save));
        writeButton.setTooltip (withKey ("Escribir automatización: lo que muevas mientras suena queda grabado (W)", C::write));
        ui::setHelp (writeButton, withKey ("Escribir automatización\nCon esto encendido, lo que muevas (volumen, panorama, silencio, envíos, mandos de los pedales, volumen general) queda grabado: "
                                              "dale a reproducir y mueve el mando. Parado, cada movimiento pone un punto en el cursor. Apágalo al terminar: los mandos seguirán solos su curva. "
                                              "Para verla o dibujarla a mano, botón A de la pista o botón derecho sobre el mando. Atajo: W.", C::write));
        const StudioCommand toolCommands[] { C::toolArrow, C::toolRange, C::toolSplit, C::toolErase, C::toolPaint };
        const char* toolTexts[] { "Flecha: mover, recortar, estirar y seleccionar", "Tramo: seleccionar un trozo de una o varias pistas",
                                  "Tijera: dividir la toma donde pulses", "Goma: borrar la toma donde pulses", "Lápiz: dibujar una toma vacía en una pista MIDI" };
        const auto tip = [this] (const char* text, C command)
        {
            const auto keyText = shortcuts.text (command);
            return keyText.isEmpty() ? u (text) : u (text) + " (" + keyText + ")";
        };
        for (int i = 0; i < 5; ++i)
            toolButtons[i].setTooltip (tip (toolTexts[i], toolCommands[i]));
        snapButton.setTooltip (tip ("Ajustar a la rejilla lo que arrastres (Mayús: al revés)", C::snap));
        browserButton.setTooltip (tip ("Explorador: instrumentos, efectos, ritmos y archivos para arrastrar", C::showBrowser));
        dockTabs[0].setTooltip (tip ("Mezclador", C::showMixer));
        dockTabs[1].setTooltip (tip ("Pedalera de la pista elegida o del máster", C::showEffects));
        dockTabs[2].setTooltip (tip ("Editor de notas de la toma MIDI elegida", C::showEditor));
        clickToggle.setTooltip (tip ("Metrónomo: se oye mientras tocas, pero nunca se graba ni se exporta", C::click));
        updateControls();
        trackList->repaint();
    }

    void StudioComponent::renameMarker (int index)
    {
        const auto& markers = studio.getMarkers();
        if (! juce::isPositiveAndBelow (index, static_cast<int> (markers.size())))
            return;
        const auto position = markers[static_cast<size_t> (index)].position;
        auto* window = new juce::AlertWindow (u ("Marcador"), u ("Nombre (estrofa, estribillo...):"), juce::MessageBoxIconType::NoIcon, this);
        window->addTextEditor ("name", markers[static_cast<size_t> (index)].name);
        window->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        window->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, window, position] (int ok)
        {
            if (weak.lock() == nullptr || ok == 0)
                return;
            // Por posición: la lista pudo cambiar mientras tanto
            const auto& now = studio.getMarkers();
            for (size_t i = 0; i < now.size(); ++i)
                if (now[i].position == position)
                {
                    studio.renameMarker (static_cast<int> (i), window->getTextEditorContents ("name"));
                    break;
                }
        }), true);
        if (auto* editor = window->getTextEditor ("name"))
        {
            editor->selectAll();
            editor->grabKeyboardFocus();
        }
    }

    void StudioComponent::toggleLoop()
    {
        if (studio.getLoopEnd() <= studio.getLoopStart())
        {
            // Sin tramo marcado: lo elegido o, si no hay nada, cuatro compases desde el cursor
            auto from = selection.from, to = selection.to;
            if (! selection.active)
            {
                if (selectedTrack >= 0 && selectedClip >= 0)
                {
                    const auto& clip = studio.getTrack (selectedTrack).clips[static_cast<size_t> (selectedClip)];
                    from = clip.start;
                    to = clip.end();
                }
                else
                {
                    const auto& map = studio.getTempoMap();
                    const double bar = std::floor (map.fractionalBar (map.beatAt (studio.getPosition(), sampleRate())) + 1.0e-6);
                    from = map.sampleAtBeat (map.beatOfFractionalBar (bar), sampleRate());
                    to = map.sampleAtBeat (map.beatOfFractionalBar (bar + 4.0), sampleRate());
                }
            }
            studio.setLoopRange (from, to);
            studio.setLoopEnabled (true);
            revealTime (from, to);
        }
        else
            studio.setLoopEnabled (! studio.isLoopEnabled());
        ruler->repaint();
        repaintOverlay();
        updateControls();
    }

    void StudioComponent::openPitchEditor (int trackIndex, int clipIndex)
    {
        if (pitchEditor != nullptr)
            if (auto* dw = pitchEditor->findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);   // uno a la vez

        auto* editor = new PitchEditor (studio, trackIndex, clipIndex);
        if (editor->getError().isNotEmpty())
        {
            showWarnings ({ editor->getError() });
            delete editor;
            return;
        }
        juce::Component::SafePointer<juce::Component> safeEditor (editor);
        editor->onClose = [safeEditor]
        {
            if (safeEditor != nullptr)
                if (auto* dw = safeEditor->findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
        };
        pitchEditor = editor;

        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (editor);
        options.dialogTitle = u ("Afinar a mano");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.componentToCentreAround = getTopLevelComponent();
        if (auto* window = options.create())
        {
            window->setResizeLimits (720, 480, 2400, 1600);
            window->setVisible (true);
            window->enterModalState (false, nullptr, true);   // no modal: se puede escuchar en el estudio
        }
    }

    void StudioComponent::openElasticEditor (int trackIndex, int clipIndex)
    {
        if (exporting || studio.isRecording())
            return;
        if (elasticEditor != nullptr)
            if (auto* dw = elasticEditor->findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);   // una a la vez

        auto* editor = new ElasticEditor (studio, trackIndex, clipIndex, [this] (const juce::String& jobTitle, ElasticEditor::Work work, std::function<void (const juce::String&)> done)
        { runJob (jobTitle, std::move (work), std::move (done)); });
        if (editor->getError().isNotEmpty())
        {
            showWarnings ({ editor->getError() });
            delete editor;
            return;
        }
        juce::Component::SafePointer<juce::Component> safeEditor (editor);
        editor->onClose = [safeEditor]
        {
            if (safeEditor != nullptr)
                if (auto* dw = safeEditor->findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
        };
        elasticEditor = editor;

        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (editor);
        options.dialogTitle = u ("Audio elástico");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.componentToCentreAround = getTopLevelComponent();
        if (auto* window = options.create())
        {
            window->setResizeLimits (860, 360, 3200, 1400);
            window->setVisible (true);
            window->enterModalState (false, nullptr, true);   // no modal: se puede escuchar en el estudio
        }
    }

    void StudioComponent::openMusicPanel (int clipTrack, int clipIndex, bool redo)
    {
        if (musicPanel != nullptr)
            if (auto* dw = musicPanel->findParentComponentOfClass<juce::DialogWindow>())
            {
                dw->toFront (true);     // puede estar generando: no se abre otra
                return;
            }
        if (! studio.hasProject() || studio.isRecording() || exporting)
            return;
        std::optional<MusicPanel::Redo> part;
        if (juce::isPositiveAndBelow (clipTrack, studio.getNumTracks()) && juce::isPositiveAndBelow (clipIndex, static_cast<int> (studio.getTrack (clipTrack).clips.size())))
        {
            const auto& clip = studio.getTrack (clipTrack).clips[static_cast<size_t> (clipIndex)];
            if (const auto data = studio.getClip (clip.clipId); data != nullptr && ! data->isMidi())
            {
                // El trozo: lo seleccionado, el bucle o unos segundos desde el cursor, lo primero que caiga en la toma
                const auto few = static_cast<std::int64_t> (4.0 * sampleRate());
                std::pair<std::int64_t, std::int64_t> candidates[] {
                    ! selection.active || clipTrack < selection.firstTrack || clipTrack > selection.lastTrack ? std::pair<std::int64_t, std::int64_t> {} : std::pair { selection.from, selection.to },
                    studio.isLoopEnabled() ? std::pair { studio.getLoopStart(), studio.getLoopEnd() } : std::pair<std::int64_t, std::int64_t> {},
                    { studio.getPosition(), studio.getPosition() + few }, { clip.start, clip.start + few } };
                for (auto& [from, to] : candidates)
                {
                    from = std::max (from, clip.start);
                    to = std::min (to, clip.end());
                    if (! part && to - from >= static_cast<std::int64_t> (generation::shortestRedo * sampleRate()))
                        part = MusicPanel::Redo { clip.uid, from, to };
                }
            }
        }
        auto* panel = new MusicPanel (studio, settings, selectedTrack, [this] (const juce::String& title, MusicPanel::Work work, MusicPanel::Done done)
        {
            studio.stop();
            runJob (title, std::move (work), std::move (done));
        }, part, redo);
        juce::Component::SafePointer<juce::Component> safePanel (panel);
        panel->onClose = [safePanel]
        {
            if (safePanel != nullptr)
                if (auto* dw = safePanel->findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
        };
        musicPanel = panel;

        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (panel);
        options.dialogTitle = u ("Música con IA");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = false;
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.componentToCentreAround = getTopLevelComponent();
        if (auto* window = options.create())
        {
            window->setResizeLimits (760, 640, 2400, 1600);
            window->setVisible (true);
            window->enterModalState (false, nullptr, true);
        }
    }

    void StudioComponent::openSingPanel (int trackIndex, int clipIndex)
    {
        if (singPanel != nullptr)
            if (auto* dw = singPanel->findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);   // uno a la vez

        auto* panel = new SingPanel (studio, settings, trackIndex, clipIndex);
        if (panel->getError().isNotEmpty())
        {
            showWarnings ({ panel->getError() });
            delete panel;
            return;
        }
        juce::Component::SafePointer<juce::Component> safePanel (panel);
        panel->onClose = [safePanel]
        {
            if (safePanel != nullptr)
                if (auto* dw = safePanel->findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
        };
        singPanel = panel;

        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (panel);
        options.dialogTitle = u ("Cantar con letra");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = false;     // no perder la ventana por un Esc al escribir
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.componentToCentreAround = getTopLevelComponent();
        if (auto* window = options.create())
        {
            window->setResizeLimits (760, 620, 2400, 1600);
            window->setVisible (true);
            window->enterModalState (false, nullptr, true);   // no modal: se puede escuchar en el estudio
        }
    }

    void StudioComponent::splitAtPlayhead()
    {
        if (studio.isRecording() || selectedTrack < 0 || selectedTrack >= studio.getNumTracks())
            return;
        const auto at = studio.getPosition();
        if (selectedClips.size() > 1 && splitSelectedAt (at))
            return;
        const auto& clips = studio.getTrack (selectedTrack).clips;
        // La toma seleccionada; si no hay, la que suena en el cursor
        int k = selectedClip;
        if (k < 0 || k >= static_cast<int> (clips.size()) || at <= clips[static_cast<size_t> (k)].start || at >= clips[static_cast<size_t> (k)].end())
        {
            const auto under = studio::clipsAt (clips, at);
            k = under.empty() ? -1 : under.front();
        }
        if (k >= 0 && studio.splitClip (selectedTrack, k, at))
            selectClip (selectedTrack, k + 1);
    }

    // =====================================================================================
    // Edición: selección, portapapeles y rejilla
    // =====================================================================================
    double StudioComponent::gridBeats() const
    {
        switch (gridBox.getSelectedId())
        {
            case 2: return 0.0;         // compases enteros
            case 3: return 1.0;
            case 4: return 0.5;
            case 5: return 0.25;
            default: return -1.0;
        }
    }

    std::int64_t StudioComponent::snapSamples (double seconds, bool free) const
    {
        free = free == snapButton.getToggleState();         // sin imán, Mayús es la que ajusta
        seconds = std::max (0.0, seconds);
        const double grid = gridBeats();
        if (free || grid < 0.0)
            return secondsToSamples (seconds);
        const auto& map = studio.getTempoMap();
        return map.sampleAtBeat (map.snapBeat (map.beatAtSeconds (seconds), grid), sampleRate());
    }

    int StudioComponent::trackIndexAtScreen (juce::Point<int> screenPoint) const
    {
        for (size_t i = 0; i < trackList->rows.size(); ++i)
            if (trackList->rows[i]->getScreenBounds().contains (screenPoint))
                return static_cast<int> (i);
        for (const auto& c : trackList->curves)             // sus carriles de automatización también son la pista
            if (c->index() >= 0 && c->getScreenBounds().contains (screenPoint))
                return c->index();
        return -1;
    }

    void StudioComponent::setSelection (int firstTrack, int lastTrack, std::int64_t from, std::int64_t to)
    {
        selection.active = to > from && studio.getNumTracks() > 0;
        selection.firstTrack = juce::jlimit (0, std::max (0, studio.getNumTracks() - 1), firstTrack);
        selection.lastTrack = juce::jlimit (selection.firstTrack, std::max (0, studio.getNumTracks() - 1), lastTrack);
        selection.from = std::max<std::int64_t> (0, from);
        selection.to = std::max (selection.from, to);
        if (selection.active)
        {
            selectedClips.clear();
            primaryClip = 0;
            selectedClip = -1;
        }
        trackList->repaint();
    }

    void StudioComponent::clearSelection()
    {
        if (! selection.active)
            return;
        selection = {};
        trackList->repaint();
    }

    bool StudioComponent::copySelection()
    {
        if (studio.isRecording())
            return false;
        studio::StudioEngine::Clipboard c;
        if (selection.active)
            c = studio.copyRange (selection.firstTrack, selection.lastTrack, selection.from, selection.to);
        else
            c = studio.copyClips (selectedClips);
        if (c.isEmpty())
            return false;
        studio.setClipboard (std::move (c));
        return true;
    }

    bool StudioComponent::cutSelection()
    {
        if (! copySelection())
            return false;
        return deleteSelection();
    }

    bool StudioComponent::deleteSelection()
    {
        if (studio.isRecording())
            return false;
        if (selection.active)
        {
            const auto was = selection;
            if (! studio.rippleErase (was.firstTrack, was.lastTrack, was.from, was.to, ripple, u ("Borrar tramo")))
                return false;
            if (ripple != Ripple::off)
                clearSelection();               // ahí ya está lo que venía después
            return true;
        }
        if (! studio.deleteClips (selectedClips, ripple))
            return false;
        syncClipSelection();
        return true;
    }

    bool StudioComponent::pasteAtCursor()
    {
        const auto& c = studio.getClipboard();
        if (c.isEmpty() || studio.isRecording())
            return false;
        int first = selection.active ? selection.firstTrack : std::max (0, selectedTrack);
        if (! selection.active && c.loose)          // con varias elegidas, desde la de más arriba: se copian y se pegan en su sitio
            for (const int uid : selectedClips)
                if (const auto clip = studio.findClip (uid); clip.track >= 0)
                    first = std::min (first, clip.track);
        const auto at = studio.getPosition();
        const auto before = allClips();
        const auto length = c.length;
        const int last = first + static_cast<int> (c.tracks.size()) - 1;
        const bool loose = c.loose;
        if (! studio.ripplePaste (c, first, at, ripple, u ("Pegar")))
            return false;
        // Lo pegado queda seleccionado y el cursor al final (para pegar otra vez detrás)
        if (loose)
        {
            clearSelection();
            selectPasted (first, last, at, at + length, before);
        }
        else
            setSelection (first, last, at, at + length);
        studio.locate (at + length);
        revealTime (at, at + length);
        return true;
    }

    bool StudioComponent::duplicateSelection()
    {
        if (studio.isRecording())
            return false;
        if (selection.active)
        {
            const auto c = studio.copyRange (selection.firstTrack, selection.lastTrack, selection.from, selection.to);
            if (c.isEmpty() || ! studio.ripplePaste (c, selection.firstTrack, selection.to, ripple, u ("Duplicar")))
                return false;
            setSelection (selection.firstTrack, selection.lastTrack, selection.to, selection.to + c.length);
            revealTime (selection.from, selection.to);
            return true;
        }
        const auto c = studio.copyClips (selectedClips);
        if (c.isEmpty())
            return false;
        int first = studio.getNumTracks();
        std::int64_t end = 0;
        for (const int uid : selectedClips)
            if (const auto at = studio.findClip (uid); at.track >= 0)
            {
                first = std::min (first, at.track);
                end = std::max (end, studio.getTrack (at.track).clips[static_cast<size_t> (at.clip)].end());
            }
        const auto before = allClips();
        if (! studio.ripplePaste (c, first, end, ripple, u ("Duplicar")))
            return false;
        selectPasted (first, first + static_cast<int> (c.tracks.size()) - 1, end, end + c.length, before);
        revealTime (end, end + c.length);
        return true;
    }

    void StudioComponent::selectAll (bool onlySelectedTrack)
    {
        const auto end = studio.getProjectLength();
        if (end <= 0 || studio.getNumTracks() == 0)
            return;
        if (onlySelectedTrack && selectedTrack >= 0)
            setSelection (selectedTrack, selectedTrack, 0, end);
        else
            setSelection (0, studio.getNumTracks() - 1, 0, end);
    }

    void StudioComponent::showEditMenu (std::int64_t clickPosition)
    {
        if (! studio.hasProject() || studio.isRecording())
            return;
        const bool hasSel = selection.active;
        const bool hasClip = ! selectedClips.empty();
        const bool fromMenu = menuButtons[editMenu].isMouseOver (true);
        // Un compás como los de justo antes del cursor
        const double bar = studio.getTempoMap().gridSecondsAt (std::max (0.0, samplesToSeconds (studio.getPosition() - 1)), 0.0);
        juce::PopupMenu m;
        m.addItem (1, withKey ("Cortar (Ctrl+X)", StudioCommand::cut), hasSel || hasClip);
        m.addItem (2, withKey ("Copiar (Ctrl+C)", StudioCommand::copy), hasSel || hasClip);
        m.addItem (3, withKey ("Pegar en el cursor (Ctrl+V)", StudioCommand::paste), ! studio.getClipboard().isEmpty());
        if (! fromMenu)
            m.addItem (4, u ("Pegar aquí"), ! studio.getClipboard().isEmpty());
        m.addItem (5, withKey ("Duplicar detrás (Ctrl+D)", StudioCommand::duplicate), hasSel || hasClip);
        m.addItem (6, withKey ("Borrar (Supr)", StudioCommand::remove), hasSel || hasClip);
        m.addSeparator();
        m.addItem (10, withKey ("Seleccionar todo (Ctrl+A)", StudioCommand::selectAll));
        m.addItem (11, withKey ("Seleccionar toda la pista (Ctrl+Mayús+A)", StudioCommand::selectTrack), selectedTrack >= 0);
        m.addItem (12, u ("Seleccionar el tramo del bucle"), studio.getLoopEnd() > studio.getLoopStart());
        m.addItem (13, u ("Quitar la selección (Esc)"), hasSel || hasClip);
        m.addSeparator();
        m.addItem (14, withKey ("Agrupar tomas (Ctrl+G)", StudioCommand::group), selectedClips.size() > 1);
        m.addItem (15, withKey ("Desagrupar tomas (Ctrl+Mayús+G)", StudioCommand::ungroup), std::any_of (selectedClips.begin(), selectedClips.end(), [this] (int uid)
        {
            const auto at = studio.findClip (uid);
            return at.track >= 0 && studio.getTrack (at.track).clips[static_cast<size_t> (at.clip)].group != 0;
        }));
        juce::PopupMenu rippleItems;
        addRippleItems (rippleItems);
        m.addSubMenu (u ("Al borrar, mover, recortar o pegar (ripple)"), rippleItems);
        m.addSeparator();
        m.addItem (20, u ("Quitar tiempo: borrar la selección en todas las pistas y cerrar el hueco"), hasSel);
        m.addItem (21, u ("Insertar silencio del tamaño de la selección en todas las pistas"), hasSel);
        m.addItem (22, u ("Insertar un compás de silencio en el cursor (todas las pistas)"));
        m.addItem (23, u ("Repetir el bucle con la selección"), hasSel);
        m.addItem (24, withKey ("Dividir en el cursor (S)", StudioCommand::split));
        m.addSeparator();
        m.addItem (30, u ("Automatización del máster (fundido final, sus pedales)..."));
        juce::Component::SafePointer<StudioComponent> safe (this);
        auto options = juce::PopupMenu::Options();
        if (menuButtons[editMenu].isMouseOver (true))
            options = options.withTargetComponent (&menuButtons[editMenu]);
        m.showMenuAsync (options, [safe, clickPosition, bar] (int r)
        {
            if (safe == nullptr || r <= 0)
                return;
            auto& o = *safe;
            auto& st = o.studio;
            const auto sel = o.selection;
            switch (r)
            {
                case 1: o.cutSelection(); break;
                case 2: o.copySelection(); break;
                case 3: o.pasteAtCursor(); break;
                case 4: st.locate (o.snapSamples (static_cast<double> (clickPosition) / o.sampleRate(), false)); o.pasteAtCursor(); break;
                case 5: o.duplicateSelection(); break;
                case 6: o.deleteSelection(); break;
                case 10: o.selectAll (false); break;
                case 11: o.selectAll (true); break;
                case 12: o.setSelection (0, st.getNumTracks() - 1, st.getLoopStart(), st.getLoopEnd()); break;
                case 13: o.clearSelection(); o.selectTrack (o.selectedTrack); break;
                case 14: o.groupChosen(); break;
                case 15: o.ungroupChosen(); break;
                case 20: if (st.removeTime (sel.from, sel.to)) o.clearSelection(); break;
                case 21: st.insertTime (sel.from, sel.to - sel.from); break;
                case 22: st.insertTime (st.getPosition(), o.secondsToSamples (bar)); break;
                case 23: st.setLoopRange (sel.from, sel.to); st.setLoopEnabled (true); break;
                case 24: o.splitAtPlayhead(); break;
                case 30: o.showCurve (studio::StudioEngine::masterIndex, volumeId); break;
                default: break;
            }
        });
    }

    // =====================================================================================
    void StudioComponent::paint (juce::Graphics& g)
    {
        if (! studio.hasProject())
        {
            ui::drawPlate (g, getLocalBounds().reduced (60, 40).toFloat(), true, 14.0f);
            return;
        }

        ui::drawPlate (g, toolbarBounds.toFloat(), false, 8.0f);
        ui::drawPlate (g, transportBounds.toFloat(), false, 8.0f);

        // Pantalla: tiempo, compás y proyecto
        const auto screen = displayBounds.toFloat();
        ui::drawDisplayWindow (g, screen, 8.0f);
        const auto pos = studio.getPosition();
        const auto& map = studio.getTempoMap();
        const auto bb = map.barBeatAt (pos, sampleRate());
        auto inner = screen.reduced (screen.getWidth() < 220.0f ? 8.0f : 12.0f, 6.0f);
        auto left = inner.removeFromLeft (inner.getWidth() * 0.55f);
        ui::drawGlowText (g, juce::String (studio::formatTime (pos, sampleRate())), left.removeFromTop (left.getHeight() * 0.62f),
                          ui::displayFont (30.0f).withHeight (30.0f), studio.isRecording() ? ui::Colours::bad : ui::Colours::amber,
                          juce::Justification::centredLeft, 10.0f, 0.5f);
        g.setColour (ui::Colours::textDim);
        g.setFont (ui::displayFont (14.0f));
        auto where = u ("Compás ") + juce::String (bb.bar) + "." + juce::String (bb.beat);
        if (! map.isConstant())
            where << juce::String::fromUTF8 (" · ") << juce::String (map.bpmAtSeconds (samplesToSeconds (pos)), 1).trimCharactersAtEnd ("0").trimCharactersAtEnd (".").replaceCharacter ('.', ',') << " BPM";
        g.drawText (where, left.toNearestInt(), juce::Justification::centredLeft);
        const float whereWidth = std::max (84.0f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), where) + 12.0f);
        // Correlación de fase: a la derecha del centro, bien; a la izquierda (rojo), se cancela en mono
        if (auto phase = left.withTrimmedLeft (whereWidth).withTrimmedRight (12.0f).removeFromLeft (90.0f); phase.getWidth() >= 40.0f)
        {
            const float value = studio.isPlaying() ? studio.getCorrelation() : 1.0f;
            const auto track = phase.withSizeKeepingCentre (phase.getWidth(), 4.0f);
            g.setColour (ui::Colours::textDim.withAlpha (0.35f));
            g.fillRoundedRectangle (track, 2.0f);
            g.fillRect (track.getCentreX() - 0.5f, track.getY() - 3.0f, 1.0f, 10.0f);
            if (studio.isPlaying())
            {
                g.setColour (value < 0.0f ? ui::Colours::bad : ui::Colours::good);
                g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ juce::jmap (value, -1.0f, 1.0f, track.getX(), track.getRight()), track.getCentreY() }));
            }
        }

        g.setColour (ui::Colours::text);
        g.setFont (ui::makeFont (14.0f, true));
        g.drawFittedText (studio.getProjectName() + (studio.isDirty() ? " *" : ""), inner.removeFromTop (inner.getHeight() * 0.5f).toNearestInt(),
                          juce::Justification::centredRight, 1, 0.7f);
        g.setColour (studio.isRecording() ? ui::Colours::bad : ui::Colours::textDim);
        g.setFont (ui::makeFont (12.5f));
        const auto loud = studio.getLoudness();
        auto lufsText = [] (double v) { return v <= dsp::LoudnessMeter::silence ? juce::String ("--") : juce::String (v, 1).replaceCharacter ('.', ','); };
        juce::String status = studio.isRecording() ? u ("GRABANDO") : (studio.isPlaying() ? u ("Reproduciendo") : u ("Parado"));
        if (studio.isPlaying() && ! studio.isRecording())
            status = lufsText (loud.shortTerm) + u (" LUFS · media ") + lufsText (loud.integrated)
                     + u (" · pico ") + lufsText (loud.truePeak) + " dB";
        g.setColour (loud.truePeak > -0.1 && studio.isPlaying() ? ui::Colours::warning : (studio.isRecording() ? ui::Colours::bad : ui::Colours::textDim));
        g.drawFittedText (status, inner.toNearestInt(), juce::Justification::centredRight, 1, 0.6f);

        // Medidor general
        drawMeter (g, masterMeterBounds.toFloat().removeFromLeft (7.0f), masterPeak[0]);
        drawMeter (g, masterMeterBounds.toFloat().removeFromRight (7.0f), masterPeak[1]);
    }

    void StudioComponent::resized()
    {
        auto area = getLocalBounds().reduced (8, 6);

        if (! studio.hasProject())
        {
            auto box = getLocalBounds().reduced (60, 40).reduced (30);
            emptyTitle.setBounds (box.removeFromTop (box.getHeight() / 3).withTrimmedTop (box.getHeight() / 8));
            emptyText.setBounds (box.removeFromTop (90));
            box.removeFromTop (20);
            auto buttons = box.removeFromTop (40).withSizeKeepingCentre (std::min (box.getWidth(), 600), 40);
            const int w = buttons.getWidth() / 3;
            if (! emptyLast.isVisible())
                buttons = buttons.withSizeKeepingCentre (2 * w, 40);
            emptyNew.setBounds (buttons.removeFromLeft (w).reduced (6, 0));
            emptyOpen.setBounds (buttons.removeFromLeft (w).reduced (6, 0));
            emptyLast.setBounds (buttons.reduced (6, 0));
            return;
        }

        // Arriba: menús, herramientas y rejilla. Con la ventana estrecha, los paneles se quedan solo con el icono
        toolbarBounds = area.removeFromTop (toolbarHeight);
        {
            auto line = toolbarBounds.reduced (6, 6);
            const bool tight = line.getWidth() < 960;
            for (auto& b : menuButtons)
            {
                const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (ui::makeFont (15.0f), b.getButtonText())) + (tight ? 14 : 22);
                b.setBounds (line.removeFromLeft (w).reduced (1, 0));
            }
            line.removeFromLeft (tight ? 4 : 12);
            for (auto* b : { &saveButton, &undoButton, &redoButton })
                b->setBounds (line.removeFromLeft (tight ? 32 : 36).reduced (1, 0));
            line.removeFromLeft (tight ? 4 : 12);
            for (auto& b : toolButtons)
                b.setBounds (line.removeFromLeft (tight ? 32 : 36).reduced (1, 0));
            line.removeFromLeft (tight ? 4 : 12);
            snapButton.setBounds (line.removeFromLeft (tight ? 32 : 36).reduced (1, 0));
            helpButton.setBounds (line.removeFromRight (tight ? 32 : 36).reduced (1, 0));
            browserButton.setBounds (line.removeFromRight (tight ? 34 : 128).reduced (1, 0));
            browserButton.setButtonText (tight ? juce::String() : u ("Explorador"));
            rippleButton.setBounds (line.removeFromLeft (tight ? 32 : 36).reduced (1, 0));
            gridBox.setBounds (line.removeFromLeft (std::min (tight ? 96 : 120, line.getWidth())).reduced (2, 0));
            line.removeFromLeft (tight ? 2 : 10);
            writeButton.setBounds (line.removeFromLeft (std::min (86, line.getWidth())).reduced (1, 0));
        }
        area.removeFromTop (6);

        // El transporte, abajo del todo o debajo de los menús, como en el programa elegido. Lo que no cabe sigue en su menú
        const bool transportOnTop = isTransportOnTop();
        transportBounds = transportOnTop ? area.removeFromTop (transportHeight) : area.removeFromBottom (transportHeight);
        {
            auto line = transportBounds.reduced (10, 7);
            const int width = line.getWidth();
            const bool tight = width < 1000;
            const auto captioned = [] (juce::Rectangle<int> r, juce::Label* caption, juce::Component& c)
            {
                auto top = r.removeFromTop (14);
                if (caption != nullptr)
                    caption->setBounds (top);
                c.setBounds (r.reduced (1, 0));
            };
            for (auto* b : { &rewindButton, &stopButton, &playButton, &recordButton, &loopButton, &captureButton })
                b->setBounds (line.removeFromLeft (tight ? 38 : 46).reduced (1, 4));
            line.removeFromLeft (8);
            masterMeterBounds = line.removeFromRight (18);
            line.removeFromRight (4);
            {
                auto m = line.removeFromRight (56);
                masterCaption.setBounds (m.removeFromBottom (12));
                masterVolume.setBounds (m);
            }
            line.removeFromRight (4);
            {
                auto m = line.removeFromRight (50);
                monoButton.setBounds (m.removeFromTop (m.getHeight() / 2).reduced (0, 1));
                dimButton.setBounds (m.reduced (0, 1));
            }
            line.removeFromRight (4);
            metersButton.setBounds (line.removeFromRight (tight ? 34 : 40).reduced (0, 4));
            line.removeFromRight (8);
            recordModeBox.setVisible (width >= 1180);
            if (recordModeBox.isVisible())
            {
                recordModeBox.setBounds (line.removeFromRight (170).withTrimmedTop (14).reduced (1, 0));
                line.removeFromRight (4);
            }
            countInBox.setVisible (width >= 1000);
            countCaption.setVisible (countInBox.isVisible());
            if (countInBox.isVisible())
            {
                captioned (line.removeFromRight (108), &countCaption, countInBox);
                line.removeFromRight (4);
            }
            {
                auto m = line.removeFromRight (66);
                clickCaption.setBounds (m.removeFromTop (14));
                clickVolume.setBounds (m.removeFromRight (30));
                clickToggle.setBounds (m.reduced (1, 0));
            }
            line.removeFromRight (4);
            captioned (line.removeFromRight (74), &meterCaption, meterBox);
            line.removeFromRight (4);
            tapButton.setVisible (width >= 860);
            linkButton.setVisible (width >= 860 && studio.hasProject());
            if (tapButton.isVisible())
            {
                auto m = line.removeFromRight (52);
                tapButton.setBounds (m.removeFromTop (m.getHeight() / 2).reduced (1));
                linkButton.setBounds (m.reduced (1));
            }
            captioned (line.removeFromRight (74), &tempoCaption, tempoBox);
            line.removeFromRight (8);
            displayBounds = line;
        }
        if (transportOnTop) area.removeFromTop (6);
        else                area.removeFromBottom (6);

        // El explorador, al lado que toque
        if (browserOpen)
        {
            const int w = juce::jlimit (230, std::max (230, area.getWidth() / 2), browserWidth);
            const bool left = isBrowserOnLeft();
            browser->setBounds (left ? area.removeFromLeft (w) : area.removeFromRight (w));
            browserSplitter->setBounds (left ? area.removeFromLeft (6) : area.removeFromRight (6));
        }

        // Debajo de las pistas: mezclador, pedalera o editor
        const int room = area.getHeight();
        if (dockOpen)
        {
            const int h = juce::jlimit (std::min (210, room / 2), std::max (210, room - 190), dock == Dock::editor ? editorHeight : dockHeight);
            const auto content = area.removeFromBottom (h);
            mixer->setBounds (content);
            pedalboard.setBounds (content);
            if (dockedRoll != nullptr)
                dockedRoll->setBounds (content);
        }
        dockBarBounds = area.removeFromBottom (dockBarHeight);
        {
            auto line = dockBarBounds.withTrimmedBottom (4);
            dockSplitter->setBounds (line);
            for (auto& b : dockTabs)
                b.setBounds (line.removeFromLeft (std::min (128, dockBarBounds.getWidth() / 4)).reduced (1, 0));
            dockCloseButton.setBounds (line.removeFromRight (30).reduced (1, 0));
            rollWindowButton.setBounds (line.removeFromRight (30).reduced (1, 0));
        }
        area.removeFromBottom (4);

        // Barra inferior de las pistas: desplazamiento y zoom
        auto bottom = area.removeFromBottom (16);
        zoomCaption.setBounds (bottom.removeFromLeft (60));
        zoomSlider.setBounds (bottom.removeFromLeft (headerWidth - 70).reduced (8, 0));
        bottom.removeFromLeft (10);
        hScroll.setBounds (bottom);

        auto rulerArea = area.removeFromTop (rulerHeight);
        ruler->setBounds (rulerArea);
        addTrackButton.setBounds (rulerArea.withWidth (headerWidth).removeFromRight (108).reduced (4, 6));
        viewport.setBounds (area);
        trackList->setSize (std::max (1, viewport.getWidth() - viewport.getScrollBarThickness()),
                            std::max (trackList->contentHeight() + 40, viewport.getHeight()));
        trackList->layout();
        shownListHeight = trackList->contentHeight();
        playhead->setBounds (rulerArea.getUnion (area).withTrimmedRight (viewport.getScrollBarThickness()));
        updateScrollRange();
    }

    // =====================================================================================
    void StudioComponent::togglePlay()
    {
        if (! studio.hasProject())
            return;
        if (studio.isPlaying() || studio.isRecording() || studio.isWaitingToPlay())
            studio.stop();
        else
        {
            engine.getStudioMasteringPlayer().pause();      // la ventana Masterizar toca esta misma canción
            studio.play();
        }
        updateControls();
    }

    void StudioComponent::toggleRecord()
    {
        if (! studio.hasProject() || exporting)
            return;
        if (studio.isRecording())
        {
            studio.stop();
        }
        else
        {
            if (studio.isPlaying())
                studio.stop();
            startRecording();
        }
        updateControls();
    }

    bool StudioComponent::canRecordTrack (int index) const
    {
        if (! juce::isPositiveAndBelow (index, studio.getNumTracks()))
            return false;
        const auto& t = studio.getTrack (index);
        return t.source != studio::TrackSource::none && t.takesClips() && ! t.isFrozen();
    }

    void StudioComponent::startRecording()
    {
        int able = 0, only = -1;
        bool armed = false;
        for (int i = 0; i < studio.getNumTracks(); ++i)
            if (canRecordTrack (i))
            {
                armed = armed || studio.getControls (i).armed.load();
                ++able;
                only = i;
            }
        if (const int target = canRecordTrack (selectedTrack) ? selectedTrack : able == 1 ? only : -1; ! armed && target >= 0)
        {
            studio.getControls (target).armed.store (true);
            syncTrackRow (target);
        }
        if (offerSystemAudio())
            return;
        engine.updateSystemAudio();
        const auto error = studio.record();
        if (error.isNotEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Grabar"), error);
        updateControls();
    }

    bool StudioComponent::offerSystemAudio()
    {
        if (offeredSystemAudio || ! SystemAudio::isSupported())
            return false;
        auto* device = engine.getDeviceManager().getCurrentAudioDevice();
        if (device == nullptr)
            return false;
        const auto isMix = [] (const juce::String& name)
        {
            for (const char* known : { "mezcla est", "stereo mix", "what u hear", "wave out mix", "cable output", "loopback", "voicemeeter out" })
                if (name.containsIgnoreCase (known))
                    return true;
            return false;
        };
        const bool whole = isMix (engine.getDeviceManager().getAudioDeviceSetup().inputDeviceName);
        juce::StringArray channels;
        const auto names = device->getInputChannelNames();
        const auto active = device->getActiveInputChannels();
        for (int i = 0; i < names.size(); ++i)
            if (active[i])
                channels.add (names[i]);
        std::vector<int> ids;
        for (int i = 0; i < studio.getNumTracks(); ++i)
            if (const auto& t = studio.getTrack (i); t.source == studio::TrackSource::input && canRecordTrack (i) && t.controls->armed.load()
                                                     && (whole || isMix (channels[t.inputChannel])))
                ids.push_back (t.id);
        if (ids.empty())
            return false;
        offeredSystemAudio = true;
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Grabar"),
            u ("Esa entrada es la mezcla de todo lo que suena en el ordenador: también se grabarían las demás pistas de la canción.\n\n"
               "La fuente «Audio del ordenador» graba solo lo de fuera (un vídeo, el navegador...). ¿La pongo en la pista?"),
            u ("Sí, solo lo de fuera"), u ("No, grabarlo todo"), this,
            juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<StudioComponent> (this), ids] (int yes)
            {
                if (safe == nullptr || ! safe->studio.hasProject() || safe->studio.isRecording())
                    return;
                if (yes != 0)
                    for (const int id : ids)
                        if (const int i = safe->studio.trackIndexForId (id); i >= 0)
                        {
                            safe->studio.setTrackSource (i, studio::TrackSource::system, 0, true);
                            safe->studio.getControls (i).armed.store (true);
                            safe->syncTrackRow (i);
                        }
                safe->startRecording();
            }));
        return true;
    }

    void StudioComponent::checkSystemAudio()
    {
        engine.updateSystemAudio();
        const auto error = studio.wantsSystemAudio() ? SystemAudio::isSupported() ? engine.getSystemAudio().getError()
                                                                                  : u ("Grabar el audio del ordenador necesita Windows 10 versión 2004 o posterior.")
                                                     : juce::String();
        if (error != systemAudioError)
        {
            systemAudioError = error;
            if (error.isNotEmpty())
                studio.addWarning (error);
        }
    }

    void StudioComponent::revealTime (std::int64_t from, std::int64_t to)
    {
        const double visible = std::max (1.0, (viewport.getWidth() - headerWidth - viewport.getScrollBarThickness()) / pxPerSecond);
        const double a = samplesToSeconds (from), b = samplesToSeconds (to);
        if (a >= viewStart && b <= viewStart + visible)
            return;
        // El final a la vista, pero antes que nada el principio
        const double wanted = a < viewStart || b - a > visible * 0.9 ? a - visible * 0.05 : b - visible * 0.95;
        viewStart = std::max (0.0, wanted);
        updateScrollRange();
    }

    void StudioComponent::moveCursor (int direction)
    {
        if (studio.isRecording())
            return;
        const auto& map = studio.getTempoMap();
        const double grid = gridBeats() < 0.0 ? 1.0 : gridBeats();
        const double now = map.beatAt (studio.getPosition(), sampleRate());
        // La casilla de al lado, no la más cercana. Atrás, por debajo de la línea en la que ya se está
        const double line = map.floorBeat (now + 1.0e-4, grid);
        double target = line;
        if (direction > 0)
        {
            const double at = map.secondsAtBeat (line);
            target = map.snapBeat (map.beatAtSeconds (at + map.gridSecondsAt (at + 1.0e-6, grid)), grid);
        }
        else if (now - line < 1.0e-3)
            target = map.floorBeat (std::max (0.0, line - 1.0e-3), grid);
        const auto to = std::max<std::int64_t> (0, map.sampleAtBeat (std::max (0.0, target), sampleRate()));
        studio.locate (to);
        revealTime (to, to);
    }

    void StudioComponent::moveToTrack (int direction)
    {
        const int count = studio.getNumTracks();
        int to = juce::isPositiveAndBelow (selectedTrack, count) ? selectedTrack + direction : direction > 0 ? 0 : count - 1;
        while (juce::isPositiveAndBelow (to, count) && shownHeightOf (to) <= 0)
            to += direction;                // dentro de una carpeta cerrada
        if (! juce::isPositiveAndBelow (to, count))
            return;
        clearSelection();
        selectTrack (to);
        revealTrack (to);
    }

    void StudioComponent::showWarnings (const juce::StringArray& warnings)
    {
        juce::StringArray unique;
        for (const auto& w : warnings)
            if (w.isNotEmpty())
                unique.addIfNotAlreadyThere (w);
        if (! unique.isEmpty())
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Estudio"), unique.joinIntoString ("\n"));
    }

    void StudioComponent::showLatencyMenu()
    {
        const double sr = sampleRate();
        const double reportedMs = studio.getReportedLatency() * 1000.0 / sr;
        const double current = studio.getLatencyOffsetMs();

        juce::PopupMenu m;
        m.addSectionHeader (u ("Latencia del dispositivo: ") + juce::String (reportedMs, 1) + u (" ms (se compensa sola)"));
        m.addSectionHeader (u ("Si las tomas de micrófono o guitarra quedan adelantadas o"));
        m.addSectionHeader (u ("retrasadas respecto al resto, ajústalas aquí:"));
        const double offsets[] = { -30.0, -20.0, -10.0, -5.0, 0.0, 5.0, 10.0, 20.0, 30.0 };
        for (int i = 0; i < 9; ++i)
        {
            const auto label = std::abs (offsets[i]) < 0.01 ? u ("Sin ajuste") :
                               (offsets[i] > 0 ? u ("Adelantar ") : u ("Retrasar ")) + juce::String (std::abs (offsets[i]), 0) + " ms";
            m.addItem (i + 1, label, true, std::abs (current - offsets[i]) < 0.01);
        }
        if (std::none_of (std::begin (offsets), std::end (offsets), [current] (double o) { return std::abs (current - o) < 0.01; }))
            m.addItem (99, (current > 0 ? u ("Adelantar ") : u ("Retrasar ")) + juce::String (std::abs (current), 1) + u (" ms (medido)"), true, true);
        m.addSeparator();
        m.addItem (100, u ("Medir la latencia automáticamente…"), sr > 0.0);
        m.addSeparator();
        m.addSectionHeader (u ("Formato de las tomas nuevas"));
        m.addItem (101, u ("WAV 24 bits"), true, ! studio.isRecordFloat());
        m.addItem (102, u ("WAV 32 bits coma flotante (nunca recorta en el archivo)"), true, studio.isRecordFloat());
        m.addSeparator();
        m.addSectionHeader (u ("Tomas de más de 30 segundos"));
        m.addItem (110, u ("Leer las tomas largas desde el disco (ocupa mucha menos memoria)"), true, studio.streamsFromDisk());
        m.addSeparator();
        m.addSectionHeader (u ("Panorama de las pistas (ley de panorama del proyecto)"));
        const auto law = studio.getPanLaw();
        m.addItem (201, u ("Potencia constante, 0 dB en el centro (recomendado)"), true, law == studio::PanLaw::constantPowerCentre);
        m.addItem (202, u ("Potencia constante, -3 dB en el centro"), true, law == studio::PanLaw::constantPower);
        m.addItem (203, u ("Balance (como en las versiones anteriores)"), true, law == studio::PanLaw::balance);
        m.addSeparator();
        m.addSectionHeader (u ("Salidas del metrónomo"));
        int activeOutputs = 2;
        if (auto* device = engine.getDeviceManager().getCurrentAudioDevice())
            activeOutputs = device->getActiveOutputChannels().countNumberOfSetBits();
        for (int pair = 0; pair < 4; ++pair)
        {
            const auto label = pair == 0 ? u ("Salidas 1-2 (con la mezcla)")
                                         : u ("Salidas ") + juce::String (pair * 2 + 1) + "-" + juce::String (pair * 2 + 2) + u (" (solo el metrónomo)");
            m.addItem (301 + pair, label, pair == 0 || pair * 2 < activeOutputs, studio.getClickOutputPair() == pair);
        }

        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButtons[transportMenu]), [this, weak, offsets] (int r)
        {
            if (weak.lock() == nullptr || r <= 0 || r == 99)
                return;
            if (r == 100)
            {
                measureLatency();
                return;
            }
            if (r == 110)
            {
                studio.setStreamFromDisk (! studio.streamsFromDisk());
                settings.setValue (streamKey, studio.streamsFromDisk());
                if (studio.hasProject())
                    showWarnings ({ u ("Las tomas que ya están abiertas cambian al volver a abrir el proyecto.") });
                return;
            }
            if (r == 101 || r == 102)
            {
                studio.setRecordFloat (r == 102);
                studio.markDirty();
                return;
            }
            if (r >= 301 && r <= 304)
            {
                studio.setClickOutputPair (r - 301);
                settings.setValue ("studio.clickOutputs", r - 301);
                return;
            }
            if (r >= 201 && r <= 203)
            {
                studio.setPanLaw (r == 201 ? studio::PanLaw::constantPowerCentre
                                : r == 202 ? studio::PanLaw::constantPower : studio::PanLaw::balance);
                updateControls();
                return;
            }
            studio.setLatencyOffsetMs (offsets[r - 1]);
            settings.setValue ("studio.latencyOffsetMs", offsets[r - 1]);
        });
    }

    void StudioComponent::measureLatency()
    {
        std::weak_ptr<bool> weak = alive;
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::InfoIcon, u ("Medir la latencia"),
            u ("Conecta con un cable una salida de tu interfaz a una entrada (lo más fiable) o pon el micrófono delante "
               "del altavoz. Baja antes el volumen de los auriculares: sonarán tres ráfagas cortas de ruido.\n\n"
               "La medida tarda unos dos segundos."),
            u ("Medir"), u ("Cancelar"), this,
            juce::ModalCallbackFunction::create ([this, weak] (int ok)
            {
                if (weak.lock() == nullptr || ok == 0)
                    return;
                const double sr = sampleRate();
                if (sr <= 0.0)
                    return;
                if (studio.isPlaying())
                    studio.stop();
                auto& probe = engine.getLatencyProbe();
                probe.start (sr);
                menuButtons[transportMenu].setEnabled (false);

                // Se espera a que termine sin bloquear la interfaz (como mucho 5 s)
                latencyPollTicks = 0;
                latencyPoll = std::make_unique<PollTimer>();
                latencyPoll->tick = [this, weak, sr]
                {
                    auto& p = engine.getLatencyProbe();
                    if (! p.isFinished() && ++latencyPollTicks < 50)
                        return;
                    latencyPoll->stopTimer();
                    juce::MessageManager::callAsync ([this, weak] { if (weak.lock() != nullptr) latencyPoll.reset(); });
                    menuButtons[transportMenu].setEnabled (true);
                    if (! p.isFinished())
                    {
                        p.cancel();
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Medir la latencia"),
                                                                u ("El dispositivo de audio no ha respondido. Comprueba que está funcionando en Ajustes."));
                        return;
                    }
                    const auto result = p.analyse();
                    if (! result.ok)
                    {
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Medir la latencia"),
                                                                u (result.problem));
                        return;
                    }
                    const double measuredMs = static_cast<double> (result.latencySamples) * 1000.0 / sr;
                    const double reportedMs = studio.getReportedLatency() * 1000.0 / sr;
                    const double offset = std::round ((measuredMs - reportedMs) * 10.0) / 10.0;
                    const auto text = u ("Ida y vuelta medida: ") + juce::String (measuredMs, 1) + u (" ms (en la entrada ")
                                    + juce::String (result.channel + 1) + u (").\nEl dispositivo dice: ") + juce::String (reportedMs, 1)
                                    + u (" ms.\n\nAjuste que se aplicará a las tomas de micrófono y guitarra: ")
                                    + juce::String (offset, 1) + " ms.";
                    juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::InfoIcon, u ("Medir la latencia"), text,
                        u ("Aplicar"), u ("Cancelar"), this,
                        juce::ModalCallbackFunction::create ([this, weak, offset] (int apply)
                        {
                            if (weak.lock() == nullptr || apply == 0)
                                return;
                            studio.setLatencyOffsetMs (offset);
                            settings.setValue ("studio.latencyOffsetMs", offset);
                        }));
                };
                latencyPoll->startTimer (100);
            }));
    }

    void StudioComponent::addTrack()
    {
        juce::PopupMenu m;
        m.addItem (1, u ("Pista de entrada de audio (micrófono, guitarra, bajo...)"));
        m.addItem (5, u ("Pista MIDI (notas que se editan, con un instrumento de tu biblioteca)"));
        m.addItem (9, SystemAudio::isSupported() ? u ("Pista que graba el audio del ordenador (un vídeo, el navegador...)")
                                                 : u ("Pista que graba el audio del ordenador (hace falta Windows 10 2004 o posterior)"), SystemAudio::isSupported());
        m.addItem (2, u ("Pista que graba como audio lo que suena en Instrumentos"));
        m.addItem (4, u ("Pista de caja de ritmos (graba lo que toca la caja)"));
        m.addItem (3, u ("Pista solo para importar audio"));
        m.addSeparator();
        m.addItem (6, u ("Bus (un grupo de pistas, o una reverb para compartir)"));
        const auto chosen = chosenTracks();
        m.addItem (7, chosen.size() > 1 ? u ("Carpeta con las pistas elegidas") + " (" + juce::String (static_cast<int> (chosen.size())) + ")" : u ("Carpeta (ordena las pistas, y su volumen manda en todas)"));
        m.addItem (8, chosen.size() > 1 ? u ("VCA para las pistas elegidas") + " (" + juce::String (static_cast<int> (chosen.size())) + ")" : u ("VCA (un mando de volumen para varias pistas)"));
        const auto presets = listOf (trackPresetsFolder());
        juce::PopupMenu fromPreset;
        for (int i = 0; i < presets.size(); ++i)
            fromPreset.addItem (100 + i, presets[i].getFileNameWithoutExtension());
        m.addSeparator();
        if (presets.isEmpty())
            m.addItem (99, u ("Desde un preset (guarda uno en el engranaje de una pista)"), false);
        else
            m.addSubMenu (u ("Desde un preset"), fromPreset);
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addTrackButton), [this, weak, presets] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            if (r >= 100)
            {
                if (juce::isPositiveAndBelow (r - 100, presets.size()))
                    addTrackFromPreset (presets[r - 100]);
                return;
            }
            if (r == 7 || r == 8)
            {
                const auto now = chosenTracks();
                const auto inside = now.size() > 1 ? now : std::vector<int> {};
                if (r == 7) makeFolder (inside);
                else        makeVca (inside);
                return;
            }
            const auto source = r == 6 ? studio::TrackSource::bus
                              : r == 1 ? studio::TrackSource::input
                              : r == 2 ? studio::TrackSource::instrument
                              : r == 4 ? studio::TrackSource::drums
                              : r == 5 ? studio::TrackSource::midi
                              : r == 9 ? studio::TrackSource::system
                                       : studio::TrackSource::none;
            const auto name = r == 1 ? u ("Audio") : r == 2 ? u ("Instrumento") : r == 4 ? u ("Ritmo") : r == 5 ? u ("MIDI") : r == 6 ? u ("Bus") : r == 9 ? u ("Ordenador") : u ("Importado");
            const int index = studio.addTrack (name + " " + juce::String (studio.getNumTracks() + 1), source, 0, r == 9);
            if (index >= 0)
            {
                selectTrack (index);
                revealTrack (index);
            }
        });
    }

    void StudioComponent::separateOutputs (int trackId, const std::vector<int>& outputs)
    {
        pedalboard.detach();
        trackList->clear();
        const auto error = studio.separateInstrumentOutputs (studio.trackIndexForId (trackId), outputs);
        rebuildRows();
        updateControls();
        if (error.isNotEmpty())
            showWarnings ({ error });
    }

    void StudioComponent::showTrackMenu (int index)
    {
        if (! juce::isPositiveAndBelow (index, studio.getNumTracks()))
            return;

        const bool busy = studio.isRecording() || exporting;
        const bool midiTrack = studio.getTrack (index).isMidi();
        const bool control = studio.getTrack (index).isControl(), bus = ! studio.getTrack (index).takesClips(), frozen = studio.getTrack (index).isFrozen();
        juce::PopupMenu m;
        if (control)
        {
            m.addSectionHeader (studio.getTrack (index).isFolder() ? u ("Carpeta: su volumen, silencio y solo mandan en lo de dentro")
                                                                   : u ("VCA: su volumen, silencio y solo mandan en las pistas que lo siguen"));
        }
        else if (bus)
        {
            m.addSectionHeader (u ("Bus: suma lo que le mandan otras pistas"));
        }
        else if (midiTrack)
        {
            const auto ref = studio.getTrackInstrumentRef (index);
            m.addItem (10, u ("Sonido: ") + (ref.name.isNotEmpty() ? ref.name : u ("Sintetizador incluido")) + "...", ! busy && ! frozen);
            auto* inst = studio.getTrackInstrument (index);
            if (inst != nullptr && ref.kind == "synth")
                m.addItem (11, u ("Mandos del sintetizador..."));
            else if (inst != nullptr && inst->kind() == instruments::Instrument::Kind::sfz)
                m.addItem (11, u ("Mandos del instrumento..."), ! inst->parameters().empty() && ! frozen);
            else
                m.addItem (11, u ("Abrir la ventana del plugin"), inst != nullptr && inst->hasEditor());
            m.addItem (14, u ("Arpegiador, acordes y escala..."), ! busy && ! frozen, studio.getTrack (index).midiEffects.active());
            m.addItem (12, u ("Tocar por el canal 10 (batería General MIDI)"), ! busy && ! frozen, studio.isDrumTrack (index));
            m.addItem (13, u ("Nueva toma MIDI vacía en el cursor (4 compases)"), ! busy && ! frozen);
            m.addItem (1, u ("Importar MIDI (.mid)..."), ! busy && ! frozen);
            m.addSeparator();
            addConnectionItems (m, index);
        }
        else
        {
            m.addItem (1, u ("Importar audio..."), ! busy && ! frozen);
        }
        m.addSeparator();
        if (! bus)
        {
            if (frozen)
                m.addItem (21, u ("Descongelar (vuelven sus tomas y pedales)"), ! busy);
            else
                m.addItem (20, u ("Congelar (deja de gastar procesador; se puede descongelar)"), ! busy && studio.canFreeze (index).isEmpty());
        }
        if (! bus && ! midiTrack)
            m.addItem (24, u ("El audio de esta pista se estira con el tempo"), ! busy, studio.getTrack (index).followTempo);
        if (! bus)
            m.addItem (25, u ("Masterizar la pista..."), ! busy);
        if (! control)
            m.addItem (22, u ("Salida y envíos..."), ! busy);
        m.addItem (23, u ("Automatización..."));
        if (! bus)
        {
            juce::PopupMenu laneMenu;
            addLaneItems (laneMenu, index);
            m.addSubMenu (u ("Carriles de tomas"), laneMenu);
        }
        m.addSeparator();
        addArrangeItems (m, index);
        m.addSeparator();
        m.addItem (2, u ("Subir"), ! busy && index > 0);
        m.addItem (3, u ("Bajar"), ! busy && studio.endOfFolder (index) < studio.getNumTracks());
        juce::PopupMenu colours;
        const juce::uint32 palette[] = { 0xffd08a2e, 0xff3f8f86, 0xffb04a3a, 0xff6d8a3a, 0xff7a5aa0, 0xff3a6aa0, 0xffb8892a, 0xff8a4a6a };
        const char* names[] = { "Ámbar", "Verdín", "Rojo", "Oliva", "Violeta", "Azul", "Oro", "Ciruela" };
        for (int i = 0; i < 8; ++i)
            colours.addColouredItem (100 + i, u (names[i]), juce::Colour (palette[i]));
        m.addSubMenu (u ("Color"), colours);
        juce::PopupMenu heights;
        const int height = heightOf (index);
        heights.addItem (60, u ("Compacta"), true, height == studio::TrackControls::minViewHeight);
        heights.addItem (61, u ("Normal"), true, height == rowHeight);
        heights.addItem (62, u ("Alta"), true, height == 150);
        heights.addItem (63, u ("Muy alta"), true, height == 240);
        m.addSubMenu (u ("Altura (o arrastra su borde de abajo)"), heights);
        const auto presets = listOf (trackPresetsFolder());
        juce::PopupMenu presetMenu, putPreset, removePreset;
        for (int i = 0; i < presets.size(); ++i)
        {
            putPreset.addItem (1000 + i, presets[i].getFileNameWithoutExtension());
            removePreset.addItem (3000 + i, presets[i].getFileNameWithoutExtension());
        }
        presetMenu.addItem (30, u ("Guardar esta pista como preset..."));
        presetMenu.addSubMenu (u ("Poner en esta pista"), putPreset, ! presets.isEmpty() && ! busy && ! frozen);
        presetMenu.addSubMenu (u ("Borrar un preset"), removePreset, ! presets.isEmpty());
        if (! control)
            m.addSubMenu (u ("Preset de pista"), presetMenu);
        m.addSeparator();
        m.addItem (4, u ("Eliminar pista"), ! busy);

        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options(), [this, weak, index, palette, midiTrack, presets] (int r)
        {
            if (weak.lock() == nullptr || r <= 0 || ! juce::isPositiveAndBelow (index, studio.getNumTracks()))
                return;

            if (r == 30)
            {
                saveTrackPreset (index);
                return;
            }
            if (r >= 60 && r <= 63)
            {
                const int choices[] { studio::TrackControls::minViewHeight, 0, 150, 240 };
                setTrackHeight (index, choices[r - 60], false);
                return;
            }
            if (r >= 1000)
            {
                const int i = r >= 3000 ? r - 3000 : r - 1000;
                if (juce::isPositiveAndBelow (i, presets.size()))
                {
                    if (r >= 3000) confirmDelete (presets[i]);
                    else           applyTrackPreset (index, presets[i]);
                }
                return;
            }

            if (r == 24)
            {
                studio.setTrackFollowsTempo (index, ! studio.getTrack (index).followTempo);
                return;
            }
            if (r == 25)
            {
                openMastering (index);
                return;
            }
            if (r == 20)
            {
                freezeTrack (index);
                return;
            }
            if (r == 21)
            {
                studio.unfreeze (index);
                return;
            }
            if (r == 22)
            {
                showRoutePanel (index, *trackList->rows[static_cast<size_t> (index)]);
                return;
            }
            if (r == 23)
            {
                showCurveMenu (index, nullptr);
                return;
            }
            if (r == 10)
            {
                showSoundMenu (index, nullptr);
                return;
            }
            if (r == 11)
            {
                openTrackPluginWindow (index);
                return;
            }
            if (r == 14)
            {
                openMidiEffects (index);
                return;
            }
            if (r == 12)
            {
                const auto ref = studio.getTrackInstrumentRef (index);
                auto* inst = studio.getTrackInstrument (index);
                juce::ignoreUnused (inst);
                // Solo cambia el canal (y el sonido incluido, si es el incluido)
                if (ref.kind == "builtin" || ref.kind == "builtin-drums")
                {
                    const bool drums = ! studio.isDrumTrack (index);
                    studio.setTrackInstrument (index, nullptr, drums ? studio::InstrumentRef { "builtin-drums", {}, u ("Batería incluida"), -1 }
                                                                     : studio::InstrumentRef {}, drums);
                }
                else
                {
                    const bool drums = ! studio.isDrumTrack (index);
                    // Mismo instrumento: no se vuelve a cargar, solo se cambia el canal
                    studio.setTrackInstrumentChannel (index, drums);
                }
                return;
            }
            if (r == 13)
            {
                newMidiClip (index, studio.getPosition());
                return;
            }
            if (r == 1)
            {
                const auto wildcard = midiTrack ? juce::String ("*.mid;*.midi") : studio.getFormatManager().getWildcardForAllFormats();
                chooser = std::make_unique<juce::FileChooser> (midiTrack ? u ("Importar MIDI") : u ("Importar audio"),
                                                               juce::File::getSpecialLocation (juce::File::userMusicDirectory), wildcard);
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                    [this, weak, index] (const juce::FileChooser& fc)
                    {
                        if (weak.lock() != nullptr && fc.getResult().existsAsFile())
                            importAudio (index, fc.getResult(), studio.getPosition());
                    });
            }
            else if (r == 2 || r == 3)
            {
                const int id = studio.getTrack (index).id;
                studio.moveTrack (index, r == 2 ? index - 1 : index + 1);
                selectTrack (studio.trackIndexForId (id));
            }
            else if (r >= 100 && r < 108)
            {
                studio.setTrackColour (index, juce::Colour (palette[r - 100]));
            }
            else if (r == 4)
            {
                const auto name = studio.getTrack (index).name;
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Eliminar pista"),
                    u ("¿Eliminar la pista \"") + name + u ("\"? Sus tomas siguen guardadas en la carpeta Audio del proyecto."),
                    u ("Eliminar"), u ("Cancelar"), this,
                    juce::ModalCallbackFunction::create ([this, weak, index] (int ok)
                    {
                        if (weak.lock() == nullptr || ok == 0 || ! juce::isPositiveAndBelow (index, studio.getNumTracks()))
                            return;
                        pedalboard.detach();        // suelta los pedales antes de destruir la cadena
                        trackList->clear();
                        studio.removeTrack (index);
                        rebuildRows();
                    }));
            }
        });
    }

    void StudioComponent::importAudio (int trackIndex, const juce::File& file, std::int64_t position)
    {
        const auto report = [file] (const juce::String& error)
        {
            if (error.isNotEmpty() && error != u ("Cancelado."))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                        file.hasFileExtension (".mid;.midi") ? u ("Importar MIDI") : u ("Importar audio"), error);
        };
        // Un archivo grande tarda segundos en convertirse: aparte, con su barra de progreso
        constexpr std::int64_t largeFile = 40 * 1024 * 1024;
        const auto size = file.getSize() * (file.hasFileExtension ("wav;aif;aiff") ? 1 : 6);       // comprimido, ocupa varias veces más
        if (file.hasFileExtension (".mid;.midi;.smf") || size < largeFile)
        {
            report (studio.importAudio (trackIndex, file, position));
            return;
        }
        const auto incoming = std::make_shared<studio::StudioEngine::AudioImport>();
        if (const auto error = studio.startAudioImport (trackIndex, file, *incoming); error.isNotEmpty())
        {
            report (error);
            return;
        }
        const int trackId = studio.getTrack (trackIndex).id;
        runJob (u ("Importando el audio..."), [incoming] (const std::function<bool (double)>& keepGoing)
                { return studio::StudioEngine::convertAudioImport (*incoming, keepGoing); },
                [this, incoming, trackId, position, report] (const juce::String& error)
        {
            report (error.isNotEmpty() ? error : studio.finishAudioImport (studio.trackIndexForId (trackId), *incoming, position));
        });
    }

    // =====================================================================================
    // Proyecto
    // =====================================================================================
    bool StudioComponent::confirmDiscard()
    {
        // Los cambios se guardan solos antes de cambiar de proyecto.
        if (studio.hasProject() && studio.isDirty())
        {
            const auto error = studio.saveProject();
            if (error.isNotEmpty())
            {
                showWarnings ({ error });
                return false;
            }
        }
        return true;
    }

    void StudioComponent::newProject()
    {
        if (studio.isRecording() || exporting)
            return;

        auto* dialog = new juce::AlertWindow (u ("Nuevo proyecto"), u ("Nombre del proyecto:"), juce::MessageBoxIconType::NoIcon, this);
        dialog->addTextEditor ("name", u ("Canción ") + juce::Time::getCurrentTime().formatted ("%d-%m-%Y %H.%M"));
        const auto templates = app::userTemplates();
        juce::StringArray startWith;
        for (const auto& t : app::songTemplates())
            startWith.add (u (t.name));
        const int included = startWith.size();
        for (const auto& t : templates)
            startWith.add (u ("Plantilla: ") + t.getFileNameWithoutExtension());
        dialog->addComboBox ("start", startWith, u ("Empezar con:"));
        dialog->getComboBoxComponent ("start")->setSelectedItemIndex (std::max (0, startWith.indexOf (settings.getValue ("studio.startWith"))), juce::dontSendNotification);
        dialog->addButton (u ("Crear"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        dialog->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

        std::weak_ptr<bool> weak = alive;
        dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, dialog, templates, included] (int result)
        {
            if (weak.lock() == nullptr || result != 1)
                return;

            const auto* start = dialog->getComboBoxComponent ("start");
            const int choice = start->getSelectedItemIndex();
            settings.setValue ("studio.startWith", start->getText());
            app::NewSong song;
            song.name = dialog->getTextEditorContents ("name");
            song.bpm = 100.0;
            if (choice >= included && choice - included < templates.size())
            {
                // Una plantilla propia trae su tempo y su compás
                song.templateFile = templates[choice - included];
                if (const auto xml = juce::XmlDocument::parse (song.templateFile))
                {
                    song.bpm = xml->getDoubleAttribute ("tempo", song.bpm);
                    song.beatsPerBar = xml->getIntAttribute ("beatsPerBar", song.beatsPerBar);
                }
            }
            else
                song.templateId = app::songTemplates()[static_cast<size_t> (std::max (0, choice))].id;
            createSong (song);
        }), true);
    }

    void StudioComponent::createSong (const app::NewSong& song)
    {
        if (studio.isRecording() || exporting)
            return;
        const auto name = juce::File::createLegalFileName (song.name.trim());
        if (name.isEmpty())
            return;
        const auto folder = studio::StudioEngine::defaultProjectsFolder().getChildFile (name);
        if (folder.exists())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Nuevo proyecto"),
                                                    u ("Ya existe un proyecto con ese nombre."));
            return;
        }
        const auto project = app::projectFor (song);
        if (project == nullptr)
        {
            showWarnings ({ u ("No se puede leer esa plantilla.") });
            return;
        }
        if (! confirmDiscard())
            return;

        pedalboard.detach();
        trackList->clear();
        const auto error = studio.newProject (folder, *project);
        missingOfferedFor = juce::File();
        retriedInstruments.clear();
        if (error.isNotEmpty())
            showWarnings ({ error });
        if (studio.getProjectFolder() == folder)
            app::rememberSong (settings, folder);

        viewStart = 0.0;
        selectedTrack = 0;
        rebuildRows();
        updateControls();
    }

    void StudioComponent::openSong (const juce::File& file)
    {
        if (studio.isRecording() || exporting)
            return;
        if (file.hasFileExtension ("zip"))
            openPackage (file);
        else if (isForeignSong (file))
            importForeignSong (file);
        else
            openProjectFolder (file.isDirectory() ? file : file.getParentDirectory());
    }

    void StudioComponent::openProject()
    {
        if (studio.isRecording() || exporting)
            return;

        const auto start = studio::StudioEngine::defaultProjectsFolder();
        start.createDirectory();
        chooser = std::make_unique<juce::FileChooser> (u ("Abrir proyecto (project.xml, el .zip que te han pasado, un DAWproject o un AAF)"), start, "project.xml;*.zip;*.dawproject;*.aaf");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() == nullptr || ! fc.getResult().existsAsFile())
                    return;
                openSong (fc.getResult());
            });
    }

    void StudioComponent::openProjectFolder (const juce::File& folder)
    {
        if (! isProjectFolder (folder) || ! confirmDiscard())
            return;

        pedalboard.detach();
        trackList->clear();
        missingOfferedFor = juce::File();
        retriedInstruments.clear();
        const auto error = studio.openProject (folder);
        if (studio.hasProject())
        {
            app::rememberSong (settings, folder);
            studio.recoverInterruptedTakes();
            offerAutosave();
        }
        viewStart = 0.0;
        selectedTrack = 0;
        rebuildRows();
        updateControls();
        if (error.isNotEmpty())
            showWarnings (juce::StringArray::fromLines (error));
    }

    void StudioComponent::checkProjectOnDisk()
    {
        if (askingReload || exporting || studio.isRecording() || studio.isPlaying() || ! studio.projectChangedOnDisk())
            return;
        if (! studio.isDirty())
        {
            reloadProjectFromDisk();
            return;
        }
        askingReload = true;
        auto* dialog = new juce::AlertWindow (u ("El proyecto ha cambiado"),
                                              u ("Otro programa (por ejemplo una IA que compone con el servidor MCP) ha cambiado este proyecto "
                                                 "mientras lo tenías abierto, y aquí hay cambios sin guardar.\n\n"
                                                 "¿Cargar la versión del disco? Se perderá lo que no hayas guardado aquí."),
                                              juce::MessageBoxIconType::QuestionIcon, this);
        dialog->addButton (u ("Cargar la del disco"), 1);
        dialog->addButton (u ("Seguir con la mía"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak] (int result)
        {
            if (weak.lock() == nullptr)
                return;
            askingReload = false;
            if (result == 1)
                reloadProjectFromDisk();
            else
                studio.acknowledgeDiskChange();   // al guardar, la versión de aquí sustituirá a la del disco
        }), true);
    }

    void StudioComponent::reloadProjectFromDisk()
    {
        if (! studio.hasProject() || studio.isRecording() || exporting)
            return;
        const auto folder = studio.getProjectFolder();
        const auto keepView = viewStart;
        const auto keepTrack = selectedTrack;
        if (studio.isPlaying())
            studio.stop();
        pedalboard.detach();
        trackList->clear();
        const auto error = studio.openProject (folder);
        viewStart = keepView;
        selectedTrack = keepTrack < 0 ? -1 : std::min (keepTrack, studio.getNumTracks() - 1);
        rebuildRows();
        updateControls();
        updateScrollRange();
        if (error.isNotEmpty())
            showWarnings (juce::StringArray::fromLines (error));
    }

    void StudioComponent::checkMissingInstruments()
    {
        if (! studio.hasProject() || askingReload || exporting || studio.isRecording())
            return;
        const auto all = studio.getMissingInstruments();
        std::vector<studio::StudioEngine::MissingInstrument> missing;
        for (const auto& m : all)
        {
            const auto kind = static_cast<library::EntryKind> (m.ref.kind.getIntValue());
            const bool sample = kind == library::EntryKind::sfz || kind == library::EntryKind::sf2;
            const bool here = sample ? fileFromPath (library::portable::resolve (m.ref.location, studio.getProjectFolder())).existsAsFile()
                                     : libraryManager.find (kind, m.ref.location.toStdString()) != nullptr;
            if (! here)
                missing.push_back (m);
            else if (retriedInstruments.insert ({ m.trackId, m.ref.name }).second)
                studio.retryInstrument (m.trackId);     // se acaba de descargar, o se ha conectado el disco
        }
        if (missing.empty() || ! isShowing() || missingOfferedFor == studio.getProjectFolder()
            || juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0)
            return;
        missingOfferedFor = studio.getProjectFolder();
        offerMissingInstruments (missing);
    }

    void StudioComponent::offerMissingInstruments (const std::vector<studio::StudioEngine::MissingInstrument>& missing)
    {
        std::vector<const library::ContentItem*> available;
        juce::StringArray unknown;
        for (const auto& m : missing)
        {
            const auto kind = static_cast<library::EntryKind> (m.ref.kind.getIntValue());
            const bool sample = kind == library::EntryKind::sfz || kind == library::EntryKind::sf2;
            const auto* item = downloads == nullptr ? nullptr
                             : sample ? library::findContentForFolder (library::portable::packageOf (m.ref.location).toStdString())
                                      : library::findContentForPlugin (m.ref.name.toStdString());
            if (item != nullptr && downloadsStarted.count (item->id) == 0)
            {
                if (std::find (available.begin(), available.end(), item) == available.end())
                    available.push_back (item);
            }
            else
                unknown.addIfNotAlreadyThere (m.ref.name + " (" + m.trackName + ")");
        }

        juce::String text = u ("A esta canción le faltan instrumentos en este ordenador. Mientras tanto, esas pistas suenan con el sonido incluido.");
        std::uint64_t total = 0;
        if (! available.empty())
        {
            text << "\n\n" << u ("Se pueden descargar gratis:");
            for (const auto* item : available)
            {
                text << "\n- " << u (item->name.c_str()) << ": " << u (library::formatBytes (item->approxBytes).c_str())
                     << ", " << u (item->license.c_str());
                total += item->approxBytes;
            }
            text << "\n\n" << u ("En total, ") << u (library::formatBytes (total).c_str())
                 << u (". Cada pista cambia a su instrumento en cuanto termina su descarga.");
        }
        if (! unknown.isEmpty())
            text << "\n\n" << u ("Estos no están en la biblioteca descargable. Pídeselos a quien hizo la canción, añade su carpeta en "
                                 "Instrumentos o elige otro sonido para la pista:")
                 << "\n- " << unknown.joinIntoString ("\n- ");

        auto* dialog = new juce::AlertWindow (u ("Faltan instrumentos"), text, juce::MessageBoxIconType::InfoIcon, this);
        if (available.empty())
            dialog->addButton (u ("Entendido"), 0, juce::KeyPress (juce::KeyPress::returnKey), juce::KeyPress (juce::KeyPress::escapeKey));
        else
        {
            dialog->addButton (u ("Descargar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
            dialog->addButton (u ("Ahora no"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        }
        std::weak_ptr<bool> weak = alive;
        dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, available] (int result)
        {
            if (weak.lock() == nullptr || result != 1 || downloads == nullptr)
                return;
            for (const auto* item : available)
            {
                downloadsStarted.insert (item->id);
                downloads->download (item->id);
            }
            if (onShowDownloads)
                onShowDownloads();
        }), true);
    }

    void StudioComponent::offerAutosave()
    {
        if (! studio.hasAutosave())
            return;
        std::weak_ptr<bool> weak = alive;
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Recuperar cambios"),
            u ("Este proyecto tiene cambios que no llegaron a guardarse (el programa se cerró antes). "
               "¿Quieres recuperarlos? Si no, se abre tal como se guardó la última vez."),
            u ("Recuperar"), u ("No, abrirlo como estaba"), nullptr,
            juce::ModalCallbackFunction::create ([this, weak] (int result)
            {
                if (weak.lock() == nullptr)
                    return;
                if (isShowing())
                    grabKeyboardFocus();        // que no se lo lleve el buscador del explorador
                if (result == 0)
                {
                    studio.discardAutosave();
                    return;
                }
                pedalboard.detach();
                trackList->clear();
                const auto error = studio.restoreAutosave();
                rebuildRows();
                updateControls();
                updateScrollRange();
                if (error.isNotEmpty())
                    showWarnings (juce::StringArray::fromLines (error));
            }));
    }

    void StudioComponent::saveProject()
    {
        const auto error = studio.saveProject();
        if (error.isNotEmpty())
            showWarnings ({ error });
        updateControls();
    }

    // =====================================================================================
    // Exportación
    // =====================================================================================
    namespace
    {
        class ExportJob final : public juce::ThreadWithProgressWindow
        {
        public:
            ExportJob (studio::StudioEngine& s, juce::File target, convert::OutputFormat f, studio::StudioEngine::ExportOptions o,
                       std::function<void (juce::String, studio::StudioEngine::ExportReport)> done)
                : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Exportando la mezcla...")), true, true),
                  studio (s), output (std::move (target)), format (f), options (o), onDone (std::move (done)) {}

            void run() override
            {
                const bool direct = format == convert::OutputFormat::wav;
                const auto wav = direct ? output : output.getSiblingFile (output.getFileNameWithoutExtension() + "-mezcla.amtpart.wav");

                setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Mezclando las pistas...")));
                if (options.normalize)
                    setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Midiendo la sonoridad y ajustando el volumen...")));
                result = studio.exportMix (wav, [this, direct] (double p)
                {
                    setProgress (direct ? p : p * 0.6);
                    return ! threadShouldExit();
                }, options, &report);

                if (result.isEmpty() && ! direct)
                {
                    setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Convirtiendo con FFmpeg...")));
                    const auto tools = converter::locateTools ({});
                    if (! tools.isValid())
                    {
                        result = juce::String::fromUTF8 (amt::i18n::tr ("No se encuentra FFmpeg. Se ha guardado la mezcla en WAV: ")) + wav.getFullPathName();
                        keepWav = true;
                    }
                    else
                    {
                        converter::ConversionRequest request;
                        request.ffmpeg = tools.ffmpeg;
                        request.input = wav;
                        request.output = output;
                        request.settings.format = format;
                        request.settings.quality = convert::defaultQuality (format);
                        if (format == convert::OutputFormat::mp3)
                        {
                            const auto labels = convert::qualityLabels (format);
                            for (size_t i = 0; i < labels.size(); ++i)
                                if (juce::String::fromUTF8 (labels[i].c_str()).contains ("320"))
                                    request.settings.quality = static_cast<int> (i);
                        }

                        juce::AudioFormatManager fm;
                        fm.registerBasicFormats();
                        if (std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (wav)); r != nullptr && r->sampleRate > 0)
                            request.durationSeconds = static_cast<double> (r->lengthInSamples) / r->sampleRate;

                        converter::ProcessRegistry registry;
                        const auto outcome = converter::runConversion (request, registry, [this, &registry] (double fraction, double)
                        {
                            if (fraction >= 0.0)
                                setProgress (0.6 + fraction * 0.4);
                            if (threadShouldExit())
                                registry.cancelAll();
                        });
                        if (outcome.result != converter::ConversionOutcome::Result::done)
                            result = outcome.result == converter::ConversionOutcome::Result::cancelled
                                         ? juce::String::fromUTF8 (amt::i18n::tr ("Exportación cancelada."))
                                         : outcome.message;
                    }
                    if (! keepWav)
                        wav.deleteFile();
                }
            }

            void threadComplete (bool userPressedCancel) override
            {
                if (userPressedCancel && result.isEmpty())
                    result = juce::String::fromUTF8 (amt::i18n::tr ("Exportación cancelada."));
                if (onDone)
                    onDone (result, report);
                delete this;
            }

        private:
            studio::StudioEngine& studio;
            juce::File output;
            convert::OutputFormat format;
            studio::StudioEngine::ExportOptions options;
            std::function<void (juce::String, studio::StudioEngine::ExportReport)> onDone;
            juce::String result;
            studio::StudioEngine::ExportReport report;
            bool keepWav = false;
        };
    }

    namespace
    {
        class StemsJob final : public juce::ThreadWithProgressWindow
        {
        public:
            StemsJob (studio::StudioEngine& s, juce::File f, bool master, std::function<void (juce::String, juce::Array<juce::File>)> done)
                : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Exportando las pistas por separado...")), true, true),
                  studio (s), folder (std::move (f)), throughMaster (master), onDone (std::move (done)) {}

            void run() override
            {
                result = studio.exportStems (folder, [this] (double p)
                {
                    setProgress (p);
                    return ! threadShouldExit();
                }, throughMaster, &files);
            }

            void threadComplete (bool userPressedCancel) override
            {
                if (userPressedCancel && result.isEmpty())
                    result = juce::String::fromUTF8 (amt::i18n::tr ("Exportación cancelada."));
                if (onDone)
                    onDone (result, files);
                delete this;
            }

        private:
            studio::StudioEngine& studio;
            juce::File folder;
            bool throughMaster;
            std::function<void (juce::String, juce::Array<juce::File>)> onDone;
            juce::String result;
            juce::Array<juce::File> files;
        };
    }

    namespace
    {
        class FreezeJob final : public juce::ThreadWithProgressWindow
        {
        public:
            using Render = studio::StudioEngine::FrozenRender;
            FreezeJob (studio::StudioEngine& s, int index, std::function<void (juce::String, Render)> done)
                : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Congelando la pista...")), true, true),
                  studio (s), track (index), onDone (std::move (done)) {}

            void run() override
            {
                result = studio.renderFrozen (track, [this] (double p)
                {
                    setProgress (p);
                    return ! threadShouldExit();
                }, render);
            }

            void threadComplete (bool userPressedCancel) override
            {
                if (userPressedCancel && render.clip != nullptr)
                {
                    render.clip->file.deleteFile();     // terminó justo al cancelar
                    render.clip = nullptr;
                }
                if (onDone)
                    onDone (userPressedCancel ? juce::String() : result, std::move (render));
                delete this;
            }

        private:
            studio::StudioEngine& studio;
            int track;
            std::function<void (juce::String, Render)> onDone;
            juce::String result;
            Render render;
        };
    }

    void StudioComponent::freezeTrack (int index)
    {
        if (exporting)
            return;
        if (const auto problem = studio.canFreeze (index); problem.isNotEmpty())
        {
            showWarnings ({ problem });
            return;
        }
        if (studio.isPlaying())
            studio.stop();
        exporting = true;
        updateControls();
        std::weak_ptr<bool> weak = alive;
        auto* job = new FreezeJob (studio, index, [this, weak] (juce::String error, studio::StudioEngine::FrozenRender render)
        {
            if (weak.lock() == nullptr)
                return;
            exporting = false;
            if (error.isEmpty() && render.clip != nullptr)
                error = studio.applyFrozen (render);
            updateControls();
            if (error.isNotEmpty())
                showWarnings ({ error });
        });
        job->launchThread();
    }

    void StudioComponent::exportStems (bool throughMaster)
    {
        if (! studio.hasProject() || exporting)
            return;
        const auto base = amt::folders::root().getChildFile ("Exportaciones");
        const auto folder = studio::freeFolder (base.getChildFile (juce::File::createLegalFileName (studio.getProjectName()) + u (" (pistas)")));
        if (! folder.createDirectory())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Exportar"),
                                                    u ("No se puede crear la carpeta ") + folder.getFullPathName());
            return;
        }

        exporting = true;
        updateControls();
        std::weak_ptr<bool> weak = alive;
        auto* job = new StemsJob (studio, folder, throughMaster, [this, weak, folder] (juce::String error, juce::Array<juce::File> files)
        {
            if (weak.lock() == nullptr)
                return;
            exporting = false;
            updateControls();
            if (error.isNotEmpty())
            {
                if (folder.isDirectory() && folder.getNumberOfChildFiles (juce::File::findFilesAndDirectories) == 0)
                    folder.deleteFile();
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Exportar"), error);
                return;
            }
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Exportar"),
                u ("Pistas guardadas (") + juce::String (files.size()) + u (" archivos WAV, todos empiezan en el 0 y duran lo mismo) en:\n")
                    + folder.getFullPathName());
            folder.revealToUser();
        });
        job->launchThread();
    }

    void StudioComponent::exportMix()
    {
        if (! studio.hasProject() || exporting)
            return;
        if (studio.isPlaying() || studio.isRecording())
            studio.stop();
        studio.completeRecording (true);     // la última grabación entra en la mezcla
        if (studio.getProjectLength() <= 0)
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Exportar"),
                                                    u ("El proyecto todavía no tiene ninguna toma."));
            return;
        }

        // Volumen del archivo: tal cual o ajustado a la sonoridad de cada plataforma
        static const std::pair<double, const char*> targets[] {
            { 0.0,   "Tal cual (sin ajustar el volumen)" },
            { -14.0, "-14 LUFS: Spotify, YouTube, Amazon" },
            { -16.0, "-16 LUFS: Apple Music, podcasts" },
            { -23.0, "-23 LUFS: televisión y radio (EBU R128)" },
        };
        const double target = settings.getDoubleValue ("studio.exportLufs", 0.0);

        const int bits = settings.getIntValue ("studio.exportBits", 24);
        const double outRate = settings.getDoubleValue ("studio.exportRate", 0.0);
        const double projectRate = sampleRate();

        juce::PopupMenu m;
        if (const auto outside = studio.getExternalOnlyTracks(); ! outside.isEmpty())
        {
            m.addSectionHeader (u ("No irán en el archivo (suenan en un equipo de fuera): ") + outside.joinIntoString (", "));
            m.addSectionHeader (u ("Para que vayan, graba antes su sonido en una pista de audio"));
        }
        m.addSectionHeader (u ("Formato"));
        m.addItem (1, bits == 16 ? u ("WAV 16 bits (CD, con tramado)") : bits == 32 ? u ("WAV 32 bits coma flotante (para seguir trabajando)")
                                 : u ("WAV 24 bits (sin pérdida)"));
        m.addItem (2, u ("FLAC (sin pérdida, ocupa menos)"));
        m.addItem (3, u ("MP3 320 kbps (para compartir)"));
        m.addSectionHeader (u ("Pistas por separado (stems)"));
        m.addItem (4, u ("Cada pista en su WAV (32 bits, sin el máster)"));
        m.addItem (5, u ("Cada pista en su WAV (32 bits, con los pedales y el volumen del máster)"));
        m.addSectionHeader (u ("Volumen del archivo (elige antes del formato)"));
        for (int i = 0; i < 4; ++i)
            m.addItem (10 + i, u (targets[i].second), true, std::abs (target - targets[i].first) < 0.01);
        m.addSectionHeader (u ("Bits del WAV (elige antes del formato)"));
        m.addItem (20, u ("16 bits con tramado (CD)"), true, bits == 16);
        m.addItem (21, u ("24 bits"), true, bits == 24);
        m.addItem (22, u ("32 bits coma flotante"), true, bits == 32);
        m.addSectionHeader (u ("Frecuencia del archivo (elige antes del formato)"));
        m.addItem (30, u ("La del proyecto (") + juce::String (projectRate / 1000.0, 1).replaceCharacter ('.', ',') + " kHz)", true, outRate <= 0.0);
        for (const double r : { 44100.0, 48000.0, 96000.0 })
            if (std::abs (r - projectRate) > 0.5)
                m.addItem (31 + (r > 90000.0 ? 2 : r > 45000.0 ? 1 : 0), juce::String (r / 1000.0, 1).replaceCharacter ('.', ',') + " kHz",
                           true, std::abs (outRate - r) < 0.5);

        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButtons[fileMenu]), [this, weak] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            if (r >= 20 && r <= 22)
            {
                settings.setValue ("studio.exportBits", r == 20 ? 16 : r == 21 ? 24 : 32);
                exportMix();
                return;
            }
            if (r >= 30 && r <= 33)
            {
                settings.setValue ("studio.exportRate", r == 30 ? 0.0 : r == 31 ? 44100.0 : r == 32 ? 48000.0 : 96000.0);
                exportMix();
                return;
            }
            if (r >= 10)
            {
                settings.setValue ("studio.exportLufs", targets[r - 10].first);
                exportMix();   // vuelve a mostrar el menú con la elección marcada
                return;
            }
            if (r == 4 || r == 5)
            {
                exportStems (r == 5);
                return;
            }

            studio::StudioEngine::ExportOptions options;
            options.targetLufs = settings.getDoubleValue ("studio.exportLufs", 0.0);
            options.normalize = options.targetLufs < -1.0;
            options.outputRate = settings.getDoubleValue ("studio.exportRate", 0.0);
            // Los bits elegidos son los del WAV; para FLAC y MP3 el intermedio va a 24 (o 16 si se pidió CD)
            const int wavBits = settings.getIntValue ("studio.exportBits", 24);
            options.bitDepth = r == 1 ? wavBits : (wavBits == 16 ? 16 : 24);

            const auto format = r == 1 ? convert::OutputFormat::wav : (r == 2 ? convert::OutputFormat::flac : convert::OutputFormat::mp3);
            const auto extension = juce::String (convert::formatInfo (format).extension);
            const auto folder = amt::folders::root().getChildFile ("Exportaciones");
            folder.createDirectory();

            chooser = std::make_unique<juce::FileChooser> (u ("Exportar la mezcla"),
                                                           folder.getChildFile (studio.getProjectName() + extension), "*" + extension);
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                [this, weak, format, extension, options] (const juce::FileChooser& fc)
                {
                    auto file = fc.getResult();
                    if (weak.lock() == nullptr || file == juce::File())
                        return;
                    if (! file.hasFileExtension (extension))
                        file = file.withFileExtension (extension);

                    exporting = true;
                    updateControls();
                    auto* job = new ExportJob (studio, file, format, options, [this, weak, file, options] (juce::String error, studio::StudioEngine::ExportReport report)
                    {
                        if (weak.lock() == nullptr)
                            return;
                        exporting = false;
                        updateControls();
                        if (error.isNotEmpty())
                        {
                            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Exportar"), error);
                            return;
                        }
                        auto number = [] (double v) { return juce::String (v, 1).replaceCharacter ('.', ','); };
                        auto message = u ("Mezcla guardada en:\n") + file.getFullPathName() + "\n\n";
                        if (options.normalize)
                            message << u ("Sonoridad: ") << number (report.integratedBefore) << u (" LUFS → ") << number (report.integrated)
                                    << u (" LUFS (volumen ") << (report.appliedGainDb >= 0.0 ? "+" : "") << number (report.appliedGainDb)
                                    << u (" dB). Pico real: ") << number (report.truePeak) << " dB.";
                        else
                            message << u ("Sonoridad: ") << number (report.integrated) << u (" LUFS. Pico real: ") << number (report.truePeak) << " dB."
                                    << (report.truePeak > 0.0 ? u ("\nAviso: pasa de 0 dB, puede sonar saturado. Baja el volumen general o pon un limitador en el máster.")
                                                              : juce::String());
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Exportar"), message);
                    });
                    job->launchThread();
                });
        });
    }

    // =====================================================================================
    // Pistas MIDI
    // =====================================================================================
    void StudioComponent::closeDockedRoll()
    {
        if (dockedRoll == nullptr)
            return;
        // Lo puede pedir el propio editor (su botón Cerrar): se destruye cuando haya terminado
        std::shared_ptr<juce::Component> old (dockedRoll.release());
        old->setVisible (false);
        removeChildComponent (old.get());
        juce::MessageManager::callAsync ([old] {});
        if (dockOpen && dock == Dock::editor)
            closeDock();
        updateWorkspace();
    }

    void StudioComponent::followInEditor (int trackIndex, int clipIndex)
    {
        const auto* shown = dynamic_cast<const PianoRoll*> (dockedRoll.get());
        if (shown == nullptr || ! dockOpen || dock != Dock::editor || ! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()))
            return;
        const auto& track = studio.getTrack (trackIndex);
        if (! track.isMidi() || track.isFrozen() || ! juce::isPositiveAndBelow (clipIndex, static_cast<int> (track.clips.size())))
            return;
        if (track.clips[static_cast<size_t> (clipIndex)].uid != shown->getClipUid())
            openPianoRoll (trackIndex, clipIndex, false);
    }

    void StudioComponent::openPianoRoll (int trackIndex, int clipIndex, bool takeKeyboard)
    {
        if (pianoRoll != nullptr)
            if (auto* dw = pianoRoll->findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);   // uno a la vez

        auto* editor = new PianoRoll (studio, trackIndex, clipIndex);
        if (editor->getError().isNotEmpty())
        {
            showWarnings ({ editor->getError() });
            delete editor;
            return;
        }
        if (! settings.getBoolValue ("studio.editorWindow", false))
        {
            closeDockedRoll();
            dockedRoll.reset (editor);
            juce::Component::SafePointer<StudioComponent> safe (this);
            editor->onClose = [safe]
            {
                if (safe != nullptr)
                {
                    safe->closeDockedRoll();
                    safe->grabKeyboardFocus();
                }
            };
            addAndMakeVisible (editor);
            showDock (Dock::editor);
            if (takeKeyboard)
                editor->grabKeyboardFocus();
            else
                grabKeyboardFocus();        // Supr sigue borrando la toma elegida, no sus notas
            return;
        }
        closeDockedRoll();
        juce::Component::SafePointer<juce::Component> safeEditor (editor);
        editor->onClose = [safeEditor]
        {
            if (safeEditor != nullptr)
                if (auto* dw = safeEditor->findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
        };
        pianoRoll = editor;

        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (editor);
        options.dialogTitle = u ("Piano roll");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = false;     // Esc quita la selección
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.componentToCentreAround = getTopLevelComponent();
        if (auto* window = options.create())
        {
            window->setResizeLimits (720, 420, 3000, 2000);
            window->setVisible (true);
            window->enterModalState (false, nullptr, true);   // no modal: el estudio sigue funcionando
            editor->grabKeyboardFocus();
        }
    }

    void StudioComponent::newMidiClip (int trackIndex, std::int64_t position)
    {
        const auto& map = studio.getTempoMap();
        const double from = map.fractionalBar (map.beatAt (position, sampleRate()));
        const auto end = map.sampleAtBeat (map.beatOfFractionalBar (from + 4.0), sampleRate());
        const int k = studio.addMidiClip (trackIndex, position, end - position);
        if (k < 0)
            return;
        selectClip (trackIndex, k);
        openPianoRoll (trackIndex, k);
    }

    void StudioComponent::exportClipMidi (int trackIndex, int clipIndex)
    {
        const auto suggested = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                                   .getChildFile (juce::File::createLegalFileName (studio.getTrack (trackIndex).name) + ".mid");
        chooser = std::make_unique<juce::FileChooser> (u ("Exportar la toma a MIDI"), suggested, "*.mid");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak, trackIndex, clipIndex] (const juce::FileChooser& fc)
            {
                if (weak.lock() == nullptr || fc.getResult() == juce::File())
                    return;
                const auto error = studio.exportClipMidi (trackIndex, clipIndex, fc.getResult().withFileExtension ("mid"));
                if (error.isNotEmpty())
                    showWarnings ({ error });
            });
    }

    void StudioComponent::showInstrumentMenu (int trackIndex, juce::Component* target)
    {
        if (! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()))
            return;
        if (studio.getTrack (trackIndex).isMidi())
        {
            showSoundMenu (trackIndex, target);
            return;
        }
        juce::PopupMenu m;
        const bool empty = isEmptyTrack (trackIndex);
        m.addSectionHeader (u ("Graba como audio lo que suena en Instrumentos"));
        m.addItem (1, u ("Pasarla a MIDI y elegir su instrumento..."), empty && ! studio.isRecording() && ! exporting);
        if (! empty)
            m.addItem (2, u ("Ya tiene tomas de audio: para otro instrumento, añade una pista MIDI"), false);
        std::weak_ptr<bool> weak = alive;
        const int id = studio.getTrack (trackIndex).id;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, weak, id] (int r)
        {
            if (weak.lock() == nullptr || r != 1 || studio.isRecording() || exporting)
                return;
            const int index = studio.trackIndexForId (id);
            if (index < 0 || ! isEmptyTrack (index))
                return;
            studio.setTrackSource (index, studio::TrackSource::midi, 0, false);
            browseSoundFor (index);
        });
    }

    void StudioComponent::showSoundMenu (int trackIndex, juce::Component* target)
    {
        if (! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()) || ! studio.getTrack (trackIndex).isMidi())
            return;
        const auto current = studio.getTrackInstrumentRef (trackIndex);
        juce::PopupMenu m;
        m.addItem (1, u ("Sintetizador incluido"), true, current.kind == "builtin");
        m.addItem (3, u ("Sintetizador con mandos (bajos, leads, pads...)"), true, current.kind == "synth");
        m.addItem (2, u ("Batería incluida (canal 10)"), true, current.kind == "builtin-drums");
        m.addSeparator();

        std::vector<library::LibraryEntry> entries;
        juce::PopupMenu sfz, sf2, vst;
        for (const auto& e : libraryManager.index().entries())
        {
            if (! library::isPlayable (e.kind))
                continue;
            entries.push_back (e);
            const int id = 1000 + static_cast<int> (entries.size()) - 1;
            const bool ticked = current.location == u (e.location.c_str()) && current.kind == juce::String (static_cast<int> (e.kind));
            const auto name = u (e.name.c_str()) + (e.favourite ? u (" ★") : juce::String());
            if (e.kind == library::EntryKind::sfz)                   sfz.addItem (id, name, true, ticked);
            else if (e.kind == library::EntryKind::sf2)              sf2.addItem (id, name, true, ticked);
            else if (e.kind == library::EntryKind::pluginInstrument) vst.addItem (id, name, true, ticked);
        }
        if (entries.empty())
            m.addItem (999, u ("No hay instrumentos en la biblioteca: descárgalos en Biblioteca o escanea en Instrumentos"), false);
        else
        {
            m.addSectionHeader (u ("De la biblioteca"));
            m.addItem (5, u ("Buscar por el nombre en el explorador..."));
            if (sfz.getNumItems() > 0) m.addSubMenu (u ("SFZ"), sfz);
            if (sf2.getNumItems() > 0) m.addSubMenu (u ("SoundFont"), sf2);
            if (vst.getNumItems() > 0) m.addSubMenu (u ("Plugins VST3"), vst);
        }
        // Programas del instrumento actual (SoundFont, plugins)
        juce::PopupMenu programs;
        if (auto* inst = studio.getTrackInstrument (trackIndex))
        {
            const auto names = inst->programNames();
            const int currentProgram = inst->currentProgram();
            for (int i = 0; i < std::min (names.size(), 512); ++i)
                programs.addItem (5000 + i, names[i], true, i == currentProgram);
        }
        if (programs.getNumItems() > 1)
            m.addSubMenu (current.kind == "synth" ? u ("Sonidos del sintetizador") : u ("Programa / preset"), programs);
        juce::PopupMenu kits;
        if (auto* inst = studio.getTrackInstrument (trackIndex); inst != nullptr && studio.isDrumTrack (trackIndex))
            for (const auto& [program, name] : inst->drumKits())
                kits.addItem (6000 + program, name, true, program == current.drumKit);
        if (kits.getNumItems() > 0)
            m.addSubMenu (u ("Batería del SoundFont"), kits);
        m.addSeparator();
        m.addItem (4, u ("Arpegiador, acordes y escala..."), ! studio.getTrack (trackIndex).isFrozen(), studio.getTrack (trackIndex).midiEffects.active());

        std::weak_ptr<bool> weak = alive;
        auto options = juce::PopupMenu::Options();
        if (target != nullptr)
            options = options.withTargetComponent (target);
        m.showMenuAsync (options, [this, weak, trackIndex, entries] (int r)
        {
            if (weak.lock() == nullptr || r <= 0 || ! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()))
                return;
            if (r == 1 || r == 2)
            {
                pluginWindow.reset();
                studio.setTrackInstrument (trackIndex, nullptr, r == 2 ? studio::InstrumentRef { "builtin-drums", {}, u ("Batería incluida"), -1 }
                                                                       : studio::InstrumentRef {}, r == 2);
                return;
            }
            if (r == 3)
            {
                pluginWindow.reset();
                studio.setTrackInstrument (trackIndex, nullptr, studio::InstrumentRef { "synth", {}, u ("Sintetizador"), 0 }, false);
                openTrackPluginWindow (trackIndex);
                return;
            }
            if (r == 4)
            {
                openMidiEffects (trackIndex);
                return;
            }
            if (r == 5)
            {
                browseSoundFor (trackIndex);
                return;
            }
            if (r >= 6000)
            {
                studio.setTrackDrumKit (trackIndex, r - 6000);
                return;
            }
            if (r >= 5000)
            {
                studio.setTrackInstrumentProgram (trackIndex, r - 5000);
                return;
            }
            if (r >= 1000 && r - 1000 < static_cast<int> (entries.size()))
                loadTrackInstrument (trackIndex, entries[static_cast<size_t> (r - 1000)]);
        });
    }

    void StudioComponent::loadTrackInstrument (int trackIndex, const library::LibraryEntry& entry)
    {
        const double sr = studio.getSampleRate() > 0.0 ? studio.getSampleRate() : 48000.0;
        const auto trackId = studio.getTrack (trackIndex).id;
        studio::InstrumentRef ref { juce::String (static_cast<int> (entry.kind)), u (entry.location.c_str()), u (entry.name.c_str()), -1 };
        std::weak_ptr<bool> weak = alive;
        // Los SFZ y los SoundFont se igualan de nivel al ponerlos (se mide en el hilo que los carga)
        const auto gain = std::make_shared<float> (0.0f);
        const auto measure = [gain, ref, drums = studio.isDrumTrack (trackIndex), cache = libraryManager.getDataFolder().getChildFile ("niveles-instrumentos.json")]
                             (instruments::Instrument& instrument)
        { *gain = instruments::matchGainDb (instrument, juce::File (ref.location), ref.program, drums, cache).value_or (0.0f); };
        libraryManager.loadInstrument (entry, sr, studio::StudioEngine::maxChunk,
            [this, weak, trackId, wanted = ref, gain] (std::unique_ptr<instruments::Instrument> instrument, const juce::String& error)
            {
                auto chosen = wanted;
                chosen.gainDb = *gain;
                if (weak.lock() == nullptr)
                    return;
                int index = -1;
                for (int t = 0; t < studio.getNumTracks(); ++t)
                    if (studio.getTrack (t).id == trackId)
                        index = t;
                if (index < 0)
                    return;
                if (instrument == nullptr)
                {
                    showWarnings ({ u ("No se pudo cargar ") + chosen.name + ": " + error });
                    return;
                }
                if (pluginWindowTrack == index)
                    pluginWindow.reset();
                studio.setTrackInstrument (index, std::move (instrument), chosen, studio.isDrumTrack (index));
            }, measure);
    }

    void StudioComponent::openTrackPluginWindow (int trackIndex)
    {
        auto* inst = studio.getTrackInstrument (trackIndex);
        const bool synth = inst != nullptr && studio.getTrackInstrumentRef (trackIndex).kind == "synth";
        const bool controls = inst != nullptr && ! synth && ! inst->hasEditor() && ! inst->parameters().empty();
        if (inst == nullptr || ! (synth || controls || inst->hasEditor()))
            return;
        if (pluginWindow != nullptr && pluginWindowInstrument == inst)
        {
            pluginWindow->toFront (true);
            return;
        }
        pluginWindow.reset();
        const auto createControls = [this, inst, trackId = studio.getTrack (trackIndex).id]
        {
            // Como los mandos de los pedales: se deshacen, se automatizan y se pueden escribir moviéndolos
            std::vector<studio::AutomationId> ids;
            for (const auto& p : inst->parameters())
                ids.push_back ({ studio::AutomationTarget::instrument, 0, p.id });
            InstrumentControlsPanel::Access access;
            const auto with = [this, trackId, ids] (int index, const std::function<void (int track, const studio::AutomationId& id)>& action)
            {
                const int track = studio.trackIndexForId (trackId);
                if (track >= 0 && juce::isPositiveAndBelow (index, static_cast<int> (ids.size())))
                    action (track, ids[static_cast<size_t> (index)]);
            };
            access.get = [this, with] (int index)
            {
                float value = 0.0f;
                with (index, [&] (int track, const studio::AutomationId& id) { value = studio.getControlValue (track, id); });
                return value;
            };
            access.set = [this, with] (int index, float value) { with (index, [&] (int track, const studio::AutomationId& id) { studio.moveControl (track, id, value); }); };
            access.begin = [this, with] (int index) { with (index, [&] (int track, const studio::AutomationId& id) { studio.beginControlGesture (track, id); }); };
            access.end = [this, with] (int index) { with (index, [&] (int track, const studio::AutomationId& id) { studio.endControlGesture (track, id); }); };
            access.setAll = [this, with] (const std::vector<float>& values)
            {
                // Un solo paso de deshacer
                for (size_t i = 0; i < values.size(); ++i)
                    with (static_cast<int> (i), [&] (int track, const studio::AutomationId& id)
                    {
                        if (std::abs (studio.getControlValue (track, id) - values[i]) > 1.0e-6f)
                            studio.moveControl (track, id, values[i], "instrument.reset:");
                    });
            };
            return new InstrumentControlsPanel (inst->parameters(), std::move (access));
        };
        if (juce::Component* editor = synth ? new SynthPanel (studio, trackIndex)
                                            : controls ? static_cast<juce::Component*> (createControls()) : static_cast<juce::Component*> (inst->createEditor()))
        {
            juce::Component::SafePointer<StudioComponent> safe (this);
            pluginWindow = std::make_unique<PluginWindow> (editor, studio.getTrack (trackIndex).name + " - " + inst->name(), [safe]
            {
                juce::MessageManager::callAsync ([safe]
                {
                    if (safe != nullptr)
                        safe->pluginWindow.reset();
                });
            });
            pluginWindowTrack = trackIndex;
            pluginWindowInstrument = inst;
        }
    }

    void StudioComponent::openMidiEffects (int trackIndex)
    {
        if (! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()) || ! studio.getTrack (trackIndex).isMidi())
            return;
        const int id = studio.getTrack (trackIndex).id;
        if (midiEffectsWindow != nullptr && midiEffectsTrack == id)
        {
            midiEffectsWindow->toFront (true);
            return;
        }
        auto* panel = new MidiEffectsPanel (studio, id);
        juce::Component::SafePointer<StudioComponent> safe (this);
        panel->onError = [safe] (const juce::String& error)
        {
            if (safe != nullptr)
                safe->showWarnings ({ error });
        };
        midiEffectsWindow = std::make_unique<PluginWindow> (panel, studio.getTrack (trackIndex).name + " - " + u ("Arpegiador, acordes y escala"), [safe]
        {
            juce::MessageManager::callAsync ([safe]
            {
                if (safe != nullptr)
                    safe->midiEffectsWindow.reset();
            });
        });
        midiEffectsTrack = id;
    }

    // =====================================================================================
    // Menú del proyecto: guardar como, zip, plantillas y presets de pista
    // =====================================================================================
    namespace
    {
        /** Un trabajo en otro hilo, con su barra de progreso y botón de cancelar. */
        class WorkJob final : public juce::ThreadWithProgressWindow
        {
        public:
            using Work = std::function<juce::String (const std::function<bool (double)>& keepGoing)>;
            WorkJob (const juce::String& title, Work w, std::function<void (juce::String)> done)
                : juce::ThreadWithProgressWindow (title, true, true, 30000), work (std::move (w)), onDone (std::move (done)) {}

            void run() override
            {
                setProgress (-1.0);         // sin saber cuánto falta, hasta que lo diga el trabajo
                result = work ([this] (double p)
                {
                    setProgress (p);
                    return ! threadShouldExit();
                });
            }

            void threadComplete (bool userPressedCancel) override
            {
                onDone (userPressedCancel && result.isEmpty() ? u ("Cancelado.") : result);
                delete this;
            }

        private:
            Work work;
            std::function<void (juce::String)> onDone;
            juce::String result;
        };
    }

    juce::File StudioComponent::trackPresetsFolder() { return documentsFolder ("Presets de pista"); }

    void StudioComponent::runJob (const juce::String& title, std::function<juce::String (const std::function<bool (double)>& keepGoing)> work,
                                  std::function<void (const juce::String& error)> done)
    {
        exporting = true;
        updateControls();
        std::weak_ptr<bool> weak = alive;
        auto* job = new WorkJob (title, std::move (work), [this, weak, done = std::move (done)] (const juce::String& error)
        {
            if (weak.lock() == nullptr)
                return;
            exporting = false;
            if (isShowing())
                grabKeyboardFocus();        // se lo quedó la ventana de progreso: que los atajos sigan
            done (error);
            updateControls();
        });
        job->launchThread();
    }

    void StudioComponent::askName (const juce::String& title, const juce::String& message, const juce::String& initial, const juce::String& accept,
                                   std::function<void (const juce::String& name)> onName)
    {
        auto* dialog = new juce::AlertWindow (title, message, juce::MessageBoxIconType::NoIcon, this);
        dialog->addTextEditor ("name", initial);
        dialog->addButton (accept, 1, juce::KeyPress (juce::KeyPress::returnKey));
        dialog->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        dialog->enterModalState (true, juce::ModalCallbackFunction::create ([weak, dialog, onName = std::move (onName)] (int result)
        {
            if (weak.lock() == nullptr || result != 1)
                return;
            if (const auto name = juce::File::createLegalFileName (dialog->getTextEditorContents ("name").trim()); name.isNotEmpty())
                onName (name);
        }), true);
        if (auto* editor = dialog->getTextEditor ("name"))
        {
            editor->selectAll();
            editor->grabKeyboardFocus();
        }
    }

    void StudioComponent::confirmReplace (const juce::File& file, std::function<void()> onYes)
    {
        if (! file.exists())
        {
            onYes();
            return;
        }
        std::weak_ptr<bool> weak = alive;
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Ya existe"),
            u ("Ya hay otro con el nombre «") + file.getFileNameWithoutExtension() + u ("». ¿Sustituirlo?"), u ("Sustituir"), u ("Cancelar"), this,
            juce::ModalCallbackFunction::create ([weak, onYes = std::move (onYes)] (int ok) { if (weak.lock() != nullptr && ok != 0) onYes(); }));
    }

    void StudioComponent::confirmDelete (const juce::File& file)
    {
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Borrar"),
            u ("¿Borrar «") + file.getFileNameWithoutExtension() + u ("»? Va a la papelera. Las canciones hechas con él no cambian."), u ("Borrar"), u ("Cancelar"), this,
            juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<StudioComponent> (this), file] (int ok)
            {
                if (ok != 0 && safe != nullptr && ! file.moveToTrash())
                    safe->showWarnings ({ u ("No se pudo borrar ") + file.getFullPathName() });
            }));
    }

    void StudioComponent::saveProjectAs()
    {
        if (! studio.hasProject() || exporting || studio.isRecording())
            return;
        const auto from = studio.getProjectFolder();
        askName (u ("Guardar como"), u ("Nombre de la copia. Seguirás trabajando en ella; el proyecto de ahora se queda como lo guardaste la última vez."),
                 studio::freeFolder (from).getFileName(), u ("Guardar"), [this, from] (const juce::String& name)
        {
            const auto to = from.getSiblingFile (name);
            if (to.exists())
            {
                showWarnings ({ u ("Ya existe «") + to.getFullPathName() + u ("»: elige un nombre nuevo.") });
                return;
            }
            if (studio.isPlaying())
                studio.stop();
            studio.completeRecording (true);
            runJob (u ("Copiando el proyecto..."), [from, to] (const auto& keepGoing) { return studio::copyProjectFiles (from, to, keepGoing); },
                    [this, to] (const juce::String& error)
            {
                if (error.isNotEmpty())
                {
                    showWarnings ({ error });
                    return;
                }
                if (curvesProject == studio.getProjectFolder())
                    curvesProject = to;                     // los carriles a la vista siguen siendo los mismos
                if (const auto problem = studio.continueIn (to); problem.isNotEmpty())
                {
                    curvesProject = studio.getProjectFolder();
                    to.deleteRecursively();                 // la acaba de crear esta orden
                    showWarnings ({ problem });
                    return;
                }
                app::rememberSong (settings, to);
                missingOfferedFor = to;                     // ya se preguntó por sus instrumentos
            });
        });
    }

    void StudioComponent::packForSharing()
    {
        if (! studio.hasProject() || exporting || studio.isRecording())
            return;
        studio.completeRecording (true);
        // El zip lleva lo guardado
        if (const auto error = studio.saveProject(); error.isNotEmpty())
        {
            showWarnings ({ error });
            return;
        }
        juce::StringArray own;
        for (int i = 0; i < studio.getNumTracks(); ++i)
        {
            if (! studio.getTrack (i).isMidi())
                continue;
            const auto ref = studio.getTrackInstrumentRef (i);
            const auto file = fileFromPath (ref.location);
            if (file.existsAsFile() && file.hasFileExtension ("sfz;sf2") && ! file.isAChildOf (studio.getProjectFolder())
                && ! isDownloadable (library::portable::toPortable (ref.location, studio.getProjectFolder())))
                own.addIfNotAlreadyThere (ref.name);
        }
        if (own.isEmpty())
        {
            startPacking (true);
            return;
        }
        auto* dialog = new juce::AlertWindow (u ("Preparar para compartir"),
            u ("Esta canción usa instrumentos que no se pueden descargar desde el programa:") + "\n- " + own.joinIntoString ("\n- ") + "\n\n"
                + u ("¿Los meto en el zip? Hazlo solo si su licencia te deja repartirlos."), juce::MessageBoxIconType::QuestionIcon, this);
        dialog->addButton (u ("Con los instrumentos"), 1);
        dialog->addButton (u ("Sin ellos"), 2);
        dialog->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        dialog->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak] (int r)
        {
            if (weak.lock() != nullptr && r > 0)
                startPacking (r == 1);
        }), true);
    }

    void StudioComponent::startPacking (bool includeInstruments)
    {
        const auto folder = documentsFolder ("Exportaciones");
        folder.createDirectory();
        chooser = std::make_unique<juce::FileChooser> (u ("Preparar para compartir"), folder.getChildFile (studio.getProjectName() + ".zip"), "*.zip");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak, includeInstruments] (const juce::FileChooser& fc)
        {
            if (weak.lock() == nullptr || fc.getResult() == juce::File())
                return;
            // Un nombre con hora («Canción 11.15») no tiene extensión: se añade, no se cambia
            const auto chosen = fc.getResult();
            const auto zip = chosen.hasFileExtension ("zip") ? chosen : chosen.getSiblingFile (chosen.getFileName() + ".zip").getNonexistentSibling (true);
            const auto report = std::make_shared<studio::PackageReport>();
            studio::PackageOptions options;
            options.includeInstruments = includeInstruments;
            options.isDownloadable = isDownloadable;
            runJob (u ("Preparando el zip..."), [project = studio.getProjectFolder(), zip, options, report] (const auto& keepGoing)
                    { return studio::packProject (project, zip, options, keepGoing, *report); },
                    [this, zip, report] (const juce::String& error)
            {
                if (error.isNotEmpty())
                {
                    showWarnings ({ error });
                    return;
                }
                auto text = zip.getFullPathName() + "\n" + juce::File::descriptionOfSizeInBytes (report->bytes) + "\n\n"
                            + u ("Quien lo reciba lo abre con Abrir, sin descomprimirlo.");
                const auto list = [&text] (const juce::String& title, const juce::StringArray& names)
                {
                    if (! names.isEmpty())
                        text << "\n\n" << title << "\n- " << names.joinIntoString ("\n- ");
                };
                list (u ("Instrumentos dentro del zip:"), report->included);
                list (u ("El programa ofrecerá descargarlos:"), report->downloadable);
                list (u ("No van dentro, los tiene que tener instalados:"), report->notIncluded);
                list (u ("Faltaban en la carpeta del proyecto:"), report->missing);
                juce::AlertWindow::showMessageBoxAsync (report->missing.isEmpty() ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                                        u ("Lista para compartir"), text);
                zip.revealToUser();
            });
        });
    }

    void StudioComponent::openPackage (const juce::File& zipFile)
    {
        if (! confirmDiscard())
            return;
        const auto parent = studio::StudioEngine::defaultProjectsFolder();
        parent.createDirectory();
        const auto folder = std::make_shared<juce::File>();
        runJob (u ("Descomprimiendo la canción..."), [zipFile, parent, folder] (const auto& keepGoing) { return studio::unpackProject (zipFile, parent, keepGoing, *folder); },
                [this, folder] (const juce::String& error)
        {
            if (error.isNotEmpty())
                showWarnings ({ error });
            else
                openProjectFolder (*folder);
        });
    }

    namespace
    {
        /** Lo que no ha ido (o venido) tal cual. */
        juce::String exchangeNotes (const exchange::Report& report)
        {
            juce::String text;
            const auto list = [&text] (const juce::String& title, const juce::StringArray& lines)
            {
                if (lines.isEmpty())
                    return;
                constexpr int most = 14;
                text << "\n\n" << title;
                for (int i = 0; i < std::min (most, lines.size()); ++i)
                    text << "\n- " << lines[i];
                if (lines.size() > most)
                    text << "\n" << u ("y otros ") << lines.size() - most;
            };
            list (u ("A tener en cuenta:"), report.notes);
            list (u ("Faltan estos archivos de audio. Cópialos en la carpeta Audio del proyecto y vuelve a abrirlo:"), report.missingAudio);
            return text;
        }
    }

    void StudioComponent::exportToOther (bool aaf)
    {
        if (! studio.hasProject() || exporting || studio.isRecording())
            return;
        studio.completeRecording (true);
        // Va lo guardado
        if (const auto error = studio.saveProject(); error.isNotEmpty())
        {
            showWarnings ({ error });
            return;
        }
        const juce::String extension (aaf ? ".aaf" : ".dawproject");
        const auto folder = documentsFolder ("Exportaciones");
        folder.createDirectory();
        chooser = std::make_unique<juce::FileChooser> (u ("Exportar a otro programa"), folder.getChildFile (studio.getProjectName() + extension), "*" + extension);
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak, aaf, extension] (const juce::FileChooser& fc)
        {
            if (weak.lock() == nullptr || fc.getResult() == juce::File())
                return;
            const auto chosen = fc.getResult();
            const auto file = chosen.hasFileExtension (extension) ? chosen : chosen.getSiblingFile (chosen.getFileName() + extension).getNonexistentSibling (true);
            const auto report = std::make_shared<exchange::Report>();
            runJob (u ("Exportando a otro programa..."), [project = studio.getProjectFolder(), file, aaf, report] (const auto& keepGoing)
            {
                exchange::Song song;
                if (const auto error = exchange::readProject (project, song, *report); error.isNotEmpty())
                    return error;
                return aaf ? exchange::writeAaf (song, file, keepGoing, *report) : exchange::writeDawProject (song, file, keepGoing, *report);
            },
            [this, file, report] (const juce::String& error)
            {
                if (error.isNotEmpty())
                {
                    showWarnings ({ error });
                    return;
                }
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Exportar a otro programa"),
                                                        u ("Lista: ") + file.getFileName() + exchangeNotes (*report));
                file.revealToUser();
            });
        });
    }

    void StudioComponent::chooseForeignSong()
    {
        if (studio.isRecording() || exporting)
            return;
        chooser = std::make_unique<juce::FileChooser> (u ("Importar de otro programa (DAWproject o AAF)"), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.dawproject;*.aaf");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, weak] (const juce::FileChooser& fc)
        {
            if (weak.lock() != nullptr && fc.getResult().existsAsFile())
                importForeignSong (fc.getResult());
        });
    }

    void StudioComponent::importForeignSong (const juce::File& file)
    {
        if (studio.isRecording() || exporting || ! confirmDiscard())
            return;
        const auto parent = studio::StudioEngine::defaultProjectsFolder();
        parent.createDirectory();
        // Los plugins que hay aquí, por el final de su identificador: la biblioteca es de este hilo y se busca en otro
        std::map<juce::String, juce::String> installed;
        for (const auto& e : libraryManager.index().entries())
            if (e.kind == library::EntryKind::pluginInstrument || e.kind == library::EntryKind::pluginEffect)
            {
                const auto id = juce::String::fromUTF8 (e.location.c_str());
                installed.emplace ((e.kind == library::EntryKind::pluginInstrument ? "i" : "e") + id.fromLastOccurrenceOf ("-", false, false).toLowerCase(), id);
            }
        const auto find = [installed = std::move (installed)] (const juce::String& classId, bool instrument)
        {
            const auto found = installed.find ((instrument ? "i" : "e") + plugins::juceIdForClass (classId).toLowerCase());
            return found != installed.end() ? found->second : juce::String();
        };
        const auto report = std::make_shared<exchange::Report>();
        const auto folder = std::make_shared<juce::File>();
        const auto wanted = parent.getChildFile (juce::File::createLegalFileName (file.getFileNameWithoutExtension()));
        runJob (u ("Importando la canción..."), [file, wanted, find, report, folder] (const auto& keepGoing)
        {
            return exchange::importSong (wanted, [&] (const juce::File& audio, exchange::Song& song)
            {
                return file.hasFileExtension ("aaf") ? exchange::readAaf (file, audio, song, keepGoing, *report) : exchange::readDawProject (file, audio, song, keepGoing, *report);
            }, find, keepGoing, *report, *folder);
        },
        [this, report, folder] (const juce::String& error)
        {
            if (error.isNotEmpty())
            {
                showWarnings ({ error });
                return;
            }
            openProjectFolder (*folder);
            if (const auto notes = exchangeNotes (*report); notes.isNotEmpty())
                juce::AlertWindow::showMessageBoxAsync (report->missingAudio.isEmpty() ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                                        u ("Importar de otro programa"), u ("La canción está abierta como proyecto nuevo.") + notes);
        });
    }

    void StudioComponent::saveAsTemplate()
    {
        if (! studio.hasProject())
            return;
        askName (u ("Guardar como plantilla"), u ("Guarda las pistas con sus instrumentos, pedales, buses y volúmenes, el máster y el tempo. Sin las tomas. Nombre:"),
                 studio.getProjectName(), u ("Guardar"), [this] (const juce::String& name)
        {
            const auto file = app::userTemplatesFolder().getChildFile (name + ".xml");
            confirmReplace (file, [this, file]
            {
                if (! file.getParentDirectory().createDirectory() || ! studio.createTemplate()->writeTo (file))
                    showWarnings ({ u ("No se pudo guardar ") + file.getFullPathName() });
            });
        });
    }

    void StudioComponent::saveTrackPreset (int trackIndex)
    {
        askName (u ("Guardar preset de pista"), u ("Guarda la entrada, el instrumento, los pedales, el volumen, el panorama, el color y a qué buses va. Sin las tomas. Nombre:"),
                 studio.getTrack (trackIndex).name, u ("Guardar"), [this, id = studio.getTrack (trackIndex).id] (const juce::String& name)
        {
            const auto file = trackPresetsFolder().getChildFile (name + ".xml");
            confirmReplace (file, [this, file, id]
            {
                const auto xml = studio.createTrackPreset (studio.trackIndexForId (id));
                if (xml != nullptr && (! file.getParentDirectory().createDirectory() || ! xml->writeTo (file)))
                    showWarnings ({ u ("No se pudo guardar ") + file.getFullPathName() });
            });
        });
    }

    void StudioComponent::addTrackFromPreset (const juce::File& file)
    {
        const auto xml = juce::XmlDocument::parse (file);
        juce::String error;
        const int index = xml != nullptr ? studio.addTrackFromPreset (*xml, error) : -1;
        if (index < 0)
        {
            showWarnings (juce::StringArray (error.isNotEmpty() ? error : u ("No se puede leer ") + file.getFullPathName()));
            return;
        }
        missingOfferedFor = juce::File();       // si le falta su instrumento, se ofrece
        selectTrack (index);
        revealTrack (index);
    }

    void StudioComponent::applyTrackPreset (int trackIndex, const juce::File& file)
    {
        const auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr)
        {
            showWarnings ({ u ("No se puede leer ") + file.getFullPathName() });
            return;
        }
        pluginWindow.reset();
        pedalboard.detach();                    // suelta los pedales antes de cambiarlos
        if (const auto error = studio.applyTrackPreset (trackIndex, *xml); error.isNotEmpty())
            showWarnings ({ error });
        missingOfferedFor = juce::File();
        selectTrack (trackIndex);
    }

    // =====================================================================================
    // Ventanas de herramientas, tempo a golpes, captura, alturas y estirar
    // =====================================================================================
    void StudioComponent::openToolWindow (std::unique_ptr<PluginWindow>& window, std::function<juce::Component*()> create, const juce::String& title,
                                          juce::Rectangle<int> limits)
    {
        if (window != nullptr)
        {
            window->toFront (true);
            return;
        }
        auto* content = create();
        window = std::make_unique<PluginWindow> (content, title, [this, weak = std::weak_ptr<bool> (alive), &window]
        {
            juce::MessageManager::callAsync ([weak, &window]
            {
                if (weak.lock() != nullptr)
                    window.reset();
            });
        });
        window->setResizable (true, false);
        window->setResizeLimits (limits.getX(), limits.getY(), limits.getWidth(), limits.getHeight());
        content->grabKeyboardFocus();
    }

    void StudioComponent::showShortcuts()
    {
        keys::ShortcutsPanel::showWindow ("studio");
    }

    juce::String StudioComponent::trackSignature (int index) const
    {
        // Tomas, sonido y pedales: si algo cambia, lo masterizado ya no es de esa pista
        juce::String s;
        for (const auto& c : studio.getTrack (index).clips)
        {
            s << c.clipId << ":" << c.start << ":" << c.offset << ":" << c.length << ":" << c.fadeIn << ":" << c.fadeOut << ":" << c.gainDb;
            if (const auto clip = studio.getClip (c.clipId); clip != nullptr && clip->isMidi())      // cada cambio en las notas es otra secuencia
                s << ":" << juce::String::toHexString (reinterpret_cast<juce::pointer_sized_int> (clip->midi.get()));
            s << " ";
        }
        for (const auto& lane : studio.getTrack (index).automation)
            if (lane.active() && (lane.id.target == studio::AutomationTarget::pedal || lane.id.target == studio::AutomationTarget::instrument))
                for (const auto& p : lane.points)
                    s << lane.id.item << juce::String (lane.id.param) << p.position << "=" << p.value << "/" << static_cast<int> (p.segment) << p.bend << " ";
        s << studio.getTrack (index).chain->saveState()->toString();
        const auto ref = studio.getTrackInstrumentRef (index);
        return s << ref.kind << ref.location << ref.program << ref.drumKit;
    }

    void StudioComponent::openMastering (int trackIndex)
    {
        if (! studio.hasProject() || studio.isRecording() || exporting)
            return;
        const bool mix = trackIndex == studio::StudioEngine::masterIndex;
        if (! mix && ! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()))
            return;
        if (! mix && studio.getTrack (trackIndex).isFrozen())
        {
            // Se masteriza siempre desde sus tomas y pedales, nunca encima de otro máster
            const int id = studio.getTrack (trackIndex).id;
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Masterizar la pista"),
                studio.getTrack (trackIndex).isMastered()
                    ? u ("Esta pista ya está masterizada. Para masterizarla otra vez se vuelve a sus tomas y pedales (se puede deshacer).")
                    : u ("Esta pista está congelada. Para masterizarla se vuelve a sus tomas y pedales (se puede deshacer)."),
                u ("Continuar"), u ("Cancelar"), nullptr,
                juce::ModalCallbackFunction::create ([this, weak = std::weak_ptr<bool> (alive), id] (int r)
                {
                    if (r == 0 || weak.lock() == nullptr)
                        return;
                    if (const int now = studio.trackIndexForId (id); now >= 0 && studio.unfreeze (now))
                        openMastering (now);
                }));
            return;
        }
        studio.stop();
        studio.completeRecording (true);
        const auto problem = mix ? (studio.getProjectLength() > 0 ? juce::String() : u ("El proyecto todavía no tiene ninguna toma.")) : studio.canFreeze (trackIndex);
        if (problem.isNotEmpty())
        {
            showWarnings ({ problem });
            return;
        }
        struct Rendered
        {
            std::shared_ptr<const juce::AudioBuffer<float>> audio;
            double rate = 0.0;
        };
        const auto rendered = std::make_shared<Rendered>();
        const int trackId = mix ? 0 : studio.getTrack (trackIndex).id;
        const double rate = sampleRate();
        runJob (mix ? u ("Calculando la mezcla...") : u ("Calculando la pista con sus pedales..."),
                [this, mix, trackIndex, rate, rendered] (const std::function<bool (double)>& keepGoing) -> juce::String
        {
            rendered->rate = rate;
            if (! mix)
            {
                studio::StudioEngine::FrozenRender render;
                const auto error = studio.renderFrozen (trackIndex, keepGoing, render);
                if (render.clip != nullptr)
                {
                    rendered->audio = render.clip->samples();
                    render.clip->file.deleteFile();         // solo hacía falta el audio
                }
                return error;
            }
            const juce::TemporaryFile temp (".wav");
            studio::StudioEngine::ExportOptions options;
            options.bitDepth = 32;
            if (const auto error = studio.exportMix (temp.getFile(), keepGoing, options, nullptr); error.isNotEmpty())
                return error;
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            juce::String error;
            if (const auto clip = studio::loadClip (formats, temp.getFile(), rate, 0, error))
                rendered->audio = clip->memory;
            return error;
        }, [this, rendered, trackId] (const juce::String& error)
        {
            if (rendered->audio != nullptr && error.isEmpty())
                showMasteringWindow (rendered->audio, rendered->rate, trackId);
            else if (error.isNotEmpty() && error != u ("Cancelado.") && error != u ("Congelación cancelada.") && error != u ("Exportación cancelada."))
                showWarnings ({ error });
        });
    }

    void StudioComponent::showMasteringWindow (std::shared_ptr<const juce::AudioBuffer<float>> audio, double rate, int trackId)
    {
        const int index = trackId != 0 ? studio.trackIndexForId (trackId) : -1;
        if (trackId != 0 && index < 0)
            return;
        const auto name = trackId != 0 ? studio.getTrack (index).name : studio.getProjectName();
        const auto signature = trackId != 0 ? trackSignature (index) : juce::String();
        if (masteringWindow != nullptr)
            if (auto* previous = dynamic_cast<MasteringComponent*> (masteringWindow->getContentComponent()))
                previous->saveOnExit();
        masteringWindow.reset();
        MasteringComponent* panel = nullptr;
        openToolWindow (masteringWindow, [this, &panel, trackId]
        {
            panel = new MasteringComponent (engine, settings, trackId != 0 ? MasteringComponent::Place::studioTrack : MasteringComponent::Place::studioMix);
            // En un portátil pequeño, lo que quepa (el límite de abajo es lo mínimo con lo que se lee todo)
            const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds());
            const auto space = display != nullptr ? display->userBounds : juce::Rectangle<float> (1920.0f, 1080.0f);
            panel->setSize (juce::jlimit (940, 1080, juce::roundToInt (space.getWidth()) - 20), juce::jlimit (600, 680, juce::roundToInt (space.getHeight()) - 60));
            return panel;
        }, trackId != 0 ? u ("Masterizar la pista: ") + name : u ("Masterizar la mezcla: ") + name, { 940, 600, 3000, 2000 });
        if (trackId != 0)
            panel->setApply (u ("Poner en la pista"), [this, trackId, signature] (std::shared_ptr<const juce::AudioBuffer<float>> result, double gainDb)
            {
                const int now = studio.trackIndexForId (trackId);
                if (exporting || studio.isRecording())
                    return;
                if (now < 0 || trackSignature (now) != signature)
                {
                    showWarnings ({ u ("La pista ha cambiado desde que abriste esta ventana. Ciérrala y vuelve a masterizar la pista.") });
                    return;
                }
                if (const auto error = studio.applyMastered (trackId, *result, gainDb); error.isNotEmpty())
                {
                    showWarnings ({ error });
                    return;
                }
                if (auto* p = dynamic_cast<MasteringComponent*> (masteringWindow != nullptr ? masteringWindow->getContentComponent() : nullptr))
                    p->saveOnExit();
                // La ventana se cierra cuando su botón haya terminado
                juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<StudioComponent> (this)]
                {
                    if (safe != nullptr)
                        safe->masteringWindow.reset();
                });
            });
        panel->openAudio (std::move (audio), rate, name);
    }

    void StudioComponent::showMeters()
    {
        const bool isNew = metersWindow == nullptr;
        openToolWindow (metersWindow, [this]
        {
            auto* meters = new MasterMeters (studio, settings);
            meters->onKey = [this] (const juce::KeyPress& key) { return keyPressed (key); };
            return meters;
        }, u ("Medidores del máster"), { 700, 380, 3000, 2000 });
        if (isNew)
        {
            metersWindow->setAlwaysOnTop (true);
            metersWindow->getContentComponent()->grabKeyboardFocus();
        }
    }

    void StudioComponent::tapTempo()
    {
        if (! studio.hasProject() || studio.isRecording() || exporting)
            return;
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        lastTapSeconds = now;
        if (const auto bpm = tapper.tap (now))
        {
            tappedBpm = std::round (std::clamp (*bpm, studio::TempoMap::minBpm, studio::TempoMap::maxBpm));
            tempoBox.setValue (tappedBpm);
        }
    }

    void StudioComponent::finishTapping()
    {
        // Se pone al terminar, una sola vez: cambiar el tempo mueve las notas y es un paso de deshacer
        if (tappedBpm <= 0.0)
            return;
        const double waited = juce::Time::getMillisecondCounterHiRes() * 0.001 - lastTapSeconds;
        if (waited < std::max (0.8, 1.5 * 60.0 / tappedBpm))
            return;
        const double bpm = std::exchange (tappedBpm, 0.0);
        tapper.reset();
        if (studio.hasProject() && ! studio.isRecording() && std::abs (bpm - studio.getTempo()) > 0.01)
            applyTempoMap (studio.getTempoMap().withInitial (bpm, studio.getBeatsPerBar()), u ("Cambiar el tempo"));
        else
            updateControls();
    }

    void StudioComponent::captureMidi()
    {
        if (! studio.hasProject() || studio.isRecording() || exporting)
            return;
        int index = selectedTrack;
        if (const auto error = studio.captureMidi (index); error.isNotEmpty())
        {
            showWarnings ({ error });
            return;
        }
        selectClip (index, static_cast<int> (studio.getTrack (index).clips.size()) - 1);
    }

    int StudioComponent::heightOf (int trackIndex) const
    {
        if (! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()))
            return rowHeight;
        const int height = studio.getTrack (trackIndex).controls->viewHeight.load();
        return height > 0 ? height : rowHeight;
    }

    int StudioComponent::shownHeightOf (int trackIndex) const { return studio.isInClosedFolder (trackIndex) ? 0 : heightOf (trackIndex); }

    void StudioComponent::setTrackHeight (int trackIndex, int height, bool allTracks)
    {
        using Controls = studio::TrackControls;
        if (height != 0)
            height = juce::jlimit (Controls::minViewHeight, Controls::maxViewHeight, height);
        if (height == rowHeight)
            height = 0;
        bool changed = false;
        for (int i = 0; i < studio.getNumTracks(); ++i)
            if (allTracks || i == trackIndex)
                changed = studio.getControls (i).viewHeight.exchange (height) != height || changed;
        if (! changed)
            return;
        studio.markDirty();
        shownListHeight = trackList->contentHeight();
        trackList->setSize (trackList->getWidth(), std::max (shownListHeight + 40, viewport.getHeight()));
        trackList->layout();
        trackList->repaint();
        playhead->repaint();
    }

    void StudioComponent::openStretchPanel (int trackIndex, int clipIndex)
    {
        if (stretchPanel != nullptr)
            if (auto* dw = stretchPanel->findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);
        const auto& clips = studio.getTrack (trackIndex).clips;
        if (! juce::isPositiveAndBelow (clipIndex, static_cast<int> (clips.size())))
            return;
        const auto clip = clips[static_cast<size_t> (clipIndex)];
        auto* panel = new StretchPanel (studio, clip);
        const juce::Component::SafePointer<juce::Component> safePanel (panel);
        const auto close = [safePanel]
        {
            if (safePanel != nullptr)
                if (auto* dw = safePanel->findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
        };
        panel->onClose = close;
        std::weak_ptr<bool> weak = alive;
        panel->onApply = [this, weak, close, trackIndex, clipIndex] (double ratio, double semitones)
        {
            close();
            if (weak.lock() != nullptr)
                stretchClip (trackIndex, clipIndex, ratio, semitones);
        };
        stretchPanel = panel;
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (panel);
        options.dialogTitle = u ("Estirar o transponer");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.componentToCentreAround = getTopLevelComponent();
        options.launchAsync();                  // modal: la toma no puede cambiar mientras
    }

    void StudioComponent::openStripPanel (int trackIndex, int clipIndex)
    {
        if (exporting || studio.isRecording() || ! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks())
            || ! juce::isPositiveAndBelow (clipIndex, static_cast<int> (studio.getTrack (trackIndex).clips.size())))
            return;
        if (const auto locked = studio.clipsLocked (trackIndex); locked.isNotEmpty())
        {
            showWarnings ({ locked });
            return;
        }
        const auto placed = studio.getTrack (trackIndex).clips[static_cast<size_t> (clipIndex)];
        const auto data = studio.getClip (placed.clipId);
        if (data == nullptr || data->isMidi())
            return;
        auto* panel = new StripPanel (data, placed, stripSettings);
        const juce::Component::SafePointer<juce::Component> safePanel (panel);
        const auto close = [safePanel]
        {
            if (safePanel != nullptr)
                if (auto* dw = safePanel->findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
        };
        panel->onClose = close;
        std::weak_ptr<bool> weak = alive;
        panel->onApply = [this, weak, close, trackIndex, clipIndex, placed] (const studio::StripSettings& settings)
        {
            close();
            if (weak.lock() == nullptr)
                return;
            stripSettings = settings;
            // La ventana es modal, pero por si acaso
            const bool same = juce::isPositiveAndBelow (trackIndex, studio.getNumTracks())
                              && juce::isPositiveAndBelow (clipIndex, static_cast<int> (studio.getTrack (trackIndex).clips.size()))
                              && studio.getTrack (trackIndex).clips[static_cast<size_t> (clipIndex)] == placed;
            if (same && studio.stripSilence (trackIndex, clipIndex, settings) > 0)
                selectClip (trackIndex, -1);
        };
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (panel);
        options.dialogTitle = u ("Quitar silencios");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.componentToCentreAround = getTopLevelComponent();
        options.launchAsync();
    }

    void StudioComponent::stretchClip (int trackIndex, int clipIndex, double ratio, double semitones)
    {
        if (exporting || studio.isRecording() || ! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks())
            || ! juce::isPositiveAndBelow (clipIndex, static_cast<int> (studio.getTrack (trackIndex).clips.size())))
            return;
        if (const auto locked = studio.clipsLocked (trackIndex); locked.isNotEmpty())
        {
            showWarnings ({ locked });
            return;
        }
        const auto placed = studio.getTrack (trackIndex).clips[static_cast<size_t> (clipIndex)];
        const auto data = studio.getClip (placed.clipId);
        if (data == nullptr || data->isMidi() || (std::abs (ratio - 1.0) < 1.0e-6 && std::abs (semitones) < 1.0e-6))
            return;
        if (static_cast<double> (placed.length) * ratio / sampleRate() > studio::maxClipMinutes * 60.0)
        {
            showWarnings ({ u ("Una toma no puede pasar de ") + juce::String (studio::maxClipMinutes, 0) + u (" minutos.") });
            return;
        }
        const auto result = std::make_shared<studio::StretchedClip>();
        runJob (u ("Estirando la toma..."), [data, placed, ratio, semitones, result] (const auto&)
                {
                    const auto audio = studio::soundingAudio (*data, placed);
                    if (audio.getNumSamples() == 0)
                        return u ("Error al leer el audio: ") + data->file.getFileName();
                    *result = studio::stretchClip (audio, data->sampleRate, placed, ratio, semitones);
                    return juce::String();
                },
                [this, trackIndex, clipIndex, placed, result] (const juce::String& error)
        {
            // Mientras se calculaba no se podía tocar, pero por si acaso
            const bool same = juce::isPositiveAndBelow (trackIndex, studio.getNumTracks())
                              && juce::isPositiveAndBelow (clipIndex, static_cast<int> (studio.getTrack (trackIndex).clips.size()))
                              && studio.getTrack (trackIndex).clips[static_cast<size_t> (clipIndex)] == placed;
            if (error.isNotEmpty())
                showWarnings ({ error });
            if (error.isNotEmpty() || ! same)
                return;
            if (const auto problem = studio.setClipAudio (trackIndex, clipIndex, std::move (result->audio), result->placement, u ("-editada"),
                                                          u ("Estirar o transponer")); problem.isNotEmpty())
                showWarnings ({ problem });
        });
    }
}
