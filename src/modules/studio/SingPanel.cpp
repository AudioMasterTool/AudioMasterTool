#include "modules/studio/SingPanel.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr const char* draftLyricsKey = "sing.lyrics";
        constexpr const char* optionsKey = "sing.options";
        constexpr int newTrackId = 1;               // en la lista de destinos; las demás, 100 + Track::id

        void style (juce::Label& l, const juce::String& text, bool dim = false, float size = 14.0f)
        {
            l.setText (text, juce::dontSendNotification);
            l.setFont (ui::makeFont (size));
            l.setColour (juce::Label::textColourId, dim ? ui::Colours::textDim : ui::Colours::text);
        }
    }

    // =====================================================================================
    class SingPanel::SingJob final : public juce::ThreadWithProgressWindow
    {
    public:
        SingJob (std::shared_ptr<singing::Singer> s, std::shared_ptr<const singing::VoiceBank> b, singing::VocalPlan p,
                 std::function<void (juce::String, singing::VocalPlan, singing::SungAudio)> d)
            : juce::ThreadWithProgressWindow (u ("Cantando..."), true, true, 20000),
              singer (std::move (s)), bank (std::move (b)), plan (std::move (p)), done (std::move (d)) {}

        void run() override
        {
            if (! singer->isLoaded())
            {
                setProgress (-1.0);
                setStatusMessage (u ("Cargando la voz..."));
                if (error = singer->load (bank); error.isNotEmpty())
                    return;
            }
            setStatusMessage (u ("Cantando con el procesador. Al cancelar, puede tardar unos segundos en parar."));
            error = singing::singPlan (*singer, plan, audio, [this] (double p)
            {
                setProgress (p);
                return ! threadShouldExit();
            });
        }

        void threadComplete (bool cancelled) override
        {
            if (cancelled && error.isEmpty())
                error = u ("Cancelado.");
            if (done)
                done (error, std::move (plan), std::move (audio));
            delete this;
        }

    private:
        std::shared_ptr<singing::Singer> singer;
        std::shared_ptr<const singing::VoiceBank> bank;
        singing::VocalPlan plan;
        singing::SungAudio audio;
        std::function<void (juce::String, singing::VocalPlan, singing::SungAudio)> done;
        juce::String error;
    };

    class SingPanel::InstallJob final : public juce::ThreadWithProgressWindow
    {
    public:
        InstallJob (juce::File z, std::function<void (juce::String)> d)
            : juce::ThreadWithProgressWindow (u ("Instalando la voz..."), true, true), zip (std::move (z)), done (std::move (d)) {}

        void run() override
        {
            const auto report = [this] (double p, const juce::String& text)
            {
                setProgress (p);
                setStatusMessage (text);
                return ! threadShouldExit();
            };
            error = zip == juce::File() ? singing::downloadVoice (singing::chiaki(), report)
                                        : singing::installVoiceZip (singing::chiaki(), zip, report);
        }

        void threadComplete (bool cancelled) override
        {
            if (cancelled && error.isEmpty())
                error = u ("Cancelado.");
            if (done)
                done (error);
            delete this;
        }

    private:
        juce::File zip;
        std::function<void (juce::String)> done;
        juce::String error;
    };

    // =====================================================================================
    SingPanel::SingPanel (studio::StudioEngine& st, juce::PropertiesFile& s, int trackIndex, int clipIndex)
        : studio (st), settings (s), project (st.getProjectFolder())
    {
        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        titleLabel.setText (u ("Cantar con letra"), juce::dontSendNotification);
        style (lyricsLabel, u ("Letra: una sílaba por nota"));
        style (planLabel, u ("Qué se canta en cada nota"));
        style (helpLabel, u ("«_» alarga la sílaba a la nota siguiente (luna_)  ·  «~» junta dos vocales en una nota (te~amo)  ·  «-» las separa (su-a-ve)"), true, 13.0f);
        style (statusLabel, {});
        statusLabel.setJustificationType (juce::Justification::topLeft);
        style (voiceLabel, {});
        style (creditLabel, u ("Si publicas la canción, pon el crédito: ") + singing::chiaki().credit, true, 13.0f);
        style (languageLabel, u ("Idioma"));
        style (octaveLabel, u ("Altura"));
        style (targetLabel, u ("Dónde se pone"));
        for (auto* l : { &titleLabel, &lyricsLabel, &planLabel, &helpLabel, &statusLabel, &voiceLabel, &creditLabel, &languageLabel, &octaveLabel, &targetLabel })
            addAndMakeVisible (*l);

        for (auto* e : { &lyricsEditor, &planView })
        {
            e->setMultiLine (true, true);
            e->setReturnKeyStartsNewLine (true);
            e->setFont (ui::makeFont (15.0f));
            e->setScrollbarsShown (true);
            addAndMakeVisible (*e);
        }
        planView.setReadOnly (true);
        planView.setCaretVisible (false);
        lyricsEditor.setInputRestrictions (8000);
        lyricsEditor.setTextToShowWhenEmpty (u ("Escribe o pega aquí la letra de esta toma"), ui::Colours::textDim);
        lyricsEditor.onTextChange = [this] { startTimer (200); };

        languageBox.addItem (u ("Español (España)"), 1);
        languageBox.addItem (u ("Español (América)"), 2);
        languageBox.addItem (u ("Inglés"), 3);
        octaveBox.addItem (u ("Dos octavas abajo"), 1);
        octaveBox.addItem (u ("Una octava abajo"), 2);
        octaveBox.addItem (u ("Como está escrita"), 3);
        octaveBox.addItem (u ("Una octava arriba"), 4);
        octaveBox.addItem (u ("Dos octavas arriba"), 5);
        for (auto* b : { &languageBox, &octaveBox })
        {
            b->onChange = [this] { replan(); };
            addAndMakeVisible (*b);
        }
        targetBox.onChange = [this] { targetTrackId = std::max (0, targetBox.getSelectedId() - 100); };
        addAndMakeVisible (targetBox);

        const auto knob = [this] (Knob& k, const juce::String& name, double lo, const juce::String& tip)
        {
            style (k.label, name);
            k.slider.setRange (lo, 100.0, 1.0);
            k.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 24);
            k.slider.setTooltip (tip);
            k.label.setTooltip (tip);
            addAndMakeVisible (k.label);
            addAndMakeVisible (k.slider);
        };
        knob (expression, u ("Expresión"), 0.0, u ("Vibrato y portamentos. Más bajo: más recta"));
        knob (breath, u ("Aire"), -100.0, u ("Más alto: más susurrada"));
        knob (tension, juce::String::fromUTF8 (i18n::trc ("voz", "Fuerza")), -100.0, u ("Más bajo: suave. Más alto: con más empuje"));
        knob (gender, u ("Carácter"), -100.0, u ("Más bajo: aniñada. Más alto: más grave (unos 40, voz de chico)"));
        draftToggle.setButtonText (u ("Borrador (más rápido, peor timbre)"));
        addAndMakeVisible (draftToggle);

        installButton.setButtonText (u ("Descargar la voz (unos 450 MB)"));
        installButton.onClick = [this] { askAndInstall ({}); };
        zipButton.setButtonText (u ("Instalar desde un zip..."));
        zipButton.setTooltip (u ("Si ya has descargado Chiaki.zip de su página oficial"));
        zipButton.onClick = [this]
        {
            chooser = std::make_unique<juce::FileChooser> (u ("Zip de la voz"), juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"), "*.zip");
            std::weak_ptr<bool> weak = alive;
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() != nullptr && fc.getResult().existsAsFile())
                    askAndInstall (fc.getResult());
            });
        };
        termsButton.setButtonText (u ("Condiciones de uso"));
        termsButton.onClick = [] { juce::URL (singing::chiaki().termsUrl).launchInDefaultBrowser(); };
        removeButton.setButtonText (u ("Borrar la voz"));
        removeButton.onClick = [this]
        {
            std::weak_ptr<bool> weak = alive;
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Borrar la voz"),
                u ("Se libera su espacio en el disco. Lo que ya está cantado no se toca, y se puede volver a descargar."), u ("Borrar"), u ("Cancelar"), this,
                juce::ModalCallbackFunction::create ([this, weak] (int ok)
                {
                    if (weak.lock() == nullptr || ok == 0 || busy)
                        return;
                    singer = std::make_shared<singing::Singer>();       // suelta los archivos antes de borrarlos
                    if (! singing::removeVoice (singing::chiaki()))
                        showMessage (u ("Borrar la voz"), u ("No se pudo borrar todo: puede que otro programa la esté usando."), true);
                    refreshVoice();
                }));
        };
        singButton.setButtonText (u ("Cantar"));
        ui::setPrimary (singButton);
        singButton.onClick = [this] { sing(); };
        closeButton.setButtonText (u ("Cerrar"));
        closeButton.onClick = [this] { if (onClose) onClose(); };
        for (auto* b : { &installButton, &zipButton, &termsButton, &removeButton, &singButton, &closeButton })
            addAndMakeVisible (*b);

        // --- De dónde sale la melodía ---
        singing::VocalSettings initial;
        const auto saved = juce::JSON::parse (settings.getValue (optionsKey));
        singing::languageFromCode (saved.getProperty ("language", "es").toString().toStdString(), initial.language);
        initial.lyrics = settings.getValue (draftLyricsKey);

        if (! juce::isPositiveAndBelow (trackIndex, studio.getNumTracks())
            || ! juce::isPositiveAndBelow (clipIndex, static_cast<int> (studio.getTrack (trackIndex).clips.size())))
        {
            error = u ("La toma ya no existe.");
        }
        else
        {
            const auto placed = studio.getTrack (trackIndex).clips[static_cast<size_t> (clipIndex)];
            const auto clip = studio.getClip (placed.clipId);
            const double rate = studio.getSampleRate();
            if (clip != nullptr && clip->isMidi())
            {
                melody = singing::melodyOfClip (studio, trackIndex, clipIndex);
                melodyStart = placed.start;
                if (melody.empty())
                    error = u ("Esta toma no tiene notas: escribe antes la melodía en el piano roll.");
                // Si esta misma melodía ya se cantó, se sigue con aquella letra
                for (int t = 0; t < studio.getNumTracks() && replacedClip == 0; ++t)
                    for (const auto& c : studio.getTrack (t).clips)
                    {
                        const auto audio = studio.getClip (c.clipId);
                        if (audio == nullptr || audio->isMidi())
                            continue;
                        const auto shared = std::min (c.end(), placed.end()) - std::max (c.start, placed.start);
                        const auto record = shared * 2 > c.length ? singing::readVocalRecord (audio->file) : std::nullopt;
                        if (record && std::abs (static_cast<double> (c.start - c.offset - placed.start) / rate + record->origin) < 0.05)
                        {
                            initial = record->settings;
                            targetTrackId = studio.getTrack (t).id;
                            replacedClip = c.clipId;
                            break;
                        }
                    }
            }
            else if (const auto record = clip != nullptr ? singing::readVocalRecord (clip->file) : std::nullopt; record && rate > 0.0)
            {
                melody = record->melody;
                melodyStart = placed.start - placed.offset + static_cast<std::int64_t> (std::llround (record->origin * rate));
                initial = record->settings;
                targetTrackId = studio.getTrack (trackIndex).id;
                replacedClip = placed.clipId;
            }
            else
                error = u ("Esta toma no la ha cantado el programa: no hay letra que cambiar.");
        }

        fillTargets();
        applySettings (initial);
        refreshVoice();
        setSize (860, 690);
    }

    SingPanel::~SingPanel()
    {
        *alive = false;
        stopTimer();
        if (error.isEmpty())
            rememberSettings();
    }

    void SingPanel::rememberSettings()
    {
        auto* o = new juce::DynamicObject();
        const juce::var options (o);
        o->setProperty ("language", singing::languageCode (currentSettings().language));
        settings.setValue (optionsKey, juce::JSON::toString (options, true));
        settings.setValue (draftLyricsKey, lyricsEditor.getText());
    }

    // =====================================================================================
    singing::VocalSettings SingPanel::currentSettings() const
    {
        singing::VocalSettings s;
        s.lyrics = lyricsEditor.getText();
        s.language = languageBox.getSelectedId() == 3 ? singing::Language::english
                   : languageBox.getSelectedId() == 2 ? singing::Language::spanishAmerican : singing::Language::spanish;
        s.transpose = (octaveBox.getSelectedId() - 3) * 12;
        s.sound = { expression.slider.getValue(), breath.slider.getValue(), tension.slider.getValue(), gender.slider.getValue(), draftToggle.getToggleState() };
        s.sound.breathCurve = breathCurve;          // no se ven aquí, pero volver a cantar no las pierde
        s.sound.tensionCurve = tensionCurve;
        return s;
    }

    void SingPanel::applySettings (const singing::VocalSettings& s)
    {
        lyricsEditor.setText (s.lyrics, false);
        languageBox.setSelectedId (s.language == singing::Language::english ? 3 : s.language == singing::Language::spanishAmerican ? 2 : 1, juce::dontSendNotification);
        octaveBox.setSelectedId (juce::jlimit (1, 5, 3 + juce::roundToInt (s.transpose / 12.0)), juce::dontSendNotification);
        expression.slider.setValue (s.sound.expression, juce::dontSendNotification);
        breath.slider.setValue (s.sound.breath, juce::dontSendNotification);
        tension.slider.setValue (s.sound.tension, juce::dontSendNotification);
        gender.slider.setValue (s.sound.gender, juce::dontSendNotification);
        draftToggle.setToggleState (s.sound.draft, juce::dontSendNotification);
        breathCurve = s.sound.breathCurve;
        tensionCurve = s.sound.tensionCurve;
        replan();
    }

    void SingPanel::setLyrics (const juce::String& text)
    {
        lyricsEditor.setText (text, false);
        replan();
    }

    void SingPanel::fillTargets()
    {
        targetBox.clear (juce::dontSendNotification);
        targetBox.addItem (u ("En una pista nueva"), newTrackId);
        int selected = newTrackId;
        for (int t = 0; t < studio.getNumTracks(); ++t)
        {
            const auto& track = studio.getTrack (t);
            if (track.isMidi() || ! track.takesClips() || track.isFrozen())
                continue;
            targetBox.addItem (juce::String (t + 1) + ". " + track.name, 100 + track.id);
            if (track.id == targetTrackId)
                selected = 100 + track.id;
        }
        targetBox.setSelectedId (selected, juce::dontSendNotification);
        targetTrackId = std::max (0, selected - 100);
    }

    void SingPanel::timerCallback()
    {
        stopTimer();
        replan();
    }

    void SingPanel::replan()
    {
        plan = singing::planVocal (currentSettings(), melody, bank.get());
        planView.setText (plan.describe(), false);
        juce::String text = juce::String (static_cast<int> (plan.melody.size())) + u (" notas  ·  la letra necesita ") + juce::String (plan.lyrics.notesNeeded());
        const bool empty = lyricsEditor.getText().trim().isEmpty();
        if (! empty)
            for (const auto& line : plan.errors)
                text << "\n" << line;
        if (plan.ok())
            for (const auto& line : plan.warnings)
                text << "\n" << line;
        statusLabel.setText (text, juce::dontSendNotification);
        statusLabel.setColour (juce::Label::textColourId, plan.ok() || empty ? ui::Colours::text : ui::Colours::brassLight);
        singButton.setEnabled (plan.ok() && bank != nullptr && ! busy);
    }

    void SingPanel::refreshVoice()
    {
        const auto& voice = singing::chiaki();
        juce::String reason;
        const bool possible = singing::canSing (reason);
        bank = possible ? singing::installedVoice (voice) : nullptr;
        voiceLabel.setText (! possible ? reason
                            : bank != nullptr ? u ("Voz: ") + voice.name + " " + bank->version
                                              : u ("Falta la voz CHiAKi: se descarga una vez y canta en tu equipo, sin enviar nada."),
                            juce::dontSendNotification);
        const bool missing = bank == nullptr;
        for (auto* b : { &installButton, &zipButton })
        {
            b->setVisible (missing);
            b->setEnabled (possible && ! busy);
        }
        removeButton.setVisible (! missing);
        removeButton.setEnabled (! busy);
        closeButton.setEnabled (! busy);
        replan();
        resized();
    }

    void SingPanel::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon, title, text, {}, this);
    }

    // =====================================================================================
    void SingPanel::askAndInstall (const juce::File& zip)
    {
        if (busy)
            return;
        std::weak_ptr<bool> weak = alive;
        const auto text = u ("CHiAKi es una voz de Suzukaze Chiaki, gratuita y con condiciones de uso propias. En resumen:\n\n"
                             "- Puedes publicar y vender lo que cantes con ella, poniendo el crédito.\n"
                             "- No puedes hacerte pasar por ella ni usarla para difamar o acosar a nadie.\n"
                             "- No puedes repartir ni vender sus archivos, ni extraer lo que hay dentro de sus modelos.\n"
                             "- Los modelos entrenados con su audio no se pueden usar comercialmente sin permiso.\n\n"
                             "Las condiciones completas están en ") + juce::String (singing::chiaki().termsUrl);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Condiciones de uso de la voz"), text,
                                            zip == juce::File() ? u ("Acepto y descargar") : u ("Acepto e instalar"), u ("Cancelar"), this,
                                            juce::ModalCallbackFunction::create ([this, weak, zip] (int ok)
                                            {
                                                if (weak.lock() != nullptr && ok != 0)
                                                    install (zip);
                                            }));
    }

    void SingPanel::install (const juce::File& zip)
    {
        if (busy)
            return;
        busy = true;
        refreshVoice();
        std::weak_ptr<bool> weak = alive;
        auto* job = new InstallJob (zip, [this, weak] (juce::String problem)
        {
            if (weak.lock() == nullptr)
                return;
            busy = false;
            refreshVoice();
            if (problem.isNotEmpty())
                showMessage (u ("Instalar la voz"), problem, problem != u ("Cancelado."));
        });
        job->launchThread();
    }

    void SingPanel::sing()
    {
        stopTimer();
        replan();
        if (busy || ! plan.ok() || bank == nullptr)
            return;
        if (studio.isRecording() || studio.getProjectFolder() != project)
        {
            showMessage (u ("Cantar"), u ("No se puede cantar mientras se graba, ni si has cambiado de proyecto."), true);
            return;
        }
        busy = true;
        rememberSettings();
        refreshVoice();
        std::weak_ptr<bool> weak = alive;
        auto* job = new SingJob (singer, bank, plan, [this, weak] (juce::String problem, singing::VocalPlan sung, singing::SungAudio audio)
        {
            if (weak.lock() == nullptr)
                return;
            busy = false;
            if (problem.isEmpty() && studio.getProjectFolder() != project)
                problem = u ("El proyecto ha cambiado: lo cantado no se ha puesto en ninguna pista.");
            if (problem.isEmpty())
            {
                int index = targetTrackId > 0 ? studio.trackIndexForId (targetTrackId) : -1;
                std::vector<int> replaced;
                if (index >= 0 && replacedClip > 0)
                    replaced.push_back (replacedClip);
                problem = singing::placeVocal (studio, index, u ("Voz"), sung, audio, melodyStart, replaced);
                if (index >= 0)
                {
                    // Volver a cantar sustituye a lo que se acaba de poner
                    targetTrackId = studio.getTrack (index).id;
                    replacedClip = 0;
                }
            }
            fillTargets();
            refreshVoice();
            if (problem.isNotEmpty())
                showMessage (u ("Cantar"), problem, problem != u ("Cancelado."));
        });
        job->launchThread();
    }

    // =====================================================================================
    void SingPanel::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
        ui::drawPlate (g, getLocalBounds().reduced (6).toFloat(), true, 10.0f);
    }

    void SingPanel::resized()
    {
        auto area = getLocalBounds().reduced (24, 20);
        titleLabel.setBounds (area.removeFromTop (28));
        area.removeFromTop (4);

        auto buttons = area.removeFromBottom (34);
        closeButton.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (8);
        singButton.setBounds (buttons.removeFromRight (170));
        buttons.removeFromRight (12);
        creditLabel.setBounds (buttons);
        area.removeFromBottom (10);

        auto voice = area.removeFromBottom (30);
        termsButton.setBounds (voice.removeFromRight (160));
        voice.removeFromRight (8);
        if (bank != nullptr)
            removeButton.setBounds (voice.removeFromRight (130));
        else
        {
            zipButton.setBounds (voice.removeFromRight (180));
            voice.removeFromRight (8);
            installButton.setBounds (voice.removeFromRight (240));
        }
        voice.removeFromRight (8);
        // Sin la voz, el texto no cabe al lado de los botones: va encima
        if (bank != nullptr)
            voiceLabel.setBounds (voice);
        else
            voiceLabel.setBounds (area.removeFromBottom (28));
        area.removeFromBottom (8);

        constexpr int rowHeight = 30, gap = 6, labelWidth = 104;
        auto controls = area.removeFromBottom (4 * rowHeight + 3 * gap);
        auto left = controls.removeFromLeft (controls.getWidth() / 2 - 8);
        controls.removeFromLeft (16);
        const auto row = [] (juce::Rectangle<int>& r) { const auto out = r.removeFromTop (rowHeight); r.removeFromTop (gap); return out; };
        const auto pair = [] (juce::Rectangle<int> r, juce::Component& label, juce::Component& control)
        {
            label.setBounds (r.removeFromLeft (labelWidth));
            control.setBounds (r);
        };
        pair (row (left), languageLabel, languageBox);
        pair (row (left), octaveLabel, octaveBox);
        pair (row (left), targetLabel, targetBox);
        draftToggle.setBounds (row (left));
        pair (row (controls), expression.label, expression.slider);
        pair (row (controls), breath.label, breath.slider);
        pair (row (controls), tension.label, tension.slider);
        pair (row (controls), gender.label, gender.slider);
        area.removeFromBottom (10);

        statusLabel.setBounds (area.removeFromBottom (74));
        area.removeFromBottom (4);
        helpLabel.setBounds (area.removeFromBottom (24));
        area.removeFromBottom (4);
        auto lyrics = area.removeFromLeft (area.getWidth() / 2 - 6);
        area.removeFromLeft (12);
        lyricsLabel.setBounds (lyrics.removeFromTop (24));
        lyricsEditor.setBounds (lyrics);
        planLabel.setBounds (area.removeFromTop (24));
        planView.setBounds (area);
    }
}
