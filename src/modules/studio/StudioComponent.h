#pragma once

#include "core/AudioEngine.h"
#include "dsp/TapTempo.h"
#include "library/DownloadManager.h"
#include "library/LibraryManager.h"
#include "modules/studio/AutomationEditor.h"
#include "modules/studio/PedalboardComponent.h"
#include "modules/studio/Shortcuts.h"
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
    */
    class StudioComponent final : public juce::Component,
                                  private juce::Timer,
                                  private juce::ChangeListener,
                                  private juce::ScrollBar::Listener
    {
    public:
        StudioComponent (AudioEngine& engine, library::LibraryManager& library, juce::PropertiesFile& settings);
        ~StudioComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        void visibilityChanged() override;

        /** Gestor de descargas (opcional): con él se ofrecen los instrumentos que le falten a una canción. */
        void setDownloadManager (library::DownloadManager* manager) { downloads = manager; }
        /** Para enseñar el progreso de lo que se está descargando. */
        std::function<void()> onShowDownloads;

        /** Al cerrar el programa: guarda el proyecto si hay cambios. */
        void saveOnExit();

    private:
        class TrackRow;
        class Ruler;
        class Playhead;
        class TrackList;
        class CurveRow;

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
        void selectTrack (int index);
        void selectClip (int track, int clip);

        void newProject();
        void openProject();
        void openProjectFolder (const juce::File& folder);
        void openPackage (const juce::File& zipFile);
        void saveProject();
        // --- Menú del proyecto: guardar como, zip, plantillas y presets de pista --------------------
        void showProjectMenu();
        void saveProjectAs();
        void packForSharing();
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
        static juce::File templatesFolder();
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
        void stretchClip (int trackIndex, int clipIndex, double ratio, double semitones);
        juce::Component::SafePointer<juce::Component> stretchPanel;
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
        void updateEditButtons();
        /** Pulsos de la rejilla: 0 = compases enteros, -1 = libre. */
        double gridBeats() const;
        /** Ajusta a la rejilla (salvo 'free', con Mayús). */
        std::int64_t snapSamples (double seconds, bool free) const;
        /** Pista bajo un punto de la pantalla (-1 si ninguna). */
        int trackIndexAtScreen (juce::Point<int> screenPoint) const;
        void openPitchEditor (int trackIndex, int clipIndex);
        juce::Component::SafePointer<juce::Component> pitchEditor;
        /** Cantar la melodía de una toma MIDI con una letra, o cambiar la letra de una toma ya cantada. */
        void openSingPanel (int trackIndex, int clipIndex);
        juce::Component::SafePointer<juce::Component> singPanel;
        // --- Pistas MIDI ---------------------------------------------------------------------
        class PluginWindow;
        void openPianoRoll (int trackIndex, int clipIndex);
        void showSoundMenu (int trackIndex, juce::Component* target);
        void loadTrackInstrument (int trackIndex, const library::LibraryEntry& entry);
        void openTrackPluginWindow (int trackIndex);
        void newMidiClip (int trackIndex, std::int64_t position);
        void exportClipMidi (int trackIndex, int clipIndex);
        juce::Component::SafePointer<juce::Component> pianoRoll;
        std::unique_ptr<PluginWindow> pluginWindow;
        std::unique_ptr<PluginWindow> metersWindow, shortcutsWindow;
        void openToolWindow (std::unique_ptr<PluginWindow>& window, std::function<juce::Component*()> create, const juce::String& title,
                             juce::Rectangle<int> limits);
        int pluginWindowTrack = -1;
        const instruments::Instrument* pluginWindowInstrument = nullptr;
        void toggleRecord();
        void showWarnings (const juce::StringArray& warnings);
        bool confirmDiscard();
        /** Si otro programa (una IA, otra copia) ha cambiado el proyecto, se carga de nuevo (o se pregunta si hay cambios sin guardar). */
        void checkProjectOnDisk();
        void reloadProjectFromDisk();

        AudioEngine& engine;
        studio::StudioEngine& studio;
        library::LibraryManager& libraryManager;
        juce::PropertiesFile& settings;
        StudioShortcuts shortcuts;

        // Barra de proyecto y transporte
        ui::IconTextButton newButton    { "Nuevo", ui::Icon::plus };
        ui::IconTextButton openButton   { "Abrir", ui::Icon::open };
        ui::IconTextButton saveButton   { "Guardar", ui::Icon::save };
        ui::IconTextButton exportButton { "Exportar", ui::Icon::upload };
        ui::IconTextButton projectMenuButton { {}, ui::Icon::gear };
        ui::IconTextButton captureButton { {}, ui::Icon::piano };
        ui::IconTextButton metersButton { {}, ui::Icon::analysis };
        juce::TextButton tapButton;
        ui::IconTextButton rewindButton { {}, ui::Icon::chevronLeft };
        ui::IconTextButton playButton   { {}, ui::Icon::play };
        ui::IconTextButton stopButton   { {}, ui::Icon::stop };
        ui::IconTextButton recordButton { {}, ui::Icon::record };
        ui::IconTextButton addTrackButton { "Pista", ui::Icon::plus };
        ui::IconTextButton latencyButton { "Latencia", ui::Icon::sliders };
        ui::IconTextButton undoButton { {}, ui::Icon::undo };
        ui::IconTextButton redoButton { {}, ui::Icon::redo };
        ui::IconTextButton loopButton { "Bucle", ui::Icon::loop };
        ui::IconTextButton masterButton { "Master", ui::Icon::master };
        juce::TextButton cutButton, copyButton, pasteButton, duplicateButton, deleteButton, editMenuButton;
        juce::ComboBox gridBox, recordModeBox;
        juce::TextButton monoButton, dimButton, writeButton;
        juce::Label editCaption, gridCaption;
        Selection selection;

        juce::Slider tempoSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::ComboBox meterBox, countInBox;
        juce::ToggleButton clickToggle;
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

        // Sin proyecto
        juce::Label emptyTitle, emptyText;
        ui::IconTextButton emptyNew { "Nuevo proyecto", ui::Icon::plus };
        ui::IconTextButton emptyOpen { "Abrir proyecto", ui::Icon::open };
        ui::IconTextButton emptyLast { {}, ui::Icon::refresh };

        juce::Rectangle<int> displayBounds, masterMeterBounds;
        int selectedTrack = -1;
        int selectedClip = -1;
        float masterPeak[2] {};
        std::int64_t shownPosition = -1;  // último cursor dibujado (parado, la página se redibuja mucho menos)
        int idleRefreshTicks = 0, playingRefreshTicks = 0;
        bool exporting = false;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);
        int diskCheckTicks = 0;
        int autosaveTicks = 0;
        bool askingReload = false;
        library::DownloadManager* downloads = nullptr;
        std::set<std::pair<int, juce::String>> retriedInstruments;   // cargados al aparecer: si fallan, no se insiste
        juce::File missingOfferedFor;               // proyecto por el que ya se ha preguntado
        std::set<std::string> downloadsStarted;     // lo que ya se ha pedido: si sigue faltando, no se vuelve a ofrecer

        static constexpr int headerWidth = 290;
        static constexpr int rowHeight = 92;
        static constexpr int curveHeight = 72;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioComponent)
    };
}
