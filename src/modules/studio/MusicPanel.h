#pragma once

#include "generation/MusicGenerator.h"
#include "studio/StudioEngine.h"

#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace amt::modules
{
    /**
        Música con IA: un modelo que funciona en el equipo hace música nueva a partir de una descripción, o vuelve a
        tocar con otro sonido las pistas o un archivo de audio. Instala el modelo si falta, y deja cada toma en una
        pista nueva. También rehace un trozo de una toma, y entonces las nuevas van encima de ella.
    */
    class MusicPanel final : public juce::Component,
                             public juce::FileDragAndDropTarget
    {
    public:
        /** Trabajo que usa el motor del estudio: lo hace el propio estudio, con su ventana de progreso. */
        using Work = std::function<juce::String (const std::function<bool (double)>&)>;
        using Done = std::function<void (const juce::String& error)>;
        using RunStudioJob = std::function<void (const juce::String& title, Work, Done)>;

        /** Una toma de audio de la que rehacer un trozo (muestras de la canción). */
        struct Redo { int clipUid = 0; std::int64_t from = 0, to = 0; };
        /** Con 'redo', la ventana ofrece también rehacer un trozo de esa toma; con 'startWithRedo', empieza por ahí. */
        MusicPanel (studio::StudioEngine& studio, juce::PropertiesFile& settings, int selectedTrack, RunStudioJob runStudioJob,
                    std::optional<Redo> redo = {}, bool startWithRedo = false);
        ~MusicPanel() override;

        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;

        // Un audio soltado encima es la base
        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void fileDragEnter (const juce::StringArray&, int, int) override;
        void fileDragExit (const juce::StringArray&) override;
        void filesDropped (const juce::StringArray& files, int, int) override;

        std::function<void()> onClose;

    private:
        class GenerateJob;
        class InstallJob;

        /** De dónde sale la música (el número es el de su entrada en la lista). */
        enum class From { nothing = 1, tracks = 2, file = 3, redo = 4 };
        From from() const;
        void fromChanged();

        // --- Un trozo de una toma
        std::optional<Redo> redoClip;
        /** Dónde está ahora esa toma; nullptr si ya no existe. */
        const studio::TrackClip* findRedoClip (int* track = nullptr) const;
        void generateRedo (std::shared_ptr<generation::MusicRequest> request, generation::MusicInstall install, std::function<void (const juce::String&)> fail);

        // --- De un archivo
        void chooseFile();
        void showFolder (const juce::File& folder, const juce::File& selected);
        void setFile (const juce::File& file);
        juce::File file;
        std::vector<juce::File> folderFiles;
        double fileSeconds = 0.0;                    // 0: no se sabe hasta leerlo entero

        /** Dónde se pone lo que no sale de las pistas (muestras). */
        std::int64_t placeAt() const;
        bool fillsLoop() const;
        /** Lo que dura la música nueva: con el tempo de la canción, compases enteros. */
        double newSeconds() const;
        void showLength();
        void start (std::shared_ptr<generation::MusicRequest> request, generation::MusicInstall install, std::int64_t position, const std::vector<int>& sourceIds, bool mute);

        const generation::MusicModel& chosenModel() const;
        void refresh();
        void askAndInstall();
        void askAndRemove();
        void generate();
        void rememberSettings();
        void showMessage (const juce::String& title, const juce::String& text, bool warning);

        studio::StudioEngine& studio;
        juce::PropertiesFile& settings;
        RunStudioJob runStudioJob;
        juce::File project;
        int selectedTrackId = 0;
        bool busy = false;

        juce::Label titleLabel, introLabel, styleLabel, modelLabel, sourceLabel, rangeLabel, takesLabel, fidelityLabel, holdLabel, statusLabel, creditLabel,
                    fromLabel, fileLabel, startLabel, lengthLabel, placeLabel, keyLabel, barsLabel, lyricsLabel, redoFromLabel, redoLengthLabel;
        juce::TextEditor styleEditor, lyricsEditor;
        juce::ComboBox modelBox, sourceBox, rangeBox, takesBox, fromBox, fileBox, placeBox, keyBox, languageBox;
        juce::Slider fidelity { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, hold { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                     startSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, lengthSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                     redoFrom { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, redoLength { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::ToggleButton muteToggle, tempoToggle, fitToggle;
        std::unique_ptr<juce::FileChooser> chooser;
        bool dropping = false;
        juce::TextButton browseButton, installButton, removeButton, generateButton, closeButton;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MusicPanel)
    };
}
