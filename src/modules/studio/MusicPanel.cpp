#include "modules/studio/MusicPanel.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr const char* styleKey = "music.style";
        constexpr const char* modelKey = "music.model";

        void style (juce::Label& l, const juce::String& text, bool dim = false, float size = 14.0f)
        {
            l.setText (text, juce::dontSendNotification);
            l.setFont (ui::makeFont (size));
            l.setColour (juce::Label::textColourId, dim ? ui::Colours::textDim : ui::Colours::text);
        }

        juce::String gigabytes (juce::int64 bytes) { return juce::String (static_cast<double> (bytes) / 1.0e9, 1) + " GB"; }
    }

    // =====================================================================================
    class MusicPanel::GenerateJob final : public juce::ThreadWithProgressWindow
    {
    public:
        using Finished = std::function<void (juce::String error, juce::String warning, std::vector<generation::MusicTake>)>;
        GenerateJob (generation::MusicInstall i, std::shared_ptr<generation::MusicRequest> r, Finished f)
            : juce::ThreadWithProgressWindow (u ("Generando música..."), true, true, 20000), install (std::move (i)), request (std::move (r)), done (std::move (f)) {}

        void run() override
        {
            const generation::MusicReport report {
                [this] (const juce::String& stage)
                {
                    setStatusMessage (stage == "loading" ? u ("Cargando el modelo en la tarjeta gráfica. La primera vez tarda más.")
                                                         : u ("Generando las tomas. Puede tardar unos minutos."));
                },
                [this] (double p) { setProgress (p); return ! threadShouldExit(); } };
            error = generation::generateMusic (install, *request, takes, warning, report);
        }

        void threadComplete (bool cancelled) override
        {
            if (cancelled && error.isEmpty() && takes.empty())
                error = u ("Cancelado.");
            if (done)
                done (error, warning, std::move (takes));
            delete this;
        }

    private:
        generation::MusicInstall install;
        std::shared_ptr<generation::MusicRequest> request;
        Finished done;
        std::vector<generation::MusicTake> takes;
        juce::String error, warning;
    };

    class MusicPanel::InstallJob final : public juce::ThreadWithProgressWindow
    {
    public:
        InstallJob (const generation::MusicModel& m, std::function<void (juce::String)> d)
            : juce::ThreadWithProgressWindow (u ("Instalando el modelo de música..."), true, true, 20000), model (m), done (std::move (d)) {}

        void run() override
        {
            error = generation::installMusicModel (model, [this] (double p, const juce::String& text)
            {
                setProgress (p);
                setStatusMessage (text);
                return ! threadShouldExit();
            });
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
        const generation::MusicModel& model;
        std::function<void (juce::String)> done;
        juce::String error;
    };

    // =====================================================================================
    MusicPanel::MusicPanel (studio::StudioEngine& st, juce::PropertiesFile& s, int selectedTrack, RunStudioJob run)
        : studio (st), settings (s), runStudioJob (std::move (run)), project (st.getProjectFolder())
    {
        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        titleLabel.setText (u ("Música con IA"), juce::dontSendNotification);
        style (introLabel, u ("Un modelo de IA vuelve a tocar tus pistas con un sonido más real. Funciona en tu tarjeta gráfica, sin enviar nada. "
                              "Cada toma sale distinta y va a una pista nueva: las tuyas no se cambian."), true);
        introLabel.setJustificationType (juce::Justification::topLeft);
        style (styleLabel, u ("Cómo tiene que sonar (en inglés funciona mejor)"));
        style (modelLabel, u ("Modelo"));
        style (sourceLabel, u ("A partir de"));
        style (rangeLabel, u ("Tramo"));
        style (takesLabel, u ("Tomas"));
        style (fidelityLabel, u ("Parecido"));
        style (holdLabel, u ("Melodía"));
        style (statusLabel, {});
        statusLabel.setJustificationType (juce::Justification::topLeft);
        style (creditLabel, {}, true, 13.0f);
        for (auto* l : { &titleLabel, &introLabel, &styleLabel, &modelLabel, &sourceLabel, &rangeLabel, &takesLabel, &fidelityLabel, &holdLabel, &statusLabel, &creditLabel })
            addAndMakeVisible (*l);

        for (auto* l : { &introLabel, &statusLabel })
            l->setMinimumHorizontalScale (1.0f);        // en dos líneas, no apretado en una
        styleEditor.setMultiLine (true, true);
        styleEditor.setFont (ui::makeFont (15.0f));
        styleEditor.setInputRestrictions (2000);
        styleEditor.setTextToShowWhenEmpty (u ("Por ejemplo: electro swing with a live brass section, upright piano, punchy kick, small club room"), ui::Colours::textDim);
        styleEditor.setText (settings.getValue (styleKey), false);
        styleEditor.onTextChange = [this] { refresh(); };
        addAndMakeVisible (styleEditor);

        const auto& models = generation::musicModels();
        for (std::size_t i = 0; i < models.size(); ++i)
            modelBox.addItem (models[i].name, static_cast<int> (i) + 1);
        const auto* saved = generation::findMusicModel (settings.getValue (modelKey));
        modelBox.setSelectedId (saved != nullptr ? static_cast<int> (saved - models.data()) + 1 : 1, juce::dontSendNotification);
        modelBox.onChange = [this] { refresh(); };

        sourceBox.addItem (u ("Todas las pistas que suenan"), 1);
        if (juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks()) && ! studio.getTrack (selectedTrack).isBus() && ! studio.getTrack (selectedTrack).clips.empty())
        {
            selectedTrackId = studio.getTrack (selectedTrack).id;
            sourceBox.addItem (u ("Solo la pista elegida: ") + studio.getTrack (selectedTrack).name, 2);
        }
        sourceBox.setSelectedId (1, juce::dontSendNotification);

        const double rate = studio.getSampleRate();
        const auto seconds = [rate] (std::int64_t samples) { return rate > 0.0 ? juce::String (juce::roundToInt (static_cast<double> (samples) / rate)) + " s" : juce::String(); };
        rangeBox.addItem (u ("Toda la canción") + " (" + seconds (studio.getProjectLength()) + ")", 1);
        const auto loop = studio.getLoopEnd() - studio.getLoopStart();
        if (loop > 0)
            rangeBox.addItem (u ("El tramo del bucle") + " (" + seconds (loop) + ")", 2);
        rangeBox.setSelectedId (loop > 0 && rate > 0.0 && static_cast<double> (loop) / rate >= generation::shortestMusic ? 2 : 1, juce::dontSendNotification);
        for (int i = 1; i <= 6; ++i)
            takesBox.addItem (juce::String (i), i);
        takesBox.setSelectedId (3, juce::dontSendNotification);
        for (auto* b : { &modelBox, &sourceBox, &rangeBox, &takesBox })
            addAndMakeVisible (*b);

        const auto knob = [this] (juce::Slider& slider, double value, const juce::String& tip)
        {
            slider.setRange (0.0, 100.0, 1.0);
            slider.setValue (value, juce::dontSendNotification);
            slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 24);
            slider.setTooltip (tip);
            addAndMakeVisible (slider);
        };
        knob (fidelity, 50.0, u ("Más alto: sigue más tu canción. Más bajo: el modelo se toma más libertades"));
        knob (hold, 15.0, u ("Cuánto queda de tu sonido. Súbelo un poco si pierde la melodía"));
        muteToggle.setButtonText (u ("Silenciar las pistas de origen al terminar"));
        muteToggle.setToggleState (true, juce::dontSendNotification);
        muteToggle.setTooltip (u ("Suena la primera toma en lugar de tus pistas. Si no, las tomas quedan en silencio"));
        addAndMakeVisible (muteToggle);

        installButton.onClick = [this] { askAndInstall(); };
        removeButton.setButtonText (u ("Borrar el modelo"));
        removeButton.onClick = [this] { askAndRemove(); };
        generateButton.setButtonText (u ("Generar"));
        ui::setPrimary (generateButton);
        generateButton.onClick = [this] { generate(); };
        closeButton.setButtonText (u ("Cerrar"));
        closeButton.onClick = [this] { if (onClose) onClose(); };
        for (auto* b : { &installButton, &removeButton, &generateButton, &closeButton })
            addAndMakeVisible (*b);
        refresh();
        setSize (760, 600);
    }

    MusicPanel::~MusicPanel()
    {
        *alive = false;
        rememberSettings();
    }

    void MusicPanel::rememberSettings()
    {
        settings.setValue (styleKey, styleEditor.getText());
        settings.setValue (modelKey, chosenModel().id);
    }

    const generation::MusicModel& MusicPanel::chosenModel() const
    {
        const auto& models = generation::musicModels();
        return models[static_cast<std::size_t> (juce::jlimit (0, static_cast<int> (models.size()) - 1, modelBox.getSelectedId() - 1))];
    }

    void MusicPanel::refresh()
    {
        const auto& model = chosenModel();
        const auto& engine = generation::musicEngine();
        const bool hasModel = generation::installedModel (model) != juce::File();
        const bool installed = generation::installedEngine() != juce::File() && hasModel;
        // Con el modelo ya bajado puede faltar solo el motor (al cambiar de versión)
        const auto download = hasModel ? juce::File::descriptionOfSizeInBytes (engine.size) : gigabytes (model.size);
        statusLabel.setText (u (model.description) + "\n" + (installed ? u ("Instalado.") : (hasModel ? u ("Falta el motor: ") : u ("Se descarga una vez: ")) + download + "."), juce::dontSendNotification);
        creditLabel.setText (u ("Crédito para la canción: ") + model.credit + u (". En YouTube hay que indicar que tiene audio hecho con IA."), juce::dontSendNotification);
        installButton.setButtonText (u ("Descargar") + " (" + download + ")");
        installButton.setVisible (! installed);
        installButton.setEnabled (! busy);
        removeButton.setVisible (installed);
        removeButton.setEnabled (! busy);
        generateButton.setEnabled (installed && ! busy && styleEditor.getText().trim().isNotEmpty());
        closeButton.setEnabled (! busy);
    }

    void MusicPanel::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon, title, text, {}, this);
    }

    void MusicPanel::askAndInstall()
    {
        const auto& model = chosenModel();
        const auto& engine = generation::musicEngine();
        juce::String list;
        if (generation::installedModel (model) == juce::File())
            list << "- " << model.name << ", " << gigabytes (model.size) << " (" << model.licence << ")\n";
        if (generation::installedEngine() == juce::File())
            list << "- " << engine.name << " " << engine.version << ", " << juce::File::descriptionOfSizeInBytes (engine.size) << " (" << engine.licence << ")\n";
        const auto text = u ("Se van a descargar:\n\n") + list + "\n"
                        + u ("Se comprueba que son exactamente las versiones revisadas. Si cancelas, la próxima vez sigue donde se quedó.");
        std::weak_ptr<bool> weak = alive;
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Descargar el modelo de música"), text, u ("Descargar"), u ("Cancelar"), this,
            juce::ModalCallbackFunction::create ([this, weak, &model] (int ok)
            {
                if (weak.lock() == nullptr || ok == 0 || busy)
                    return;
                busy = true;
                refresh();
                auto* job = new InstallJob (model, [this, weak] (juce::String problem)
                {
                    if (weak.lock() == nullptr)
                        return;
                    busy = false;
                    refresh();
                    if (problem.isNotEmpty() && problem != u ("Cancelado."))
                        showMessage (u ("Descargar el modelo de música"), problem, true);
                });
                job->launchThread();
            }));
    }

    void MusicPanel::askAndRemove()
    {
        const auto& model = chosenModel();
        std::weak_ptr<bool> weak = alive;
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Borrar el modelo"),
            u ("Se libera su espacio en el disco. Las tomas ya generadas no se tocan, y se puede volver a descargar."), u ("Borrar"), u ("Cancelar"), this,
            juce::ModalCallbackFunction::create ([this, weak, &model] (int ok)
            {
                if (weak.lock() == nullptr || ok == 0 || busy)
                    return;
                if (! generation::removeMusicModel (model))
                    showMessage (u ("Borrar el modelo"), u ("No se pudo borrar todo: puede que otro programa lo esté usando."), true);
                refresh();
            }));
    }

    void MusicPanel::generate()
    {
        const auto title = u ("Música con IA");
        if (busy)
            return;
        if (studio.isRecording() || studio.getProjectFolder() != project)
        {
            showMessage (title, u ("No se puede generar mientras se graba, ni si has cambiado de proyecto."), true);
            return;
        }
        juce::String problem;
        const auto install = generation::findInstall (chosenModel().id, problem);
        if (! install)
        {
            showMessage (title, problem, true);
            return;
        }
        std::vector<int> tracks;
        if (sourceBox.getSelectedId() == 2)
        {
            if (const int t = studio.trackIndexForId (selectedTrackId); t >= 0)
                tracks.push_back (t);
        }
        else
            tracks = generation::defaultSourceTracks (studio);
        std::vector<int> ids;
        for (const int t : tracks)
            ids.push_back (studio.getTrack (t).id);
        const auto range = rangeBox.getSelectedId() == 2 ? studio::StudioEngine::RenderRange { studio.getLoopStart(), studio.getLoopEnd() }
                                                         : studio::StudioEngine::RenderRange { 0, studio.getProjectLength() };

        const auto request = std::make_shared<generation::MusicRequest>();
        request->style = styleEditor.getText().trim();
        request->fidelity = fidelity.getValue() / 100.0;
        request->melodyHold = hold.getValue() / 100.0;
        for (int i = 0; i < takesBox.getSelectedId(); ++i)
            request->seeds.push_back (static_cast<juce::uint32> (juce::Random::getSystemRandom().nextInt64()));
        const auto& map = studio.getTempoMap();
        const double rate = studio.getSampleRate();
        const double first = map.beatAt (range.from, rate), last = map.beatAt (range.to - 1, rate);
        if (const double bpm = map.bpmAtSeconds (map.secondsAtBeat (first)); std::abs (bpm - map.bpmAtSeconds (map.secondsAtBeat (last))) < 0.01)
            request->bpm = bpm;
        request->beatsPerBar = map.beatsPerBarOfBar (map.positionAtBeat (first).bar);

        busy = true;
        rememberSettings();
        refresh();
        std::weak_ptr<bool> weak = alive;
        const bool mute = muteToggle.getToggleState();
        const auto finish = [this, title] (const juce::String& error)
        {
            busy = false;
            refresh();
            if (error.isNotEmpty() && error != u ("Cancelado.") && error != u ("Exportación cancelada."))
                showMessage (title, error, true);
        };
        // Primero, el audio de las pistas (con el motor del estudio); después, el modelo, que ya no lo necesita
        runStudioJob (u ("Preparando el audio de las pistas..."),
            [&engine = studio, tracks, range, request] (const std::function<bool (double)>& keepGoing) { return generation::renderSource (engine, tracks, range, request->source, keepGoing); },
            [this, weak, finish, install, request, ids, mute, range, title] (const juce::String& error)
            {
                if (weak.lock() == nullptr)
                    return;
                if (error.isNotEmpty())
                {
                    finish (error);
                    return;
                }
                auto* job = new GenerateJob (*install, request, [this, weak, finish, install, request, ids, mute, range, title] (juce::String failure, juce::String warning, std::vector<generation::MusicTake> takes)
                {
                    if (weak.lock() == nullptr)
                        return;
                    if (failure.isEmpty() && studio.getProjectFolder() != project)
                        failure = u ("El proyecto ha cambiado: las tomas no se han puesto en ninguna pista.");
                    std::vector<generation::PlacedMusic> placed;
                    if (failure.isEmpty())
                        failure = generation::placeMusic (studio, takes, *request, *install->info, "IA", range.from, ids, mute, placed);
                    finish (failure);
                    if (failure.isEmpty())
                        showMessage (title, juce::String (static_cast<int> (placed.size())) + u (" tomas en pistas nuevas. Escúchalas una a una (quita el silencio a la que quieras oír) y borra las que no te gusten.")
                                                + (warning.isNotEmpty() ? "\n\n" + warning : juce::String()), warning.isNotEmpty());
                });
                job->launchThread();
            });
    }

    // =====================================================================================
    void MusicPanel::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
        ui::drawPlate (g, getLocalBounds().reduced (6).toFloat(), true, 10.0f);
    }

    void MusicPanel::resized()
    {
        auto area = getLocalBounds().reduced (24, 20);
        titleLabel.setBounds (area.removeFromTop (28));
        introLabel.setBounds (area.removeFromTop (44));
        area.removeFromTop (6);
        auto buttons = area.removeFromBottom (34);
        closeButton.setBounds (buttons.removeFromRight (110));
        buttons.removeFromRight (8);
        generateButton.setBounds (buttons.removeFromRight (170));
        area.removeFromBottom (8);
        creditLabel.setBounds (area.removeFromBottom (24));
        area.removeFromBottom (4);

        constexpr int rowHeight = 30, gap = 6, labelWidth = 96;
        auto status = area.removeFromBottom (48);
        auto action = status.removeFromRight (190).withSizeKeepingCentre (190, 32);
        installButton.setBounds (action);
        removeButton.setBounds (action);
        status.removeFromRight (8);
        statusLabel.setBounds (status);
        area.removeFromBottom (gap);

        auto controls = area.removeFromBottom (4 * rowHeight + 3 * gap);
        const auto row = [&controls] { const auto r = controls.removeFromTop (rowHeight); controls.removeFromTop (gap); return r; };
        const auto pair = [] (juce::Rectangle<int> r, juce::Component& label, juce::Component& control)
        {
            label.setBounds (r.removeFromLeft (labelWidth));
            control.setBounds (r);
        };
        const auto two = [&row, &pair] (juce::Component& l1, juce::Component& c1, juce::Component& l2, juce::Component& c2)
        {
            auto r = row();
            pair (r.removeFromLeft (r.getWidth() / 2 - 8), l1, c1);
            r.removeFromLeft (16);
            pair (r, l2, c2);
        };
        two (modelLabel, modelBox, takesLabel, takesBox);
        two (sourceLabel, sourceBox, rangeLabel, rangeBox);
        two (fidelityLabel, fidelity, holdLabel, hold);
        muteToggle.setBounds (row());
        area.removeFromBottom (10);
        styleLabel.setBounds (area.removeFromTop (24));
        styleEditor.setBounds (area);
    }
}
