#pragma once

#include "keys/Shortcuts.h"
#include "core/AudioEngine.h"
#include "dsp/Mastering.h"
#include "media/AudioFileWriter.h"
#include "modules/mastering/MasteringAdvancedPanel.h"
#include "ui/Widgets.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <atomic>
#include <memory>

namespace amt::modules
{
    /**
        Masterizar: abre una mezcla, elige un estilo y una sonoridad final, ajusta la cadena
        (limpieza, tono, igualar a una referencia, multibanda, pegamento, calidez, estéreo y
        limitador de pico real) y compara original y masterizada con la misma sonoridad.
        Exporta a WAV (24 o 16 bits con tramado), FLAC o MP3, una canción o un lote.
    */
    /** Picos para la forma de onda (uno cada 512 muestras). */
    std::vector<float> peaksOfForTest (const juce::AudioBuffer<float>& audio);

    class MasteringComponent final : public juce::Component,
                                     public juce::FileDragAndDropTarget,
                                     private juce::Timer
    {
    public:
        /** Las dos del Estudio: la ventana que se abre desde allí, con su propio reproductor y sus propios ajustes guardados. */
        enum class Place { page, studioMix, studioTrack };
        MasteringComponent (AudioEngine& engine, juce::PropertiesFile& settings, Place place = Place::page);
        ~MasteringComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        void saveOnExit();

        /** Abre una mezcla (en segundo plano) y la masteriza con los ajustes actuales. */
        void open (const juce::File& file);
        /** Masteriza un audio que ya está en memoria (la mezcla o una pista del Estudio). */
        void openAudio (std::shared_ptr<const juce::AudioBuffer<float>> audio, double audioRate, const juce::String& name);
        /**
            Botón para llevarse el resultado (a la pista del Estudio). 'keepLevel': el volumen que se le ha
            subido o bajado (dB) hay que deshacerlo, para que la pista no cambie de sitio en la mezcla.
        */
        void setApply (const juce::String& buttonText, std::function<void (std::shared_ptr<const juce::AudioBuffer<float>> result, double undoGainDb)> action);
        /** Carga la canción de referencia para igualar el tono. */
        void loadReference (const juce::File& file);

        using Format = media::AudioFileFormat;

        // --- Estado (también para las pruebas) -----------------------------------------
        dsp::mastering::Settings currentSettings() const;
        void applySettings (const dsp::mastering::Settings& s);
        void applyPreset (int index);
        bool isBusy() const noexcept { return loading || rendering; }
        bool hasResult() const noexcept { return processed != nullptr; }
        const dsp::mastering::Report& getReport() const noexcept { return report; }
        bool hasReference() const noexcept { return ! matchDb.empty(); }
        /** Modo avanzado: todos los parámetros a mano (para quien sabe). */
        void setAdvancedMode (bool shouldBeAdvanced);
        bool isAdvancedMode() const noexcept { return advancedMode; }

        /** Masteriza y escribe (bloquea: hilo de trabajo). Devuelve el error o vacío. */
        static juce::String renderToFile (const juce::AudioBuffer<float>& source, double sampleRate,
                                          const dsp::mastering::Settings& settings, const std::vector<double>* matchDb,
                                          const juce::File& output, Format format, dsp::mastering::Report* report,
                                          const std::function<bool (double)>& progress, const juce::File& ffmpegFolder = {});
        static juce::String extensionFor (Format format);

    private:
        class Renderer;
        class Waveform;
        class ReportPanel;
        class FileJob;

        struct Control
        {
            juce::Slider slider;
            juce::Label caption;
        };

        void openWith (const juce::String& name, std::function<juce::String (FileJob&, std::shared_ptr<const juce::AudioBuffer<float>>& audio, double& rate)> load);
        juce::String key (const char* name) const { return (place == Place::page ? "" : place == Place::studioMix ? "studio.mix." : "studio.track.") + juce::String (name); }
        void openDialog();
        void chooseReference();
        void clearReference();
        void scheduleRender();
        void startRender();
        void renderFinished (int generation, std::shared_ptr<juce::AudioBuffer<float>> result,
                             dsp::mastering::Report newReport, std::vector<float> newPeaks);
        void publishMaterial();
        void showExportMenu (bool batch);
        void exportCurrent (Format format);
        void exportBatch (Format format);
        void togglePlay();
        void setListenProcessed (bool processedSide);
        void refreshAll();
        void timerCallback() override;
        void showMessage (const juce::String& title, const juce::String& text, bool warning = false);
        void saveState();
        void loadState();
        void copyFromSimple();
        void saveAdvancedPreset();
        void loadAdvancedPreset();
        void layoutControls (juce::Rectangle<int> area);

        AudioEngine& engine;
        const Place place;
        practice::ABPlayer& player;
        juce::PropertiesFile& settings;

        // Canción
        std::shared_ptr<const juce::AudioBuffer<float>> original;
        std::shared_ptr<const juce::AudioBuffer<float>> processed;
        double sampleRate = 44100.0;
        juce::File currentFile;
        juce::String songName;
        std::vector<float> originalPeaks, processedPeaks;
        dsp::mastering::Spectrum sourceSpectrum, referenceSpectrum;
        std::vector<double> matchDb;
        juce::String referenceName;
        dsp::mastering::Report report;

        bool loading = false, rendering = false, renderPending = false, stale = false;
        int generation = 0;
        std::atomic<double> renderProgress { 0.0 };
        std::unique_ptr<Renderer> renderer;

        // Interfaz
        juce::Label titleLabel, timeLabel, statusLabel, hintLabel, warningsLabel;
        juce::Label presetCaption, targetCaption, ceilingCaption, referenceLabel;
        juce::Label cleanHeader, matchHeader, dynamicsHeader, stereoHeader;
        juce::ComboBox presetBox, targetBox, ceilingBox;
        std::vector<std::unique_ptr<Control>> controls;   // en el orden de ControlId
        std::unique_ptr<Waveform> waveform;
        std::unique_ptr<ReportPanel> reportPanel;
        ui::IconTextButton openButton { {}, ui::Icon::open }, exportButton { {}, ui::Icon::upload };
        ui::IconTextButton playButton { {}, ui::Icon::play }, backButton { {}, ui::Icon::chevronLeft };
        juce::TextButton batchButton, referenceButton, referenceClear, originalButton, masteredButton;
        juce::ToggleButton matchToggle;
        juce::TextButton applyButton;
        juce::ToggleButton keepLevelToggle;
        std::function<void (std::shared_ptr<const juce::AudioBuffer<float>>, double)> onApply;
        juce::TextButton modeButton;
        std::unique_ptr<MasteringAdvancedPanel> advancedPanel;
        juce::Viewport advancedView;
        bool advancedMode = false;
        dsp::mastering::Advanced lastSimpleEffective;
        bool hasSimpleEffective = false;

        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        keys::Watcher keyTexts;              // los textos que enseñan teclas

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasteringComponent)
    };
}
