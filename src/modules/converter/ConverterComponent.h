#pragma once

#include "convert/ConversionSpec.h"
#include "convert/FfmpegOutput.h"
#include "convert/OutputNaming.h"
#include "modules/converter/FfmpegTools.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Conversor de formatos por lotes basado en FFmpeg (LGPL, ejecutable aparte).
        Admite cualquier audio o vídeo que FFmpeg sepa leer y PCM sin cabecera
        (.raw / .pcm). Las conversiones se hacen en hilos de trabajo y varias a
        la vez; la interfaz solo recibe avisos de progreso.
    */
    class ConverterComponent final : public juce::Component,
                                     public juce::FileDragAndDropTarget,
                                     private juce::ListBoxModel
    {
    public:
        explicit ConverterComponent (juce::PropertiesFile& settings);
        ~ConverterComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        void paintOverChildren (juce::Graphics&) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void fileDragEnter (const juce::StringArray& files, int x, int y) override;
        void fileDragExit (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        /** Número máximo de archivos en la lista. */
        static constexpr int maxItems = 2000;

    private:
        // --- Modelo ------------------------------------------------------------
        enum class State
        {
            probing,     // analizando con ffprobe
            ready,       // listo para convertir
            noAudio,     // el archivo no tiene audio
            invalid,     // FFmpeg no puede leerlo
            queued,
            converting,
            done,
            failed,
            skipped,
            cancelled
        };

        struct Item
        {
            juce::int64 id = 0;
            juce::File source;
            bool raw = false;
            State state = State::probing;
            convert::ProbeInfo info;
            double progress = -1.0;          // 0..1 o -1 si se desconoce
            double processedSeconds = 0.0;
            juce::String message;            // error o aviso
            juce::File output;
            bool probeStarted = false;
        };

        /** Panel de opciones (dentro de un Viewport para pantallas pequeñas). */
        class OptionsPanel final : public juce::Component
        {
        public:
            OptionsPanel();
            void resized() override;
            void paint (juce::Graphics&) override;
            int preferredHeight();

            juce::Label outputHeader, formatCaption, qualityCaption, rateCaption, channelsCaption, coverCaption, coverPathLabel,
                        destHeader, destCaption, conflictCaption, parallelCaption,
                        rawHeader, rawFormatCaption, rawRateCaption, rawChannelsCaption, destPathLabel;
            juce::ComboBox formatBox, qualityBox, rateBox, channelsBox, coverBox,
                           destModeBox, conflictBox, parallelBox,
                           rawFormatBox, rawRateBox, rawChannelsBox;
            juce::TextButton chooseDestButton;

        private:
            /** Coloca los controles; con apply = false solo calcula la altura necesaria. */
            int layout (int width, bool apply);
        };

        // --- ListBoxModel --------------------------------------------------------
        int  getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
        void deleteKeyPressed (int lastRowSelected) override;
        void selectedRowsChanged (int lastRowSelected) override;
        juce::String getTooltipForRow (int row) override;

        // --- Acciones ------------------------------------------------------------
        void addPaths (const juce::StringArray& paths);
        void addFile (const juce::File& file);
        void removeSelected();
        void clearList();
        void chooseFiles();
        void chooseFolder();
        void chooseDestination();
        void chooseFfmpegFolder();

        void startConversion();
        void cancelConversion();

        void startProbe (const Item& item);
        void onProbeFinished (juce::int64 id, const converter::ProbeOutcome& outcome);
        void onConversionStarted (juce::int64 id);
        void onConversionProgress (juce::int64 id, double fraction, double seconds);
        void onConversionFinished (juce::int64 id, const converter::ConversionOutcome& outcome);

        // --- Ajustes -------------------------------------------------------------
        void setupOptions();
        void loadSettings();
        void refreshQualityChoices();
        void refreshRawItems();
        void refreshTools();
        void refreshControls();
        void refreshSummary();

        convert::OutputFormat selectedFormat() const;
        convert::ConversionSettings currentSettings() const;
        convert::RawInputSpec currentRawSpec() const;
        convert::ConflictPolicy currentPolicy() const;
        bool useSourceFolder() const;
        int  currentParallelism() const;

        Item* findItem (juce::int64 id);
        int   rowOf (juce::int64 id) const;
        bool  isBusy() const noexcept { return running; }
        bool  anyProbing() const;

        juce::String describeInfo (const Item& item) const;
        static juce::String formatDuration (double seconds);
        static juce::String channelsText (int channels);

        juce::PropertiesFile& settings;

        converter::ToolPaths tools;
        converter::ProcessRegistry probeRegistry, convertRegistry;
        std::unique_ptr<juce::ThreadPool> probePool, convertPool;
        int convertPoolSize = 0;

        std::vector<Item> items;
        juce::int64 nextId = 1;
        bool running = false;
        int  remainingInBatch = 0;
        juce::uint32 batchStartMs = 0;
        juce::String lastBatchSummary;
        juce::File destinationFolder;
        bool dragActive = false;

        // --- Interfaz ------------------------------------------------------------
        juce::Label toolsLabel, emptyHint, summaryLabel;
        ui::IconTextButton locateFfmpegButton, addFilesButton, addFolderButton, removeButton, clearButton,
                           convertButton, cancelButton;
        juce::ListBox list { "Archivos", this };
        OptionsPanel options;
        juce::Viewport optionsViewport;
        std::unique_ptr<juce::FileChooser> chooser;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ConverterComponent)
    };
}
