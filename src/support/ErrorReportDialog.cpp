#include "support/ErrorReportDialog.h"

#include "core/AudioEngine.h"
#include "i18n/I18n.h"
#include "support/AppLog.h"
#include "support/ReportText.h"
#include "ui/AmtLookAndFeel.h"
#include "update/Updater.h"

#ifndef AMT_SUPPORT_EMAIL
 #define AMT_SUPPORT_EMAIL "sondela.soporte@gmail.com"
#endif

namespace amt::support
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        std::string s (const char* text) { return amt::i18n::tr (text); }
        std::string std8 (const juce::String& text) { return text.toStdString(); }

        ReportLabels labels()
        {
            ReportLabels l;
            l.title = s ("Informe de errores de AudioMasterTool");
            l.version = s ("Versión");
            l.system = s ("Sistema");
            l.language = s ("Idioma");
            l.whatHappened = s ("Qué ha pasado");
            l.noDescription = s ("(sin descripción)");
            l.unexpectedClose = s ("El programa se cerró de forma inesperada");
            l.sessionStarted = s ("sesión iniciada");
            l.crashDetails = s ("Detalles del fallo");
            l.hardware = s ("Equipo");
            l.cpu = s ("Procesador");
            l.cores = s ("núcleos");
            l.physical = s ("físicos");
            l.memory = s ("Memoria");
            l.display = amt::i18n::trc ("informe", "Pantalla");
            l.audio = s ("Audio");
            l.inputs = s ("entradas");
            l.outputs = s ("salidas");
            l.samples = s ("muestras");
            l.log = s ("Registro");
            l.emptyLog = s ("(vacío)");
            l.cut = s ("[recortado: el informe completo va en el archivo adjunto]");
            return l;
        }

        /** Lo que identifica a la persona se quita de todo el texto. */
        std::string anonymized (const juce::String& text)
        {
            std::vector<std::string> folders;
            for (auto type : { juce::File::userHomeDirectory, juce::File::userDocumentsDirectory,
                               juce::File::userApplicationDataDirectory, juce::File::userMusicDirectory,
                               juce::File::userDesktopDirectory, juce::File::tempDirectory })
            {
                const auto path = juce::File::getSpecialLocation (type).getFullPathName();
                if (path.isNotEmpty())
                    folders.push_back (std8 (path));
            }
            return anonymize (std8 (text), folders, std8 (juce::SystemStats::getLogonName()),
                              std8 (juce::SystemStats::getComputerName()));
        }

        Hardware collectHardware (AudioEngine& engine)
        {
            Hardware h;
            h.cpu = std8 (juce::SystemStats::getCpuModel().trim());
            h.logicalCores = juce::SystemStats::getNumCpus();
            h.physicalCores = juce::SystemStats::getNumPhysicalCpus();
            h.memoryMb = juce::SystemStats::getMemorySizeInMegabytes();
            if (const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            {
                const auto area = display->logicalBounds;
                const double scale = display->scale;
                h.display = std8 (juce::String (juce::roundToInt (area.getWidth() * scale)) + " x "
                                  + juce::String (juce::roundToInt (area.getHeight() * scale)) + ", "
                                  + juce::String (juce::roundToInt (scale * 100.0)) + " %");
            }
            auto& manager = engine.getDeviceManager();
            if (auto* device = manager.getCurrentAudioDevice())
            {
                h.audioType = std8 (device->getTypeName());
                h.audioDevice = std8 (device->getName());
                h.sampleRate = device->getCurrentSampleRate();
                h.bufferSize = device->getCurrentBufferSizeSamples();
                h.inputChannels = device->getActiveInputChannels().countNumberOfSetBits();
                h.outputChannels = device->getActiveOutputChannels().countNumberOfSetBits();
            }
            else
                h.audioType = s ("(sin dispositivo de audio)");
            return h;
        }

        void styleLabel (juce::Label& l, float size, juce::Colour colour)
        {
            l.setFont (ui::makeFont (size));
            l.setColour (juce::Label::textColourId, colour);
            l.setJustificationType (juce::Justification::topLeft);
            l.setMinimumHorizontalScale (1.0f);
        }

        void styleEditor (juce::TextEditor& e, bool readOnly)
        {
            e.setMultiLine (true, true);
            e.setReturnKeyStartsNewLine (true);
            e.setReadOnly (readOnly);
            e.setScrollbarsShown (true);
            if (readOnly)
                e.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain)));
            else
                e.setFont (ui::makeFont (15.0f));
        }
    }

    ErrorReportDialog::ErrorReportDialog (AudioEngine& e, bool afterUnexpectedClose)
        : engine (e), afterClose (afterUnexpectedClose)
    {
        const auto& previous = AppLog::previous();
        includesPreviousSession = (previous.unexpectedClose || previous.pendingReport) && previous.log.existsAsFile();

        intro.setText (afterClose
                           ? u ("AudioMasterTool se cerró de forma inesperada la última vez. Si envías este informe, ayudas a "
                                "encontrar y arreglar el fallo. Revisa abajo exactamente qué se envía: nada sale del equipo "
                                "sin que lo envíes tú.")
                           : u ("Cuenta qué ha pasado y envía el informe. Revisa abajo exactamente qué se envía: nada sale del "
                                "equipo sin que lo envíes tú."),
                       juce::dontSendNotification);
        styleLabel (intro, 15.0f, ui::Colours::text);

        descriptionCaption.setText (u ("¿Qué estabas haciendo? (opcional, pero ayuda mucho)"), juce::dontSendNotification);
        styleLabel (descriptionCaption, 14.0f, ui::Colours::brassLight);
        styleEditor (description, false);
        description.setTextToShowWhenEmpty (u ("Por ejemplo: «Al exportar una canción del Estudio a MP3 el programa se cerró.»"),
                                            ui::Colours::textDim);
        description.onTextChange = [this] { refreshPreview(); };

        hardwareToggle.setButtonText (u ("Incluir los datos del equipo"));
        hardwareToggle.setToggleState (false, juce::dontSendNotification);
        hardwareToggle.onClick = [this] { refreshPreview(); };
        hardwareInfo.setText (u ("Solo procesador, núcleos, memoria, resolución de la pantalla y tarjeta de sonido con su "
                                 "configuración. Nunca tu nombre, el del equipo, tus archivos ni tu dirección IP."),
                              juce::dontSendNotification);
        styleLabel (hardwareInfo, 13.0f, ui::Colours::textDim);

        previewCaption.setText (u ("Esto es lo que se envía (las rutas de tu carpeta personal se cambian por ~):"),
                                juce::dontSendNotification);
        styleLabel (previewCaption, 14.0f, ui::Colours::brassLight);
        styleEditor (preview, true);

        status.setText ({}, juce::dontSendNotification);
        styleLabel (status, 14.0f, ui::Colours::amber);

        emailButton.setButtonText (u ("Enviar por correo"));
        emailButton.setTooltip (u ("Abre tu programa de correo con el informe a ") + AMT_SUPPORT_EMAIL
                                + u (" y deja el informe completo en un archivo para adjuntarlo."));
        emailButton.setColour (juce::TextButton::buttonColourId, ui::Colours::brass);
        emailButton.setColour (juce::TextButton::textColourOffId, ui::Colours::textOnBrass);
        emailButton.onClick = [this] { sendByEmail(); };
        githubButton.setButtonText (u ("Abrir una issue en GitHub"));
        githubButton.setTooltip (u ("Abre en el navegador una issue ya rellenada. Es pública y necesita una cuenta de GitHub."));
        githubButton.onClick = [this] { openGitHubIssue(); };
        copyButton.setButtonText (u ("Copiar el informe"));
        copyButton.onClick = [this] { copyReport(); };
        laterButton.setButtonText (afterClose ? u ("Ahora no") : u ("Cerrar"));
        laterButton.setTooltip (afterClose ? u ("Lo puedes enviar más tarde desde Acerca de → Informar de un error.") : juce::String());
        laterButton.onClick = [this] { dismiss (false); };
        discardButton.setButtonText (u ("No enviar"));
        discardButton.setTooltip (u ("Descarta el informe de este cierre (el registro se queda en la carpeta de ajustes)."));
        discardButton.onClick = [this] { dismiss (true); };

        for (auto* c : std::initializer_list<juce::Component*> { &intro, &descriptionCaption, &description, &hardwareToggle,
                                                                  &hardwareInfo, &previewCaption, &preview, &status,
                                                                  &emailButton, &githubButton, &copyButton, &laterButton })
            addAndMakeVisible (c);
        if (afterClose)
            addAndMakeVisible (discardButton);

        refreshPreview();
        setSize (820, 680);
    }

    ErrorReportDialog::~ErrorReportDialog() = default;

    void ErrorReportDialog::show (AudioEngine& engine, bool afterUnexpectedClose)
    {
        juce::DialogWindow::LaunchOptions o;
        o.dialogTitle = u ("Informar de un error");
        o.content.setOwned (new ErrorReportDialog (engine, afterUnexpectedClose));
        o.dialogBackgroundColour = ui::Colours::panel;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar = true;
        o.resizable = true;
        if (auto* window = o.launchAsync())
            window->setResizeLimits (640, 520, 4000, 4000);
        AppLog::write ("Ventana de informe de errores abierta");
    }

    juce::String ErrorReportDialog::reportText (bool fullLog) const
    {
        ReportInput in;
        in.version = std8 (juce::JUCEApplication::getInstance() != nullptr
                               ? juce::JUCEApplication::getInstance()->getApplicationVersion() : juce::String());
        in.system = std8 (juce::SystemStats::getOperatingSystemName()
                          + (juce::SystemStats::isOperatingSystem64Bit() ? " (64 bits)" : ""));
        in.language = amt::i18n::isEnglish() ? "en" : "es";
        in.description = std8 (description.getText());

        const auto& previous = AppLog::previous();
        std::string log;
        if (includesPreviousSession)
        {
            in.unexpectedClose = true;
            in.closeTime = std8 (previous.started);
            in.crashDetails = anonymized (previous.crashDetails);
            const auto text = std8 (previous.log.loadFileAsString());
            log += "--- " + s ("Sesión que se cerró") + " ---\n" + (fullLog ? tailOf (text, 3000, 400000) : tailOf (text, 300, 60000)) + "\n\n";
        }
        const auto current = std8 (AppLog::currentText());
        log += "--- " + s ("Esta sesión") + " ---\n" + (fullLog ? tailOf (current, 3000, 400000) : tailOf (current, 150, 30000));
        in.log = anonymized (juce::String::fromUTF8 (log.c_str()));

        in.includeHardware = hardwareToggle.getToggleState();
        if (in.includeHardware)
            in.hardware = collectHardware (engine);
        // La descripción también: puede llevar rutas pegadas
        in.description = anonymized (juce::String::fromUTF8 (in.description.c_str()));
        return juce::String::fromUTF8 (buildReport (in, labels()).c_str());
    }

    void ErrorReportDialog::refreshPreview()
    {
        preview.setText (reportText (false), false);
    }

    juce::File ErrorReportDialog::saveReport()
    {
        auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Informes");
        if (! folder.createDirectory())
            folder = AppLog::folder();
        const auto file = folder.getChildFile ("informe-" + juce::Time::getCurrentTime().formatted ("%Y-%m-%d_%H-%M-%S") + ".txt")
                              .getNonexistentSibling (false);
        if (! file.replaceWithText (reportText (true), false, false, "\r\n"))
            return {};
        return file;
    }

    void ErrorReportDialog::sendByEmail()
    {
        const auto file = saveReport();
        const auto version = juce::JUCEApplication::getInstance() != nullptr ? juce::JUCEApplication::getInstance()->getApplicationVersion()
                                                                            : juce::String();
        const auto subject = s ("AudioMasterTool") + " " + std8 (version) + " · " + s ("informe de errores");
        auto body = std8 (preview.getText());
        if (file.existsAsFile())
            body = s ("(El informe completo va en el archivo adjunto: ") + std8 (file.getFileName()) + ")\n\n" + body;
        const auto url = mailtoUrl (AMT_SUPPORT_EMAIL, subject, body, 1900, labels().cut);

        const bool opened = juce::URL (juce::String::fromUTF8 (url.c_str())).launchInDefaultBrowser();
        if (file.existsAsFile())
            file.revealToUser();
        if (opened)
        {
            status.setText (file.existsAsFile()
                                ? u ("Se ha abierto tu programa de correo. Adjunta el archivo «") + file.getFileName()
                                      + u ("» (se ha abierto su carpeta) y pulsa Enviar.")
                                : u ("Se ha abierto tu programa de correo con el informe. Revísalo y pulsa Enviar."),
                            juce::dontSendNotification);
        }
        else
        {
            juce::SystemClipboard::copyTextToClipboard (reportText (true));
            status.setText (u ("No se pudo abrir un programa de correo. El informe está copiado: pégalo en un correo a ")
                                + AMT_SUPPORT_EMAIL + (file.existsAsFile() ? u (" o adjunta ") + file.getFileName() : juce::String()) + ".",
                            juce::dontSendNotification);
        }
        AppLog::write ("Informe de errores preparado para enviar por correo");
        AppLog::markPreviousHandled();
    }

    void ErrorReportDialog::openGitHubIssue()
    {
        const auto full = reportText (true);
        const auto version = juce::JUCEApplication::getInstance() != nullptr ? juce::JUCEApplication::getInstance()->getApplicationVersion()
                                                                            : juce::String();
        auto title = std8 (description.getText().trim().upToFirstOccurrenceOf ("\n", false, false).substring (0, 80));
        if (title.empty())
            title = includesPreviousSession ? s ("Cierre inesperado") : s ("Error");
        title = s ("Informe") + " " + std8 (version) + ": " + anonymized (juce::String::fromUTF8 (title.c_str()));

        const auto body = std8 (preview.getText());
        const auto url = githubIssueUrl (std8 (update::repository()), title, body, 7000, s ("[recortado: pega aquí el informe completo, ya está copiado]"));
        const bool cut = fitEncoded (body, 7000 - std::min<std::size_t> (6000, 120 + percentEncode (title).size()), "-") != body;
        juce::SystemClipboard::copyTextToClipboard (full);
        if (juce::URL (juce::String::fromUTF8 (url.c_str())).launchInDefaultBrowser())
            status.setText (u ("Se ha abierto GitHub en el navegador. La issue es pública: revisa el texto antes de publicarla.")
                                + (cut ? u (" El informe completo está copiado para pegarlo.") : juce::String()),
                            juce::dontSendNotification);
        else
            status.setText (u ("No se pudo abrir el navegador. El informe está copiado."), juce::dontSendNotification);
        AppLog::write ("Informe de errores abierto como issue de GitHub");
        AppLog::markPreviousHandled();
    }

    void ErrorReportDialog::copyReport()
    {
        juce::SystemClipboard::copyTextToClipboard (reportText (true));
        status.setText (u ("Informe copiado. Puedes pegarlo en un correo a ") + AMT_SUPPORT_EMAIL + ".", juce::dontSendNotification);
    }

    void ErrorReportDialog::dismiss (bool handled)
    {
        if (handled)
        {
            AppLog::write ("Informe del cierre inesperado descartado");
            AppLog::markPreviousHandled();
        }
        // La ventana se borra sola al salir del estado modal (después de este clic)
        if (auto* window = findParentComponentOfClass<juce::DialogWindow>())
            window->exitModalState (0);
    }

    void ErrorReportDialog::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::panel);
    }

    void ErrorReportDialog::resized()
    {
        auto r = getLocalBounds().reduced (18, 14);
        intro.setBounds (r.removeFromTop (60));
        r.removeFromTop (6);
        descriptionCaption.setBounds (r.removeFromTop (22));
        description.setBounds (r.removeFromTop (78));
        r.removeFromTop (8);
        hardwareToggle.setBounds (r.removeFromTop (26));
        hardwareInfo.setBounds (r.removeFromTop (36).withTrimmedLeft (26));
        r.removeFromTop (6);

        auto buttons = r.removeFromBottom (36);
        r.removeFromBottom (6);
        status.setBounds (r.removeFromBottom (40));
        r.removeFromBottom (4);
        previewCaption.setBounds (r.removeFromTop (22));
        preview.setBounds (r);

        const int w = std::min (200, buttons.getWidth() / (afterClose ? 5 : 4));
        emailButton.setBounds (buttons.removeFromLeft (w).reduced (3, 0));
        githubButton.setBounds (buttons.removeFromLeft (w + 20).reduced (3, 0));
        copyButton.setBounds (buttons.removeFromLeft (w - 20).reduced (3, 0));
        laterButton.setBounds (buttons.removeFromRight (std::min (120, w)).reduced (3, 0));
        if (afterClose)
            discardButton.setBounds (buttons.removeFromRight (std::min (120, w)).reduced (3, 0));
    }
}
