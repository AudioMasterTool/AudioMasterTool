#include "modules/separator/SeparatorComponent.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "practice/TrackLoader.h"
#include "separation/ModelStore.h"
#include "studio/AudioClip.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr const char* gpuKey = "separator.gpu";

        juce::File separationsFolder()
        {
            return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Separaciones");
        }
    }

    // =====================================================================================
    class SeparatorComponent::SeparateJob final : public juce::ThreadWithProgressWindow
    {
    public:
        SeparateJob (juce::File f, juce::File ffmpeg, std::shared_ptr<separation::StemSeparator> s, bool reload, bool gpu,
                     int passesToUse, std::function<void (std::unique_ptr<Result>, juce::String)> d)
            : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Separando pistas...")), true, true),
              file (std::move (f)), ffmpegFolder (std::move (ffmpeg)), separator (std::move (s)), reloadModel (reload),
              useGpu (gpu), passes (passesToUse), done (std::move (d)) {}

        void run() override
        {
            const auto started = juce::Time::getMillisecondCounterHiRes();
            setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Leyendo la canción...")));
            setProgress (-1.0);
            auto track = practice::loadTrack (file, ffmpegFolder, error, [this] { return threadShouldExit(); });
            if (track == nullptr)
                return;
            auto mix = separation::resample (track->audio, track->sampleRate, separation::modelSampleRate);
            track.reset();

            const bool reloaded = reloadModel || ! separator->isLoaded();
            if (reloaded)
            {
                setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Cargando el modelo de IA...")));
                separation::Options options;
                options.useGpu = useGpu;
                error = separator->load (separation::installedModel(), options);
                if (error.isNotEmpty())
                    return;
            }
            setStatusMessage (separator->isUsingGpu() ? juce::String::fromUTF8 (amt::i18n::tr ("Separando con la tarjeta gráfica..."))
                                                      : juce::String::fromUTF8 (amt::i18n::tr ("Separando con el procesador (puede tardar varios minutos)...")));
            // Si la sesión ya venía del procesador por un fallo anterior, no se vuelve a avisar
            const bool fellBackBefore = ! reloaded && separator->fellBackToCpu();
            separator->setPasses (passes);
            if (passes > 1)
                setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Separando en alta calidad (")) + juce::String (passes)
                                  + juce::String::fromUTF8 (amt::i18n::tr (" pasadas)")) + (separator->isUsingGpu() ? juce::String::fromUTF8 (amt::i18n::tr (" con la tarjeta gráfica..."))
                                                                                                     : juce::String::fromUTF8 (amt::i18n::tr (" con el procesador: tardará bastante..."))));
            auto r = std::make_unique<Result>();
            error = separator->separate (mix, r->stems, [this] (double p)
            {
                setProgress (p * 0.95);
                return ! threadShouldExit();
            });
            if (error.isNotEmpty())
                return;

            // Se guardan solas en Documentos\AudioMasterTool\Separaciones\<canción>
            setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Guardando las pistas...")));
            r->name = file.getFileNameWithoutExtension();
            r->folder = separationsFolder().getChildFile (juce::File::createLegalFileName (r->name));
            if (! r->folder.createDirectory())
            {
                error = juce::String::fromUTF8 (amt::i18n::tr ("No se puede crear ")) + r->folder.getFullPathName();
                return;
            }
            for (int s = 0; s < separation::numStems; ++s)
            {
                error = studio::writeWav (r->folder.getChildFile (juce::String (separation::stemFileName (s)) + ".wav"),
                                          r->stems[static_cast<size_t> (s)], separation::modelSampleRate);
                if (error.isNotEmpty())
                    return;
                setProgress (0.95 + 0.05 * (s + 1) / separation::numStems);
            }
            r->gpu = separator->isUsingGpu();
            r->fellBack = useGpu && separator->fellBackToCpu() && ! fellBackBefore;
            r->seconds = (juce::Time::getMillisecondCounterHiRes() - started) / 1000.0;
            result = std::move (r);
        }

        void threadComplete (bool cancelled) override
        {
            if (cancelled && error.isEmpty())
                error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
            if (done)
                done (std::move (result), error);
            delete this;
        }

    private:
        juce::File file, ffmpegFolder;
        std::shared_ptr<separation::StemSeparator> separator;
        bool reloadModel, useGpu;
        int passes = 1;
        std::function<void (std::unique_ptr<Result>, juce::String)> done;
        std::unique_ptr<Result> result;
        juce::String error;
    };

    class SeparatorComponent::DownloadJob final : public juce::ThreadWithProgressWindow
    {
    public:
        explicit DownloadJob (std::function<void (juce::String)> d)
            : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Descargando el modelo de separación...")), true, true),
              done (std::move (d)) {}

        void run() override
        {
            error = separation::downloadModel ({}, [this] (double p, const juce::String& text)
            {
                setProgress (p);
                setStatusMessage (text);
                return ! threadShouldExit();
            });
        }

        void threadComplete (bool cancelled) override
        {
            if (cancelled && error.isEmpty())
                error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
            if (done)
                done (error);
            delete this;
        }

    private:
        std::function<void (juce::String)> done;
        juce::String error;
    };

    // =====================================================================================
    SeparatorComponent::SeparatorComponent (AudioEngine& e, juce::PropertiesFile& s)
        : engine (e), settings (s), separator (std::make_shared<separation::StemSeparator>())
    {
        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        titleLabel.setText (u ("Separa una canción en batería, bajo, voz y el resto"), juce::dontSendNotification);
        for (auto* l : { &sourceLabel, &modelLabel, &engineLabel, &resultLabel, &noteLabel })
        {
            l->setFont (ui::makeFont (14.0f));
            l->setColour (juce::Label::textColourId, ui::Colours::text);
        }
        noteLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        noteLabel.setFont (ui::makeFont (13.0f));
        noteLabel.setText (u ("Modelo HT-Demucs de Meta (licencia MIT), ejecutado en tu equipo: la canción no sale de él. "
                              "Las pistas se guardan en Documentos\\AudioMasterTool\\Separaciones. "
                              "Respeta los derechos de autor de lo que separes."), juce::dontSendNotification);
        noteLabel.setJustificationType (juce::Justification::topLeft);
        ui::styleSectionHeader (modelCaption, u ("MODELO DE IA"));
        ui::styleSectionHeader (resultCaption, u ("PISTAS SEPARADAS"));
        for (auto* c : std::initializer_list<juce::Component*> { &titleLabel, &sourceLabel, &modelLabel, &engineLabel, &resultLabel,
                                                                  &noteLabel, &modelCaption, &resultCaption })
            addAndMakeVisible (*c);

        openButton.setTooltip (u ("Elegir canción o vídeo (también puedes arrastrarlo aquí)"));
        openButton.onClick = [this] { openDialog(); };
        addAndMakeVisible (openButton);

        separateButton.setButtonText (u ("Separar"));
        ui::setPrimary (separateButton);
        separateButton.onClick = [this] { startSeparation(); };
        downloadButton.onClick = [this] { downloadModel(); };
        removeModelButton.setButtonText (u ("Borrar modelo"));
        removeModelButton.onClick = [this]
        {
            separator = std::make_shared<separation::StemSeparator>();
            loadedModelPath.clear();
            separation::removeModel();
            refresh();
        };
        gpuToggle.setButtonText (u ("Usar la tarjeta gráfica"));
        gpuToggle.setToggleState (settings.getBoolValue (gpuKey, true), juce::dontSendNotification);
        gpuToggle.setTooltip (u ("DirectML (tarjetas AMD, Intel o NVIDIA). Si no funciona, se usa el procesador"));
        gpuToggle.onClick = [this] { settings.setValue (gpuKey, gpuToggle.getToggleState()); };
        qualityBox.addItem (u ("Calidad normal"), 1);
        qualityBox.addItem (u ("Alta calidad (3 pasadas, 3 veces más lenta)"), 2);
        qualityBox.setSelectedId (settings.getIntValue ("separator.quality", 1) == 2 ? 2 : 1, juce::dontSendNotification);
        qualityBox.onChange = [this] { settings.setValue ("separator.quality", qualityBox.getSelectedId()); };
        qualityBox.setTooltip (u ("Alta calidad: separa la canción tres veces, cada vez un poco desplazada, y promedia los resultados (el «shift trick» de los autores de Demucs, que en su artículo mejoró algo la separación)"));
        addAndMakeVisible (qualityBox);
        for (auto* b : std::initializer_list<juce::Button*> { &separateButton, &downloadButton, &removeModelButton, &gpuToggle })
            addAndMakeVisible (*b);

        for (int i = 0; i < separation::numStems; ++i)
        {
            auto& t = stemToggles[static_cast<size_t> (i)];
            t.setButtonText (u (separation::stemName (i)));
            t.setToggleState (true, juce::dontSendNotification);
            t.onClick = [this] { presetBox.setSelectedId (0, juce::dontSendNotification); };
            addAndMakeVisible (t);
            auto& b = stemSaveButtons[static_cast<size_t> (i)];
            b.setButtonText (u ("Guardar..."));
            b.setTooltip (u ("Guardar esta pista en WAV"));
            b.onClick = [this, i]
            {
                if (result == nullptr)
                    return;
                const auto name = result->name + " - " + separation::stemFileName (i);
                chooser = std::make_unique<juce::FileChooser> (u ("Guardar pista"), result->folder.getChildFile (juce::File::createLegalFileName (name) + ".wav"), "*.wav");
                std::weak_ptr<bool> weak = alive;
                chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                          | juce::FileBrowserComponent::warnAboutOverwriting,
                    [this, weak, i] (const juce::FileChooser& fc)
                    {
                        auto f = fc.getResult();
                        if (weak.lock() == nullptr || f == juce::File() || result == nullptr)
                            return;
                        f = f.withFileExtension (".wav");
                        const auto error = studio::writeWav (f, result->stems[static_cast<size_t> (i)], separation::modelSampleRate);
                        showMessage (u ("Guardar"), error.isEmpty() ? u ("Guardado en:\n") + f.getFullPathName() : error, error.isNotEmpty());
                    });
            };
            addAndMakeVisible (b);

            auto& sb = stemScoreButtons[static_cast<size_t> (i)];
            sb.setButtonText (u ("A partitura..."));
            sb.setTooltip (i == separation::drums ? u ("Transcribe la batería a golpes (bombo, caja, charles y platos)")
                                                  : u ("Transcribe esta pista a notas con IA"));
            sb.onClick = [this, i]
            {
                if (result == nullptr)
                    return;
                // La batería va por el detector de golpes (panel de varias pistas); el resto, por Basic Pitch
                if (i == separation::drums)
                {
                    sendToScore ({ i });
                    return;
                }
                if (! onTranscribe)
                    return;
                const auto file = result->folder.getChildFile (juce::String (separation::stemFileName (i)) + ".wav");
                if (file.existsAsFile())
                    onTranscribe (file, i);
                else
                    showMessage (u ("A partitura"), u ("No se encuentra ") + file.getFullPathName(), true);
            };
            addAndMakeVisible (sb);
        }
        presetBox.addItem (u ("Todas"), 1);
        presetBox.addItem (u ("Sin voz (karaoke)"), 2);
        presetBox.addItem (u ("Solo la voz"), 3);
        presetBox.addItem (u ("Sin batería (para tocarla tú)"), 4);
        presetBox.addItem (u ("Sin bajo"), 5);
        presetBox.addItem (u ("Sin guitarras ni teclados"), 6);
        presetBox.setTextWhenNothingSelected (u ("Mezcla personalizada"));
        presetBox.onChange = [this] { applyPreset (presetBox.getSelectedId()); };
        presetBox.setSelectedId (1, juce::dontSendNotification);
        addAndMakeVisible (presetBox);

        practiceButton.setButtonText (u ("Practicar con las marcadas"));
        practiceButton.setTooltip (u ("Abre la mezcla de las pistas marcadas en Práctica (tempo, tono y bucle)"));
        practiceButton.onClick = [this] { sendToPractice(); };
        studioButton.setButtonText (u ("Al estudio"));
        studioButton.setTooltip (u ("Añade cada pista marcada como pista del estudio"));
        studioButton.onClick = [this] { sendToStudio(); };
        scoreButton.setButtonText (u ("A partitura las marcadas"));
        scoreButton.setTooltip (u ("Transcribe juntas las pistas marcadas (batería incluida) a una sola partitura, con una parte por pista"));
        scoreButton.onClick = [this]
        {
            juce::Array<int> stems;
            for (int i = 0; i < separation::numStems; ++i)
                if (stemToggles[static_cast<size_t> (i)].getToggleState())
                    stems.add (i);
            if (stems.isEmpty())
                showMessage (u ("A partitura"), u ("No hay pistas marcadas."));
            else
                sendToScore (stems);
        };
        mixButton.setButtonText (u ("Guardar mezcla..."));
        mixButton.setTooltip (u ("Guarda en un WAV la mezcla de las pistas marcadas"));
        mixButton.onClick = [this] { saveMix(); };
        folderButton.setButtonText (u ("Abrir carpeta"));
        folderButton.onClick = [this] { if (result != nullptr) result->folder.revealToUser(); };
        for (auto* b : { &practiceButton, &studioButton, &scoreButton, &mixButton, &folderButton })
            addAndMakeVisible (*b);

        refresh();
    }

    SeparatorComponent::~SeparatorComponent()
    {
        *alive = false;
    }

    // =====================================================================================
    bool SeparatorComponent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return files.size() == 1 && juce::File (files[0]).existsAsFile();
    }

    void SeparatorComponent::filesDropped (const juce::StringArray& files, int, int)
    {
        if (! files.isEmpty())
            setSource (juce::File (files[0]));
    }

    void SeparatorComponent::openDialog()
    {
        chooser = std::make_unique<juce::FileChooser> (u ("Canción o vídeo"), source.existsAsFile() ? source.getParentDirectory()
                                                                                                    : juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() != nullptr && fc.getResult() != juce::File())
                    setSource (fc.getResult());
            });
    }

    void SeparatorComponent::setSource (const juce::File& file)
    {
        source = file;
        refresh();
    }

    void SeparatorComponent::downloadModel()
    {
        if (busy)
            return;
        busy = true;
        refresh();
        std::weak_ptr<bool> weak = alive;
        auto* job = new DownloadJob ([this, weak] (juce::String error)
        {
            if (weak.lock() == nullptr)
                return;
            busy = false;
            loadedModelPath.clear();
            refresh();
            if (error.isNotEmpty())
                showMessage (u ("Modelo"), error, true);
        });
        job->launchThread();
    }

    void SeparatorComponent::startSeparation()
    {
        if (busy || ! source.existsAsFile())
            return;
        const auto model = separation::installedModel();
        if (model == juce::File())
        {
            showMessage (u ("Separar"), u ("Primero descarga el modelo de IA (botón «Descargar modelo»)."));
            return;
        }
        const bool gpu = gpuToggle.getToggleState();
        const bool reload = loadedModelPath != model.getFullPathName() || loadedWithGpu != gpu;
        busy = true;
        refresh();
        std::weak_ptr<bool> weak = alive;
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        auto* job = new SeparateJob (source, ffmpeg, separator, reload, gpu,
            qualityBox.getSelectedId() == 2 ? separation::StemSeparator::highQualityPasses : 1,
            [this, weak, model, gpu] (std::unique_ptr<Result> r, juce::String error)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                if (separator->isLoaded())
                {
                    loadedModelPath = model.getFullPathName();
                    loadedWithGpu = gpu;
                }
                const bool fellBack = r != nullptr && r->fellBack;
                if (r != nullptr)
                    result = std::move (r);
                refresh();
                if (error.isNotEmpty())
                    showMessage (u ("Separar"), error, error != u ("Cancelado."));
                else if (fellBack)
                    showMessage (u ("Separar"), u ("La tarjeta gráfica no pudo con el modelo (normalmente por falta de memoria de vídeo) "
                                                   "y se ha usado el procesador. La separación es igual de buena, solo más lenta.\n\n"
                                                   "Si vuelve a pasar, desmarca «Usar la tarjeta gráfica»."));
            });
        job->launchThread();
    }

    // =====================================================================================
    void SeparatorComponent::applyPreset (int preset)
    {
        // Orden: batería, bajo, otros, voz
        const std::array<std::array<bool, 4>, 7> presets { {
            { true, true, true, true }, { true, true, true, true }, { true, true, true, false }, { false, false, false, true },
            { false, true, true, true }, { true, false, true, true }, { true, true, false, true } } };
        if (preset < 1 || preset > 6)
            return;
        for (int i = 0; i < separation::numStems; ++i)
            stemToggles[static_cast<size_t> (i)].setToggleState (presets[static_cast<size_t> (preset)][static_cast<size_t> (i)], juce::dontSendNotification);
    }

    juce::AudioBuffer<float> SeparatorComponent::mixChecked() const
    {
        juce::AudioBuffer<float> mix;
        if (result == nullptr)
            return mix;
        mix.setSize (2, result->stems[0].getNumSamples());
        mix.clear();
        for (int i = 0; i < separation::numStems; ++i)
            if (stemToggles[static_cast<size_t> (i)].getToggleState())
                for (int c = 0; c < 2; ++c)
                    mix.addFrom (c, 0, result->stems[static_cast<size_t> (i)], c, 0, mix.getNumSamples());
        return mix;
    }

    void SeparatorComponent::sendToPractice()
    {
        if (result == nullptr || ! onPractice)
            return;
        auto track = std::make_unique<practice::Track>();
        track->audio = mixChecked();
        track->sampleRate = separation::modelSampleRate;
        juce::StringArray parts;
        for (int i = 0; i < separation::numStems; ++i)
            if (stemToggles[static_cast<size_t> (i)].getToggleState())
                parts.add (separation::stemFileName (i));
        track->name = result->name + " (" + (parts.size() == separation::numStems ? u ("todas") : parts.joinIntoString (" + ")) + ")";
        track->file = result->folder.getChildFile ("mezcla.wav");
        track->computePeaks();
        onPractice (std::move (track));
    }

    void SeparatorComponent::sendToStudio()
    {
        if (result == nullptr)
            return;
        auto& studio = engine.getStudio();
        if (studio.getSampleRate() <= 0.0 || ! studio.hasProject())
        {
            showMessage (u ("Al estudio"), u ("Abre o crea primero un proyecto en la página Estudio (con un dispositivo de audio activo)."));
            return;
        }
        if (studio.isRecording() || studio.isExporting())
        {
            showMessage (u ("Al estudio"), u ("El estudio está grabando o exportando; espera a que termine."));
            return;
        }
        juce::StringArray added;
        for (int i = 0; i < separation::numStems; ++i)
        {
            if (! stemToggles[static_cast<size_t> (i)].getToggleState())
                continue;
            const auto audio = separation::resample (result->stems[static_cast<size_t> (i)], separation::modelSampleRate, studio.getSampleRate());
            const auto name = result->name + " - " + u (separation::stemName (i));
            const auto error = studio.addRenderedClip (name, audio, 0);
            if (error.isNotEmpty())
            {
                showMessage (u ("Al estudio"), error, true);
                return;
            }
            added.add (u (separation::stemName (i)));
        }
        studio.saveProject();
        showMessage (u ("Al estudio"), added.isEmpty() ? u ("No hay pistas marcadas.")
                                                       : u ("Añadidas al proyecto: ") + added.joinIntoString (", ") + ".");
    }

    void SeparatorComponent::sendToScore (const juce::Array<int>& stems)
    {
        if (result == nullptr || ! onTranscribeStems)
            return;
        juce::Array<juce::File> files;
        for (int i : stems)
        {
            const auto file = result->folder.getChildFile (juce::String (separation::stemFileName (i)) + ".wav");
            if (! file.existsAsFile())
            {
                showMessage (u ("A partitura"), u ("No se encuentra ") + file.getFullPathName(), true);
                return;
            }
            files.add (file);
        }
        onTranscribeStems (result->name, files, stems);
    }

    void SeparatorComponent::saveMix()
    {
        if (result == nullptr)
            return;
        chooser = std::make_unique<juce::FileChooser> (u ("Guardar mezcla"), result->folder.getChildFile ("mezcla.wav"), "*.wav");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak] (const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (weak.lock() == nullptr || f == juce::File() || result == nullptr)
                    return;
                f = f.withFileExtension (".wav");
                const auto error = studio::writeWav (f, mixChecked(), separation::modelSampleRate);
                showMessage (u ("Guardar"), error.isEmpty() ? u ("Guardado en:\n") + f.getFullPathName() : error, error.isNotEmpty());
            });
    }

    // =====================================================================================
    void SeparatorComponent::refresh()
    {
        sourceLabel.setText (source.existsAsFile() ? source.getFileName() : u ("Elige una canción o un vídeo, o arrástralo aquí."),
                             juce::dontSendNotification);
        const auto model = separation::installedModel();
        const bool hasModel = model != juce::File();
        modelLabel.setText (hasModel ? separation::installedModelDescription()
                                     : u ("No descargado. Se baja una sola vez de Hugging Face, comprobando su huella SHA-256."),
                            juce::dontSendNotification);
        bool available = false;
        engineLabel.setText (separation::runtimeStatus (available), juce::dontSendNotification);
        engineLabel.setColour (juce::Label::textColourId, available ? ui::Colours::textDim : ui::Colours::warning);
        downloadButton.setButtonText (hasModel ? u ("Volver a descargar") : u ("Descargar modelo"));
        downloadButton.setEnabled (! busy);
        qualityBox.setEnabled (! busy);
        removeModelButton.setVisible (hasModel);
        removeModelButton.setEnabled (! busy);
        separateButton.setEnabled (! busy && available && hasModel && source.existsAsFile());
        openButton.setEnabled (! busy);

        const bool has = result != nullptr;
        for (auto& t : stemToggles) t.setEnabled (has);
        for (auto& b : stemSaveButtons) b.setEnabled (has);
        for (int i = 0; i < separation::numStems; ++i)
            stemScoreButtons[static_cast<size_t> (i)].setEnabled (has && (i == separation::drums ? onTranscribeStems != nullptr : onTranscribe != nullptr));
        scoreButton.setEnabled (has && onTranscribeStems != nullptr);
        for (auto* b : std::initializer_list<juce::Component*> { &presetBox, &practiceButton, &studioButton, &mixButton, &folderButton })
            b->setEnabled (has);
        if (has)
            resultLabel.setText (result->name + u ("  ·  ") + juce::String (result->stems[0].getNumSamples() / static_cast<double> (separation::modelSampleRate), 1)
                                     + u (" s de audio en ") + juce::String (result->seconds, 1) + u (" s")
                                     + (result->gpu ? u (" (tarjeta gráfica)") : u (" (procesador)")),
                                 juce::dontSendNotification);
        else
            resultLabel.setText (u ("Aún no hay pistas separadas."), juce::dontSendNotification);
        resized();
        repaint();
    }

    void SeparatorComponent::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon, title, text);
    }

    void SeparatorComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().reduced (16, 10).toFloat(), true, 10.0f);
    }

    void SeparatorComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 24);
        titleLabel.setBounds (area.removeFromTop (28));
        area.removeFromTop (8);

        auto row = area.removeFromTop (36);
        openButton.setBounds (row.removeFromLeft (40));
        row.removeFromLeft (8);
        separateButton.setBounds (row.removeFromRight (150));
        row.removeFromRight (8);
        sourceLabel.setBounds (row);

        area.removeFromTop (16);
        modelCaption.setBounds (area.removeFromTop (20));
        area.removeFromTop (4);
        auto m = area.removeFromTop (30);
        downloadButton.setBounds (m.removeFromRight (170));
        m.removeFromRight (6);
        if (removeModelButton.isVisible())
        {
            removeModelButton.setBounds (m.removeFromRight (130));
            m.removeFromRight (6);
        }
        modelLabel.setBounds (m);
        auto e = area.removeFromTop (30);
        gpuToggle.setBounds (e.removeFromRight (220));
        e.removeFromRight (8);
        qualityBox.setBounds (e.removeFromRight (std::min (300, e.getWidth() / 2)));
        e.removeFromRight (8);
        engineLabel.setBounds (e);

        area.removeFromTop (16);
        resultCaption.setBounds (area.removeFromTop (20));
        area.removeFromTop (4);
        resultLabel.setBounds (area.removeFromTop (24));
        area.removeFromTop (6);
        for (int i = 0; i < separation::numStems; ++i)
        {
            auto r = area.removeFromTop (32);
            stemSaveButtons[static_cast<size_t> (i)].setBounds (r.removeFromRight (110).reduced (0, 2));
            r.removeFromRight (6);
            stemScoreButtons[static_cast<size_t> (i)].setBounds (r.removeFromRight (130).reduced (0, 2));
            stemToggles[static_cast<size_t> (i)].setBounds (r);
        }
        area.removeFromTop (10);
        auto actions = area.removeFromTop (34);
        presetBox.setBounds (actions.removeFromLeft (std::min (260, actions.getWidth() / 4)));
        actions.removeFromLeft (10);
        const int w = (actions.getWidth() - 4 * 6) / 5;
        for (auto* b : { &practiceButton, &studioButton, &scoreButton, &mixButton, &folderButton })
        {
            b->setBounds (actions.removeFromLeft (w));
            actions.removeFromLeft (6);
        }
        area.removeFromTop (12);
        noteLabel.setBounds (area.removeFromTop (std::min (60, area.getHeight())));
    }
}
