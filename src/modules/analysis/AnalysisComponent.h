#pragma once

#include "keys/Shortcuts.h"
#include "core/AudioEngine.h"
#include "dsp/SongAnalysis.h"
#include "practice/PracticePlayer.h"
#include "score/Score.h"
#include "ui/Widgets.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <memory>

namespace amt::modules
{
    /**
        Analizar una canción: tempo y pulsos, compás, tonalidad, afinación, acordes y
        sonoridad. Se escucha con los acordes en pantalla (el que suena y el siguiente), se
        puede transportar (con sugerencia de cejilla), ralentizar y exportar como hoja de
        acordes, como .lab o como partitura (cifrado, piano y bajo).
    */
    class AnalysisComponent final : public juce::Component,
                                    public juce::FileDragAndDropTarget,
                                    private juce::Timer
    {
    public:
        AnalysisComponent (AudioEngine& engine, juce::PropertiesFile& settings);
        ~AnalysisComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        void saveOnExit();

        /** Carga y analiza una canción (en segundo plano, con ventana de progreso). */
        void analyse (const juce::File& file);
        bool isBusy() const noexcept { return busy; }

        /** Abrir la canción en la página de práctica. */
        std::function<void (const juce::File&)> onPractice;
        /** Llevar los acordes a la página de partituras. */
        std::function<void (score::Score)> onScore;

        // --- Estado (también para las pruebas) -----------------------------------------
        const dsp::SongAnalysis* getAnalysis() const noexcept { return analysis.get(); }
        int getTranspose() const noexcept { return transpose; }
        void setTranspose (int semitones);
        void setDetail (dsp::ChordDetail detail);
        void setNaming (dsp::NoteNaming naming);
        /** Doble (2) o mitad (0.5) de tempo. */
        void scaleTempo (double factor);
        void setBeatsPerBar (int beats);
        /** Mueve el "1" un pulso adelante (+1) o atrás (-1). */
        void shiftDownbeat (int direction);
        /** Hoja de acordes con cabecera (título, tonalidad, tempo, compás y cejilla). */
        juce::String getSheetText (int barsPerLine = 4) const;
        juce::String chordNameAt (double seconds) const;
        /** Valores de las tarjetas: tempo, compás, tonalidad, afinación y sonoridad. */
        juce::StringArray getCardValues() const;
        score::Score makeScore() const;
        bool exportText (const juce::File& file, bool lab) const;

    private:
        class Timeline;
        class Card;
        class AnalyseJob;

        void openDialog();
        void showExportMenu();
        void chooseExportFile (bool lab);
        void togglePlay();
        void seek (double seconds);
        void setResult (std::unique_ptr<practice::Track> track, std::unique_ptr<dsp::SongAnalysis> result, const juce::File& file);
        void applyPitch();
        void refreshAll();
        void refreshCards();
        void refreshNowPlaying();
        void refreshSheet();
        void timerCallback() override;
        void showMessage (const juce::String& title, const juce::String& text, bool warning = false);

        juce::String displayName (const dsp::Chord& chord) const;
        dsp::Key displayKey() const;
        bool useFlats() const;

        AudioEngine& engine;
        practice::PracticePlayer& player;
        juce::PropertiesFile& settings;

        std::unique_ptr<dsp::SongAnalysis> analysis;
        juce::File currentFile;
        juce::String songName;
        int transpose = 0;
        dsp::NoteNaming naming = dsp::NoteNaming::English;
        bool busy = false;
        bool showSheet = false;

        std::unique_ptr<Timeline> timeline;
        juce::Viewport viewport;
        juce::TextEditor sheetView;
        std::unique_ptr<Card> tempoCard, meterCard, keyCard, tuningCard, loudnessCard;

        juce::Label titleLabel, timeLabel, hintLabel, capoLabel;
        juce::Label nowCaption, nowLabel, nextLabel, positionLabel;
        juce::Label transposeCaption, transposeValue, speedCaption, detailCaption, namingCaption;
        juce::ComboBox speedBox, detailBox, namingBox;
        juce::ToggleButton audioFollowsToggle, to440Toggle;

        ui::IconTextButton openButton { {}, ui::Icon::open }, exportButton { {}, ui::Icon::upload };
        ui::IconTextButton playButton { {}, ui::Icon::play }, backButton { {}, ui::Icon::chevronLeft };
        juce::TextButton halfButton, doubleButton, meterButton, downbeatLeft, downbeatRight;
        juce::TextButton transposeDown, transposeUp, timelineButton, sheetButton;
        juce::TextButton zoomIn, zoomOut;

        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        keys::Watcher keyTexts;              // los textos que enseñan teclas

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AnalysisComponent)
    };
}
