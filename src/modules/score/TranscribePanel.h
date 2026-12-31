#pragma once

#include "transcription/Transcriber.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <memory>

namespace amt::modules
{
    /**
        Ajustes de una transcripción ya analizada: instrumento, sensibilidad, tempo, primer
        tiempo, compás y armadura. Vuelve a decodificar al momento (el modelo ya se pasó) y
        crea una partitura nueva, añade las partes a la actual o guarda un MIDI sin cuantizar.
    */
    class TranscribePanel final : public juce::Component,
                                  private juce::Timer
    {
    public:
        TranscribePanel (std::shared_ptr<const transcription::Analysis> analysis, transcription::Instrument instrument,
                         double currentScoreTempo);
        ~TranscribePanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Partitura nueva con las notas. */
        std::function<void (score::Score)> onNewScore;
        /** Partes y sus notas (en ticks, con el tempo de la partitura actual) para añadirlas. */
        std::function<void (std::vector<score::Part>, std::vector<std::vector<score::RawNote>>)> onAddParts;
        std::function<void()> onClose;

        // Para el anfitrión y las pruebas
        void setInstrument (transcription::Instrument instrument);
        transcription::DecodeOptions decodeOptions() const;
        transcription::ScoreOptions scoreOptions() const;
        const std::vector<transcription::NoteEvent>& getNotes() const noexcept { return notes; }
        void redecode();

        /** "Do mayor / La menor (sin alteraciones)"... para elegir armadura. */
        static juce::String fifthsLabel (int fifths);

    private:
        void timerCallback() override;
        void scheduleDecode();
        void updateSummary();
        void setTempo (double bpm);
        void updateFirstBeatRange();
        void meterChanged();
        void saveMidi();

        std::shared_ptr<const transcription::Analysis> analysis;
        double scoreTempo;
        std::vector<transcription::NoteEvent> notes;
        transcription::KeyEstimate detectedKey;
        bool keyTouched = false;
        bool compoundMeter = false;

        juce::Label titleLabel, summaryLabel, instrumentLabel, sensitivityLabel, onsetLabel, minLengthLabel,
                    tempoLabel, tempoInfo, firstBeatLabel, meterLabel, keyLabel, noteLabel;
        juce::ComboBox instrumentBox, meterBox, keyBox;
        juce::ToggleButton melodyToggle, tripletToggle, bendsToggle, cleanToggle;
        juce::Slider sensitivitySlider, onsetSlider, minLengthSlider, tempoSlider, firstBeatSlider;
        juce::TextButton halfButton, doubleButton, newButton, addButton, midiButton, closeButton;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TranscribePanel)
    };
}
