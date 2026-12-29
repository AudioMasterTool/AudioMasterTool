#pragma once

#include "keys/Shortcuts.h"
#include "core/AudioEngine.h"
#include "dsp/AudioEdit.h"
#include "dsp/Dereverb.h"
#include "modules/editor/SpectralPanel.h"
#include "dsp/Repair.h"
#include "modules/editor/EditorProcessPanel.h"
#include "media/AudioFileWriter.h"
#include "ui/Widgets.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <deque>
#include <memory>

namespace amt::modules
{
    /**
        Editor de audio para archivos sueltos: abrir, seleccionar con el ratón, cortar,
        copiar, pegar, recortar, silencio, fundidos, volumen, normalizar (pico o sonoridad),
        dar la vuelta, polaridad, quitar la continua, mono/estéreo y quitar ruido con un
        perfil aprendido de un tramo. Deshacer y rehacer sin límite de pasos salvo la memoria,
        guardar en WAV/FLAC/MP3 y procesar lotes de archivos. Panel «Procesar»: volumen, panorama,
        tempo, tono y velocidad, y una pedalera de efectos, que se oyen al reproducir y se aplican a la
        selección.

        El documento es un búfer inmutable compartido: cada cambio crea uno nuevo y el anterior
        queda en la pila de deshacer (y lo puede seguir leyendo el reproductor sin copias).
    */
    class EditorComponent final : public juce::Component,
                                  public juce::FileDragAndDropTarget,
                                  private juce::Timer
    {
    public:
        EditorComponent (AudioEngine& engine, library::LibraryManager& library, juce::PropertiesFile& settings);
        ~EditorComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;
        void visibilityChanged() override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        void saveOnExit();
        bool hasUnsavedChanges() const noexcept { return audio != nullptr && dirty; }

        /** Abre un archivo (en segundo plano). Si hay cambios sin guardar, pregunta antes. */
        void open (const juce::File& file);

        // --- Estado y operaciones (también para las pruebas) ---------------------------
        struct Selection
        {
            juce::int64 start = 0, end = 0;      // [start, end) en muestras
            bool isEmpty() const noexcept { return end <= start; }
            juce::int64 length() const noexcept { return end - start; }
        };

        bool hasAudio() const noexcept { return audio != nullptr; }
        bool isBusy() const noexcept { return busy; }
        const juce::AudioBuffer<float>* getAudio() const noexcept { return audio.get(); }
        double getSampleRate() const noexcept { return sampleRate; }
        juce::int64 getLength() const noexcept { return audio != nullptr ? audio->getNumSamples() : 0; }
        Selection getSelection() const noexcept { return selection; }
        void setSelection (juce::int64 start, juce::int64 end);
        void clearSelection();
        juce::int64 getCursor() const noexcept { return cursor; }
        void setCursor (juce::int64 sample);
        bool isDirty() const noexcept { return dirty; }
        juce::File getFile() const { return currentFile; }

        /** Carga audio ya en memoria (sin archivo: "Sin título"). */
        void setDocument (juce::AudioBuffer<float> newAudio, double newSampleRate, const juce::String& name, const juce::File& file = {});

        bool cut();
        bool copy();
        bool paste();
        bool deleteSelection();
        bool cropToSelection();
        bool silenceSelection();
        bool insertSilence (double seconds);
        bool fade (bool fadeIn, dsp::edit::FadeCurve curve);
        bool changeGain (double db);
        bool normalizePeak (double targetDb);
        bool reverse();
        bool invert();
        bool removeDc();
        bool setChannelCount (int channels);
        bool learnNoise();
        bool hasNoiseProfile() const noexcept { return noiseProfile.isValid(); }
        /** Quitar ruido (en segundo plano si 'background'; las pruebas lo llaman en primer plano). */
        bool denoise (const dsp::edit::DenoiseSettings& settings, bool background = true);
        bool normalizeLoudness (double targetLufs, double ceilingDbTp, bool background = true);
        /** Quitar clics y crujidos. Si no encuentra ninguno, el audio (y Deshacer) se quedan como estaban. */
        bool removeClicks (const dsp::repair::ClickSettings& settings, bool background = true);
        /** Rehace la selección (un corte muy corto) a partir de lo de los lados. */
        bool rebuildSelection();
        bool removeHum (const dsp::repair::HumSettings& settings, bool background = true);
        /** Quitar la reverberación de la selección (o de todo). */
        bool removeReverb (const dsp::DereverbSettings& settings, bool background = true);

        // --- Espectro ---------------------------------------------------------------------
        bool isSpectralShown() const noexcept { return spectral != nullptr && spectral->isVisible(); }
        void showSpectral (bool show);
        /** Cambia solo lo elegido en el espectro. */
        bool applySpectral (const std::vector<dsp::spectral::Shape>& shapes, const dsp::spectral::Settings& settings, bool background = true);

        // --- Panel «Procesar» ------------------------------------------------------------
        editorfx::Settings getProcessSettings() const;
        void setProcessSettings (const editorfx::Settings& s);
        bool isPreviewOn() const;
        void setPreviewOn (bool on);
        /** ¿Hay algo que aplicar (mandos fuera de su valor neutro o algún efecto activo)? */
        bool processingHasChanges() const;
        /** Escribe los mandos y los efectos en la selección (o en todo). Tras aplicar se apaga la escucha previa. */
        bool applyProcessing (bool background = true);
        /** Mandos a su valor neutro y sin efectos. */
        void resetProcessing();
        /** Sustituye los efectos por los de un preset (los plugins se cargan después, sin bloquear). */
        void loadChainPreset (const juce::XmlElement& chainXml);
        /** Volumen de lo que se oye (dB), sin cambiar el archivo. */
        void setMonitorDb (double db);

        /**
            Procesa [from, to) de 'source' (bloquea; hilo de trabajo o pruebas). 'chain' puede ser nullptr
            (sin efectos); si no, se toma la cadena del editor del motor mientras dura.
        */
        static juce::String processRange (const juce::AudioBuffer<float>& source, std::size_t from, std::size_t to, double sampleRate,
                                          const editorfx::Settings& settings, AudioEngine* chainOwner, bool withTail,
                                          dsp::edit::Channels& result, const std::function<bool (double)>& keepGoing);

        bool canUndo() const noexcept { return ! undoStack.empty(); }
        bool canRedo() const noexcept { return ! redoStack.empty(); }
        bool undo();
        bool redo();
        juce::String undoName() const { return undoStack.empty() ? juce::String() : undoStack.back().name; }

        /** Guarda en el archivo indicado (bloquea: para pruebas y para el hilo de guardar). */
        juce::String saveTo (const juce::File& file, media::AudioFileFormat format);

        /** Lote: abre, procesa y guarda cada archivo (bloquea). Devuelve un resumen. */
        static juce::String processFiles (const juce::Array<juce::File>& files, const juce::File& outputFolder,
                                          const dsp::edit::BatchSettings& settings, media::AudioFileFormat format,
                                          const juce::File& ffmpegFolder, const std::function<bool (double, const juce::String&)>& progress,
                                          int* succeeded = nullptr);

        /** Bytes de audio que puede ocupar la pila de deshacer. */
        static constexpr juce::int64 undoMemoryLimit = juce::int64 (1536) * 1024 * 1024;

    private:
        class Waveform;
        class Job;

        struct UndoState
        {
            std::shared_ptr<const juce::AudioBuffer<float>> audio;
            double sampleRate = 44100.0;
            Selection selection;
            juce::int64 cursor = 0;
            bool dirty = false;
            juce::String name;
        };

        using EditFn = std::function<bool (dsp::edit::Channels&, Selection&, juce::int64& cursorSample)>;
        bool applyEdit (const juce::String& name, const EditFn& fn);
        /**
            Edición larga con su ventana de progreso. 'work' corre en otro hilo y devuelve false si se cancela o no hay nada
            que cambiar; 'finished' (hilo de mensajes) dice si se ha aplicado. Con background = false, todo en primer plano.
        */
        using LongEdit = std::function<bool (dsp::edit::Channels&, const std::function<bool (double)>& keepGoing)>;
        bool runLongEdit (const juce::String& name, const juce::String& title, bool background, LongEdit work,
                          std::function<void (bool applied, bool cancelled)> finished = {});
        void commit (const juce::String& name, dsp::edit::Channels&& channels, Selection newSelection, juce::int64 newCursor);
        void pushUndo (const juce::String& name);
        void trimUndo();
        static dsp::edit::Channels toChannels (const juce::AudioBuffer<float>& b);
        void setAudio (std::shared_ptr<const juce::AudioBuffer<float>> newAudio, double newSampleRate);
        void computePeaks();
        void publishMaterial();
        bool needsSelection();
        std::pair<std::size_t, std::size_t> rangeOrAll() const;

        void openDialog();
        void openNow (const juce::File& file);
        void confirmDiscard (std::function<void()> then);
        void save();
        void showSaveAsMenu();
        void saveAs (media::AudioFileFormat format);
        void saveInBackground (const juce::File& file, media::AudioFileFormat format);
        void showEffectsMenu();
        void askGain();
        void askNormalize();
        void askInsertSilence();
        void askDenoise();
        void showRepairMenu();
        void askClicks();
        void findHumThenAsk();
        void measureReverbThenAsk();
        void askReverb (double measuredSeconds);
        void askHum (const dsp::repair::Hum& found);
        void askBatch();
        void togglePlay();
        void playSelection();
        void stopPlayback();
        void zoom (double factor, double anchorSample);
        void zoomToFit();
        void zoomToSelection();
        void refreshAll();
        void refreshProcessPanel();
        void insertPluginWhenIdle (fx::EffectChain* target, int token, std::shared_ptr<std::unique_ptr<fx::PluginSlot>> slot);
        void updatePreview();
        void timerCallback() override;
        void showMessage (const juce::String& title, const juce::String& text, bool warning = false);
        juce::String timeText (juce::int64 sample, bool precise = true) const;

        AudioEngine& engine;
        library::LibraryManager& library;
        practice::PracticePlayer& player;
        juce::PropertiesFile& settings;

        // Documento
        std::shared_ptr<const juce::AudioBuffer<float>> audio;
        double sampleRate = 44100.0;
        juce::File currentFile;
        juce::String name;
        bool dirty = false;
        Selection selection;
        juce::int64 cursor = 0;
        juce::int64 playStop = -1;             // reproducir hasta aquí (reproducir la selección)
        static constexpr int peakBin = 256;
        std::vector<std::vector<float>> peakMin, peakMax;   // por canal, una barra cada peakBin muestras

        std::deque<UndoState> undoStack, redoStack;
        dsp::edit::Channels clipboard;
        double clipboardRate = 0.0;
        dsp::edit::NoiseProfile noiseProfile;
        bool busy = false;

        // Interfaz
        juce::Label titleLabel, infoLabel, timeLabel, selectionLabel, statusLabel, hintLabel;
        std::unique_ptr<Waveform> waveform;
        std::unique_ptr<SpectralPanel> spectral;
        bool fromSpectral = false;             // la selección viene de elegir en el espectro
        juce::ScrollBar scrollBar { false };
        std::unique_ptr<juce::ScrollBar::Listener> scrollListener;
        ui::IconTextButton openButton { {}, ui::Icon::open }, saveButton { {}, ui::Icon::save };
        ui::IconTextButton playButton { {}, ui::Icon::play }, backButton { {}, ui::Icon::chevronLeft };
        ui::IconTextButton undoButton { {}, ui::Icon::undo }, redoButton { {}, ui::Icon::redo };
        juce::TextButton saveAsButton, batchButton, playSelectionButton;
        juce::TextButton cutButton, copyButton, pasteButton, deleteButton, cropButton, silenceButton;
        juce::TextButton fadeInButton, fadeOutButton, normalizeButton, noiseButton, repairButton, spectralButton, effectsButton;
        juce::TextButton zoomInButton, zoomOutButton, zoomFitButton, zoomSelButton;
        juce::Label monitorLabel;
        juce::Slider monitorSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        std::unique_ptr<EditorProcessPanel> processPanel;
        PedalboardComponent::External chainHost;

        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        keys::Watcher keyTexts;              // los textos que enseñan teclas

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EditorComponent)
    };
}
