#include "modules/internet/InternetComponent.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        constexpr const char* recentKey = "internet.recent";
        constexpr const char* webFormatKey = "internet.webFormat";
        constexpr const char* extractFormatKey = "internet.extractFormat";
        constexpr int maxRecent = 30;

        const char* videoPatterns = "*.mp4;*.mkv;*.mov;*.avi;*.webm;*.m4v;*.wmv;*.flv;*.mpg;*.mpeg;*.ts;*.mts;*.m2ts;*.3gp;*.ogv";
    }

    // =====================================================================================
    /** Trabajo en segundo plano con ventana de progreso y botón Cancelar. */
    class InternetComponent::Job final : public juce::ThreadWithProgressWindow
    {
    public:
        using Progress = std::function<bool (double, const juce::String&)>;
        using Work = std::function<media::WebDownloadOutcome (const Progress&)>;
        using Done = std::function<void (media::WebDownloadOutcome)>;

        Job (const juce::String& title, Work w, Done d)
            : juce::ThreadWithProgressWindow (title, true, true), work (std::move (w)), done (std::move (d)) {}

        void run() override
        {
            setProgress (-1.0);
            outcome = work ([this] (double p, const juce::String& text)
            {
                if (p > -1.5)   // -2 = solo pregunta si hay que cancelar
                {
                    setProgress (p >= 0.0 ? juce::jlimit (0.0, 1.0, p) : -1.0);
                    if (text.isNotEmpty())
                        setStatusMessage (text);
                }
                return ! threadShouldExit();
            });
        }

        void threadComplete (bool cancelled) override
        {
            if (cancelled && outcome.error.isEmpty())
            {
                outcome.error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
                outcome.file = juce::File();
            }
            if (done)
                done (std::move (outcome));
            delete this;
        }

    private:
        Work work;
        Done done;
        media::WebDownloadOutcome outcome;
    };

    // =====================================================================================
    InternetComponent::InternetComponent (juce::PropertiesFile& s)
        : settings (s)
    {
        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        titleLabel.setText (u ("Baja audio o vídeo de una web, o saca el audio de tus vídeos"), juce::dontSendNotification);
        ui::styleSectionHeader (webCaption, u ("DESDE UNA PÁGINA WEB"));
        ui::styleSectionHeader (localCaption, u ("DESDE UN VÍDEO DE TU EQUIPO"));
        ui::styleSectionHeader (listCaption, u ("DESCARGADOS"));
        for (auto* l : { &urlLabel, &toolLabel, &legalLabel, &localLabel })
        {
            l->setFont (ui::makeFont (14.0f));
            l->setColour (juce::Label::textColourId, ui::Colours::text);
            l->setJustificationType (juce::Justification::centredLeft);
        }
        urlLabel.setText (u ("Dirección:"), juce::dontSendNotification);
        toolLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        legalLabel.setFont (ui::makeFont (13.0f));
        legalLabel.setColour (juce::Label::textColourId, ui::Colours::warning);
        legalLabel.setJustificationType (juce::Justification::topLeft);
        legalLabel.setText (u ("Descarga solo lo que tengas derecho a descargar: contenido tuyo, con licencia libre o con permiso "
                               "del autor. Las condiciones de YouTube y de otras webs prohíben descargar sin un botón de descarga "
                               "autorizado; la responsabilidad del uso es tuya."), juce::dontSendNotification);
        localLabel.setText (u ("Elige o arrastra aquí un vídeo (MP4, MKV, MOV, AVI, WebM...). El vídeo original no se toca."),
                            juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &titleLabel, &webCaption, &localCaption, &listCaption, &urlLabel,
                                                                  &toolLabel, &legalLabel, &localLabel })
            addAndMakeVisible (*c);

        urlEditor.setFont (ui::makeFont (15.0f));
        urlEditor.setJustification (juce::Justification::centredLeft);
        urlEditor.setTextToShowWhenEmpty (u ("https://..."), ui::Colours::textDim);
        urlEditor.setInputRestrictions (2048);
        urlEditor.onReturnKey = [this] { startDownload(); };
        urlEditor.onTextChange = [this] { updateButtons(); };
        addAndMakeVisible (urlEditor);

        webFormatBox.addItem (u ("Audio MP3"), 1);
        webFormatBox.addItem (u ("Audio WAV"), 2);
        webFormatBox.addItem (u ("Vídeo MP4"), 3);
        webFormatBox.setSelectedId (juce::jlimit (1, 3, settings.getIntValue (webFormatKey, 1)), juce::dontSendNotification);
        webFormatBox.onChange = [this] { settings.setValue (webFormatKey, webFormatBox.getSelectedId()); };
        extractFormatBox.addItem (u ("MP3 (320 kbps)"), 1);
        extractFormatBox.addItem (u ("WAV (24 bits)"), 2);
        extractFormatBox.setSelectedId (juce::jlimit (1, 2, settings.getIntValue (extractFormatKey, 1)), juce::dontSendNotification);
        extractFormatBox.onChange = [this] { settings.setValue (extractFormatKey, extractFormatBox.getSelectedId()); };
        addAndMakeVisible (webFormatBox);
        addAndMakeVisible (extractFormatBox);

        downloadButton.setButtonText (u ("Descargar"));
        ui::setPrimary (downloadButton);
        downloadButton.onClick = [this] { startDownload(); };
        toolButton.onClick = [this] { installTool(); };
        extractButton.setButtonText (u ("Elegir vídeo y sacar el audio..."));
        extractButton.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> (u ("Vídeo"), juce::File::getSpecialLocation (juce::File::userMoviesDirectory), videoPatterns);
            std::weak_ptr<bool> weak = alive;
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [this, weak] (const juce::FileChooser& fc)
                {
                    if (weak.lock() != nullptr && fc.getResult() != juce::File())
                        extractFrom (fc.getResult());
                });
        };
        for (auto* b : { &downloadButton, &toolButton, &extractButton })
            addAndMakeVisible (*b);

        list.setRowHeight (30);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (list);

        practiceButton.setButtonText (u ("Abrir en Práctica"));
        practiceButton.onClick = [this] { if (onPractice && selectedFile().existsAsFile()) onPractice (selectedFile()); };
        separateButton.setButtonText (u ("Separar pistas"));
        separateButton.onClick = [this] { if (onSeparate && selectedFile().existsAsFile()) onSeparate (selectedFile()); };
        revealButton.setButtonText (u ("Mostrar en carpeta"));
        revealButton.onClick = [this] { if (selectedFile().existsAsFile()) selectedFile().revealToUser(); };
        forgetButton.setButtonText (u ("Quitar de la lista"));
        forgetButton.setTooltip (u ("Solo lo quita de la lista; el archivo no se borra"));
        forgetButton.onClick = [this]
        {
            const int row = list.getSelectedRow();
            if (juce::isPositiveAndBelow (row, recent.size()))
            {
                recent.remove (row);
                juce::StringArray paths;
                for (const auto& f : recent)
                    paths.add (f.getFullPathName());
                settings.setValue (recentKey, paths.joinIntoString ("\n"));
                list.updateContent();
                list.deselectAllRows();
                updateButtons();
            }
        };
        folderButton.setButtonText (u ("Abrir carpeta de descargas"));
        folderButton.onClick = [] { if (downloadsFolder().createDirectory()) downloadsFolder().startAsProcess(); };
        for (auto* b : { &practiceButton, &separateButton, &revealButton, &forgetButton, &folderButton })
            addAndMakeVisible (*b);

        // Lista guardada (solo los archivos que siguen existiendo)
        juce::StringArray saved;
        saved.addLines (settings.getValue (recentKey));
        for (const auto& path : saved)
        {
            const auto f = fileFromPath (path.trim());
            if (f.existsAsFile() && ! recent.contains (f))
                recent.add (f);
        }
        list.updateContent();

        refreshToolStatus();
    }

    InternetComponent::~InternetComponent()
    {
        *alive = false;
    }

    juce::File InternetComponent::downloadsFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Descargas");
    }

    juce::File InternetComponent::ffmpegFolder() const
    {
        return fileFromPath (settings.getValue ("converter.ffmpegFolder"));
    }

    juce::StringArray InternetComponent::getRecentFiles() const
    {
        juce::StringArray paths;
        for (const auto& f : recent)
            paths.add (f.getFullPathName());
        return paths;
    }

    // =====================================================================================
    void InternetComponent::refreshToolStatus()
    {
        checkingTool = true;
        updateButtons();
        std::weak_ptr<bool> weak = alive;
        juce::Thread::launch ([this, weak]
        {
            auto version = media::ytDlpVersion();
            juce::MessageManager::callAsync ([this, weak, version]
            {
                if (weak.lock() == nullptr)
                    return;
                toolVersion = version;
                checkingTool = false;
                updateButtons();
            });
        });
    }

    void InternetComponent::installTool()
    {
        if (busy)
            return;
        busy = true;
        updateButtons();
        std::weak_ptr<bool> weak = alive;
        auto* job = new Job (u ("Descargando yt-dlp..."),
            [] (const Job::Progress& progress)
            {
                media::WebDownloadOutcome o;
                o.error = media::installYtDlp (progress);
                return o;
            },
            [this, weak] (media::WebDownloadOutcome o)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                refreshToolStatus();
                if (o.error.isNotEmpty())
                    showMessage (u ("yt-dlp"), o.error, o.error != u ("Cancelado."));
            });
        job->launchThread();
    }

    void InternetComponent::startDownload()
    {
        const auto url = urlEditor.getText().trim();
        if (busy || toolVersion.isEmpty())
            return;
        if (! media::isValidMediaUrl (url))
        {
            showMessage (u ("Descargar"), u ("Escribe una dirección completa (empieza por https://)."), true);
            return;
        }
        busy = true;
        updateButtons();
        media::WebDownloadRequest request;
        request.url = url;
        request.format = selectedWebFormat();
        request.outputFolder = downloadsFolder();
        request.ffmpegFolder = ffmpegFolder();
        std::weak_ptr<bool> weak = alive;
        auto* job = new Job (u ("Descargando..."),
            [request] (const Job::Progress& progress) { return media::downloadFromWeb (request, progress); },
            [this, weak] (media::WebDownloadOutcome o)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                if (o.error.isEmpty())
                {
                    addRecent (o.file);
                    urlEditor.clear();
                }
                else if (o.error != u ("Cancelado."))
                {
                    showMessage (u ("Descargar"), o.error + u ("\n\nSi la web ha cambiado, prueba a actualizar yt-dlp."), true);
                }
                updateButtons();
            });
        job->launchThread();
    }

    void InternetComponent::extractFrom (const juce::File& video)
    {
        if (busy || ! video.existsAsFile())
            return;
        busy = true;
        updateButtons();
        const auto format = selectedExtractFormat();
        const auto out = downloadsFolder();
        const auto ffmpeg = ffmpegFolder();
        std::weak_ptr<bool> weak = alive;
        auto* job = new Job (u ("Sacando el audio de ") + video.getFileName(),
            [video, format, out, ffmpeg] (const Job::Progress& progress) { return media::extractAudio (video, format, out, ffmpeg, progress); },
            [this, weak] (media::WebDownloadOutcome o)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                if (o.error.isEmpty())
                    addRecent (o.file);
                else if (o.error != u ("Cancelado."))
                    showMessage (u ("Sacar el audio"), o.error, true);
                updateButtons();
            });
        job->launchThread();
    }

    void InternetComponent::addRecent (const juce::File& file)
    {
        recent.removeFirstMatchingValue (file);
        recent.insert (0, file);
        while (recent.size() > maxRecent)
            recent.removeLast();
        settings.setValue (recentKey, getRecentFiles().joinIntoString ("\n"));
        list.updateContent();
        list.selectRow (0);
        list.repaint();
    }

    media::WebFormat InternetComponent::selectedWebFormat() const
    {
        switch (webFormatBox.getSelectedId())
        {
            case 2:  return media::WebFormat::audioWav;
            case 3:  return media::WebFormat::video;
            default: return media::WebFormat::audioMp3;
        }
    }

    media::WebFormat InternetComponent::selectedExtractFormat() const
    {
        return extractFormatBox.getSelectedId() == 2 ? media::WebFormat::audioWav : media::WebFormat::audioMp3;
    }

    juce::File InternetComponent::selectedFile() const
    {
        const int row = list.getSelectedRow();
        return juce::isPositiveAndBelow (row, recent.size()) ? recent[row] : juce::File();
    }

    void InternetComponent::updateButtons()
    {
        if (checkingTool)
            toolLabel.setText (u ("Comprobando yt-dlp..."), juce::dontSendNotification);
        else if (toolVersion.isEmpty())
            toolLabel.setText (u ("Para descargar de webs hace falta yt-dlp (programa libre). Se baja de su página oficial en GitHub "
                                  "comprobando su huella SHA-256. También hace falta FFmpeg (el del Conversor)."),
                               juce::dontSendNotification);
        else
            toolLabel.setText (u ("yt-dlp ") + toolVersion + u (". Actualízalo si una web deja de funcionar."), juce::dontSendNotification);
        toolButton.setButtonText (toolVersion.isEmpty() ? u ("Instalar yt-dlp") : u ("Actualizar yt-dlp"));
        toolButton.setEnabled (! busy && ! checkingTool);
        downloadButton.setEnabled (! busy && toolVersion.isNotEmpty() && urlEditor.getText().trim().isNotEmpty());
        urlEditor.setEnabled (! busy);
        extractButton.setEnabled (! busy);
        const bool has = selectedFile().existsAsFile();
        practiceButton.setEnabled (has && onPractice != nullptr);
        separateButton.setEnabled (has && onSeparate != nullptr);
        revealButton.setEnabled (has);
        forgetButton.setEnabled (has);
    }

    void InternetComponent::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon, title, text);
    }

    // =====================================================================================
    bool InternetComponent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return files.size() == 1 && juce::File (files[0]).existsAsFile();
    }

    void InternetComponent::filesDropped (const juce::StringArray& files, int, int)
    {
        if (! files.isEmpty())
            extractFrom (juce::File (files[0]));
    }

    int InternetComponent::getNumRows()
    {
        return recent.size();
    }

    void InternetComponent::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
    {
        if (! juce::isPositiveAndBelow (row, recent.size()))
            return;
        const auto& f = recent.getReference (row);
        auto area = juce::Rectangle<int> (width, height).reduced (4, 1);
        if (selected)
        {
            g.setColour (ui::Colours::brass.withAlpha (0.25f));
            g.fillRoundedRectangle (area.toFloat(), 5.0f);
        }
        const bool exists = f.existsAsFile();
        g.setFont (ui::makeFont (14.0f));
        g.setColour (exists ? ui::Colours::text : ui::Colours::textDim);
        auto text = area.reduced (8, 0);
        const auto size = exists ? juce::File::descriptionOfSizeInBytes (f.getSize()) : u ("ya no existe");
        g.drawText (size, text.removeFromRight (110), juce::Justification::centredRight);
        g.drawFittedText (f.getFileName(), text, juce::Justification::centredLeft, 1, 0.8f);
    }

    void InternetComponent::selectedRowsChanged (int)
    {
        updateButtons();
    }

    void InternetComponent::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
    {
        if (juce::isPositiveAndBelow (row, recent.size()) && recent[row].existsAsFile() && onPractice)
            onPractice (recent[row]);
    }

    // =====================================================================================
    void InternetComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().reduced (16, 10).toFloat(), true, 10.0f);
    }

    void InternetComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 24);
        titleLabel.setBounds (area.removeFromTop (28));
        area.removeFromTop (10);

        webCaption.setBounds (area.removeFromTop (20));
        area.removeFromTop (4);
        auto row = area.removeFromTop (34);
        urlLabel.setBounds (row.removeFromLeft (80));
        downloadButton.setBounds (row.removeFromRight (130));
        row.removeFromRight (6);
        webFormatBox.setBounds (row.removeFromRight (130));
        row.removeFromRight (6);
        urlEditor.setBounds (row);
        area.removeFromTop (4);
        auto toolRow = area.removeFromTop (34);
        toolButton.setBounds (toolRow.removeFromRight (160).reduced (0, 2));
        toolRow.removeFromRight (6);
        toolLabel.setBounds (toolRow);
        legalLabel.setBounds (area.removeFromTop (40));

        area.removeFromTop (12);
        localCaption.setBounds (area.removeFromTop (20));
        area.removeFromTop (4);
        auto local = area.removeFromTop (34);
        extractButton.setBounds (local.removeFromRight (250));
        local.removeFromRight (6);
        extractFormatBox.setBounds (local.removeFromRight (150));
        local.removeFromRight (6);
        localLabel.setBounds (local);

        area.removeFromTop (14);
        listCaption.setBounds (area.removeFromTop (20));
        area.removeFromTop (4);
        auto buttons = area.removeFromBottom (34);
        const int w = (buttons.getWidth() - 4 * 6) / 5;
        for (auto* b : { &practiceButton, &separateButton, &revealButton, &forgetButton, &folderButton })
        {
            b->setBounds (buttons.removeFromLeft (w));
            buttons.removeFromLeft (6);
        }
        area.removeFromBottom (6);
        list.setBounds (area);
    }
}
