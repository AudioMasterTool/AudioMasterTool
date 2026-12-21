#pragma once

#include "core/AudioEngine.h"
#include "practice/PracticePlayer.h"
#include "separation/ModelStore.h"
#include "separation/StemSeparator.h"
#include "ui/Widgets.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <array>
#include <functional>
#include <memory>

namespace amt::modules
{
    /**
        Separador de pistas: abre una canción (o el audio de un vídeo) y la separa con IA en
        batería, bajo, otros (guitarras, teclados...) y voz. Las pistas se guardan solas en
        WAV y se pueden mezclar a gusto para practicar, para el estudio o para exportar.
    */
    class SeparatorComponent final : public juce::Component,
                                     public juce::FileDragAndDropTarget
    {
    public:
        SeparatorComponent (AudioEngine& engine, juce::PropertiesFile& settings);
        ~SeparatorComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        /** Elige la canción que se va a separar (no empieza a separar). */
        void setSource (const juce::File& file);
        /** Separa la canción elegida (con barra de progreso). */
        void startSeparation();

        /** Se llama con la mezcla de las pistas marcadas para abrirla en Práctica. */
        std::function<void (std::unique_ptr<practice::Track>)> onPractice;
        /** Se llama con el WAV de una pista (no la batería) para transcribirla a partitura. */
        std::function<void (const juce::File&, int stem)> onTranscribe;
        /** Se llama con los WAV de varias pistas (o de la batería) para transcribirlas juntas a una partitura. */
        std::function<void (const juce::String& song, const juce::Array<juce::File>& files, const juce::Array<int>& stems, int totalStems)> onTranscribeStems;

        bool hasResult() const noexcept { return result != nullptr; }
        const separation::StemSeparator::Stems* getStems() const noexcept { return result != nullptr ? &result->stems : nullptr; }
        juce::File getResultFolder() const { return result != nullptr ? result->folder : juce::File(); }

    private:
        class SeparateJob;
        class DownloadJob;

        struct Result
        {
            separation::StemSeparator::Stems stems;   // 44,1 kHz, 4 o 6 pistas
            juce::String name;
            juce::File folder;
            double seconds = 0.0;
            bool gpu = false;
            bool fellBack = false;   // se pidió la tarjeta pero acabó en el procesador
        };

        void openDialog();
        void downloadModel();
        /** Modelo elegido en la lista (el de siempre si no hay ninguno guardado). */
        const separation::ModelInfo& currentModel() const;
        void fillModelBox();
        int visibleStems() const;
        void refresh();
        void applyPreset (int preset);
        juce::AudioBuffer<float> mixChecked() const;
        void sendToPractice();
        void sendToStudio();
        void sendToScore (const juce::Array<int>& stems);
        void saveMix();
        void showMessage (const juce::String& title, const juce::String& text, bool warning = false);

        AudioEngine& engine;
        juce::PropertiesFile& settings;
        juce::File source;
        std::unique_ptr<Result> result;
        std::shared_ptr<separation::StemSeparator> separator;   // se reutiliza entre separaciones
        juce::String loadedModelPath;
        bool loadedWithGpu = false;
        bool busy = false;

        juce::Label titleLabel, sourceLabel, modelCaption, modelLabel, engineLabel, resultCaption, resultLabel, noteLabel;
        ui::IconTextButton openButton { {}, ui::Icon::open };
        juce::TextButton separateButton, downloadButton, removeModelButton;
        juce::ToggleButton gpuToggle;
        juce::ComboBox qualityBox, modelBox;
        std::array<juce::ToggleButton, separation::maxStems> stemToggles;
        std::array<juce::TextButton, separation::maxStems> stemSaveButtons, stemScoreButtons;
        juce::ComboBox presetBox;
        juce::TextButton practiceButton, studioButton, scoreButton, mixButton, folderButton;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SeparatorComponent)
    };
}
