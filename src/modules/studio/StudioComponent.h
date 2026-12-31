#pragma once

#include "app/LaunchRequest.h"
#include "core/AudioEngine.h"
#include "dsp/TapTempo.h"
#include "library/DownloadManager.h"
#include "library/LibraryManager.h"
#include "modules/studio/AutomationEditor.h"
#include "modules/studio/BrowserPanel.h"
#include "modules/studio/MixerPanel.h"
#include "modules/studio/StudioDrop.h"
#include "modules/studio/PedalboardComponent.h"
#include "modules/studio/Shortcuts.h"
#include "modules/studio/StudioControls.h"
#include "practice/PracticePlayer.h"
#include "sync/LinkControl.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <memory>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace amt::modules
{
    /**
        Estudio de grabación multipista: graba la guitarra, la voz, el teclado
        o cualquier entrada encima de lo ya grabado, con metrónomo que solo se
        oye, pedalera por pista, importación de audio y exportación de la mezcla.

        Repartido como los programas de estudio habituales: menús y herramientas arriba, las pistas en el centro, el
        explorador a la derecha (de él se arrastra todo a las pistas), mezclador, pedalera y editor de notas debajo, y el
        transporte al pie. El reparto y los menús están en StudioWorkspace.cpp.
    */
    class StudioComponent final : public juce::Component,
                                  public juce::DragAndDropContainer,
                                  private juce::Timer,
                                  private juce::ChangeListener,
                                  private juce::ScrollBar::Listener
    {
    public:
        StudioComponent (AudioEngine& engine, library::LibraryManager& library, juce::PropertiesFile& settings, bool reopenLastSong = true);
        ~StudioComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        void visibilityChanged() override;

        /** Gestor de descargas (opcional): con él se ofrecen los instrumentos que le falten a una canción. */
        void setDownloadManager (library::DownloadManager* manager) { downloads = manager; }
        /** Para enseñar el progreso de lo que se está descargando. */
        std::function<void()> onShowDownloads;
        /** Abre la ayuda (la página del Estudio no lleva la cabecera de las demás). */
        std::function<void()> onHelp;

        /** Al cerrar el programa: guarda el proyecto si hay cambios. */
        void saveOnExit();

        /** Desde la pantalla de arranque: crea una canción (si ya hay una abierta, antes la guarda). */
        void createSong (const app::NewSong& song);
        /** La carpeta de una canción, su project.xml o un .zip preparado para compartir. */
        void openSong (const juce::File& file);

    private:
        class TrackRow;
        class Ruler;
        class Playhead;
        class TrackList;
        class CurveRow;
        class LaneRow;

        // Vista de tiempo compartida
        double pxPerSecond = 40.0;
        double viewStart = 0.0;     // segundos
        double secondsToX (double s) const noexcept { return (s - viewStart) * pxPerSecond; }
        double xToSeconds (double x) const noexcept { return viewStart + x / pxPerSecond; }
        std::int64_t secondsToSamples (double s) const noexcept;
        double samplesToSeconds (std::int64_t s) const noexcept;
        double sampleRate() const noexcept;

        void timerCallback() override;
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;

        void rebuildRows();
        void updateControls();
        void updateScrollRange();
        /** Solo esa pista. */
        void selectTrack (int index);
        /** Solo esa toma, con las de su grupo (-1: ninguna). */
        void selectClip (int track, int clip);

        // --- Varias tomas y varias pistas, ripple, carriles, carpetas y grupos (StudioArrange.cpp) ----------
        using Ripple = studio::StudioEngine::Ripple;
        void setUpArrange();
        /** Esa toma y las que se eligen con ella: las de su grupo y las que van a la vez en pistas enlazadas. */
        std::vector<int> linkedClips (int uid) const;
        bool isClipSelected (int uid) const;
        /** La pone como principal (la del editor, los fundidos...) sin cambiar qué tomas están elegidas. */
        void focusClip (int track, int clip);
        void focusTrack (int index);
        void toggleClip (int track, int clip);
        /** Todas las que hay entre la toma 'anchor' y esa. */
        void extendClips (int anchor, int track, int clip);
        /** Después de editar o deshacer: las que ya no están dejan de estar elegidas. */
        void syncClipSelection();
        std::vector<int> allClips() const;
        /** Las tomas nuevas de ese tramo. */
        void selectPasted (int firstTrack, int lastTrack, std::int64_t from, std::int64_t to, const std::vector<int>& before);
        /** Lo que se está arrastrando: las tomas elegidas se dibujan ya en su sitio nuevo. */
        struct ClipDrag { bool active = false; std::int64_t delta = 0; int trackDelta = 0; bool copy = false; } clipDrag;
        /** 'copy': con Ctrl, se llevan copias y las tomas se quedan donde están. */
        void dragClips (std::int64_t delta, int trackDelta, bool copy);
        void dropCopies (const ClipDrag& drag);
        void selectClipsStartingAt (std::int64_t at, const std::vector<int>& before);
        bool splitSelectedAt (std::int64_t at);
        bool isTrackSelected (int index) const;
        /** Las pistas elegidas; si 'index' no es una de ellas, solo esa. */
        std::vector<int> chosenTracks (int index = -1) const;
        void selectTracksWith (int index, const juce::ModifierKeys& mods);
        void refreshTrackLooks();
        void showChainOf (int index);
        void setRipple (Ripple r);
        juce::String rippleHelp() const;
        void addRippleItems (juce::PopupMenu& m);
        void showRippleMenu();
        void groupChosen();
        void ungroupChosen();
        void newTrackGroup (const std::vector<int>& tracks);
        void showClipsMenu (std::int64_t clickPosition, std::function<void()> onlyThis);
        void showTakeLanes (int index, bool show);
        void addLaneItems (juce::PopupMenu& m, int index);
        void syncLaneRows();
        void toggleFolder (int index);
        void addArrangeItems (juce::PopupMenu& m, int index);
        /** Lo mismo a varias pistas (por Track::id), en un solo paso de deshacer. */
        void forTracks (const std::vector<int>& ids, const std::function<void (int index)>& edit);
        void makeFolder (const std::vector<int>& indexes);
        void makeVca (const std::vector<int>& indexes);
        int countTracks (studio::TrackSource source) const;
        void openClipEffects (int trackIndex, int clipIndex);
        void closeClipEffects();
        void syncClipEffects();
        void addClipEffectItems (juce::PopupMenu& m, int trackIndex, int clipIndex);
        /** Lo que ocupa ahora en la lista: nada dentro de una carpeta cerrada. */
        int shownHeightOf (int trackIndex) const;
        void paintWave (juce::Graphics& g, const studio::TrackClip& tc, const studio::ClipData& clip, juce::Rectangle<float> clipArea, int width, double stretch) const;
        void paintNotes (juce::Graphics& g, const studio::TrackClip& tc, const studio::ClipData& clip, juce::Rectangle<float> area, int width) const;

        std::vector<int> selectedClips;             // TrackClip::uid
        int primaryClip = 0;                        // la de selectedTrack / selectedClip
        std::set<int> selectedTracks;               // Track::id, si hay más de una
        Ripple ripple = Ripple::off;
        ui::IconTextButton rippleButton { {}, ui::Icon::ripple };
        int shownListHeight = 0;
        int clipEffects = 0;                        // TrackClip::uid de la toma cuyos pedales se ven
        std::shared_ptr<fx::EffectChain> clipEffectsChain;
        std::unique_ptr<juce::Component> clipEffectsWindow;
        juce::Component::SafePointer<PedalboardComponent> clipBoard;
        std::unique_ptr<juce::Component> makeToolWindow (juce::Component* content, const juce::String& title, std::function<void()> onClose);

        void newProject();
        void openProject();
        void openProjectFolder (const juce::File& folder);
        void openPackage (const juce::File& zipFile);
        void saveProject();
        // --- Menú del proyecto: guardar como, zip, plantillas y presets de pista --------------------
        void saveProjectAs();
        void packForSharing();
        /** DAWproject o, con 'aaf', AAF. */
        void exportToOther (bool aaf);
        void chooseForeignSong();
        /** Convierte una canción de otro programa en un proyecto nuevo y lo abre. */
        void importForeignSong (const juce::File& file);
        static bool isForeignSong (const juce::File& file) { return file.hasFileExtension ("dawproject;aaf"); }
        void startPacking (bool includeInstruments);
        void saveAsTemplate();
        void saveTrackPreset (int trackIndex);
        void addTrackFromPreset (const juce::File& file);
        void applyTrackPreset (int trackIndex, const juce::File& file);
        /** Pregunta un nombre de archivo válido. 'exists' dice si ya está cogido: entonces pregunta si lo sustituye. */
        void askName (const juce::String& title, const juce::String& message, const juce::String& initial, const juce::String& accept,
                      std::function<void (const juce::String& name)> onName);
        void confirmReplace (const juce::File& file, std::function<void()> onYes);
        void confirmDelete (const juce::File& file);
        static juce::File trackPresetsFolder();
        /** Hace algo en otro hilo con una ventana de progreso. Mientras, el proyecto no se toca. */
        void runJob (const juce::String& title, std::function<juce::String (const std::function<bool (double)>& keepGoing)> work,
                     std::function<void (const juce::String& error)> done);

        // --- Atajos, medidores, tempo a golpes, captura y altura de las pistas -----------------------
        /** Texto traducido con la tecla que tenga ahora esa orden. */
        juce::String withKey (const char* text, StudioCommand command) const;
        void updateShortcutTexts();
        bool perform (StudioCommand command);
        void showShortcuts();
        void showMeters();
        void tapTempo();
        void finishTapping();
        dsp::TapTempo tapper;
        double tappedBpm = 0.0;              // 0: no se está marcando
        double lastTapSeconds = 0.0;
        void captureMidi();
        int heightOf (int trackIndex) const;
        void setTrackHeight (int trackIndex, int height, bool allTracks);
        void openStretchPanel (int trackIndex, int clipIndex);
        void openStripPanel (int trackIndex, int clipIndex);
        void openElasticEditor (int trackIndex, int clipIndex);
        void stretchClip (int trackIndex, int clipIndex, double ratio, double semitones);
        juce::Component::SafePointer<juce::Component> stretchPanel;
        studio::StripSettings stripSettings;                 // los últimos usados: una sesión suele tener varias tomas parecidas
        void exportMix();
        /** Si el proyecto abierto tiene un autoguardado más nuevo, pregunta si recuperarlo. */
        void offerAutosave();
        /** Una vez por segundo: carga los instrumentos que faltaban y ya están, y ofrece descargar los demás. */
        void checkMissingInstruments();
        void offerMissingInstruments (const std::vector<studio::StudioEngine::MissingInstrument>& missing);
        /** Exporta cada pista a su WAV (en una carpeta nueva de Exportaciones). */
        void exportStems (bool throughMaster);
        void importAudio (int trackIndex, const juce::File& file, std::int64_t position);
        void addTrack();
        void showTrackMenu (int trackIndex);
        void showLatencyMenu();
        void measureLatency();
        struct PollTimer final : juce::Timer
        {
            std::function<void()> tick;
            void timerCallback() override { if (tick) tick(); }
        };
        std::unique_ptr<PollTimer> latencyPoll;
        int latencyPollTicks = 0;
        void togglePlay();
        void toggleLoop();
        /** Graba lo armado; si no hay nada, arma antes la pista elegida (o la única que puede grabar). */
        void startRecording();
        bool canRecordTrack (int index) const;
        /** Si se va a grabar una entrada que en realidad es la mezcla de Windows, ofrece grabar solo lo de fuera. true: ha preguntado. */
        bool offerSystemAudio();
        bool offeredSystemAudio = false;
        juce::String systemAudioError;
        /** Avisa si el audio del ordenador no se puede capturar. */
        void checkSystemAudio();
        /** Desplaza la vista lo justo para que ese momento (o ese tramo) se vea. */
        void revealTime (std::int64_t from, std::int64_t to);
        void moveCursor (int direction);
        void moveToTrack (int direction);
        /** Con el editor de notas a la vista, enseña en él esa toma sin quitarle el teclado a las pistas. */
        void followInEditor (int trackIndex, int clipIndex);
        void renameMarker (int index);
        void repaintOverlay();
        void paintGrid (juce::Graphics& g, int width, int height) const;

        // --- Automatización, buses, congelar y tempo ---------------------------------------------
        /** Curvas que se ven debajo de cada pista, por Track::id (0 = máster), en el orden en que se abrieron. */
        std::map<int, std::vector<studio::AutomationId>> shownCurves;
        juce::File curvesProject;
        AutomationEditor::View automationView();
        void syncCurveRows();
        void showCurve (int trackIndex, const studio::AutomationId& id);
        void hideCurve (int trackIndex, const std::optional<studio::AutomationId>& id);     // sin id, todas las de la pista
        void showCurveMenu (int trackIndex, juce::Component* target);
        void showKnobMenu (int trackIndex, const studio::AutomationId& id);
        void showRoutePanel (int trackIndex, juce::Component& target);
        void freezeTrack (int trackIndex);
        void applyTempoMap (const studio::TempoMap& map, const juce::String& description);
        /** Con la decisión sobre el audio ya tomada: lo estira en otro hilo si hace falta y pone el tempo. */
        void applyTempoMapNow (const studio::TempoMap& map, const juce::String& description);
        void askAboutTempo (std::function<void()> then);

        // --- Reparto de la página (StudioWorkspace.cpp) -------------------------------------------
        enum class Tool { arrow, range, split, erase, paint };
        enum class Dock { mixer, effects, editor };
        void setUpWorkspace();
        void setTool (Tool newTool);
        void showDock (Dock what);
        void closeDock();
        /** Atajo o botón: lo enseña o, si ya se veía, lo cierra. */
        void toggleDock (Dock what);
        void toggleEditor();
        void showBrowser (bool visible);
        // Dónde están: como en el programa elegido en los atajos, o donde se diga en el menú Ver
        bool isBrowserOnLeft() const;
        bool isTransportOnTop() const;
        void showLayoutMenuResult (int result);
        void showBrowserTab (BrowserPanel::Tab tab);
        void updateWorkspace();
        void showFileMenu();
        void showSongTrackMenu();
        void showTransportMenu();
        void showViewMenu();
        void zoomTo (double fromSeconds, double toSeconds);
        void zoomAround (double seconds, double newPxPerSecond);
        void importFiles();
        void toggleTrackFlag (StudioCommand which);
        std::pair<float, float> trackLevels (int trackIndex) const;
        void syncTrackRow (int trackIndex);
        void repaintTracks();
        std::int64_t dropPositionAt (const BrowserItem& item, int xInTracks) const;
        /** Desplaza las pistas lo justo para que se vea esa. */
        void revealTrack (int trackIndex);
        void closePluginWindow (int trackIndex);
        /** Pone algo del explorador en una pista (-1: donde encaje o en una nueva) y en un momento de la canción. */
        /** 'at': en qué hueco de la pedalera, si es un efecto (-1: el último). */
        void useItem (const BrowserItem& item, int trackIndex, std::int64_t position, int at = -1);
        // --- Arrastrar y soltar (StudioDrop.cpp)
        bool isEmptyTrack (int index) const;
        bool knowsDrag (const juce::var& what) const;
        /** 'track': una pista, masterIndex o cualquier otra cosa (fuera de las pistas). 'along': por dónde de la pista, de 0 a 1. */
        DropPlan planDrop (const juce::var& what, int track, double along, std::int64_t position, int clip) const;
        DropPlan planTrackDrop (const std::vector<int>& ids, int target, double along) const;
        void drop (const juce::var& what, int track, const DropPlan& plan, int at = -1);
        void dropTracks (const std::vector<int>& ids, int target, DropPlan::Where where);
        void dropFiles (const juce::StringArray& files, int track, std::int64_t position);
        void dragTracks (int index, juce::Component& from);
        void scrollWhileDragging();
        /** La pista elegida sigue siendo la misma aunque haya cambiado de sitio. */
        void followSelectedTrack();
        static constexpr int noTrack = -2;
        bool canUseItem (const BrowserItem& item, int trackIndex) const;
        void setBuiltinSound (int trackIndex, const juce::String& id);
        void addRhythm (int trackIndex, int preset, std::int64_t position);
        void preview (const juce::File& file);
        /** Calcula la mezcla (masterIndex) o una pista con sus pedales y abre con ella la ventana Masterizar. */
        void openMastering (int trackIndex);
        juce::String trackSignature (int trackIndex) const;
        void showMasteringWindow (std::shared_ptr<const juce::AudioBuffer<float>> audio, double rate, int trackId);
        void closeDockedRoll();
        Tool tool = Tool::arrow;
        bool dockOpen = false, browserOpen = true;
        Dock dock = Dock::mixer;
        /** Pide tempo y compás para ese compás (1 = el principio). */
        void editTempoChange (int bar);
        juce::String undoShown;
        void splitAtPlayhead();

        // --- Edición: selección de tramos, portapapeles y rejilla ------------------------------
        struct Selection
        {
            bool active = false;
            int firstTrack = 0, lastTrack = 0;
            std::int64_t from = 0, to = 0;
        };
        void setSelection (int firstTrack, int lastTrack, std::int64_t from, std::int64_t to);
        void clearSelection();
        bool copySelection();
        bool cutSelection();
        bool pasteAtCursor();
        bool duplicateSelection();
        bool deleteSelection();
        void selectAll (bool onlySelectedTrack);
        void showEditMenu (std::int64_t clickPosition);
        /** Pulsos de la rejilla: 0 = compases enteros, -1 = libre. */
        double gridBeats() const;
        /** Ajusta a la rejilla (salvo 'free', con Mayús). */
        std::int64_t snapSamples (double seconds, bool free) const;
        /** Pista bajo un punto de la pantalla (-1 si ninguna). */
        int trackIndexAtScreen (juce::Point<int> screenPoint) const;
        void openPitchEditor (int trackIndex, int clipIndex);
        juce::Component::SafePointer<juce::Component> pitchEditor;
        juce::Component::SafePointer<juce::Component> elasticEditor;
        /** Cantar la melodía de una toma MIDI con una letra, o cambiar la letra de una toma ya cantada. */
        void openSingPanel (int trackIndex, int clipIndex);
        juce::Component::SafePointer<juce::Component> singPanel;
        /** Con una toma de audio, se ofrece también rehacer un trozo suyo ('redo': empezar por ahí). */
        void openMusicPanel (int clipTrack = -1, int clipIndex = -1, bool redo = false);
        juce::Component::SafePointer<juce::Component> musicPanel;
        // --- Pistas MIDI ---------------------------------------------------------------------
        class PluginWindow;
        void openPianoRoll (int trackIndex, int clipIndex, bool takeKeyboard = true);
        void showSoundMenu (int trackIndex, juce::Component* target);
        /** El botón del instrumento de una pista: su menú de sonidos o, si graba el de Instrumentos como audio, cómo ponerle uno propio. */
        void showInstrumentMenu (int trackIndex, juce::Component* target);
        /** Abre el explorador para buscarle un instrumento a la pista. */
        void browseSoundFor (int trackIndex);
        int soundTrackId = 0;            // la pista a la que se le busca instrumento en el explorador
        void loadTrackInstrument (int trackIndex, const library::LibraryEntry& entry);
        void openTrackPluginWindow (int trackIndex);
        void newMidiClip (int trackIndex, std::int64_t position);
        void exportClipMidi (int trackIndex, int clipIndex);
        juce::Component::SafePointer<juce::Component> pianoRoll;
        std::unique_ptr<PluginWindow> pluginWindow;
        std::unique_ptr<PluginWindow> midiEffectsWindow;        // arpegiador, acordes y escala de una pista
        int midiEffectsTrack = 0;                               // Track::id
        void openMidiEffects (int trackIndex);
        std::unique_ptr<PluginWindow> metersWindow, masteringWindow;
        void openToolWindow (std::unique_ptr<PluginWindow>& window, std::function<juce::Component*()> create, const juce::String& title,
                             juce::Rectangle<int> limits);
        int pluginWindowTrack = -1;
        const instruments::Instrument* pluginWindowInstrument = nullptr;
        void toggleRecord();
        /** Entrada y salida MIDI de la pista y salidas separadas de su instrumento, en su menú. */
        void addConnectionItems (juce::PopupMenu& m, int index);
        void separateOutputs (int trackId, const std::vector<int>& outputs);
        juce::PopupMenu linkMenu();
        void refreshLink();
        void showWarnings (const juce::StringArray& warnings);
        bool confirmDiscard();
        /** Si otro programa (una IA, otra copia) ha cambiado el proyecto, se carga de nuevo (o se pregunta si hay cambios sin guardar). */
        void checkProjectOnDisk();
        void reloadProjectFromDisk();

        AudioEngine& engine;
        studio::StudioEngine& studio;
        library::LibraryManager& libraryManager;
        juce::PropertiesFile& settings;
        sync::LinkControl link;
        StudioShortcuts shortcuts;
        keys::Watcher keyTexts;

        // Barra de proyecto y transporte
        juce::TextButton menuButtons[5];             // Archivo, Edición, Pista, Transporte y Ver
        enum { fileMenu, editMenu, trackMenu, transportMenu, viewMenu };
        ui::IconTextButton toolButtons[5];           // en el orden de Tool
        ui::IconTextButton snapButton { {}, ui::Icon::magnet };
        ui::IconTextButton saveButton { {}, ui::Icon::save };
        ui::IconTextButton helpButton { {}, ui::Icon::help };
        ui::IconTextButton browserButton { {}, ui::Icon::sidePanel };
        ui::IconTextButton captureButton { {}, ui::Icon::piano };
        ui::IconTextButton metersButton { {}, ui::Icon::analysis };
        juce::TextButton tapButton, linkButton;
        ui::IconTextButton rewindButton { {}, ui::Icon::chevronLeft };
        ui::IconTextButton playButton   { {}, ui::Icon::play };
        ui::IconTextButton stopButton   { {}, ui::Icon::stop };
        ui::IconTextButton recordButton { {}, ui::Icon::record };
        ui::IconTextButton addTrackButton { "Pista", ui::Icon::plus };
        ui::IconTextButton undoButton { {}, ui::Icon::undo };
        ui::IconTextButton redoButton { {}, ui::Icon::redo };
        ui::IconTextButton loopButton { {}, ui::Icon::loop };
        juce::ComboBox gridBox, recordModeBox;
        juce::TextButton monoButton, dimButton, writeButton;
        Selection selection;

        TempoBox tempoBox;
        juce::ComboBox meterBox, countInBox;
        ui::IconTextButton clickToggle { {}, ui::Icon::metronome };
        juce::Slider clickVolume { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::Slider masterVolume { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        juce::Label tempoCaption, meterCaption, countCaption, clickCaption, masterCaption, zoomCaption;
        juce::Slider zoomSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };

        // Pistas
        std::unique_ptr<Ruler> ruler;
        std::unique_ptr<TrackList> trackList;
        juce::Viewport viewport;
        std::unique_ptr<Playhead> playhead;
        juce::ScrollBar hScroll { false };

        PedalboardComponent pedalboard;
        std::unique_ptr<BrowserPanel> browser;
        std::unique_ptr<MixerPanel> mixer;
        std::unique_ptr<juce::Component> dockedRoll;         // el editor de notas, abajo
        ui::IconTextButton dockTabs[3];                      // en el orden de Dock
        ui::IconTextButton dockCloseButton { {}, ui::Icon::remove }, rollWindowButton { {}, ui::Icon::window };
        std::unique_ptr<Splitter> dockSplitter, browserSplitter;
        int dockHeight = 300, editorHeight = 430, browserWidth = 290;
        practice::PracticePlayer& previewPlayer;
        juce::ThreadPool previewPool { juce::ThreadPoolOptions{}.withThreadName ("AMT escucha previa").withNumberOfThreads (1) };
        int previewRequest = 0;
        bool previewWasPlaying = false;

        // Sin proyecto
        juce::Label emptyTitle, emptyText;
        ui::IconTextButton emptyNew { "Nuevo proyecto", ui::Icon::plus };
        ui::IconTextButton emptyOpen { "Abrir proyecto", ui::Icon::open };
        ui::IconTextButton emptyLast { {}, ui::Icon::refresh };

        juce::Rectangle<int> displayBounds, masterMeterBounds, toolbarBounds, transportBounds, dockBarBounds;
        int selectedTrack = -1;
        int selectedTrackId = 0;
        int selectedClip = -1;
        float masterPeak[2] {};
        std::int64_t shownPosition = -1;  // último cursor dibujado (parado, la página se redibuja mucho menos)
        int idleRefreshTicks = 0, playingRefreshTicks = 0;
        bool exporting = false;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);
        int diskCheckTicks = 0;
        juce::uint32 lastDiskWarning = 0;
        int autosaveTicks = 0;
        bool askingReload = false;
        library::DownloadManager* downloads = nullptr;
        std::set<std::pair<int, juce::String>> retriedInstruments;   // cargados al aparecer: si fallan, no se insiste
        juce::File missingOfferedFor;               // proyecto por el que ya se ha preguntado
        std::set<std::string> downloadsStarted;     // lo que ya se ha pedido: si sigue faltando, no se vuelve a ofrecer

        static constexpr int headerWidth = 290;
        static constexpr int rowHeight = 92;
        static constexpr int curveHeight = 72;
        static constexpr int laneHeight = 50;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioComponent)
    };
}
