#pragma once

#include "transcription/Transcriber.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <memory>

namespace amt::modules
{
    /**
        Ajustes para transcribir a la vez varias pistas de una canción (las que saca el
        separador): qué pistas entran, qué instrumento es cada una y su sensibilidad, más el
        tempo, el primer tiempo, el compás y la armadura comunes. Vuelve a decodificar al
        momento (los modelos ya se pasaron) y crea una partitura con una parte por pista
        (dos para el piano), las añade a la actual o guarda un MIDI de varias pistas.
    */
    class MultiTranscribePanel final : public juce::Component,
                                       private juce::Timer
    {
    public:
        MultiTranscribePanel (std::shared_ptr<const transcription::MultiAnalysis> analysis, double currentScoreTempo);
        ~MultiTranscribePanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        std::function<void (score::Score)> onNewScore;
        std::function<void (std::vector<score::Part>, std::vector<std::vector<score::RawNote>>)> onAddParts;
        std::function<void()> onClose;

        // Para el anfitrión y las pruebas
        void redecode();
        const std::vector<transcription::SourceNotes>& getSources() const noexcept { return decoded; }
        transcription::ScoreOptions scoreOptions() const;
        void setIncluded (int source, bool included);

    private:
        struct Row
        {
            juce::ToggleButton include;
            juce::ComboBox instrument;
            juce::Label drumsLabel;
            juce::Slider sensitivity;
            juce::Label count;
        };

        void timerCallback() override;
        void scheduleDecode();
        void updateSummary();
        void setTempo (double bpm);
        void updateFirstBeatRange();
        void meterChanged();
        void saveMidi();
        std::vector<transcription::SourceNotes> includedSources() const;

        std::shared_ptr<const transcription::MultiAnalysis> analysis;
        double scoreTempo;
        std::vector<transcription::SourceNotes> decoded;   // una por pista analizada (incluidas o no)
        transcription::KeyEstimate detectedKey;
        bool keyTouched = false;
        bool compoundMeter = false;

        juce::Label titleLabel, summaryLabel, tracksLabel, sensitivityCaption, tempoLabel, tempoInfo, firstBeatLabel,
                    meterLabel, keyLabel, noteLabel;
        juce::OwnedArray<Row> rows;
        juce::ComboBox meterBox, keyBox;
        juce::ToggleButton tripletToggle, bendsToggle;
        juce::Slider tempoSlider, firstBeatSlider;
        juce::TextButton halfButton, doubleButton, newButton, addButton, midiButton, closeButton;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MultiTranscribePanel)
    };
}
