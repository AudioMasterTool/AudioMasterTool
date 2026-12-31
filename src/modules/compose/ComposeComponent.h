#pragma once

#include "core/AudioEngine.h"
#include "score/Score.h"
#include "theory/MusicTheory.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace amt::modules
{
    /**
        Herramientas de composición: progresiones de acordes (estilos conocidos o generadas con
        reglas de armonía), círculo de quintas, diccionario de acordes (piano y guitarra, para
        cualquier afinación, y reconocer un acorde tocando sus notas) y escalas (piano y mástil).
        Todo se escucha; las progresiones van al estudio (pista MIDI), a partitura o a .mid.
    */
    class ComposeComponent final : public juce::Component,
                                   private juce::Timer
    {
    public:
        ComposeComponent (AudioEngine& engine, juce::PropertiesFile& settings);
        ~ComposeComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;
        void visibilityChanged() override;

        void saveOnExit();

        /** Abre una partitura (la página de Partituras). */
        std::function<void (score::Score)> onScore;
        /** Lleva a la página del Estudio. */
        std::function<void()> onShowStudio;
        /** Crea en el Estudio una canción vacía a ese tempo. */
        std::function<void (double bpm)> onNewSong;

        enum Tab { progressionsTab, circleTab, chordsTab, scalesTab, numTabs };
        void showTab (int tab);
        /** Pestaña de escalas con esta escala (desde el círculo de quintas). */
        void showScale (int root, const char* scaleId);
        int getTab() const noexcept { return currentTab; }
        theory::NoteNaming naming() const;

    private:
        /** Pone el acorde al final de la progresión y lo toca. false si ya no caben más. */
        bool addToProgression (const theory::Chord& chord);
        class AddButton;
        class ProgressionPanel;
        class CirclePanel;
        class ChordPanel;
        class ScalePanel;

        void timerCallback() override;
        void refreshAll();

        AudioEngine& engine;
        juce::PropertiesFile& settings;
        SequencePlayer& player;

        juce::TextButton tabButtons[numTabs];
        juce::Label namingCaption;
        juce::ComboBox namingBox;
        std::unique_ptr<ProgressionPanel> progressions;
        std::unique_ptr<CirclePanel> circle;
        std::unique_ptr<ChordPanel> chords;
        std::unique_ptr<ScalePanel> scales;
        int currentTab = progressionsTab;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ComposeComponent)
    };
}
