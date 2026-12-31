// El reparto de la página del Estudio: menús, herramientas, explorador, mezclador, editor de notas, y poner en la
// canción lo que se arrastra. Las pistas, la regla y las tomas están en StudioComponent.cpp.
#include "modules/studio/StudioComponent.h"

#include "core/Paths.h"
#include "drums/DrumPattern.h"
#include "modules/studio/MasterMeters.h"
#include "modules/studio/PianoRoll.h"
#include "practice/TrackLoader.h"
#include "studio/MidiSequence.h"
#include "app/SongTemplates.h"
#include "keys/Shortcuts.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        constexpr const char* toolKey = "studio.tool";
        constexpr const char* snapKey = "studio.snap";
        constexpr const char* dockKey = "studio.dock";                 // 0: cerrado; 1 mezclador, 2 pedalera, 3 editor
        constexpr const char* dockHeightKey = "studio.dockHeight";
        constexpr const char* editorHeightKey = "studio.editorHeight";
        constexpr const char* browserKey = "studio.browserOpen";
        constexpr const char* browserWidthKey = "studio.browserWidth";
        constexpr const char* browserSideKey = "studio.browserSide";
        constexpr const char* transportPlaceKey = "studio.transportPlace";

        juce::Array<juce::File> xmlFiles (const juce::File& folder)
        {
            auto files = folder.findChildFiles (juce::File::findFiles, false, "*.xml");
            std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
            return files;
        }
    }

    // =====================================================================================
    void StudioComponent::setUpWorkspace()
    {
        const char* menuNames[] { "Archivo", "Edición", "Pista", "Transporte", "Ver" };
        const std::function<void()> menuActions[] { [this] { showFileMenu(); }, [this] { showEditMenu (studio.getPosition()); }, [this] { showSongTrackMenu(); },
                                                    [this] { showTransportMenu(); }, [this] { showViewMenu(); } };
        for (int i = 0; i < 5; ++i)
        {
            menuButtons[i].setButtonText (u (menuNames[i]));
            menuButtons[i].setTriggeredOnMouseDown (true);
            menuButtons[i].setWantsKeyboardFocus (false);
            menuButtons[i].onClick = menuActions[i];
            addAndMakeVisible (menuButtons[i]);
        }

        const ui::Icon toolIcons[] { ui::Icon::cursor, ui::Icon::range, ui::Icon::cut, ui::Icon::eraser, ui::Icon::pencil };
        for (int i = 0; i < 5; ++i)
        {
            toolButtons[i].setIcon (toolIcons[i]);
            toolButtons[i].setWantsKeyboardFocus (false);
            toolButtons[i].onClick = [this, i] { setTool (static_cast<Tool> (i)); };
            addAndMakeVisible (toolButtons[i]);
        }
        styleToggleButton (snapButton, {});
        snapButton.setColour (juce::TextButton::buttonOnColourId, ui::Colours::amberDeep);
        snapButton.setToggleState (settings.getBoolValue (snapKey, true), juce::dontSendNotification);
        snapButton.onClick = [this] { settings.setValue (snapKey, snapButton.getToggleState()); };
        helpButton.setTooltip (u ("Ayuda del Estudio"));
        helpButton.onClick = [this] { if (onHelp) onHelp(); };
        browserButton.onClick = [this] { showBrowser (! browserOpen); };
        for (auto* b : { &snapButton, &helpButton, &browserButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }

        setUpArrange();

        // --- Explorador
        browser = std::make_unique<BrowserPanel> (libraryManager, settings);
        browser->numInputs = [this] { return engine.getNumActiveInputs(); };
        browser->projectFolder = [this] { return studio.hasProject() ? studio.getProjectFolder() : juce::File(); };
        browser->trackPresets = [] { return xmlFiles (trackPresetsFolder()); };
        browser->onUse = [this] (const BrowserItem& item)
        {
            // Los sonidos y las entradas, en una pista nueva, para no cambiar el de la elegida sin querer...
            using Kind = BrowserItem::Kind;
            // ...salvo que se esté eligiendo el instrumento de una pista (menú «Sonido»)
            if ((item.kind == Kind::instrument || item.kind == Kind::builtin) && browser->isChoosingSound())
                if (const int track = studio.trackIndexForId (soundTrackId); track >= 0 && canUseItem (item, track))
                {
                    useItem (item, track, studio.getPosition());
                    return;
                }
            const bool own = item.isEffect() || item.kind == Kind::file || item.kind == Kind::rhythm;
            const int target = item.isEffect() && pedalboard.isShowingMaster() ? studio::StudioEngine::masterIndex : selectedTrack;
            useItem (item, target == studio::StudioEngine::masterIndex || (own && canUseItem (item, target)) ? target : -1, studio.getPosition());
        };
        browser->onPreview = [this] (const juce::File& file) { preview (file); };
        browser->isPreviewing = [this] { return previewPlayer.isPlaying(); };
        browser->refresh();
        previewPlayer.setDirectWhenNeutral (true);
        addChildComponent (*browser);
        browserWidth = settings.getIntValue (browserWidthKey, 290);
        browserSplitter = std::make_unique<Splitter> (false, [this] { return browser->getWidth(); }, [this] (int w)
        {
            browserWidth = juce::jlimit (230, 600, w);
            settings.setValue (browserWidthKey, browserWidth);
            resized();
        });
        browserSplitter->mirrored = [this] { return isBrowserOnLeft(); };
        addChildComponent (*browserSplitter);

        // --- Mezclador
        MixerPanel::Callbacks calls;
        calls.select = [this] (int track)
        {
            grabKeyboardFocus();
            if (track == studio::StudioEngine::masterIndex)
                pedalboard.setTrack (PedalboardComponent::masterTrack);
            else if (track != selectedTrack || pedalboard.isShowingMaster() || selectedTracks.size() > 1)
                selectTrack (track);
        };
        calls.isSelected = [this] (int track) { return isTrackSelected (track); };
        calls.selectMore = [this] (int track, const juce::ModifierKeys& mods)
        {
            grabKeyboardFocus();
            selectTracksWith (track, mods);
        };
        calls.showEffects = [this] (int track)
        {
            if (track == studio::StudioEngine::masterIndex)
                pedalboard.setTrack (PedalboardComponent::masterTrack);
            else
                selectTrack (track);
            showDock (Dock::effects);
        };
        calls.showRouting = [this] (int track, juce::Component& target) { showRoutePanel (track, target); };
        calls.showKnobMenu = [this] (int track, const studio::AutomationId& id) { showKnobMenu (track, id); };
        calls.showTrackMenu = [this] (int track) { showTrackMenu (track); };
        calls.openMastering = [this] (int track) { openMastering (track); };
        calls.knowsDrag = [this] (const juce::var& what) { return knowsDrag (what); };
        calls.planDrop = [this] (int track, const juce::var& what, double along) { return planDrop (what, track, along, 0, -1); };
        calls.drop = [this] (int track, const juce::var& what, const DropPlan& plan, int at) { drop (what, track, plan, at); };
        calls.dragTracks = [this] (int track, juce::Component& from) { dragTracks (track, from); };
        calls.levels = [this] (int track) -> std::pair<float, float>
        {
            if (track == studio::StudioEngine::masterIndex)
                return { masterPeak[0], masterPeak[1] };
            return trackLevels (track);
        };
        mixer = std::make_unique<MixerPanel> (studio, std::move (calls));
        addChildComponent (*mixer);

        const char* dockNames[] { "Mezclador", "Pedalera", "Notas" };
        const ui::Icon dockIcons[] { ui::Icon::mixer, ui::Icon::pedal, ui::Icon::piano };
        dockSplitter = std::make_unique<Splitter> (true, [this] { return dockOpen ? mixer->getHeight() : 0; }, [this] (int h)
        {
            if (h < 120)
            {
                closeDock();
                return;
            }
            if (! dockOpen)
                showDock (dock);
            auto& height = dock == Dock::editor ? editorHeight : dockHeight;
            height = juce::jlimit (210, 900, h);
            settings.setValue (dock == Dock::editor ? editorHeightKey : dockHeightKey, height);
            resized();
        });
        addAndMakeVisible (*dockSplitter);
        for (int i = 0; i < 3; ++i)
        {
            dockTabs[i].setButtonText (u (dockNames[i]));
            dockTabs[i].setIcon (dockIcons[i]);
            dockTabs[i].setWantsKeyboardFocus (false);
            dockTabs[i].onClick = [this, i]
            {
                if (static_cast<Dock> (i) == Dock::editor)
                    toggleEditor();
                else
                    toggleDock (static_cast<Dock> (i));
            };
            addAndMakeVisible (dockTabs[i]);
        }
        dockCloseButton.setTooltip (u ("Cerrar este panel"));
        dockCloseButton.onClick = [this] { closeDock(); };
        rollWindowButton.setTooltip (u ("Editor de notas en una ventana aparte, o aquí abajo"));
        rollWindowButton.onClick = [this]
        {
            settings.setValue ("studio.editorWindow", ! settings.getBoolValue ("studio.editorWindow", false));
            if (selectedClip >= 0)
                openPianoRoll (selectedTrack, selectedClip);
            else
                closeDockedRoll();
        };
        for (auto* b : { &dockCloseButton, &rollWindowButton })
        {
            b->setWantsKeyboardFocus (false);
            addChildComponent (*b);
        }
        dockHeight = juce::jlimit (210, 900, settings.getIntValue (dockHeightKey, 300));
        editorHeight = juce::jlimit (210, 900, settings.getIntValue (editorHeightKey, 430));
        browserOpen = settings.getBoolValue (browserKey, true);
        const int savedDock = settings.getIntValue (dockKey, 1);
        dockOpen = savedDock == 1 || savedDock == 2;
        dock = savedDock == 2 ? Dock::effects : Dock::mixer;

        addTrackButton.toFront (false);
        setTool (static_cast<Tool> (juce::jlimit (0, 4, settings.getIntValue (toolKey, 0))));
        mixer->refresh();
    }

    void StudioComponent::setTool (Tool newTool)
    {
        tool = newTool;
        settings.setValue (toolKey, static_cast<int> (tool));
        for (int i = 0; i < 5; ++i)
            ui::setPrimary (toolButtons[i], i == static_cast<int> (tool));
    }

    void StudioComponent::updateWorkspace()
    {
        const bool project = studio.hasProject();
        const bool busy = studio.isRecording() || exporting;
        for (auto& b : menuButtons)
            b.setVisible (project);
        menuButtons[fileMenu].setEnabled (! busy);
        menuButtons[editMenu].setEnabled (! busy);
        menuButtons[trackMenu].setEnabled (! busy);
        for (auto& b : toolButtons)
            b.setVisible (project);
        for (auto* b : { &snapButton, &rippleButton, &helpButton, &browserButton })
            b->setVisible (project);
        ui::setPrimary (browserButton, browserOpen);
        browser->setVisible (project && browserOpen);
        browserSplitter->setVisible (project && browserOpen);
        const bool open = project && dockOpen;
        mixer->setVisible (open && dock == Dock::mixer);
        pedalboard.setVisible (open && dock == Dock::effects);
        if (dockedRoll != nullptr)
            dockedRoll->setVisible (open && dock == Dock::editor);
        for (int i = 0; i < 3; ++i)
        {
            dockTabs[i].setVisible (project);
            ui::setPrimary (dockTabs[i], open && i == static_cast<int> (dock));
        }
        dockSplitter->setVisible (project);
        dockCloseButton.setVisible (open);
        rollWindowButton.setVisible (open && dock == Dock::editor);
        // Lo que no cabe a lo ancho lo decide resized()
        if (! project)
            for (auto* c : std::initializer_list<juce::Component*> { &recordModeBox, &countInBox, &countCaption, &tapButton })
                c->setVisible (false);
    }

    void StudioComponent::showDock (Dock what)
    {
        dock = what;
        dockOpen = true;
        if (what != Dock::editor)
            settings.setValue (dockKey, static_cast<int> (what) + 1);
        updateWorkspace();
        resized();
        if (what != Dock::mixer)
            revealTrack (selectedTrack);
        else
        {
            mixer->refresh();
            mixer->reveal (selectedTrack);
        }
    }

    void StudioComponent::closeDock()
    {
        dockOpen = false;
        settings.setValue (dockKey, juce::var (0));
        updateWorkspace();
        resized();
    }

    void StudioComponent::toggleDock (Dock what)
    {
        if (dockOpen && dock == what)
            closeDock();
        else
            showDock (what);
    }

    void StudioComponent::toggleEditor()
    {
        if (dockOpen && dock == Dock::editor)
        {
            closeDock();
            return;
        }
        // Sin toma elegida, la que hay bajo el cursor en la pista elegida, o la primera
        if (selectedClip < 0 && juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks()))
            if (const auto& track = studio.getTrack (selectedTrack); track.isMidi() && ! track.isFrozen() && ! track.clips.empty())
            {
                const auto at = studio.getPosition();
                const auto under = std::find_if (track.clips.begin(), track.clips.end(), [at] (const auto& c) { return at >= c.start && at < c.end(); });
                selectClip (selectedTrack, under != track.clips.end() ? static_cast<int> (under - track.clips.begin()) : 0);
            }
        // La toma elegida; si tampoco hay, la última que se abrió
        if (juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks()) && selectedClip >= 0)
        {
            const auto& track = studio.getTrack (selectedTrack);
            if (track.isMidi() && ! track.isFrozen() && juce::isPositiveAndBelow (selectedClip, static_cast<int> (track.clips.size())))
            {
                const auto* roll = dynamic_cast<PianoRoll*> (dockedRoll.get());
                if (roll == nullptr || roll->getClipUid() != track.clips[static_cast<size_t> (selectedClip)].uid)
                {
                    openPianoRoll (selectedTrack, selectedClip);
                    return;
                }
            }
        }
        if (dockedRoll != nullptr)
            showDock (Dock::editor);
        else
            showWarnings ({ u ("Elige una toma MIDI para ver sus notas. Para hacer una vacía, usa el lápiz o haz doble clic en una pista MIDI.") });
    }

    void StudioComponent::showBrowser (bool visible)
    {
        browserOpen = visible;
        settings.setValue (browserKey, visible);
        updateWorkspace();
        resized();
        updateScrollRange();
    }

    bool StudioComponent::isBrowserOnLeft() const
    {
        const auto side = settings.getValue (browserSideKey);
        return side.isEmpty() ? keys::shortcuts().getScheme (keys::Family::daw).browserLeft : side == "left";
    }

    bool StudioComponent::isTransportOnTop() const
    {
        const auto place = settings.getValue (transportPlaceKey);
        return place.isEmpty() ? keys::shortcuts().getScheme (keys::Family::daw).transportTop : place == "top";
    }

    void StudioComponent::showLayoutMenuResult (int r)
    {
        const auto put = [this] (const char* key, const char* value)
        {
            if (juce::String (value).isEmpty()) settings.removeValue (key);
            else                                settings.setValue (key, value);
        };
        if (r == 30) put (browserSideKey, "left");
        if (r == 31) put (browserSideKey, "right");
        if (r == 32) put (transportPlaceKey, "top");
        if (r == 33) put (transportPlaceKey, "bottom");
        if (r == 34)
        {
            put (browserSideKey, "");
            put (transportPlaceKey, "");
        }
        resized();
        updateScrollRange();
        repaint();
    }

    void StudioComponent::showBrowserTab (BrowserPanel::Tab tab)
    {
        if (browserOpen && browser->getTab() == tab)
        {
            showBrowser (false);
            return;
        }
        browser->setTab (tab);
        showBrowser (true);
    }

    void StudioComponent::browseSoundFor (int trackIndex)
    {
        if (! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()))
            return;
        const auto& track = studio.getTrack (trackIndex);
        if (selectedTrackId != track.id)
            selectTrack (trackIndex);
        soundTrackId = track.id;
        browser->chooseSoundFor (track.name);
        showBrowser (true);
        // Cuando el menú ya ha devuelto el foco: así se escribe el nombre directamente
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<BrowserPanel> (browser.get())]
        {
            if (safe != nullptr && safe->isShowing())
                safe->focusSearch();
        });
    }

    void StudioComponent::zoomAround (double seconds, double newPxPerSecond)
    {
        // El momento que está bajo el ratón (o el cursor) se queda en su sitio
        const double visible = std::max (100, viewport.getWidth() - headerWidth);
        const double x = juce::jlimit (0.0, visible, secondsToX (seconds));
        const bool onScreen = secondsToX (seconds) >= 0.0 && secondsToX (seconds) <= visible;
        const double wanted = juce::jlimit (zoomSlider.getMinimum(), zoomSlider.getMaximum(), newPxPerSecond);
        viewStart = std::max (0.0, seconds - (onScreen ? x : visible * 0.3) / wanted);
        if (std::abs (wanted - pxPerSecond) < 1.0e-9)
            updateScrollRange();
        else
            zoomSlider.setValue (wanted);
    }

    void StudioComponent::zoomTo (double fromSeconds, double toSeconds)
    {
        const double width = std::max (100, viewport.getWidth() - headerWidth - viewport.getScrollBarThickness());
        const double length = std::max (0.05, toSeconds - fromSeconds);
        const double wanted = juce::jlimit (zoomSlider.getMinimum(), zoomSlider.getMaximum(), width * 0.94 / length);
        viewStart = std::max (0.0, fromSeconds - (fromSeconds > 0.0 ? width * 0.03 / wanted : 0.0));
        if (std::abs (wanted - pxPerSecond) < 1.0e-9)
            updateScrollRange();
        else
            zoomSlider.setValue (wanted);
    }

    void StudioComponent::toggleTrackFlag (StudioCommand which)
    {
        if (! juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks()))
            return;
        const auto& track = studio.getTrack (selectedTrack);
        auto& c = studio.getControls (selectedTrack);
        const bool canRecord = track.source != studio::TrackSource::none && track.takesClips() && ! track.isFrozen();
        if (which == StudioCommand::mute)
            studio.moveControl (selectedTrack, muteId, c.mute.load() ? 0.0f : 1.0f);
        else if (which == StudioCommand::solo)
        {
            studio.setSolo (selectedTrack, ! c.solo.load());
        }
        else if (which == StudioCommand::arm && canRecord && ! studio.isRecording())
            c.armed.store (! c.armed.load());
        else if (which == StudioCommand::monitor && canRecord)
        {
            c.monitor.store (! c.monitor.load());
            studio.markDirty();
        }
        syncTrackRow (selectedTrack);
    }

    // =====================================================================================
    // Menús
    // =====================================================================================
    namespace
    {
        /** Añade una orden a un menú con su tecla a la derecha. */
        void addCommand (juce::PopupMenu& m, const StudioShortcuts& shortcuts, StudioCommand command, bool enabled = true, bool ticked = false)
        {
            juce::PopupMenu::Item item (u (StudioShortcuts::info (command).name));
            item.itemID = 10000 + static_cast<int> (command);
            item.isEnabled = enabled;
            item.isTicked = ticked;
            item.shortcutKeyDescription = shortcuts.text (command);
            m.addItem (item);
        }
        StudioCommand commandOf (int result) { return result >= 10000 ? static_cast<StudioCommand> (result - 10000) : StudioCommand::none; }
    }

    void StudioComponent::showFileMenu()
    {
        using C = StudioCommand;
        const auto templates = app::userTemplates();
        juce::PopupMenu m, remove;
        addCommand (m, shortcuts, C::newProject);
        addCommand (m, shortcuts, C::openProject);
        m.addSeparator();
        addCommand (m, shortcuts, C::save);
        addCommand (m, shortcuts, C::saveAs);
        m.addItem (4, u ("Guardar como plantilla..."));
        for (int i = 0; i < templates.size(); ++i)
            remove.addItem (100 + i, templates[i].getFileNameWithoutExtension());
        m.addSubMenu (u ("Borrar una plantilla"), remove, ! templates.isEmpty());
        m.addSeparator();
        addCommand (m, shortcuts, C::importFile);
        addCommand (m, shortcuts, C::masterMix);
        addCommand (m, shortcuts, C::exportMix);
        m.addItem (2, u ("Preparar para compartir (.zip)..."));
        m.addSeparator();
        juce::PopupMenu others;
        const bool ready = studio.hasProject() && ! exporting && ! studio.isRecording();
        others.addItem (5, u ("DAWproject (Bitwig, Studio One, Cubase...): pistas, notas, plugins y mezcla"), ready);
        others.addItem (6, u ("AAF (Pro Tools, Premiere, Resolve, Logic...): solo el montaje de audio"), ready);
        m.addSubMenu (u ("Exportar a otro programa"), others);
        m.addItem (7, u ("Importar de otro programa (DAWproject o AAF)..."), ! exporting && ! studio.isRecording());
        m.addSeparator();
        m.addItem (3, u ("Abrir la carpeta del proyecto"));
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButtons[fileMenu]), [this, weak, templates] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            if (const auto command = commandOf (r); command != StudioCommand::none)
                perform (command);
            else if (r == 2) packForSharing();
            else if (r == 3) studio.getProjectFolder().revealToUser();
            else if (r == 4) saveAsTemplate();
            else if (r == 5) exportToOther (false);
            else if (r == 6) exportToOther (true);
            else if (r == 7) chooseForeignSong();
            else if (juce::isPositiveAndBelow (r - 100, templates.size())) confirmDelete (templates[r - 100]);
        });
    }

    void StudioComponent::showSongTrackMenu()
    {
        using C = StudioCommand;
        const bool any = juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks());
        juce::PopupMenu m;
        addCommand (m, shortcuts, C::addTrack, addTrackButton.isEnabled());
        m.addItem (2, u ("Música con IA..."), studio.hasProject() && ! exporting && ! studio.isRecording());
        m.addSeparator();
        if (any)
        {
            const auto& t = studio.getTrack (selectedTrack);
            const auto& c = studio.getControls (selectedTrack);
            const bool canRecord = t.source != studio::TrackSource::none && t.takesClips() && ! t.isFrozen();
            m.addSectionHeader (t.name);
            addCommand (m, shortcuts, C::mute, true, c.mute.load());
            addCommand (m, shortcuts, C::solo, true, c.solo.load());
            addCommand (m, shortcuts, C::arm, canRecord, c.armed.load());
            addCommand (m, shortcuts, C::monitor, canRecord, c.monitor.load());
            addCommand (m, shortcuts, C::automation);
            addCommand (m, shortcuts, C::lanes, t.takesClips() && ! studio.isRecording(), t.controls->viewLanes.load() && ! t.lanes.empty());
            addCommand (m, shortcuts, C::masterTrack, ! t.clips.empty());
            m.addItem (1, u ("Más opciones de la pista..."));
            m.addSeparator();
        }
        addCommand (m, shortcuts, C::taller, any);
        addCommand (m, shortcuts, C::shorter, any);
        juce::PopupMenu heights;
        heights.addItem (20, u ("Compactas"));
        heights.addItem (21, u ("Normales"));
        heights.addItem (22, u ("Altas"));
        heights.addItem (23, u ("Muy altas"));
        m.addSubMenu (u ("Altura de todas las pistas"), heights, any);
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButtons[trackMenu]), [this, weak] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            if (const auto command = commandOf (r); command != StudioCommand::none)
                perform (command);
            else if (r == 1) showTrackMenu (selectedTrack);
            else if (r == 2) openMusicPanel (selectedTrack, selectedClip);
            else if (r == 20) setTrackHeight (0, studio::TrackControls::minViewHeight, true);
            else if (r == 21) setTrackHeight (0, 0, true);
            else if (r == 22) setTrackHeight (0, 150, true);
            else if (r == 23) setTrackHeight (0, 240, true);
        });
    }

    void StudioComponent::showTransportMenu()
    {
        using C = StudioCommand;
        using AudioTempo = studio::StudioEngine::AudioTempo;
        const bool recording = studio.isRecording();
        juce::PopupMenu m;
        addCommand (m, shortcuts, C::play);
        addCommand (m, shortcuts, C::record, ! exporting, recording);
        addCommand (m, shortcuts, C::toStart, ! recording);
        addCommand (m, shortcuts, C::loop, studio.getLoopEnd() > studio.getLoopStart(), studio.isLoopEnabled());
        addCommand (m, shortcuts, C::loopSelection, ! recording && (selection.active || selectedClip >= 0));
        addCommand (m, shortcuts, C::capture, captureButton.isEnabled());
        m.addSeparator();
        juce::PopupMenu mode;
        const char* modes[] { "Normal: desde el cursor hasta que pares", "Solo el tramo del bucle", "Por tomas: repite el tramo y guarda cada vuelta" };
        for (int i = 0; i < 3; ++i)
            mode.addItem (10 + i, u (modes[i]), ! recording, static_cast<int> (studio.getRecordMode()) == i);
        m.addSubMenu (u ("Cómo se graba"), mode);
        juce::PopupMenu count;
        const char* counts[] { "Sin cuenta", "1 compás", "2 compases" };
        for (int i = 0; i < 3; ++i)
            count.addItem (15 + i, u (counts[i]), ! recording, studio.getCountInBars() == i);
        m.addSubMenu (u ("Cuenta antes de grabar"), count);
        addCommand (m, shortcuts, C::click, true, studio.isClickEnabled());
        m.addItem (1, u ("Latencia, formato de las tomas y salida del metrónomo..."), ! recording);
        m.addSeparator();
        addCommand (m, shortcuts, C::tapTempo, ! recording);
        juce::PopupMenu tempo;
        tempo.addItem (20, u ("Las notas MIDI se quedan en su compás"), ! recording, studio.getMidiFollowsTempo());
        tempo.addSeparator();
        tempo.addItem (21, u ("El audio se estira con el tempo (sin cambiar de tono)"), ! recording, studio.getAudioTempo() == AudioTempo::follow);
        tempo.addItem (22, u ("El audio se queda como está"), ! recording, studio.getAudioTempo() == AudioTempo::stay);
        tempo.addItem (23, u ("Preguntarlo la próxima vez"), ! recording, studio.getAudioTempo() == AudioTempo::ask);
        m.addSubMenu (u ("Al cambiar el tempo"), tempo);
        m.addSubMenu (u ("Tocar con otros programas (Ableton Link)"), linkMenu(), ! recording);
        m.addSeparator();
        addCommand (m, shortcuts, C::marker, ! recording);
        addCommand (m, shortcuts, C::nextMarker);
        addCommand (m, shortcuts, C::previousMarker);
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButtons[transportMenu]), [this, weak] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            if (const auto command = commandOf (r); command != StudioCommand::none)
                perform (command);
            else if (r == 1) showLatencyMenu();
            else if (r >= 10 && r <= 12) studio.setRecordMode (static_cast<studio::RecordMode> (r - 10));
            else if (r >= 15 && r <= 17) { studio.setCountInBars (r - 15); studio.markDirty(); }
            else if (r == 20) studio.setMidiFollowsTempo (! studio.getMidiFollowsTempo());
            else if (r >= 21 && r <= 23) studio.setAudioTempo (r == 21 ? AudioTempo::follow : r == 22 ? AudioTempo::stay : AudioTempo::ask);
            updateControls();
            repaintOverlay();
        });
    }

    void StudioComponent::showViewMenu()
    {
        using C = StudioCommand;
        juce::PopupMenu m;
        addCommand (m, shortcuts, C::showMixer, true, dockOpen && dock == Dock::mixer);
        addCommand (m, shortcuts, C::showEffects, true, dockOpen && dock == Dock::effects);
        addCommand (m, shortcuts, C::showEditor, true, dockOpen && dock == Dock::editor);
        addCommand (m, shortcuts, C::meters);
        m.addSeparator();
        addCommand (m, shortcuts, C::showBrowser, true, browserOpen);
        addCommand (m, shortcuts, C::browseInstruments);
        addCommand (m, shortcuts, C::browseEffects);
        addCommand (m, shortcuts, C::browseLoops);
        addCommand (m, shortcuts, C::browseFiles);
        m.addSeparator();
        addCommand (m, shortcuts, C::zoomIn);
        addCommand (m, shortcuts, C::zoomOut);
        addCommand (m, shortcuts, C::zoomFull);
        addCommand (m, shortcuts, C::zoomSelection, selection.active || selectedClip >= 0);
        m.addSeparator();
        juce::PopupMenu layout;
        layout.addItem (30, u ("Explorador a la izquierda"), true, isBrowserOnLeft());
        layout.addItem (31, u ("Explorador a la derecha"), true, ! isBrowserOnLeft());
        layout.addSeparator();
        layout.addItem (32, u ("Transporte arriba"), true, isTransportOnTop());
        layout.addItem (33, u ("Transporte abajo"), true, ! isTransportOnTop());
        layout.addSeparator();
        layout.addItem (34, u ("Como en el programa de los atajos"), settings.containsKey (browserSideKey) || settings.containsKey (transportPlaceKey));
        m.addSubMenu (u ("Disposición"), layout);
        m.addItem (1, u ("Atajos de teclado..."));
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&menuButtons[viewMenu]), [this, weak] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            if (const auto command = commandOf (r); command != StudioCommand::none)
                perform (command);
            else if (r == 1)
                showShortcuts();
            else if (r >= 30)
                showLayoutMenuResult (r);
        });
    }

    // =====================================================================================
    // Del explorador a la canción
    // =====================================================================================
    bool StudioComponent::canUseItem (const BrowserItem& item, int trackIndex) const
    {
        using Kind = BrowserItem::Kind;
        if (! studio.hasProject() || studio.isRecording() || exporting)
            return false;
        if (! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()))
            return ! item.isEffect() && studio.getNumTracks() < studio::StudioEngine::maxTracks;
        const auto& t = studio.getTrack (trackIndex);
        if (t.isFrozen())
            return false;
        // Sin tomas todavía, puede pasar de audio a MIDI o al revés
        const bool empty = isEmptyTrack (trackIndex);
        const bool room = studio.getNumTracks() < studio::StudioEngine::maxTracks;
        switch (item.kind)
        {
            case Kind::effect:
            case Kind::effectPlugin: return ! t.isControl();
            case Kind::builtin:
            case Kind::instrument:   return t.isMidi() || empty;
            case Kind::rhythm:       return empty || (t.isMidi() && studio.isDrumTrack (trackIndex));
            case Kind::input:
            case Kind::system:
            case Kind::drumMachine:  return empty || (! t.isMidi() && t.takesClips());
            case Kind::file:         return t.takesClips() && fileFromPath (item.id).hasFileExtension ("mid;midi") == t.isMidi();
            case Kind::trackPreset:  return ! t.isControl();
            case Kind::bus:          return ! t.isControl() && room;
            case Kind::folder:
            case Kind::vca:          return room;
        }
        return false;
    }

    void StudioComponent::setBuiltinSound (int trackIndex, const juce::String& id)
    {
        closePluginWindow (trackIndex);
        const bool drums = id == "builtin-drums";
        studio.setTrackInstrument (trackIndex, nullptr, id == "synth" ? studio::InstrumentRef { "synth", {}, u ("Sintetizador"), 0 }
                                                       : drums ? studio::InstrumentRef { "builtin-drums", {}, u ("Batería incluida"), -1 } : studio::InstrumentRef {}, drums);
    }

    void StudioComponent::useItem (const BrowserItem& item, int trackIndex, std::int64_t position, int at)
    {
        using Kind = BrowserItem::Kind;
        if (! studio.hasProject() || studio.isRecording() || exporting)
            return;
        ++previewRequest;           // ya está en la canción: lo que se estaba escuchando se calla
        previewPlayer.pause();
        if (item.isEffect() && ! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()) && trackIndex != studio::StudioEngine::masterIndex)
        {
            showWarnings ({ u ("Elige primero la pista a la que le va el efecto, o arrástralo encima.") });
            return;
        }
        if (item.isEffect())
        {
            if (trackIndex == studio::StudioEngine::masterIndex)
                pedalboard.setTrack (PedalboardComponent::masterTrack);
            else
                selectTrack (trackIndex);
            if (pedalboard.isLocked())
            {
                showWarnings ({ u ("La pista está congelada: descongélala para cambiar sus tomas o sus pedales.") });
                return;
            }
            if (item.kind == Kind::effect)
                pedalboard.addBuiltin (item.id, at);
            else
                pedalboard.addPlugin (item.id, item.name, at);
            if (! dockOpen || dock != Dock::mixer)
                showDock (Dock::effects);
            studio.sendChangeMessage();
            return;
        }

        const bool intoTrack = juce::isPositiveAndBelow (trackIndex, studio.getNumTracks()) && canUseItem (item, trackIndex);
        if (! intoTrack && studio.getNumTracks() >= studio::StudioEngine::maxTracks)
        {
            showWarnings ({ u ("El proyecto ya tiene el máximo de pistas.") });
            return;
        }
        const auto newTrack = [this] (const juce::String& name, studio::TrackSource source, int input = 0, bool stereo = false)
        {
            const int index = studio.addTrack (name, source, input, stereo);
            if (index >= 0)
            {
                selectTrack (index);
                revealTrack (index);
            }
            return index;
        };
        // Una pista sin tomas se convierte en lo que haga falta para lo que se le pone
        const bool wantsMidi = item.kind == Kind::builtin || item.kind == Kind::instrument || item.kind == Kind::rhythm;
        if (intoTrack && wantsMidi && ! studio.getTrack (trackIndex).isMidi())
            studio.setTrackSource (trackIndex, studio::TrackSource::midi, 0, false);
        switch (item.kind)
        {
            case Kind::input:
                if (intoTrack)
                    studio.setTrackSource (trackIndex, studio::TrackSource::input, item.number, item.stereo);
                else
                    newTrack (item.name, studio::TrackSource::input, item.number, item.stereo);
                break;
            case Kind::system:
                if (intoTrack)
                    studio.setTrackSource (trackIndex, studio::TrackSource::system, 0, true);
                else
                    newTrack (item.name, studio::TrackSource::system, 0, true);
                break;
            case Kind::drumMachine:
                if (intoTrack)
                    studio.setTrackSource (trackIndex, studio::TrackSource::drums, 0, false);
                else
                    newTrack (item.name, studio::TrackSource::drums);
                break;
            case Kind::bus:
            {
                const auto name = u ("Bus") + " " + juce::String (studio.getNumTracks() + 1);
                if (! intoTrack)
                {
                    newTrack (name, studio::TrackSource::bus);
                    break;
                }
                // Sale por él; en su sitio, para que se vea lo que ha pasado
                const int id = studio.getTrack (trackIndex).id;
                int bus = -1;
                studio.asOneUndo ([&]
                {
                    bus = studio.addTrack (name, studio::TrackSource::bus, 0, false);
                    if (bus >= 0)
                        studio.setTrackOutput (studio.trackIndexForId (id), studio.getTrack (bus).id);
                });
                if (bus >= 0)
                {
                    selectTrack (bus);
                    revealTrack (bus);
                }
                break;
            }
            case Kind::folder:
                makeFolder (intoTrack ? chosenTracks (trackIndex) : std::vector<int> {});
                break;
            case Kind::vca:
                makeVca (intoTrack ? chosenTracks (trackIndex) : std::vector<int> {});
                break;
            case Kind::trackPreset:
            {
                const auto file = fileFromPath (item.id);
                if (! intoTrack)
                {
                    addTrackFromPreset (file);
                    break;
                }
                if (const auto xml = juce::XmlDocument::parse (file); xml != nullptr && isEmptyTrack (trackIndex))
                    if (const bool midi = xml->getStringAttribute ("source") == "midi"; midi != studio.getTrack (trackIndex).isMidi())
                        studio.setTrackSource (trackIndex, midi ? studio::TrackSource::midi : studio::TrackSource::none, 0, false);
                applyTrackPreset (trackIndex, file);
                break;
            }
            case Kind::builtin:
                if (const int index = intoTrack ? trackIndex : newTrack (item.name, studio::TrackSource::midi); index >= 0)
                    setBuiltinSound (index, item.id);
                break;
            case Kind::instrument:
            {
                const auto kind = static_cast<library::EntryKind> (item.number);
                const auto* entry = libraryManager.find (kind, item.id.toStdString());
                if (entry == nullptr)
                {
                    showWarnings ({ u ("Ese instrumento ya no está en la biblioteca.") });
                    break;
                }
                const auto copy = *entry;
                if (const int index = intoTrack ? trackIndex : newTrack (item.name, studio::TrackSource::midi); index >= 0)
                    loadTrackInstrument (index, copy);
                break;
            }
            case Kind::rhythm:
                if (intoTrack && ! studio.isDrumTrack (trackIndex))
                    setBuiltinSound (trackIndex, "builtin-drums");
                addRhythm (intoTrack ? trackIndex : -1, item.number, position);
                break;
            case Kind::file:
            {
                const auto file = fileFromPath (item.id);
                const bool midi = file.hasFileExtension ("mid;midi");
                const int index = intoTrack ? trackIndex : newTrack (item.name, midi ? studio::TrackSource::midi : studio::TrackSource::none);
                if (index >= 0)
                    importAudio (index, file, position);
                break;
            }
            case Kind::effect:
            case Kind::effectPlugin:
                break;
        }
    }

    void StudioComponent::addRhythm (int trackIndex, int preset, std::int64_t position)
    {
        const auto& presets = drums::rhythmPresets();
        if (! juce::isPositiveAndBelow (preset, static_cast<int> (presets.size())))
            return;
        // Cuatro compases del ritmo, a 60 pulsos por minuto: así sus segundos son pulsos y se pasan al tempo de la canción
        const auto& rhythm = presets[static_cast<size_t> (preset)];
        drums::Song song;
        drums::applyPreset (rhythm, song.lanes, song.patterns[0]);
        song.currentPattern = 0;
        song.songMode = false;
        song.tempo = 60.0;
        const double barQuarters = rhythm.shape.quartersPerBeat() * rhythm.shape.beatsPerBar;
        const int repeats = std::max (1, 4 / std::max (1, rhythm.shape.bars));
        const auto bytes = drums::writeMidiFile (song, repeats);
        studio::MidiSequence beats;
        std::string error;
        if (! studio::readSequenceMidi (bytes.data(), bytes.size(), beats, error))
        {
            showWarnings ({ juce::String::fromUTF8 (error.c_str()) });
            return;
        }

        int index = trackIndex;
        if (index < 0)
        {
            index = studio.addTrack (u ("Batería"), studio::TrackSource::midi, 0, false);
            if (index < 0)
                return;
            setBuiltinSound (index, "builtin-drums");
        }
        const auto& map = studio.getTempoMap();
        const double sr = sampleRate(), start = samplesToSeconds (position), firstBeat = map.beatAtSeconds (start);
        const auto at = [&] (double beat) { return map.secondsAtBeat (firstBeat + beat) - start; };
        const double length = barQuarters * rhythm.shape.bars * repeats;
        studio::MidiSequence notes;
        notes.length = at (length);
        for (auto n : beats.notes)
        {
            if (n.start >= length - 1.0e-6)
                continue;
            const double from = at (n.start);
            n.length = std::max (studio::minNoteLength, at (std::min (length, n.start + n.length)) - from);
            n.start = from;
            notes.notes.push_back (std::move (n));
        }
        const int clip = studio.addMidiClip (index, position, static_cast<std::int64_t> (std::llround (notes.length * sr)));
        if (clip < 0)
            return;
        const auto problem = studio.replaceClipMidi (index, studio.getTrack (index).clips[static_cast<size_t> (clip)].clipId, notes, u ("Añadir un ritmo"),
                                                      nullptr, {}, studio.getTrack (index).clips[static_cast<size_t> (clip)].uid);
        if (problem.isNotEmpty())
            showWarnings ({ problem });
        selectClip (index, clip);
        revealTrack (index);
        // Otro doble clic lo pone detrás
        studio.locate (studio.getTrack (index).clips[static_cast<size_t> (clip)].end());
    }

    void StudioComponent::importFiles()
    {
        chooser = std::make_unique<juce::FileChooser> (u ("Importar audio o MIDI"), fileFromPath (settings.getValue ("studio.lastImportFolder")),
                                                       "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.mid;*.midi");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this, weak] (const juce::FileChooser& fc)
        {
            if (weak.lock() == nullptr)
                return;
            const auto position = studio.getPosition();
            for (const auto& file : fc.getResults())
            {
                settings.setValue ("studio.lastImportFolder", file.getParentDirectory().getFullPathName());
                BrowserItem item;
                item.id = file.getFullPathName();
                item.name = file.getFileNameWithoutExtension();
                useItem (item, -1, position);
            }
        });
    }

    void StudioComponent::preview (const juce::File& file)
    {
        const int request = ++previewRequest;
        previewPlayer.pause();
        if (! file.existsAsFile())
            return;
        // Leer un archivo largo tarda: en otro hilo, y si mientras se ha elegido otro, este ya no suena
        std::weak_ptr<bool> weak = alive;
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        previewPool.addJob ([this, weak, file, ffmpeg, request]
        {
            juce::String error;
            auto track = std::make_shared<std::unique_ptr<practice::Track>> (practice::loadTrack (file, ffmpeg, error, [weak] { return weak.lock() == nullptr; }));
            juce::MessageManager::callAsync ([this, weak, track, error, request]
            {
                if (weak.lock() == nullptr || request != previewRequest)
                    return;
                if (*track == nullptr)
                {
                    showWarnings ({ error });
                    return;
                }
                previewPlayer.setTrack (std::move (*track));
                previewPlayer.setTempo (1.0);
                previewPlayer.play();
            });
        });
    }

    // =====================================================================================
    // Tempo
    // =====================================================================================
    void StudioComponent::askAboutTempo (std::function<void()> then)
    {
        auto* window = new juce::AlertWindow (u ("Cambiar el tempo"),
                                              u ("¿Las pistas que ya tienes siguen al tempo nuevo?\n\n"
                                                 "«Que lo sigan»: las notas se quedan en su compás y el audio se estira o se encoge sin cambiar de tono.\n"
                                                 "«Dejarlas como están»: solo cambia la rejilla. Es lo que quieres si estás buscando el tempo de una grabación.\n\n"
                                                 "Se recuerda para esta canción. Se cambia en Transporte > Al cambiar el tempo."), juce::MessageBoxIconType::QuestionIcon, this);
        window->addButton (u ("Que lo sigan"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        window->addButton (u ("Dejarlas como están"), 2);
        window->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        window->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, then = std::move (then)] (int answer)
        {
            if (weak.lock() == nullptr)
                return;
            if (answer != 0)
            {
                studio.setAudioTempo (answer == 1 ? studio::StudioEngine::AudioTempo::follow : studio::StudioEngine::AudioTempo::stay);
                studio.setMidiFollowsTempo (answer == 1);
                then();
            }
            updateControls();
        }), true);
    }

    void StudioComponent::applyTempoMap (const studio::TempoMap& map, const juce::String& description)
    {
        if (map == studio.getTempoMap() || exporting)
        {
            updateControls();
            return;
        }
        if (studio.getAudioTempo() == studio::StudioEngine::AudioTempo::ask)
        {
            // Solo si hay algo que decidir: audio que se movería, o notas de un proyecto en el que no seguían al tempo
            studio::StudioEngine::TempoAudioPlan plan;
            const auto problem = studio.planTempoAudio (map, plan);
            bool notes = false;
            for (int i = 0; i < studio.getNumTracks(); ++i)
                notes = notes || (studio.getTrack (i).isMidi() && ! studio.getTrack (i).clips.empty());
            if (! plan.isEmpty() || problem.isNotEmpty() || (notes && ! studio.getMidiFollowsTempo()))
            {
                askAboutTempo ([this, map, description] { applyTempoMapNow (map, description); });
                return;
            }
        }
        applyTempoMapNow (map, description);
    }

    void StudioComponent::applyTempoMapNow (const studio::TempoMap& map, const juce::String& description)
    {
        // Una pista congelada o masterizada es audio ya calculado: para moverse con el tempo vuelve a sus tomas
        const bool follow = studio.getAudioTempo() == studio::StudioEngine::AudioTempo::follow;
        std::vector<int> frozen;
        juce::StringArray names;
        for (int i = 0; i < studio.getNumTracks(); ++i)
            if (const auto& t = studio.getTrack (i); t.isFrozen() && ! t.isBus() && ! t.clips.empty()
                                                     && (t.isMidi() ? studio.getMidiFollowsTempo() : follow && t.followTempo))
            {
                frozen.push_back (t.id);
                names.add (u ("«") + t.name + u ("»"));
            }
        if (! frozen.empty())
        {
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Cambiar el tempo"),
                u ("Congeladas o masterizadas: ") + names.joinIntoString (", ") + ".\n\n"
                    + u ("Para seguir al tempo nuevo vuelven a sus tomas y pedales. Después puedes congelarlas o masterizarlas otra vez."),
                u ("Continuar"), u ("Cancelar"), nullptr,
                juce::ModalCallbackFunction::create ([this, weak = std::weak_ptr<bool> (alive), frozen, map, description] (int r)
                {
                    if (weak.lock() == nullptr)
                        return;
                    bool ready = r != 0;
                    for (const int id : frozen)
                        ready = ready && studio.unfreeze (studio.trackIndexForId (id));
                    if (ready)
                        applyTempoMapNow (map, description);
                    else
                        updateControls();
                }));
            return;
        }

        const auto finish = [this] (const juce::String& error)
        {
            if (error.isNotEmpty())
                showWarnings ({ error });
            updateControls();
            repaintTracks();
        };
        const auto plan = std::make_shared<studio::StudioEngine::TempoAudioPlan>();
        if (follow)
            if (const auto problem = studio.planTempoAudio (map, *plan); problem.isNotEmpty())
            {
                finish (problem);
                return;
            }
        if (plan->isEmpty())
        {
            finish (studio.setTempoMap (map, description));
            return;
        }
        runJob (u ("Poniendo el audio al tempo nuevo..."), [plan] (const std::function<bool (double)>& keepGoing) { return studio::StudioEngine::renderTempoAudio (*plan, keepGoing); },
                [this, plan, map, description, finish] (const juce::String& error)
        {
            finish (error.isNotEmpty() ? (error == u ("Cancelado.") ? juce::String() : error) : studio.setTempoMap (map, description, std::move (*plan)));
        });
    }
}
