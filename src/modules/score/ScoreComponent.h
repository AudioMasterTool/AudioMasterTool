#pragma once

#include "keys/Shortcuts.h"
#include "core/AudioEngine.h"
#include "core/DeviceHub.h"
#include "library/LibraryManager.h"
#include "score/Score.h"
#include "score/ScoreRenderer.h"
#include "transcription/Transcriber.h"
#include "ui/Widgets.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Partituras: editor (pentagrama, tablatura, percusión y cifrado), reproducción con
        un instrumento por parte, grabación desde teclado MIDI y entrada paso a paso,
        importación (MusicXML, MIDI, caja de ritmos) y exportación (PDF, MusicXML, MIDI,
        WAV y al estudio).
    */
    class ScoreComponent final : public juce::Component,
                                 private juce::Timer
    {
    public:
        ScoreComponent (AudioEngine& engine, DeviceHub& devices, library::LibraryManager& library,
                        juce::PropertiesFile& settings);
        ~ScoreComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;
        void visibilityChanged() override;

        /** Guarda la sesión al cerrar el programa. */
        void saveOnExit();

        /** Sustituye la partitura (para abrir archivos y para las pruebas). */
        void setScore (score::Score newScore, const juce::File& file);
        /** Abre una partitura generada (p. ej. los acordes del análisis), avisando si hay cambios sin guardar. */
        void openScore (score::Score newScore);
        const score::Score& getScore() const noexcept { return score; }
        score::Position getCursor() const noexcept { return cursor; }
        void setCursor (score::Position p);
        /** Escribe como si se pulsara la tecla (para las pruebas y los atajos). */
        bool handleKey (const juce::KeyPress& key);

        /**
            Transcribe una grabación (o el audio de un vídeo) con IA: analiza en segundo plano
            y abre el panel de ajustes para crear la partitura o añadir sus partes.
        */
        void transcribeFile (const juce::File& file, transcription::Instrument instrument);

        /** Una pista (WAV) de una canción separada. */
        struct StemFile
        {
            juce::File file;
            juce::String name;
            transcription::Instrument instrument = transcription::Instrument::piano;
            bool drums = false;
        };

        /**
            Transcribe a la vez varias pistas de una canción (las del separador): analiza todas
            en segundo plano (la batería con su detector propio) y abre el panel para crear
            una partitura con una parte por pista o añadirlas a la actual.
        */
        void transcribeStems (const juce::String& songName, std::vector<StemFile> stems);

    private:
        class Canvas;
        class PartRow;
        class DurationButton;
        class PluginWindow;
        class RenderJob;

        // Edición
        void pushUndo();
        void undo();
        void redo();
        void scoreChanged (bool structure = false);
        void afterHistoryChange (const score::Score& previous);
        void ensureCursorValid();
        void writeAtCursor (score::Event event, bool preview = true);
        void writePitch (int writtenMidi, bool addToChord);
        void writeLetter (int step, bool addToChord);
        void writeDrum (int midi, bool addToChord);
        void writeFret (int digit);
        void writeRest();
        void applyDurationToSelection();
        void moveCursor (int direction, bool byMeasure);
        void clickAt (juce::Point<float> point, const juce::ModifierKeys& mods);
        void showContextMenu (juce::Point<float> point);
        score::Event* eventAtCursor();
        int keyAt (int measure) const;
        void previewEvent (const score::Event& e);

        // Diálogos y menús
        void newScoreDialog();
        void openFile();
        void saveFile (bool saveAs);
        void showExportMenu();
        void showImportMenu();
        void exportTo (const juce::String& extension);
        void exportAudio (bool toStudio);
        void importFromDrums();
        void chooseTranscription();
        void showTranscribePanel (std::shared_ptr<const transcription::Analysis> analysis, transcription::Instrument instrument);
        void showMultiTranscribePanel (std::shared_ptr<const transcription::MultiAnalysis> analysis);
        void closeTranscribePanel();
        void launchTranscribeDialog (juce::Component* panel);
        void addTranscribedParts (std::vector<score::Part> parts, std::vector<std::vector<score::RawNote>> notes);
        void chordSymbolDialog();
        void timeSignatureDialog();
        void keySignatureDialog();
        void tempoDialog();
        void addPartMenu();
        void showPartMenu (int part, juce::Component* target);
        void showInstrumentMenu (int part, juce::Component* target);
        void loadPartInstrument (int part, const library::LibraryEntry& entry);
        void restorePartInstruments();
        void remapInstruments (const std::vector<int>& newToOld);
        void openPluginEditor (int part);
        void confirmDiscard (std::function<void()> action);

        // Reproducción
        void togglePlay (bool fromStart);
        void toggleRecord();
        void finishRecording();
        void processMidiInput();

        void rebuildPartRows();
        void refreshToolbar();
        void updateStatus();
        void scrollToCursor();
        void timerCallback() override;
        void showMessage (const juce::String& title, const juce::String& text, bool warning = false);
        juce::File scoresFolder() const;
        juce::File sessionFile() const;

        AudioEngine& engine;
        DeviceHub& devices;
        library::LibraryManager& libraryManager;
        juce::PropertiesFile& settings;

        score::Score score;
        std::vector<score::Score> undoStack, redoStack;
        juce::File currentFile;
        bool dirty = false;

        score::Position cursor;
        score::Duration duration;
        bool tupletMode = false;
        bool noteInput = true;
        bool midiStep = false;
        bool loopPlayback = false;
        bool clickPlayback = false;
        int tabString = 0;
        int lastPitch = 60;
        double lastDigitTime = 0.0;
        int lastDigitFret = -1;
        score::Position lastWritten;
        int playTick = -1;
        bool wasPlaying = false;
        bool wasRecording = false;
        float zoom = 1.0f;

        struct PendingMidi { int note; int velocity; };
        std::vector<PendingMidi> pendingMidi;
        double pendingSince = 0.0;

        score::RenderStyle style;
        score::Layout layout;

        std::unique_ptr<Canvas> canvas;
        juce::Viewport viewport;
        std::vector<std::unique_ptr<PartRow>> partRows;
        juce::Component partsHolder;
        juce::Viewport partsViewport;
        juce::Label partsCaption, statusLabel, tempoLabel;

        ui::IconTextButton newButton { {}, ui::Icon::plus }, openButton { {}, ui::Icon::open }, saveButton { {}, ui::Icon::save };
        ui::IconTextButton exportButton { {}, ui::Icon::upload }, importButton { {}, ui::Icon::download };
        ui::IconTextButton playButton { {}, ui::Icon::play }, stopButton { {}, ui::Icon::stop }, recordButton { {}, ui::Icon::record };
        ui::IconTextButton loopButton { {}, ui::Icon::refresh }, clickButton { {}, ui::Icon::metronome };
        ui::IconTextButton zoomOutButton { "-", ui::Icon::none }, zoomInButton { "+", ui::Icon::none };
        ui::IconTextButton addPartButton { {}, ui::Icon::plus };

        juce::TextButton inputButton, midiStepButton, dotButton, tupletButton, restButton, tieButton;
        juce::TextButton voice1Button, voice2Button, flatButton, sharpButton, respellButton;
        juce::TextButton chordButton, timeButton, keyButton, tempoButton, addMeasureButton, removeMeasureButton;
        std::vector<std::unique_ptr<DurationButton>> durationButtons;

        std::unique_ptr<PluginWindow> pluginWindow;
        std::shared_ptr<transcription::Transcriber> transcriber = std::make_shared<transcription::Transcriber>();
        juce::Component::SafePointer<juce::Component> transcribePanel;
        bool transcribing = false;
        std::unique_ptr<juce::FileChooser> chooser;
        std::vector<int> loadingParts;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        keys::Watcher keyTexts;              // los textos que enseñan teclas

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScoreComponent)
    };
}
