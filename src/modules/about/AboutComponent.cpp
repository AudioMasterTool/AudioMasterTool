#include "modules/about/AboutComponent.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr const char* autoKey = "update.autoCheck";
        constexpr const char* lastKey = "update.lastCheck";
        constexpr const char* autoInstallKey = "update.autoInstall";

        class InstallJob final : public juce::ThreadWithProgressWindow
        {
        public:
            InstallJob (update::ReleaseInfo r, std::function<void (juce::String, juce::File)> f)
                : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Preparando la actualización...")), true, true),
                  release (std::move (r)), done (std::move (f)) {}

            void run() override
            {
                error = update::prepareUpdate (release, prepared, [this] (double p, const juce::String& stage)
                {
                    setProgress (p);
                    setStatusMessage (stage);
                    return ! threadShouldExit();
                });
            }

            void threadComplete (bool cancelled) override
            {
                if (cancelled && error.isEmpty())
                    error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
                if (done)
                    done (error, prepared);
                delete this;
            }

        private:
            update::ReleaseInfo release;
            std::function<void (juce::String, juce::File)> done;
            juce::String error;
            juce::File prepared;
        };
    }

    AboutComponent::AboutComponent (juce::PropertiesFile& s) : settings (s)
    {
        title.setText ("AudioMasterTool", juce::dontSendNotification);
        title.setFont (ui::titleFont (30.0f));
        title.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        addAndMakeVisible (title);

        versionLabel.setText (u ("Versión ") + juce::String (update::toString (update::currentVersion()))
                                  + u ("  ·  Repositorio: github.com/") + update::repository(),
                              juce::dontSendNotification);
        versionLabel.setFont (ui::makeFont (15.0f));
        versionLabel.setColour (juce::Label::textColourId, ui::Colours::text);
        addAndMakeVisible (versionLabel);

        statusLabel.setFont (ui::makeFont (14.5f, true));
        statusLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        statusLabel.setText (u ("Pulsa \"Buscar actualizaciones\" para comprobar si hay una versión nueva."), juce::dontSendNotification);
        addAndMakeVisible (statusLabel);

        ui::styleSectionHeader (notesCaption, u ("NOVEDADES DE LA VERSIÓN PUBLICADA"));
        ui::styleSectionHeader (dataCaption, u ("DATOS Y LICENCIAS"));
        addAndMakeVisible (notesCaption);
        addAndMakeVisible (dataCaption);

        notes.setMultiLine (true);
        notes.setReadOnly (true);
        notes.setScrollbarsShown (true);
        notes.setFont (ui::makeFont (14.0f));
        notes.setText (u ("Las actualizaciones se descargan de las versiones publicadas en GitHub, se comprueban con su huella SHA-256 "
                          "y se instalan al cerrar el programa (si algo falla, se deja la versión anterior). "
                          "Tus ajustes, proyectos, ritmos y bibliotecas no se tocan."));
        addAndMakeVisible (notes);

        autoToggle.setButtonText (u ("Buscar actualizaciones al abrir el programa (una vez al día)"));
        autoToggle.setToggleState (settings.getBoolValue (autoKey, true), juce::dontSendNotification);
        autoToggle.onClick = [this] { settings.setValue (autoKey, autoToggle.getToggleState()); };
        addAndMakeVisible (autoToggle);
        autoInstallToggle.setButtonText (u ("Descargar las versiones nuevas e instalarlas solas al cerrar el programa"));
        autoInstallToggle.setToggleState (settings.getBoolValue (autoInstallKey, true), juce::dontSendNotification);
        autoInstallToggle.onClick = [this] { settings.setValue (autoInstallKey, autoInstallToggle.getToggleState()); };
        addAndMakeVisible (autoInstallToggle);

        checkButton.onClick = [this] { check (false); };
        installButton.onClick = [this] { install(); };
        ui::setPrimary (installButton);
        installButton.setVisible (false);
        addAndMakeVisible (checkButton);
        addChildComponent (installButton);

        pageButton.setButtonText (u ("Ver en GitHub"));
        pageButton.onClick = [this]
        {
            juce::URL (latest.pageUrl.startsWith ("https://") ? latest.pageUrl
                                                               : "https://github.com/" + update::repository() + "/releases").launchInDefaultBrowser();
        };
        addAndMakeVisible (pageButton);

        licencesButton.setButtonText (u ("Licencias y créditos"));
        licencesButton.setTooltip (u ("Licencia del programa (AGPLv3), créditos de todos los autores y licencias de JUCE, sfizz, FFmpeg, tipografías..."));
        licencesButton.onClick = [this]
        {
            juce::PopupMenu m;
            m.addItem (1, u ("Créditos: quién ha hecho cada parte (CREDITOS.md)"));
            m.addItem (2, u ("Licencia del programa: GNU AGPL v3 (LICENSE)"));
            m.addItem (3, u ("Licencias de las bibliotecas incluidas (LICENCIAS-TERCEROS.txt)"));
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&licencesButton), [] (int r)
            {
                // Los créditos, en el idioma del programa (CREDITS.md en inglés)
                const char* names[] = { "", amt::i18n::isEnglish() ? "CREDITS.md" : "CREDITOS.md", "LICENSE", "LICENCIAS-TERCEROS.txt" };
                if (r < 1 || r > 3)
                    return;
                const auto file = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory().getChildFile (names[r]);
                if (! file.existsAsFile())
                {
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Licencias"),
                                                            u ("No se encuentra ") + names[r] + u (" junto al programa."));
                    return;
                }
                // Se muestra dentro del programa: Windows no siempre sabe con qué abrir un .md o un archivo sin extensión
                auto text = std::make_unique<juce::TextEditor>();
                text->setMultiLine (true);
                text->setReadOnly (true);
                text->setScrollbarsShown (true);
                text->setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 14.0f, juce::Font::plain));
                text->setText (file.loadFileAsString(), false);
                text->setSize (860, 620);
                juce::DialogWindow::LaunchOptions o;
                o.dialogTitle = juce::String (names[r]);
                o.content.setOwned (text.release());
                o.dialogBackgroundColour = ui::Colours::panel;
                o.escapeKeyTriggersCloseButton = true;
                o.useNativeTitleBar = true;
                o.resizable = true;
                o.launchAsync();
            });
        };
        settingsFolderButton.setButtonText (u ("Carpeta de ajustes"));
        settingsFolderButton.onClick = [this] { settings.getFile().getParentDirectory().revealToUser(); };
        documentsFolderButton.setButtonText (u ("Proyectos y bibliotecas"));
        documentsFolderButton.onClick = []
        {
            const auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool");
            folder.createDirectory();
            folder.revealToUser();
        };
        reportButton.setButtonText (u ("Informar de un error"));
        reportButton.setTooltip (u ("Envía un informe de errores con el registro del programa (y, si quieres, los datos del equipo). "
                                    "Antes de enviarlo ves exactamente qué contiene."));
        reportButton.onClick = [this] { if (onReportError) onReportError(); };
        for (auto* b : { &licencesButton, &settingsFolderButton, &documentsFolderButton, &reportButton })
            addAndMakeVisible (*b);
    }

    AboutComponent::~AboutComponent()
    {
        *alive = false;
        cancelDownload->store (true);
        // Actualización ya descargada y comprobada: se instala ahora que el programa se cierra
        // (el script espera a que termine de cerrarse; no vuelve a abrirlo).
        if (pendingUpdate.isDirectory() && ! installerLaunched)
            update::launchInstaller (pendingUpdate, false);
    }

    void AboutComponent::autoCheck()
    {
        update::removeOldUpdates();
        if (! settings.getBoolValue (autoKey, true))
            return;
        const auto last = juce::Time (settings.getValue (lastKey, "0").getLargeIntValue());
        if (juce::Time::getCurrentTime() - last < juce::RelativeTime::hours (24))
            return;
        check (true);
    }

    void AboutComponent::check (bool automatic)
    {
        if (busy)
            return;
        busy = true;
        checkButton.setEnabled (false);
        if (! automatic)
            statusLabel.setText (u ("Consultando GitHub..."), juce::dontSendNotification);

        std::weak_ptr<bool> weak = alive;
        juce::Thread::launch ([this, weak, automatic]
        {
            auto outcome = std::make_shared<update::CheckOutcome> (update::checkForUpdate());
            juce::MessageManager::callAsync ([this, weak, automatic, outcome]
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                checkButton.setEnabled (true);
                settings.setValue (lastKey, juce::String (juce::Time::getCurrentTime().toMilliseconds()));
                showResult (*outcome);
                if (automatic && outcome->ok && outcome->newer)
                {
                   #if JUCE_WINDOWS
                    if (settings.getBoolValue (autoInstallKey, true) && update::canWriteProgramFolder())
                    {
                        downloadInBackground();
                        return;
                    }
                   #endif
                    if (onUpdateAvailable)
                        onUpdateAvailable (u ("Hay una versión nueva (") + juce::String (update::toString (outcome->release.version))
                                           + u ("). Está en Acerca de."));
                }
            });
        });
    }

    void AboutComponent::showResult (const update::CheckOutcome& outcome)
    {
        hasUpdate = outcome.ok && outcome.newer;
        if (outcome.ok)
            latest = outcome.release;
        statusLabel.setText (outcome.message, juce::dontSendNotification);
        statusLabel.setColour (juce::Label::textColourId, hasUpdate ? ui::Colours::amber : ui::Colours::textDim);
        installButton.setVisible (hasUpdate);
        if (outcome.ok && outcome.release.notes.isNotEmpty())
            notes.setText (outcome.release.name + "\n\n" + outcome.release.notes);
        resized();
    }

    void AboutComponent::downloadInBackground()
    {
        if (busy || ! hasUpdate)
            return;
        busy = true;
        statusLabel.setText (u ("Descargando la versión ") + juce::String (update::toString (latest.version)) + u (" en segundo plano..."),
                             juce::dontSendNotification);
        std::weak_ptr<bool> weak = alive;
        auto cancel = cancelDownload;
        const auto release = latest;
        juce::Thread::launch ([this, weak, cancel, release]
        {
            juce::File prepared;
            const auto error = update::prepareUpdate (release, prepared, [cancel] (double, const juce::String&) { return ! cancel->load(); });
            juce::MessageManager::callAsync ([this, weak, error, prepared, release]
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                if (error.isNotEmpty())
                {
                    statusLabel.setText (u ("No se pudo descargar la actualización: ") + error, juce::dontSendNotification);
                    statusLabel.setColour (juce::Label::textColourId, ui::Colours::warning);
                    return;
                }
                pendingUpdate = prepared;
                const auto text = u ("La versión ") + juce::String (update::toString (release.version))
                                  + u (" está descargada y comprobada: se instalará al cerrar el programa.");
                statusLabel.setText (text, juce::dontSendNotification);
                installButton.setButtonText (u ("Instalar ya"));
                if (onUpdateAvailable)
                    onUpdateAvailable (text);
            });
        });
    }

    void AboutComponent::install()
    {
        if (! hasUpdate || busy)
            return;
       #if ! JUCE_WINDOWS
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Actualizar"),
                                                u ("La instalación automática solo está disponible en Windows."));
        return;
       #else
        if (! update::canWriteProgramFolder())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Actualizar"),
                u ("El programa está en una carpeta protegida y no puede actualizarse solo. "
                   "Descarga el paquete desde \"Ver en GitHub\" y sustituye los archivos a mano."));
            return;
        }

        auto askAndInstall = [this] (const juce::File& prepared)
        {
            std::weak_ptr<bool> weakSelf = alive;
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Actualizar"),
                u ("La versión ") + juce::String (update::toString (latest.version))
                    + u (" está lista. El programa se cerrará (guardando tu trabajo), se instalará y se volverá a abrir."),
                u ("Instalar ahora"), u ("Más tarde"), this,
                juce::ModalCallbackFunction::create ([this, weakSelf, prepared] (int ok)
                {
                    if (weakSelf.lock() == nullptr || ok == 0)
                        return;
                    const auto launchError = update::launchInstaller (prepared, true);
                    if (launchError.isNotEmpty())
                    {
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Actualizar"), launchError);
                        return;
                    }
                    installerLaunched = true;
                    if (auto* app = juce::JUCEApplicationBase::getInstance())
                        app->systemRequestedQuit();
                }));
        };
        if (pendingUpdate.isDirectory())
        {
            askAndInstall (pendingUpdate);
            return;
        }

        busy = true;
        std::weak_ptr<bool> weak = alive;
        auto* job = new InstallJob (latest, [this, weak, askAndInstall] (juce::String error, juce::File prepared)
        {
            if (weak.lock() == nullptr)
                return;
            busy = false;
            if (error.isNotEmpty())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Actualizar"), error);
                return;
            }
            pendingUpdate = prepared;      // si elige «Más tarde», se instala al cerrar
            askAndInstall (prepared);
        });
        job->launchThread();
       #endif
    }

    void AboutComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, headerArea.toFloat(), true, 10.0f);
        ui::drawPlate (g, updateArea.toFloat(), true, 10.0f);
        ui::drawPlate (g, dataArea.toFloat(), true, 10.0f);
    }

    void AboutComponent::resized()
    {
        auto area = getLocalBounds().reduced (16, 10);
        headerArea = area.removeFromTop (104);
        {
            auto r = headerArea.reduced (20, 14);
            title.setBounds (r.removeFromTop (44));
            versionLabel.setBounds (r);
        }
        area.removeFromTop (10);
        dataArea = area.removeFromBottom (84);
        {
            auto r = dataArea.reduced (20, 12);
            dataCaption.setBounds (r.removeFromTop (20));
            r.removeFromTop (6);
            const int w = std::min (240, r.getWidth() / 4);
            licencesButton.setBounds (r.removeFromLeft (w).reduced (3, 0));
            settingsFolderButton.setBounds (r.removeFromLeft (w).reduced (3, 0));
            documentsFolderButton.setBounds (r.removeFromLeft (w).reduced (3, 0));
            reportButton.setBounds (r.removeFromLeft (w).reduced (3, 0));
        }
        area.removeFromBottom (10);
        updateArea = area;
        {
            auto r = updateArea.reduced (20, 14);
            auto buttons = r.removeFromTop (36);
            checkButton.setBounds (buttons.removeFromLeft (240).reduced (3, 0));
            if (installButton.isVisible())
                installButton.setBounds (buttons.removeFromLeft (230).reduced (3, 0));
            pageButton.setBounds (buttons.removeFromLeft (170).reduced (3, 0));
            r.removeFromTop (8);
            statusLabel.setBounds (r.removeFromTop (26));
            autoToggle.setBounds (r.removeFromTop (28));
            autoInstallToggle.setBounds (r.removeFromTop (28));
            r.removeFromTop (8);
            notesCaption.setBounds (r.removeFromTop (20));
            r.removeFromTop (6);
            notes.setBounds (r);
        }
    }
}
