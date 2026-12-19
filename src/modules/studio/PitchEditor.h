#pragma once

#include "dsp/PitchEdit.h"
#include "studio/StudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Afinación a mano de una toma: muestra las notas cantadas sobre una rejilla de semitonos
        y la curva de tono; las notas se arrastran arriba o abajo, se llevan al semitono más
        cercano o se aplanan (vibrato y deriva). "Aplicar" guarda una toma nueva (el original
        no se toca) con un archivo .amtpitch al lado, para volver a abrirla con los cambios.
    */
    class PitchEditor final : public juce::Component
    {
    public:
        PitchEditor (studio::StudioEngine& studio, int trackIndex, int clipIndex);
        ~PitchEditor() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

        std::function<void()> onClose;

        // Para el anfitrión y las pruebas
        juce::String getError() const { return error; }
        int getNumNotes() const noexcept { return static_cast<int> (notes.size()); }
        const std::vector<dsp::SungNote>& getNotes() const noexcept { return notes; }
        const std::vector<dsp::NoteEdit>& getEdits() const noexcept { return edits; }
        void selectNote (int index, bool add);
        void shiftSelected (double semitones);
        void tuneAll();
        void setFlattenForSelection (double amount);
        void resetEdits();
        bool undoEdit();
        /** Calcula el audio nuevo y lo pone en la toma (se puede deshacer en el estudio). */
        juce::String apply (bool thenPlay);
        /** Pistas de la toma de partida (audio original y las notas). */
        juce::File getSourceFile() const { return sourceFile; }

        /** Archivo con los cambios junto a una toma afinada. */
        static juce::File sidecarFor (const juce::File& audioFile) { return audioFile.withFileExtension (".amtpitch"); }

    private:
        class NoteView;

        void analyse();
        void loadSidecar (const juce::File& clipFile);
        void pushHistory();
        void refresh();

        studio::StudioEngine& studio;
        int track;
        int clipId = 0;
        juce::File clipFile, sourceFile;
        std::shared_ptr<const studio::ClipData> source;
        dsp::VoiceType voice = dsp::VoiceType::medium;
        dsp::PitchTrack pitchTrack;
        std::vector<dsp::SungNote> notes;
        std::vector<dsp::NoteEdit> edits;
        std::vector<int> selected;
        std::vector<std::vector<dsp::NoteEdit>> history;
        juce::String error;

        /** Repinta la columna de nombres de notas al desplazarse. */
        struct EditorViewport final : public juce::Viewport
        {
            std::function<void()> onScroll;
            void visibleAreaChanged (const juce::Rectangle<int>&) override { if (onScroll) onScroll(); }
        };

        std::unique_ptr<NoteView> view;
        EditorViewport viewport;
        juce::Label title, info, flattenLabel;
        juce::ComboBox voiceBox;
        juce::TextButton tuneAllButton, resetButton, applyButton, playButton, closeButton;
        juce::Slider flattenSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
        juce::Slider zoomSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchEditor)
    };
}
