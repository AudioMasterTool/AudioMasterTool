#include "modules/converter/ConverterComponent.h"
#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"

#include "core/Paths.h"
#include "tags/AudioTags.h"
#include "ui/Drawing.h"

#include <array>
#include <set>

namespace amt::modules
{
    namespace
    {
        namespace Keys
        {
            constexpr const char* format       = "converter.format";
            constexpr const char* qualityPrefix = "converter.quality.";
            constexpr const char* sampleRate   = "converter.sampleRate";
            constexpr const char* channels     = "converter.channels";
            constexpr const char* destMode     = "converter.destMode";
            constexpr const char* destFolder   = "converter.destFolder";
            constexpr const char* conflict     = "converter.conflict";
            constexpr const char* parallel     = "converter.parallel";
            constexpr const char* rawFormat    = "converter.raw.format";
            constexpr const char* rawRate      = "converter.raw.sampleRate";
            constexpr const char* rawChannels  = "converter.raw.channels";
            constexpr const char* ffmpegFolder = "converter.ffmpegFolder";
            constexpr const char* lastFolder   = "converter.lastFolder";
            constexpr const char* coverMode    = "converter.coverMode";
            constexpr const char* coverImage   = "converter.coverImage";
        }

        constexpr int coverKeep  = 1;    // carátula y etiquetas del original
        constexpr int coverImage = 2;    // etiquetas del original y esta imagen
        constexpr int coverNone  = 3;    // etiquetas del original, sin imágenes

        constexpr int destSameFolder   = 1;
        constexpr int destCustomFolder = 2;

        constexpr int conflictRename    = 1;
        constexpr int conflictOverwrite = 2;
        constexpr int conflictSkip      = 3;

        constexpr int maxParallel = 8;
        constexpr int rowHeight = 46;
        constexpr int statusWidth = 190;
        constexpr int optionsWidth = 340;

        /** Extensiones que se recogen al añadir una carpeta entera. */
        const std::set<juce::String>& mediaExtensions()
        {
            static const std::set<juce::String> ext {
                ".wav", ".wave", ".w64", ".rf64", ".bwf", ".aif", ".aiff", ".aifc", ".flac", ".mp3", ".mp2",
                ".m4a", ".m4b", ".aac", ".alac", ".ogg", ".oga", ".opus", ".wma", ".wv", ".ape", ".ac3",
                ".eac3", ".dts", ".mka", ".mpc", ".tta", ".caf", ".amr", ".au", ".snd", ".spx", ".raw",
                ".pcm", ".mp4", ".m4v", ".mov", ".mkv", ".webm", ".avi", ".flv", ".3gp", ".wmv", ".mpg",
                ".mpeg", ".ts", ".vob"
            };
            return ext;
        }

        juce::String sampleRateText (int rate)
        {
            if (rate % 1000 == 0)
                return juce::String (rate / 1000) + " kHz";
            return juce::String (rate / 1000.0, 1).replaceCharacter ('.', ',') + " kHz";
        }

        juce::String fromStd (const std::string& s)
        {
            return juce::String::fromUTF8 (s.c_str());
        }
    }

    static juce::File lastFolderOr (const juce::PropertiesFile& settings, const char* key);

    // =========================================================================
    // Panel de opciones
    // =========================================================================
    ConverterComponent::OptionsPanel::OptionsPanel()
    {
        ui::styleSectionHeader (outputHeader, "Salida");
        ui::styleCaption (formatCaption, "Formato");
        ui::styleCaption (qualityCaption, "Calidad");
        ui::styleCaption (rateCaption, "Frecuencia");
        ui::styleCaption (channelsCaption, "Canales");
        ui::styleCaption (coverCaption, ui::utf8 ("Etiquetas y carátula"));
        coverPathLabel.setFont (ui::makeFont (12.5f));
        coverPathLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        coverPathLabel.setMinimumHorizontalScale (0.7f);

        ui::styleSectionHeader (destHeader, "Destino");
        ui::styleCaption (destCaption, "Guardar en");
        ui::styleCaption (conflictCaption, "Si ya existe");
        ui::styleCaption (parallelCaption, "Conversiones a la vez");

        ui::styleSectionHeader (rawHeader, "Entrada RAW (.raw / .pcm)");
        ui::styleCaption (rawFormatCaption, "Formato de muestra");
        ui::styleCaption (rawRateCaption, "Frecuencia");
        ui::styleCaption (rawChannelsCaption, "Canales");

        destPathLabel.setFont (ui::makeFont (12.5f));
        destPathLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        destPathLabel.setMinimumHorizontalScale (0.7f);

        chooseDestButton.setButtonText (ui::utf8 ("Elegir carpeta…"));

        for (auto* c : std::initializer_list<juce::Component*> {
                 &outputHeader, &formatCaption, &qualityCaption, &rateCaption, &channelsCaption, &coverCaption, &coverPathLabel, &coverBox,
                 &destHeader, &destCaption, &conflictCaption, &parallelCaption,
                 &rawHeader, &rawFormatCaption, &rawRateCaption, &rawChannelsCaption, &destPathLabel,
                 &formatBox, &qualityBox, &rateBox, &channelsBox, &destModeBox, &conflictBox, &parallelBox,
                 &rawFormatBox, &rawRateBox, &rawChannelsBox, &chooseDestButton })
            addAndMakeVisible (c);
    }

    int ConverterComponent::OptionsPanel::layout (int width, bool apply)
    {
        constexpr int pad = 26;
        constexpr int captionH = 20;
        constexpr int boxH = 30;
        constexpr int gap = 10;
        constexpr int headerH = 26;
        constexpr int column = 10;

        int y = 16;
        const int inner = width - 2 * pad;
        const int half = (inner - column) / 2;

        auto place = [apply] (juce::Component& c, int x, int top, int w, int h)
        {
            if (apply)
                c.setBounds (x, top, w, h);
        };

        auto header = [&] (juce::Label& label)
        {
            place (label, pad, y, inner, headerH);
            y += headerH + 4;
        };

        auto single = [&] (juce::Label& caption, juce::Component& box)
        {
            place (caption, pad, y, inner, captionH);
            place (box, pad, y + captionH, inner, boxH);
            y += captionH + boxH + gap;
        };

        auto pair = [&] (juce::Label& c1, juce::Component& b1, juce::Label& c2, juce::Component& b2)
        {
            place (c1, pad, y, half, captionH);
            place (b1, pad, y + captionH, half, boxH);
            place (c2, pad + half + column, y, half, captionH);
            place (b2, pad + half + column, y + captionH, half, boxH);
            y += captionH + boxH + gap;
        };

        header (outputHeader);
        single (formatCaption, formatBox);
        single (qualityCaption, qualityBox);
        pair (rateCaption, rateBox, channelsCaption, channelsBox);
        single (coverCaption, coverBox);
        if (coverPathLabel.isVisible())
        {
            place (coverPathLabel, pad, y - gap + 2, inner, captionH);
            y += captionH;
        }

        y += 6;
        header (destHeader);
        single (destCaption, destModeBox);
        if (chooseDestButton.isVisible())
        {
            place (chooseDestButton, pad, y, inner, boxH);
            y += boxH + 2;
            place (destPathLabel, pad, y, inner, captionH);
            y += captionH + gap;
        }
        pair (conflictCaption, conflictBox, parallelCaption, parallelBox);

        y += 6;
        header (rawHeader);
        single (rawFormatCaption, rawFormatBox);
        pair (rawRateCaption, rawRateBox, rawChannelsCaption, rawChannelsBox);

        return y + 14;
    }

    int ConverterComponent::OptionsPanel::preferredHeight()
    {
        return layout (juce::jmax (200, getWidth()), false);
    }

    void ConverterComponent::OptionsPanel::resized()
    {
        layout (getWidth(), true);
    }

    void ConverterComponent::OptionsPanel::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().toFloat().reduced (6.0f), true, 12.0f);

        // Separadores de latón entre secciones.
        for (auto* header : { &destHeader, &rawHeader })
        {
            const float y = static_cast<float> (header->getY()) - 6.0f;
            juce::ColourGradient line (ui::Colours::brassDark.withAlpha (0.0f), 20.0f, y,
                                       ui::Colours::brassDark.withAlpha (0.0f), static_cast<float> (getWidth()) - 20.0f, y, false);
            line.addColour (0.5, ui::Colours::brass.withAlpha (0.55f));
            g.setGradientFill (line);
            g.fillRect (20.0f, y, static_cast<float> (getWidth()) - 40.0f, 1.0f);
        }
    }

    // =========================================================================
    // Componente principal
    // =========================================================================
    ConverterComponent::ConverterComponent (juce::PropertiesFile& settingsFile)
        : settings (settingsFile)
    {
        probePool = std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions{}
                                                            .withThreadName ("AMT ffprobe")
                                                            .withNumberOfThreads (2));


        toolsLabel.setFont (ui::makeFont (13.0f));
        toolsLabel.setMinimumHorizontalScale (0.8f);
        addAndMakeVisible (toolsLabel);

        locateFfmpegButton.setButtonText (ui::utf8 ("Buscar FFmpeg…"));
        locateFfmpegButton.setTooltip (ui::utf8 ("Indica dónde está ffmpeg.exe (ffprobe.exe debe estar en la misma carpeta)."));
        locateFfmpegButton.onClick = [this] { chooseFfmpegFolder(); };
        addChildComponent (locateFfmpegButton);

        addFilesButton.setButtonText (ui::utf8 ("Añadir archivos…"));
        addFilesButton.setTooltip (ui::utf8 ("Añadir archivos de audio o vídeo"));
        addFilesButton.onClick = [this] { chooseFiles(); };
        addFolderButton.setButtonText (ui::utf8 ("Añadir carpeta…"));
        addFolderButton.setTooltip (ui::utf8 ("Añade todos los archivos de audio y vídeo de una carpeta y sus subcarpetas."));
        addFolderButton.onClick = [this] { chooseFolder(); };
        removeButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Quitar")));
        removeButton.setTooltip (ui::utf8 ("Quita de la lista los archivos seleccionados (tecla Supr). No borra nada del disco."));
        removeButton.onClick = [this] { removeSelected(); };
        clearButton.setButtonText (ui::utf8 ("Vaciar lista"));
        clearButton.setTooltip (ui::utf8 ("Vaciar la lista (no borra nada del disco)"));
        clearButton.onClick = [this] { clearList(); };

        convertButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Convertir")));
        ui::setPrimary (convertButton);
        convertButton.setIcon (ui::Icon::converter);
        cancelButton.setIcon (ui::Icon::stop);
        addFilesButton.setIcon (ui::Icon::plus);
        addFolderButton.setIcon (ui::Icon::folder);
        removeButton.setIcon (ui::Icon::remove);
        clearButton.setIcon (ui::Icon::trash);
        locateFfmpegButton.setIcon (ui::Icon::folder);
        convertButton.onClick = [this] { startConversion(); };
        cancelButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Cancelar")));
        cancelButton.onClick = [this] { cancelConversion(); };

        for (auto* b : { &addFilesButton, &addFolderButton, &removeButton, &clearButton, &convertButton, &cancelButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        list.setRowHeight (rowHeight);
        list.setMultipleSelectionEnabled (true);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.setOutlineThickness (0);
        addAndMakeVisible (list);

        emptyHint.setText (ui::utf8 ("Arrastra aquí archivos o carpetas de audio o vídeo,\no usa «Añadir archivos…»."),
                           juce::dontSendNotification);
        emptyHint.setFont (ui::makeFont (16.0f));
        emptyHint.setColour (juce::Label::textColourId, ui::Colours::textDim);
        emptyHint.setJustificationType (juce::Justification::centred);
        emptyHint.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (emptyHint);

        summaryLabel.setFont (ui::makeFont (13.5f));
        summaryLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        summaryLabel.setMinimumHorizontalScale (0.8f);
        addAndMakeVisible (summaryLabel);

        optionsViewport.setViewedComponent (&options, false);
        optionsViewport.setScrollBarsShown (true, false);
        addAndMakeVisible (optionsViewport);

        setupOptions();
        loadSettings();
        refreshTools();
        refreshControls();
        refreshSummary();
    }

    ConverterComponent::~ConverterComponent()
    {
        // Detiene ffmpeg/ffprobe en marcha y espera a los hilos. Los avisos pendientes
        // a la interfaz se descartan solos (usan SafePointer).
        convertRegistry.cancelAll();
        probeRegistry.cancelAll();

        if (convertPool != nullptr)
            convertPool->removeAllJobs (true, 15000);
        probePool->removeAllJobs (true, 15000);

        list.setModel (nullptr);
    }

    // -------------------------------------------------------------------------
    void ConverterComponent::setupOptions()
    {
        auto& o = options;

        for (size_t i = 0; i < convert::outputFormats().size(); ++i)
            o.formatBox.addItem (fromStd (convert::outputFormats()[i].name), static_cast<int> (i) + 1);
        o.formatBox.onChange = [this]
        {
            settings.setValue (Keys::format, convert::formatInfo (selectedFormat()).key);
            refreshQualityChoices();
        };

        o.qualityBox.onChange = [this]
        {
            if (options.qualityBox.getSelectedId() > 0)
                settings.setValue (Keys::qualityPrefix + juce::String (convert::formatInfo (selectedFormat()).key),
                                   options.qualityBox.getSelectedId() - 1);
        };

        const auto& rates = convert::sampleRateChoices();
        for (size_t i = 0; i < rates.size(); ++i)
            o.rateBox.addItem (rates[i] == 0 ? juce::String ("Original") : sampleRateText (rates[i]), static_cast<int> (i) + 1);
        o.rateBox.setTooltip (ui::utf8 ("MP3, AAC y Opus solo admiten algunas frecuencias: si eliges otra se usa la más cercana."));
        o.rateBox.onChange = [this]
        {
            const int index = options.rateBox.getSelectedId() - 1;
            if (index >= 0)
                settings.setValue (Keys::sampleRate, convert::sampleRateChoices()[static_cast<size_t> (index)]);
        };

        o.channelsBox.addItem ("Original", 1);
        o.channelsBox.addItem ("Mono", 2);
        o.channelsBox.addItem (ui::utf8 ("Estéreo"), 3);
        o.channelsBox.onChange = [this] { settings.setValue (Keys::channels, options.channelsBox.getSelectedId() - 1); };

        o.destModeBox.addItem (ui::utf8 ("La carpeta de cada original"), destSameFolder);
        o.destModeBox.addItem (ui::utf8 ("Una carpeta elegida"), destCustomFolder);
        o.destModeBox.onChange = [this]
        {
            settings.setValue (Keys::destMode, options.destModeBox.getSelectedId());
            refreshControls();
        };
        o.chooseDestButton.onClick = [this] { chooseDestination(); };

        o.coverBox.addItem (ui::utf8 ("Conservar las del original"), coverKeep);
        o.coverBox.addItem (ui::utf8 ("Original con esta carátula…"), coverImage);
        o.coverBox.addItem (ui::utf8 ("Original sin carátula"), coverNone);
        o.coverBox.setTooltip (ui::utf8 ("Las etiquetas (título, artista, álbum…) y la carátula del original pasan al archivo convertido. "
                                         "También se puede poner otra imagen a todos o quitarla. En RAW no hay etiquetas."));
        o.coverBox.onChange = [this]
        {
            const int mode = options.coverBox.getSelectedId();
            if (mode == coverImage)
            {
                chooser = std::make_unique<juce::FileChooser> (ui::utf8 ("Elige la carátula"), lastFolderOr (settings, Keys::lastFolder), "*.jpg;*.jpeg;*.png");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                      [safe = juce::Component::SafePointer<ConverterComponent> (this)] (const juce::FileChooser& fc)
                                      {
                                          if (safe == nullptr)
                                              return;
                                          tags::Picture p;
                                          const auto error = fc.getResult() == juce::File() ? ui::utf8 ("Cancelado.") : tags::loadPicture (fc.getResult(), p);
                                          if (error.isEmpty())
                                          {
                                              safe->settings.setValue (Keys::coverMode, coverImage);
                                              safe->settings.setValue (Keys::coverImage, fc.getResult().getFullPathName());
                                          }
                                          else if (error != ui::utf8 ("Cancelado."))
                                          {
                                              juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, juce::String::fromUTF8 (amt::i18n::tr ("Conversor")), error);
                                          }
                                          safe->loadSettings();
                                          safe->resized();
                                      });
                return;
            }
            settings.setValue (Keys::coverMode, mode);
            loadSettings();
            resized();
        };

        o.conflictBox.addItem (juce::String::fromUTF8 (amt::i18n::tr ("Renombrar")), conflictRename);
        o.conflictBox.setTooltip (ui::utf8 ("Renombrar añade (1), (2)… al nombre. Nunca se sobrescribe el archivo original."));
        o.conflictBox.addItem (juce::String::fromUTF8 (amt::i18n::tr ("Sobrescribir")), conflictOverwrite);
        o.conflictBox.addItem (juce::String::fromUTF8 (amt::i18n::tr ("Omitir")), conflictSkip);
        o.conflictBox.onChange = [this] { settings.setValue (Keys::conflict, options.conflictBox.getSelectedId()); };

        for (int n = 1; n <= maxParallel; ++n)
            o.parallelBox.addItem (juce::String (n), n);
        o.parallelBox.setTooltip (ui::utf8 ("Cuántos archivos se convierten a la vez. Más rápido en procesadores con varios núcleos."));
        o.parallelBox.onChange = [this] { settings.setValue (Keys::parallel, options.parallelBox.getSelectedId()); };

        for (size_t i = 0; i < convert::rawFormats().size(); ++i)
            o.rawFormatBox.addItem (fromStd (convert::rawFormats()[i].label), static_cast<int> (i) + 1);
        o.rawFormatBox.onChange = [this]
        {
            const int index = options.rawFormatBox.getSelectedId() - 1;
            if (index >= 0)
                settings.setValue (Keys::rawFormat, convert::rawFormats()[static_cast<size_t> (index)].key);
            refreshRawItems();
        };

        for (size_t i = 1; i < rates.size(); ++i)   // sin "Original"
            o.rawRateBox.addItem (sampleRateText (rates[i]), rates[i]);
        o.rawRateBox.onChange = [this]
        {
            settings.setValue (Keys::rawRate, options.rawRateBox.getSelectedId());
            refreshRawItems();
        };

        for (int ch = 1; ch <= convert::maxRawChannels; ++ch)
            o.rawChannelsBox.addItem (ch == 1 ? ui::utf8 ("1 (mono)") : ch == 2 ? ui::utf8 ("2 (estéreo)") : juce::String (ch), ch);
        o.rawChannelsBox.onChange = [this]
        {
            settings.setValue (Keys::rawChannels, options.rawChannelsBox.getSelectedId());
            refreshRawItems();
        };

        const auto rawTip = ui::utf8 ("Los archivos .raw y .pcm no tienen cabecera: indica aquí cómo están grabados.");
        o.rawFormatBox.setTooltip (rawTip);
        o.rawRateBox.setTooltip (rawTip);
        o.rawChannelsBox.setTooltip (rawTip);
    }

    void ConverterComponent::loadSettings()
    {
        auto& o = options;

        const auto format = convert::formatFromKey (settings.getValue (Keys::format, "mp3").toStdString())
                                .value_or (convert::OutputFormat::mp3);
        for (size_t i = 0; i < convert::outputFormats().size(); ++i)
            if (convert::outputFormats()[i].id == format)
                o.formatBox.setSelectedId (static_cast<int> (i) + 1, juce::dontSendNotification);
        refreshQualityChoices();

        const int rate = settings.getIntValue (Keys::sampleRate, 0);
        const auto& rates = convert::sampleRateChoices();
        int rateId = 1;
        for (size_t i = 0; i < rates.size(); ++i)
            if (rates[i] == rate)
                rateId = static_cast<int> (i) + 1;
        o.rateBox.setSelectedId (rateId, juce::dontSendNotification);

        o.channelsBox.setSelectedId (juce::jlimit (0, 2, settings.getIntValue (Keys::channels, 0)) + 1, juce::dontSendNotification);

        const int coverMode = juce::jlimit (coverKeep, coverNone, settings.getIntValue (Keys::coverMode, coverKeep));
        const auto coverFile = fileFromPath (settings.getValue (Keys::coverImage));
        const bool coverValid = coverMode != coverImage || coverFile.existsAsFile();
        o.coverBox.setSelectedId (coverValid ? coverMode : coverKeep, juce::dontSendNotification);
        o.coverPathLabel.setText (coverValid && coverMode == coverImage ? coverFile.getFileName() : juce::String(), juce::dontSendNotification);
        o.coverPathLabel.setVisible (coverValid && coverMode == coverImage);

        const int destMode = settings.getIntValue (Keys::destMode, destSameFolder);
        o.destModeBox.setSelectedId (destMode == destCustomFolder ? destCustomFolder : destSameFolder, juce::dontSendNotification);
        const auto savedDest = settings.getValue (Keys::destFolder);
        destinationFolder = fileFromPath (savedDest);

        o.conflictBox.setSelectedId (juce::jlimit (conflictRename, conflictSkip, settings.getIntValue (Keys::conflict, conflictRename)),
                                     juce::dontSendNotification);

        const int defaultParallel = juce::jlimit (1, 4, juce::SystemStats::getNumCpus() / 2);
        o.parallelBox.setSelectedId (juce::jlimit (1, maxParallel, settings.getIntValue (Keys::parallel, defaultParallel)),
                                     juce::dontSendNotification);

        const auto rawFormat = convert::rawFormatFromKey (settings.getValue (Keys::rawFormat, "s16le").toStdString())
                                   .value_or (convert::RawSampleFormat::s16le);
        for (size_t i = 0; i < convert::rawFormats().size(); ++i)
            if (convert::rawFormats()[i].id == rawFormat)
                o.rawFormatBox.setSelectedId (static_cast<int> (i) + 1, juce::dontSendNotification);

        const int rawRate = settings.getIntValue (Keys::rawRate, 44100);
        o.rawRateBox.setSelectedId (o.rawRateBox.indexOfItemId (rawRate) >= 0 ? rawRate : 44100, juce::dontSendNotification);
        o.rawChannelsBox.setSelectedId (juce::jlimit (1, convert::maxRawChannels, settings.getIntValue (Keys::rawChannels, 2)),
                                        juce::dontSendNotification);
    }

    void ConverterComponent::refreshQualityChoices()
    {
        const auto format = selectedFormat();
        const auto labels = convert::qualityLabels (format);

        options.qualityBox.clear (juce::dontSendNotification);
        for (size_t i = 0; i < labels.size(); ++i)
            options.qualityBox.addItem (fromStd (labels[i]), static_cast<int> (i) + 1);

        int quality = settings.getIntValue (Keys::qualityPrefix + juce::String (convert::formatInfo (format).key),
                                            convert::defaultQuality (format));
        if (quality < 0 || quality >= static_cast<int> (labels.size()))
            quality = convert::defaultQuality (format);

        options.qualityBox.setSelectedId (quality + 1, juce::dontSendNotification);
        options.qualityCaption.setText (format == convert::OutputFormat::raw ? ui::utf8 ("Formato de muestra")
                                                                             : juce::String::fromUTF8 (amt::i18n::tr ("Calidad")),
                                        juce::dontSendNotification);
    }

    void ConverterComponent::refreshRawItems()
    {
        const auto spec = currentRawSpec();
        for (auto& item : items)
        {
            if (! item.raw)
                continue;
            item.info.durationSeconds = convert::rawDurationSeconds (static_cast<std::uint64_t> (item.source.getSize()), spec);
            item.info.sampleRate = spec.sampleRate;
            item.info.channels = spec.channels;
        }
        list.repaint();
    }

    void ConverterComponent::refreshTools()
    {
        const auto saved = settings.getValue (Keys::ffmpegFolder);
        tools = converter::locateTools (fileFromPath (saved));

        if (tools.isValid())
        {
            toolsLabel.setText ("FFmpeg: " + tools.ffmpeg.getParentDirectory().getFullPathName(), juce::dontSendNotification);
            toolsLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
            locateFfmpegButton.setVisible (false);

            for (auto& item : items)
                if (item.state == State::probing && ! item.probeStarted)
                    startProbe (item);
        }
        else
        {
            toolsLabel.setText (ui::utf8 ("No se encuentra FFmpeg. Se instala con el programa en la carpeta «ffmpeg»; "
                                          "si falta, indica dónde está con «Buscar FFmpeg…»."),
                                juce::dontSendNotification);
            toolsLabel.setColour (juce::Label::textColourId, ui::Colours::warning);
            locateFfmpegButton.setVisible (true);
        }

        refreshControls();
        resized();
    }

    void ConverterComponent::refreshControls()
    {
        const bool busy = isBusy();
        const bool hasItems = ! items.empty();

        addFilesButton.setEnabled (! busy);
        addFolderButton.setEnabled (! busy);
        removeButton.setEnabled (! busy && list.getNumSelectedRows() > 0);
        clearButton.setEnabled (! busy && hasItems);

        bool anyConvertible = false;
        for (const auto& item : items)
            anyConvertible = anyConvertible || (item.state != State::probing && item.state != State::noAudio
                                                && item.state != State::invalid);

        convertButton.setEnabled (! busy && tools.isValid() && anyConvertible && ! anyProbing());
        cancelButton.setEnabled (busy && ! convertRegistry.isCancelled());
        cancelButton.setVisible (busy);

        const bool custom = ! useSourceFolder();
        options.chooseDestButton.setVisible (custom);
        options.destPathLabel.setVisible (custom);
        options.destPathLabel.setText (destinationFolder == juce::File() ? ui::utf8 ("(ninguna carpeta elegida)")
                                                                         : destinationFolder.getFullPathName(),
                                       juce::dontSendNotification);
        options.destPathLabel.setTooltip (destinationFolder.getFullPathName());

        options.setEnabled (! busy);
        emptyHint.setVisible (! hasItems);

        if (! getLocalBounds().isEmpty())
            resized();   // el panel cambia de altura al mostrar u ocultar la carpeta de destino
    }

    void ConverterComponent::refreshSummary()
    {
        juce::String text;

        if (running)
        {
            int done = 0, failed = 0, total = 0;
            for (const auto& item : items)
            {
                if (item.state == State::queued || item.state == State::converting)
                    ++total;
                else if (item.state == State::done)
                {
                    ++done;
                    ++total;
                }
                else if (item.state == State::failed)
                {
                    ++failed;
                    ++total;
                }
            }

            text = convertRegistry.isCancelled() ? ui::utf8 ("Cancelando…")
                                                 : juce::String::fromUTF8 (amt::i18n::tr ("Convirtiendo: ")) + juce::String (done + failed) + juce::String::fromUTF8 (amt::i18n::tr (" de ")) + juce::String (total);
            if (failed > 0)
                text << ui::utf8 ("  ·  ") << failed << (failed == 1 ? juce::String::fromUTF8 (amt::i18n::tr (" con error")) : juce::String::fromUTF8 (amt::i18n::tr (" con errores")));
        }
        else
        {
            const auto count = static_cast<int> (items.size());
            text = count == 0 ? juce::String() : juce::String (count) + (count == 1 ? juce::String::fromUTF8 (amt::i18n::tr (" archivo")) : juce::String::fromUTF8 (amt::i18n::tr (" archivos")));
            if (anyProbing())
                text << ui::utf8 ("  ·  analizando…");
            if (lastBatchSummary.isNotEmpty())
                text << (text.isEmpty() ? juce::String() : ui::utf8 ("  ·  ")) << lastBatchSummary;
        }

        summaryLabel.setText (text, juce::dontSendNotification);
    }

    // -------------------------------------------------------------------------
    convert::OutputFormat ConverterComponent::selectedFormat() const
    {
        const int index = options.formatBox.getSelectedId() - 1;
        const auto& formats = convert::outputFormats();
        return index >= 0 && index < static_cast<int> (formats.size()) ? formats[static_cast<size_t> (index)].id
                                                                       : convert::OutputFormat::mp3;
    }

    convert::ConversionSettings ConverterComponent::currentSettings() const
    {
        convert::ConversionSettings s;
        s.format = selectedFormat();
        s.quality = juce::jmax (0, options.qualityBox.getSelectedId() - 1);

        const int rateIndex = options.rateBox.getSelectedId() - 1;
        const auto& rates = convert::sampleRateChoices();
        s.sampleRate = rateIndex >= 0 && rateIndex < static_cast<int> (rates.size()) ? rates[static_cast<size_t> (rateIndex)] : 0;
        s.channels = juce::jlimit (0, 2, options.channelsBox.getSelectedId() - 1);
        return s;
    }

    convert::RawInputSpec ConverterComponent::currentRawSpec() const
    {
        convert::RawInputSpec spec;
        const int index = options.rawFormatBox.getSelectedId() - 1;
        const auto& formats = convert::rawFormats();
        spec.format = index >= 0 && index < static_cast<int> (formats.size()) ? formats[static_cast<size_t> (index)].id
                                                                              : convert::RawSampleFormat::s16le;
        spec.sampleRate = options.rawRateBox.getSelectedId() > 0 ? options.rawRateBox.getSelectedId() : 44100;
        spec.channels = juce::jlimit (1, convert::maxRawChannels, options.rawChannelsBox.getSelectedId());
        return spec;
    }

    convert::ConflictPolicy ConverterComponent::currentPolicy() const
    {
        switch (options.conflictBox.getSelectedId())
        {
            case conflictOverwrite: return convert::ConflictPolicy::overwrite;
            case conflictSkip:      return convert::ConflictPolicy::skip;
            default:                return convert::ConflictPolicy::rename;
        }
    }

    bool ConverterComponent::useSourceFolder() const
    {
        return options.destModeBox.getSelectedId() != destCustomFolder;
    }

    int ConverterComponent::currentParallelism() const
    {
        return juce::jlimit (1, maxParallel, options.parallelBox.getSelectedId());
    }

    ConverterComponent::Item* ConverterComponent::findItem (juce::int64 id)
    {
        for (auto& item : items)
            if (item.id == id)
                return &item;
        return nullptr;
    }

    int ConverterComponent::rowOf (juce::int64 id) const
    {
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].id == id)
                return static_cast<int> (i);
        return -1;
    }

    bool ConverterComponent::anyProbing() const
    {
        for (const auto& item : items)
            if (item.state == State::probing)
                return true;
        return false;
    }

    // -------------------------------------------------------------------------
    // Lista de archivos
    // -------------------------------------------------------------------------
    void ConverterComponent::addPaths (const juce::StringArray& paths)
    {
        if (isBusy())
            return;

        const auto before = items.size();
        bool truncated = false;

        for (const auto& path : paths)
        {
            const auto f = fileFromPath (path);
            if (f == juce::File())
                continue;

            if (f.isDirectory())
            {
                for (const auto& entry : juce::RangedDirectoryIterator (f, true, "*", juce::File::findFiles))
                {
                    if (static_cast<int> (items.size()) >= maxItems)
                    {
                        truncated = true;
                        break;
                    }
                    const auto file = entry.getFile();
                    if (mediaExtensions().count (file.getFileExtension().toLowerCase()) > 0)
                        addFile (file);
                }
            }
            else if (f.existsAsFile())
            {
                if (static_cast<int> (items.size()) >= maxItems)
                    truncated = true;
                else
                    addFile (f);
            }
        }

        if (items.size() != before)
            settings.setValue (Keys::lastFolder, fileFromPath (paths[0]).getParentDirectory().getFullPathName());

        list.updateContent();
        list.repaint();
        refreshControls();
        refreshSummary();

        if (truncated)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, juce::String::fromUTF8 (amt::i18n::tr ("Conversor")),
                                                    ui::utf8 ("La lista admite como máximo ") + juce::String (maxItems)
                                                        + ui::utf8 (" archivos. Convierte estos y añade el resto después."));
    }

    void ConverterComponent::addFile (const juce::File& file)
    {
        for (const auto& item : items)
            if (item.source == file)
                return;   // ya está en la lista

        // Restos de conversiones interrumpidas: no son audio.
        if (file.getFileExtension().equalsIgnoreCase (".amtpart"))
            return;

        Item item;
        item.id = nextId++;
        item.source = file;
        item.raw = convert::isRawInputExtension (file.getFileExtension().toStdString());

        if (item.raw)
        {
            const auto spec = currentRawSpec();
            item.state = State::ready;
            item.info.hasAudio = true;
            item.info.codec = "raw";
            item.info.sampleRate = spec.sampleRate;
            item.info.channels = spec.channels;
            item.info.durationSeconds = convert::rawDurationSeconds (static_cast<std::uint64_t> (file.getSize()), spec);
            items.push_back (item);
        }
        else
        {
            item.state = State::probing;
            items.push_back (item);
            if (tools.isValid())
                startProbe (items.back());
        }
    }

    void ConverterComponent::startProbe (const Item& item)
    {
        auto* target = findItem (item.id);
        if (target == nullptr)
            return;
        target->probeStarted = true;

        const auto id = item.id;
        const auto file = item.source;
        const auto ffprobe = tools.ffprobe;
        const juce::Component::SafePointer<ConverterComponent> safe (this);

        probePool->addJob ([this, safe, id, file, ffprobe]
        {
            // probeRegistry vive mientras el componente exista: el destructor espera a este hilo.
            const auto outcome = converter::runProbe (ffprobe, file, probeRegistry);
            juce::MessageManager::callAsync ([safe, id, outcome]
            {
                if (auto* c = safe.getComponent())
                    c->onProbeFinished (id, outcome);
            });
        });
    }

    void ConverterComponent::onProbeFinished (juce::int64 id, const converter::ProbeOutcome& outcome)
    {
        auto* item = findItem (id);
        if (item == nullptr || item->state != State::probing)
            return;

        if (! outcome.ok)
        {
            item->state = State::invalid;
            item->message = outcome.error;
        }
        else if (! outcome.info.hasAudio)
        {
            item->state = State::noAudio;
            item->info = outcome.info;
            item->message = juce::String::fromUTF8 (amt::i18n::tr ("No contiene audio."));
        }
        else
        {
            item->state = State::ready;
            item->info = outcome.info;
        }

        list.repaintRow (rowOf (id));
        refreshControls();
        refreshSummary();
    }

    void ConverterComponent::removeSelected()
    {
        if (isBusy())
            return;

        const auto selected = list.getSelectedRows();
        for (int i = selected.size(); --i >= 0;)
        {
            const int row = selected[i];
            if (row >= 0 && row < static_cast<int> (items.size()))
                items.erase (items.begin() + row);
        }

        list.deselectAllRows();
        list.updateContent();
        list.repaint();
        refreshControls();
        refreshSummary();
    }

    void ConverterComponent::clearList()
    {
        if (isBusy())
            return;

        items.clear();
        lastBatchSummary.clear();
        list.deselectAllRows();
        list.updateContent();
        list.repaint();
        refreshControls();
        refreshSummary();
    }

    static juce::File lastFolderOr (const juce::PropertiesFile& settings, const char* key)
    {
        const auto saved = settings.getValue (key);
        if (const auto folder = fileFromPath (saved); folder.isDirectory())
            return folder;
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    }

    void ConverterComponent::chooseFiles()
    {
        chooser = std::make_unique<juce::FileChooser> (ui::utf8 ("Añadir archivos"), lastFolderOr (settings, Keys::lastFolder), "*");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& fc)
                              {
                                  juce::StringArray paths;
                                  for (const auto& f : fc.getResults())
                                      paths.add (f.getFullPathName());
                                  if (! paths.isEmpty())
                                      addPaths (paths);
                              });
    }

    void ConverterComponent::chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser> (ui::utf8 ("Añadir carpeta"), lastFolderOr (settings, Keys::lastFolder));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto folder = fc.getResult();
                                  if (folder.isDirectory())
                                      addPaths (juce::StringArray (folder.getFullPathName()));
                              });
    }

    void ConverterComponent::chooseDestination()
    {
        const auto start = destinationFolder.isDirectory() ? destinationFolder
                                                           : lastFolderOr (settings, Keys::lastFolder);
        chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 (amt::i18n::tr ("Carpeta de destino")), start);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto folder = fc.getResult();
                                  if (! folder.isDirectory())
                                      return;
                                  destinationFolder = folder;
                                  settings.setValue (Keys::destFolder, folder.getFullPathName());
                                  refreshControls();
                              });
    }

    void ConverterComponent::chooseFfmpegFolder()
    {
        chooser = std::make_unique<juce::FileChooser> (ui::utf8 ("Selecciona ffmpeg"),
                                                       juce::File::getSpecialLocation (juce::File::userHomeDirectory),
                                                       converter::executableName ("ffmpeg"));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
                              {
                                  const auto file = fc.getResult();
                                  if (! file.existsAsFile())
                                      return;

                                  const auto folder = file.getParentDirectory();
                                  if (! converter::toolsInFolder (folder).isValid())
                                  {
                                      juce::AlertWindow::showMessageBoxAsync (
                                          juce::MessageBoxIconType::WarningIcon, "FFmpeg",
                                          ui::utf8 ("En esa carpeta tienen que estar ffmpeg y ffprobe."));
                                      return;
                                  }

                                  settings.setValue (Keys::ffmpegFolder, folder.getFullPathName());
                                  refreshTools();
                              });
    }

    // -------------------------------------------------------------------------
    // Conversión
    // -------------------------------------------------------------------------
    void ConverterComponent::startConversion()
    {
        if (isBusy() || anyProbing())
            return;

        if (! tools.isValid())
        {
            refreshTools();
            return;
        }

        if (! useSourceFolder())
        {
            if (destinationFolder == juce::File())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, juce::String::fromUTF8 (amt::i18n::tr ("Conversor")),
                                                        ui::utf8 ("Elige primero la carpeta de destino."));
                return;
            }
            if (! destinationFolder.createDirectory())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, juce::String::fromUTF8 (amt::i18n::tr ("Conversor")),
                                                        "No se puede crear la carpeta de destino:\n"
                                                            + destinationFolder.getFullPathName());
                return;
            }
        }

        // Etiquetas y carátula: se lee la imagen una vez para todo el lote
        const int coverMode = options.coverBox.getSelectedId();
        auto coverPicture = std::make_shared<tags::Picture>();
        if (coverMode == coverImage)
        {
            if (const auto error = tags::loadPicture (fileFromPath (settings.getValue (Keys::coverImage)), *coverPicture); error.isNotEmpty())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, juce::String::fromUTF8 (amt::i18n::tr ("Conversor")), ui::utf8 ("Carátula: ") + error);
                return;
            }
        }

        const auto conversion = currentSettings();
        const auto rawSpec = currentRawSpec();
        const auto policy = currentPolicy();
        const auto& format = convert::formatInfo (conversion.format);
        const juce::String extension (format.extension);

        // Pool de conversión: se recrea si cambió el número de conversiones a la vez.
        const int parallel = currentParallelism();
        if (convertPool == nullptr || convertPoolSize != parallel)
        {
            convertPool = std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions{}
                                                                  .withThreadName ("AMT ffmpeg")
                                                                  .withNumberOfThreads (parallel));
            convertPoolSize = parallel;
        }

        convertRegistry.reset();
        lastBatchSummary.clear();

        juce::Array<juce::File> reserved;
        std::vector<converter::ConversionRequest> requests;
        std::vector<juce::int64> requestIds;

        for (auto& item : items)
        {
            if (item.state == State::probing || item.state == State::noAudio || item.state == State::invalid)
                continue;

            item.progress = -1.0;
            item.processedSeconds = 0.0;
            item.message.clear();
            item.output = juce::File();

            const auto folder = useSourceFolder() ? item.source.getParentDirectory() : destinationFolder;
            const auto stem = item.source.getFileNameWithoutExtension();

            const auto naming = convert::chooseOutputName (
                stem.toStdString(), extension.toStdString(), policy,
                [&folder] (const std::string& name) { return folder.getChildFile (juce::String::fromUTF8 (name.c_str())).exists(); },
                [&folder, &reserved, &item] (const std::string& name)
                {
                    const auto f = folder.getChildFile (juce::String::fromUTF8 (name.c_str()));
                    return f == item.source || reserved.contains (f);
                });

            if (naming.kind == convert::NamingResult::Kind::skip)
            {
                item.state = State::skipped;
                item.message = juce::String::fromUTF8 (amt::i18n::tr ("Ya existe ")) + fromStd (naming.fileName) + ".";
                continue;
            }
            if (naming.kind == convert::NamingResult::Kind::failed)
            {
                item.state = State::failed;
                item.message = ui::utf8 ("No se encontró un nombre libre en ") + folder.getFullPathName() + ".";
                continue;
            }

            item.output = folder.getChildFile (fromStd (naming.fileName));
            reserved.add (item.output);
            item.state = State::queued;

            converter::ConversionRequest request;
            request.ffmpeg = tools.ffmpeg;
            request.input = item.source;
            request.output = item.output;
            request.settings = conversion;
            if (item.raw)
                request.rawInput = rawSpec;
            request.durationSeconds = item.info.durationSeconds;

            requests.push_back (request);
            requestIds.push_back (item.id);
        }

        list.repaint();

        if (requests.empty())
        {
            lastBatchSummary = juce::String::fromUTF8 (amt::i18n::tr ("No hay nada que convertir."));
            refreshControls();
            refreshSummary();
            return;
        }

        running = true;
        remainingInBatch = static_cast<int> (requests.size());
        batchStartMs = juce::Time::getMillisecondCounter();

        const juce::Component::SafePointer<ConverterComponent> safe (this);

        for (size_t i = 0; i < requests.size(); ++i)
        {
            const auto id = requestIds[i];
            const auto request = requests[i];

            convertPool->addJob ([this, safe, id, request, coverMode, coverPicture]
            {
                juce::MessageManager::callAsync ([safe, id]
                {
                    if (auto* c = safe.getComponent())
                        c->onConversionStarted (id);
                });

                // convertRegistry vive mientras el componente exista: el destructor espera a este hilo.
                auto outcome = converter::runConversion (request, convertRegistry,
                    [safe, id] (double fraction, double seconds)
                    {
                        juce::MessageManager::callAsync ([safe, id, fraction, seconds]
                        {
                            if (auto* c = safe.getComponent())
                                c->onConversionProgress (id, fraction, seconds);
                        });
                    });

                // Etiquetas y carátula del original (FFmpeg solo copia el texto) o la imagen elegida
                if (outcome.result == converter::ConversionOutcome::Result::done && tags::isSupported (request.output))
                {
                    const auto tagError = tags::copy (request.input, request.output,
                                                      coverMode == coverImage ? coverPicture.get() : nullptr, coverMode == coverNone);
                    if (tagError.isNotEmpty())
                        outcome.message = ui::utf8 ("Convertido, pero sin etiquetas: ") + tagError;
                }

                juce::MessageManager::callAsync ([safe, id, outcome]
                {
                    if (auto* c = safe.getComponent())
                        c->onConversionFinished (id, outcome);
                });
            });
        }

        refreshControls();
        refreshSummary();
    }

    void ConverterComponent::cancelConversion()
    {
        if (! isBusy())
            return;

        convertRegistry.cancelAll();
        refreshControls();
        refreshSummary();
    }

    void ConverterComponent::onConversionStarted (juce::int64 id)
    {
        if (auto* item = findItem (id); item != nullptr && item->state == State::queued && ! convertRegistry.isCancelled())
        {
            item->state = State::converting;
            item->progress = item->info.durationSeconds > 0.0 ? 0.0 : -1.0;
            list.repaintRow (rowOf (id));
        }
    }

    void ConverterComponent::onConversionProgress (juce::int64 id, double fraction, double seconds)
    {
        if (auto* item = findItem (id); item != nullptr && item->state == State::converting)
        {
            item->progress = fraction;
            item->processedSeconds = juce::jmax (0.0, seconds);
            list.repaintRow (rowOf (id));
        }
    }

    void ConverterComponent::onConversionFinished (juce::int64 id, const converter::ConversionOutcome& outcome)
    {
        using Result = converter::ConversionOutcome::Result;

        if (auto* item = findItem (id))
        {
            switch (outcome.result)
            {
                case Result::done:
                    item->state = State::done;
                    item->progress = 1.0;
                    item->message = outcome.message;      // aviso de las etiquetas, si lo hay
                    break;
                case Result::failed:
                    item->state = State::failed;
                    item->message = outcome.message;
                    break;
                case Result::cancelled:
                    item->state = State::cancelled;
                    item->message.clear();
                    break;
            }
            list.repaintRow (rowOf (id));
        }

        if (--remainingInBatch <= 0)
        {
            running = false;
            remainingInBatch = 0;

            int done = 0, failed = 0, skipped = 0, cancelled = 0;
            for (const auto& item : items)
            {
                done      += item.state == State::done ? 1 : 0;
                failed    += item.state == State::failed ? 1 : 0;
                skipped   += item.state == State::skipped ? 1 : 0;
                cancelled += item.state == State::cancelled ? 1 : 0;
            }

            const double elapsed = (juce::Time::getMillisecondCounter() - batchStartMs) / 1000.0;
            lastBatchSummary = (cancelled > 0 ? ui::utf8 ("Cancelado tras ") : ui::utf8 ("Terminado en "))
                             + formatDuration (elapsed) + ": " + juce::String (done)
                             + (done == 1 ? juce::String::fromUTF8 (amt::i18n::tr (" convertido")) : juce::String::fromUTF8 (amt::i18n::tr (" convertidos")));
            if (failed > 0)
                lastBatchSummary << ", " << failed << (failed == 1 ? juce::String::fromUTF8 (amt::i18n::tr (" con error")) : juce::String::fromUTF8 (amt::i18n::tr (" con errores")));
            if (skipped > 0)
                lastBatchSummary << ", " << skipped << (skipped == 1 ? juce::String::fromUTF8 (amt::i18n::tr (" omitido")) : juce::String::fromUTF8 (amt::i18n::tr (" omitidos")));
        }

        refreshControls();
        refreshSummary();
    }

    // -------------------------------------------------------------------------
    // ListBoxModel
    // -------------------------------------------------------------------------
    int ConverterComponent::getNumRows()
    {
        return static_cast<int> (items.size());
    }

    juce::String ConverterComponent::formatDuration (double seconds)
    {
        if (seconds < 0.0)
            return {};

        const auto total = static_cast<int> (seconds + 0.5);
        const int h = total / 3600;
        const int m = (total / 60) % 60;
        const int s = total % 60;

        if (h > 0)
            return juce::String (h) + ":" + juce::String (m).paddedLeft ('0', 2) + ":" + juce::String (s).paddedLeft ('0', 2);
        if (total < 60 && seconds < 10.0)
            return juce::String (seconds, 1).replaceCharacter ('.', ',') + " s";
        return juce::String (m) + ":" + juce::String (s).paddedLeft ('0', 2);
    }

    juce::String ConverterComponent::channelsText (int channels)
    {
        if (channels == 1) return "mono";
        if (channels == 2) return ui::utf8 ("estéreo");
        if (channels <= 0) return {};
        return juce::String (channels) + juce::String::fromUTF8 (amt::i18n::tr (" canales"));
    }

    juce::String ConverterComponent::describeInfo (const Item& item) const
    {
        if (item.state == State::probing)
            return tools.isValid() ? ui::utf8 ("Analizando…") : ui::utf8 ("Esperando a FFmpeg…");

        if (item.state == State::invalid || item.state == State::noAudio)
            return item.message;

        juce::StringArray parts;

        if (item.raw)
        {
            const auto spec = currentRawSpec();
            parts.add ("RAW " + fromStd (convert::rawFormatInfo (spec.format).key));
        }
        else
        {
            auto codec = fromStd (item.info.codec);
            if (codec.startsWithIgnoreCase ("pcm_"))
                codec = "PCM " + codec.substring (4);
            parts.add (codec.toUpperCase());
        }

        if (item.info.sampleRate > 0)
            parts.add (sampleRateText (item.info.sampleRate));
        if (item.info.channels > 0)
            parts.add (channelsText (item.info.channels));
        if (item.info.durationSeconds >= 0.0)
            parts.add (formatDuration (item.info.durationSeconds));

        auto text = parts.joinIntoString (ui::utf8 ("  ·  "));

        if (item.state == State::done && item.output != juce::File())
            text << ui::utf8 ("  →  ") << item.output.getFileName();
        else if ((item.state == State::failed || item.state == State::skipped) && item.message.isNotEmpty())
            text << ui::utf8 ("  —  ") << item.message.upToFirstOccurrenceOf ("\n", false, false);

        return text;
    }

    void ConverterComponent::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
    {
        if (row < 0 || row >= static_cast<int> (items.size()))
            return;

        const auto& item = items[static_cast<size_t> (row)];
        auto bounds = juce::Rectangle<int> (0, 0, width, height);

        if (selected)
        {
            g.setColour (ui::Colours::brass.withAlpha (0.16f));
            g.fillRect (bounds);
            g.setColour (ui::Colours::amber);
            g.fillRect (0, 6, 3, height - 12);
        }
        else if (row % 2 == 1)
        {
            g.setColour (juce::Colours::white.withAlpha (0.018f));
            g.fillRect (bounds);
        }

        g.setColour (ui::Colours::brassDark.withAlpha (0.25f));
        g.fillRect (10, height - 1, width - 20, 1);

        auto content = bounds.reduced (12, 5);
        auto status = content.removeFromRight (statusWidth);
        content.removeFromRight (12);

        g.setColour (ui::Colours::text);
        g.setFont (ui::makeFont (15.0f));
        g.drawFittedText (item.source.getFileName(), content.removeFromTop (20), juce::Justification::centredLeft, 1, 0.8f);

        const bool problem = item.state == State::failed || item.state == State::invalid || item.state == State::noAudio;
        g.setColour (problem ? ui::Colours::bad.withAlpha (0.85f) : ui::Colours::textDim);
        g.setFont (ui::makeFont (12.5f));
        g.drawFittedText (describeInfo (item), content, juce::Justification::centredLeft, 1, 0.8f);

        // --- Estado ----------------------------------------------------------
        juce::String text;
        juce::Colour colour = ui::Colours::textDim;

        switch (item.state)
        {
            case State::probing:    text = ui::utf8 ("Analizando…"); break;
            case State::ready:      text = juce::String::fromUTF8 (amt::i18n::tr ("Pendiente")); break;
            case State::noAudio:    text = juce::String::fromUTF8 (amt::i18n::tr ("Sin audio")); colour = ui::Colours::warning; break;
            case State::invalid:    text = juce::String::fromUTF8 (amt::i18n::tr ("No compatible")); colour = ui::Colours::bad; break;
            case State::queued:     text = juce::String::fromUTF8 (amt::i18n::tr ("En cola")); break;
            case State::done:       text = juce::String::fromUTF8 (amt::i18n::tr ("Hecho")); colour = ui::Colours::good; break;
            case State::failed:     text = "Error"; colour = ui::Colours::bad; break;
            case State::skipped:    text = juce::String::fromUTF8 (amt::i18n::tr ("Omitido")); colour = ui::Colours::warning; break;
            case State::cancelled:  text = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado")); break;
            case State::converting: break;
        }

        if (item.state == State::converting)
        {
            auto barArea = status.withSizeKeepingCentre (status.getWidth(), 9).translated (0, 9).toFloat();
            ui::drawRecess (g, barArea, 4.5f);
            g.setFont (ui::makeFont (13.0f));
            g.setColour (ui::Colours::text);

            if (item.progress >= 0.0)
            {
                juce::Path fill;
                fill.addRoundedRectangle (barArea.reduced (1.0f).withWidth (juce::jmax (7.0f, (barArea.getWidth() - 2.0f) * static_cast<float> (item.progress))), 3.5f);
                juce::DropShadow (ui::Colours::amber.withAlpha (0.55f), 8, {}).drawForPath (g, fill);
                g.setGradientFill (juce::ColourGradient (ui::Colours::amberDeep, barArea.getX(), 0.0f,
                                                         ui::Colours::amber, barArea.getRight(), 0.0f, false));
                g.fillPath (fill);
                g.setColour (ui::Colours::amber);
                g.setFont (ui::displayFont (16.0f));
                g.drawText (juce::String (juce::roundToInt (item.progress * 100.0)) + " %",
                            status.withTrimmedBottom (height / 2 - 2), juce::Justification::centredRight);
            }
            else
            {
                g.drawText (ui::utf8 ("Convirtiendo ") + formatDuration (item.processedSeconds),
                            status.withTrimmedBottom (height / 2 - 2), juce::Justification::centredRight);
            }
        }
        else
        {
            g.setColour (colour);
            g.setFont (ui::makeFont (14.0f, item.state == State::done || item.state == State::failed));
            g.drawText (text, status, juce::Justification::centredRight);
        }
    }

    void ConverterComponent::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
    {
        if (row < 0 || row >= static_cast<int> (items.size()))
            return;

        const auto& item = items[static_cast<size_t> (row)];
        if (item.state == State::done && item.output.existsAsFile())
            item.output.revealToUser();
        else
            item.source.revealToUser();
    }

    void ConverterComponent::selectedRowsChanged (int)
    {
        refreshControls();
    }

    void ConverterComponent::deleteKeyPressed (int)
    {
        removeSelected();
    }

    juce::String ConverterComponent::getTooltipForRow (int row)
    {
        if (row < 0 || row >= static_cast<int> (items.size()))
            return {};

        const auto& item = items[static_cast<size_t> (row)];
        auto tip = item.source.getFullPathName();

        if (item.state == State::done)
            tip << ui::utf8 ("\n→ ") << item.output.getFullPathName() << ui::utf8 ("\n(doble clic para mostrarlo en la carpeta)");
        else if (item.message.isNotEmpty())
            tip << "\n\n" << item.message;

        return tip;
    }

    // -------------------------------------------------------------------------
    // Arrastrar y soltar
    // -------------------------------------------------------------------------
    bool ConverterComponent::isInterestedInFileDrag (const juce::StringArray&)
    {
        return ! isBusy();
    }

    void ConverterComponent::fileDragEnter (const juce::StringArray&, int, int)
    {
        dragActive = true;
        repaint();
    }

    void ConverterComponent::fileDragExit (const juce::StringArray&)
    {
        dragActive = false;
        repaint();
    }

    void ConverterComponent::filesDropped (const juce::StringArray& files, int, int)
    {
        dragActive = false;
        repaint();
        addPaths (files);
    }

    // -------------------------------------------------------------------------
    void ConverterComponent::paint (juce::Graphics& g)
    {
        ui::drawRecess (g, list.getBounds().toFloat().expanded (2.0f), 10.0f);
    }

    void ConverterComponent::paintOverChildren (juce::Graphics& g)
    {
        if (dragActive)
        {
            g.setColour (ui::Colours::accentStrong);
            g.drawRoundedRectangle (list.getBounds().toFloat().reduced (1.0f), 6.0f, 2.5f);
        }
    }

    void ConverterComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 14);

        auto header = area.removeFromTop (30);
        if (locateFfmpegButton.isVisible())
        {
            locateFfmpegButton.setBounds (header.removeFromRight (180));
            header.removeFromRight (10);
        }
        toolsLabel.setBounds (header);
        area.removeFromTop (10);

        auto right = area.removeFromRight (juce::jlimit (280, optionsWidth, area.getWidth() * 2 / 5));
        area.removeFromRight (16);

        optionsViewport.setBounds (right);
        const int innerWidth = right.getWidth() - optionsViewport.getScrollBarThickness();
        options.setSize (innerWidth, 10);
        options.setSize (innerWidth, juce::jmax (options.preferredHeight(), right.getHeight()));

        // Barra de botones: anchos preferidos, reducidos a la vez si no caben.
        auto toolbar = area.removeFromTop (36);
        {
            constexpr int spacing = 8;
            const std::array<juce::Button*, 4> buttons { &addFilesButton, &addFolderButton, &removeButton, &clearButton };
            const std::array<int, 4> preferred { 160, 160, 100, 120 };
            const int totalPreferred = 540;
            const int available = toolbar.getWidth() - spacing * 3;
            const float scale = juce::jmin (1.0f, static_cast<float> (available) / static_cast<float> (totalPreferred));

            for (size_t i = 0; i < buttons.size(); ++i)
            {
                const int w = juce::roundToInt (static_cast<float> (preferred[i]) * scale);
                if (i == 2)   // Quitar y Vaciar van a la derecha
                    toolbar.removeFromLeft (juce::jmax (0, toolbar.getWidth() - w - spacing - juce::roundToInt (static_cast<float> (preferred[3]) * scale)));
                buttons[i]->setBounds (toolbar.removeFromLeft (w));
                toolbar.removeFromLeft (spacing);
            }
        }

        area.removeFromTop (10);

        auto bottom = area.removeFromBottom (44);
        convertButton.setBounds (bottom.removeFromRight (juce::jmin (170, bottom.getWidth() / 3)));
        bottom.removeFromRight (8);
        cancelButton.setBounds (bottom.removeFromRight (juce::jmin (130, bottom.getWidth() / 3)));
        bottom.removeFromRight (8);
        summaryLabel.setBounds (bottom);

        area.removeFromBottom (10);
        list.setBounds (area);
        emptyHint.setBounds (area.reduced (20));
    }
}
