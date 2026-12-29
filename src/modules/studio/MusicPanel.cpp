#include "modules/studio/MusicPanel.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "practice/TrackLoader.h"
#include "theory/MusicTheory.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <utility>
#include <initializer_list>
#include <algorithm>
#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr const char* styleKey = "music.style";
        constexpr const char* modelKey = "music.model";
        constexpr const char* fromKey = "music.from";
        constexpr const char* fileKey = "music.file";
        constexpr const char* secondsKey = "music.seconds";
        constexpr const char* lyricsKey = "music.lyrics";
        constexpr const char* languageKey = "music.language";
        constexpr const char* fitKey = "music.fitTempo";
        constexpr double longestFile = practice::maxTrackMinutes * 60.0;

        juce::String clock (double seconds)
        {
            const int whole = std::max (0, juce::roundToInt (seconds));
            return juce::String (whole / 60) + ":" + juce::String (whole % 60).paddedLeft ('0', 2);
        }

        /** «1:30», «90» o «90 s». */
        double secondsIn (const juce::String& text)
        {
            const auto t = text.trim().replaceCharacter (',', '.');
            return t.containsChar (':') ? t.upToFirstOccurrenceOf (":", false, false).getDoubleValue() * 60.0 + t.fromFirstOccurrenceOf (":", false, false).getDoubleValue()
                                        : t.getDoubleValue();
        }

        bool isAudioFile (const juce::File& f) { return f.existsAsFile() && f.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;m4a;aac;opus;wma"); }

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
    MusicPanel::MusicPanel (studio::StudioEngine& st, juce::PropertiesFile& s, int selectedTrack, RunStudioJob run, std::optional<Redo> redo, bool startWithRedo)
        : studio (st), settings (s), runStudioJob (std::move (run)), project (st.getProjectFolder()), redoClip (std::move (redo))
    {
        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        titleLabel.setText (u ("Música con IA"), juce::dontSendNotification);
        style (introLabel, {}, true);
        introLabel.setJustificationType (juce::Justification::topLeft);
        style (styleLabel, u ("Cómo tiene que sonar (en inglés funciona mejor)"));
        style (modelLabel, u ("Modelo"));
        style (lyricsLabel, u ("Letra (vacía: instrumental)"));
        style (redoFromLabel, u ("Desde"));
        style (redoLengthLabel, juce::String::fromUTF8 (amt::i18n::trc ("música", "Duración")));
        style (fromLabel, u ("A partir de"));
        style (sourceLabel, juce::String::fromUTF8 (amt::i18n::trc ("música", "Pistas")));
        style (fileLabel, u ("Archivo"));
        style (startLabel, u ("Desde"));
        style (lengthLabel, juce::String::fromUTF8 (amt::i18n::trc ("música", "Duración")));
        style (placeLabel, u ("Se pone"));
        style (keyLabel, u ("Tonalidad"));
        style (barsLabel, {}, true, 13.0f);
        style (rangeLabel, u ("Tramo"));
        style (takesLabel, u ("Tomas"));
        style (fidelityLabel, u ("Parecido"));
        style (holdLabel, u ("Melodía"));
        style (statusLabel, {});
        statusLabel.setJustificationType (juce::Justification::topLeft);
        style (creditLabel, {}, true, 13.0f);
        for (auto* l : { &titleLabel, &introLabel, &styleLabel, &modelLabel, &sourceLabel, &rangeLabel, &takesLabel, &fidelityLabel, &holdLabel, &statusLabel, &creditLabel,
                         &fromLabel, &fileLabel, &startLabel, &lengthLabel, &placeLabel, &keyLabel, &barsLabel, &lyricsLabel, &redoFromLabel, &redoLengthLabel })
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

        lyricsEditor.setMultiLine (true, true);
        lyricsEditor.setReturnKeyStartsNewLine (true);
        lyricsEditor.setFont (ui::makeFont (15.0f));
        lyricsEditor.setInputRestrictions (generation::longestLyrics);
        lyricsEditor.setTextToShowWhenEmpty (u ("Una línea por verso. Para marcar las partes: [verse], [chorus], [bridge], [outro]"), ui::Colours::textDim);
        lyricsEditor.setText (settings.getValue (lyricsKey), false);
        lyricsEditor.onTextChange = [this] { languageBox.setEnabled (lyricsEditor.getText().trim().isNotEmpty()); };
        addAndMakeVisible (lyricsEditor);
        const auto& languages = generation::lyricsLanguages();
        const auto wantedLanguage = settings.getValue (languageKey, amt::i18n::isEnglish() ? "en" : "es");
        for (std::size_t i = 0; i < languages.size(); ++i)
        {
            languageBox.addItem (u (languages[i].name), static_cast<int> (i) + 1);
            if (wantedLanguage == languages[i].code)
                languageBox.setSelectedId (static_cast<int> (i) + 1, juce::dontSendNotification);
        }
        if (languageBox.getSelectedId() == 0)
            languageBox.setSelectedId (1, juce::dontSendNotification);
        languageBox.setTooltip (u ("El idioma en el que canta. Tiene que ser el de la letra"));
        languageBox.setEnabled (lyricsEditor.getText().trim().isNotEmpty());
        addAndMakeVisible (languageBox);

        const auto& models = generation::musicModels();
        for (std::size_t i = 0; i < models.size(); ++i)
            modelBox.addItem (models[i].name, static_cast<int> (i) + 1);
        const auto* saved = generation::findMusicModel (settings.getValue (modelKey));
        modelBox.setSelectedId (saved != nullptr ? static_cast<int> (saved - models.data()) + 1 : 1, juce::dontSendNotification);
        modelBox.onChange = [this] { refresh(); };

        const bool anyAudio = studio.getProjectLength() > 0;
        fromBox.addItem (u ("Desde cero: solo con la descripción"), static_cast<int> (From::nothing));
        fromBox.addItem (anyAudio ? u ("Las pistas de la canción, con otro sonido") : u ("Las pistas de la canción (todavía no hay tomas)"), static_cast<int> (From::tracks));
        fromBox.setItemEnabled (static_cast<int> (From::tracks), anyAudio);
        fromBox.addItem (u ("Un archivo de audio, con otro sonido"), static_cast<int> (From::file));
        if (const auto* clip = findRedoClip(); clip != nullptr && studio.getSampleRate() > 0.0)
        {
            const double sampleRate = studio.getSampleRate();
            const auto data = studio.getClip (clip->clipId);
            fromBox.addItem (u ("Rehacer un trozo de la toma: ") + (data != nullptr ? data->file.getFileNameWithoutExtension() : juce::String()), static_cast<int> (From::redo));
            const double length = static_cast<double> (clip->length) / sampleRate;
            const auto exact = [] (double v) { const int tenths = juce::roundToInt (v * 10.0); return juce::String (tenths / 600) + ":" + juce::String (static_cast<double> (tenths % 600) / 10.0, 1).paddedLeft ('0', 4); };
            for (auto* slider : { &redoFrom, &redoLength })
            {
                slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 24);
                slider->textFromValueFunction = exact;
                slider->valueFromTextFunction = [] (const juce::String& t) { return secondsIn (t); };
                addChildComponent (*slider);
            }
            redoFrom.setRange (0.0, std::max (0.1, length - generation::shortestRedo), 0.1);
            redoFrom.setTooltip (u ("Dónde empieza el trozo que se rehace, desde el principio de la toma"));
            redoLength.setRange (generation::shortestRedo, std::max (generation::shortestRedo + 0.1, length), 0.1);
            redoLength.setTooltip (u ("Cuánto dura el trozo que se rehace. Lo de alrededor se queda igual"));
            redoFrom.setValue (static_cast<double> (redoClip->from - clip->start) / sampleRate, juce::dontSendNotification);
            redoLength.setValue (static_cast<double> (redoClip->to - redoClip->from) / sampleRate, juce::dontSendNotification);
        }
        const int wanted = findRedoClip() != nullptr && startWithRedo ? static_cast<int> (From::redo) : juce::jlimit (1, 3, settings.getIntValue (fromKey, static_cast<int> (anyAudio ? From::tracks : From::nothing)));
        fromBox.setSelectedId (wanted == static_cast<int> (From::tracks) && ! anyAudio ? static_cast<int> (From::nothing) : wanted, juce::dontSendNotification);
        fromBox.onChange = [this] { fromChanged(); };

        sourceBox.addItem (u ("Todas las pistas que suenan"), 1);
        if (juce::isPositiveAndBelow (selectedTrack, studio.getNumTracks()) && ! studio.getTrack (selectedTrack).clips.empty())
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
        placeBox.addItem (u ("En el cursor") + " (" + clock (rate > 0.0 ? static_cast<double> (studio.getPosition()) / rate : 0.0) + ")", 1);
        placeBox.addItem (u ("Al principio de la canción"), 2);
        if (loop > 0)
            placeBox.addItem (u ("En el bucle") + " (" + seconds (loop) + ")", 3);
        placeBox.setSelectedId (1, juce::dontSendNotification);
        placeBox.onChange = [this] { showLength(); refresh(); };

        keyBox.addItem (u ("La que elija el modelo"), 1);
        const auto naming = settings.getIntValue ("compose.naming", settings.getIntValue ("tuner.naming", 1)) == 2 ? theory::NoteNaming::Solfege : theory::NoteNaming::English;
        for (const bool minor : { false, true })
        {
            keyBox.addSeparator();
            for (int tonic = 0; tonic < 12; ++tonic)
                keyBox.addItem (juce::String::fromUTF8 (theory::keyName ({ tonic, minor }, naming).c_str()), 2 + tonic + (minor ? 12 : 0));
        }
        keyBox.setSelectedId (1, juce::dontSendNotification);
        tempoToggle.setButtonText (u ("Al tempo de la canción") + " (" + juce::String (juce::roundToInt (studio.getTempo())) + ")");
        tempoToggle.setTooltip (u ("Se le pide el tempo y el compás de la canción, y dura compases enteros. Si no, los elige el modelo"));
        tempoToggle.setToggleState (true, juce::dontSendNotification);
        tempoToggle.onClick = [this] { showLength(); };
        addAndMakeVisible (tempoToggle);

        fitToggle.setButtonText (u ("Ajustar al tempo de la canción") + " (" + juce::String (juce::roundToInt (studio.getTempo())) + ")");
        fitToggle.setTooltip (u ("Busca los pulsos del archivo y los lleva a los de la canción antes de generar. Si no, la toma conserva el tempo del archivo"));
        fitToggle.setToggleState (settings.getBoolValue (fitKey, true), juce::dontSendNotification);
        addAndMakeVisible (fitToggle);

        for (auto* slider : { &startSlider, &lengthSlider })
        {
            slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 24);
            slider->textFromValueFunction = [] (double v) { return clock (v); };
            slider->valueFromTextFunction = [] (const juce::String& t) { return secondsIn (t); };
            addAndMakeVisible (*slider);
        }
        startSlider.setRange (0.0, longestFile, 1.0);
        startSlider.setTooltip (u ("En qué punto del archivo empieza el trozo que se usa"));
        startSlider.onValueChange = [this] { showLength(); };
        lengthSlider.setRange (generation::shortestMusic, generation::longestMusic, 1.0);
        lengthSlider.setSkewFactorFromMidPoint (90.0);
        lengthSlider.setValue (settings.getDoubleValue (secondsKey, 60.0), juce::dontSendNotification);
        lengthSlider.setTooltip (u ("De 10 segundos a 10 minutos. Cuanto más largo, más tarda y más memoria pide"));
        lengthSlider.onValueChange = [this] { showLength(); };

        fileBox.setTextWhenNothingSelected (u ("Elige un audio o suéltalo aquí"));
        fileBox.setTextWhenNoChoicesAvailable (u ("No hay audio en esa carpeta"));
        fileBox.onChange = [this]
        {
            if (const int i = fileBox.getSelectedId() - 1; juce::isPositiveAndBelow (i, static_cast<int> (folderFiles.size())))
                setFile (folderFiles[static_cast<std::size_t> (i)]);
        };
        browseButton.setButtonText (u ("Examinar..."));
        browseButton.setTooltip (u ("Elegir un audio de cualquier carpeta. Los demás de esa carpeta salen después en la lista"));
        browseButton.onClick = [this] { chooseFile(); };
        addAndMakeVisible (browseButton);
        for (auto* b : { &modelBox, &sourceBox, &rangeBox, &takesBox, &fromBox, &fileBox, &placeBox, &keyBox })
            addAndMakeVisible (*b);

        const auto knob = [this] (juce::Slider& slider, double value, const juce::String& tip)
        {
            slider.setRange (0.0, 100.0, 1.0);
            slider.setValue (value, juce::dontSendNotification);
            slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 24);
            slider.setTooltip (tip);
            addAndMakeVisible (slider);
        };
        knob (fidelity, 50.0, u ("Más alto: sigue más el original. Más bajo: el modelo se toma más libertades"));
        knob (hold, 15.0, u ("Cuánto queda del sonido original. Súbelo un poco si pierde la melodía"));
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
        const auto last = fileFromPath (settings.getValue (fileKey));
        if (isAudioFile (last))
            showFolder (last.getParentDirectory(), last);
        setSize (820, 680);
        fromChanged();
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
        settings.setValue (lyricsKey, lyricsEditor.getText());
        settings.setValue (languageKey, generation::lyricsLanguages()[static_cast<std::size_t> (std::max (0, languageBox.getSelectedId() - 1))].code);
        settings.setValue (fitKey, fitToggle.getToggleState());
        if (from() != From::redo)
            settings.setValue (fromKey, static_cast<int> (from()));
        settings.setValue (secondsKey, lengthSlider.getValue());
        if (file != juce::File())
            settings.setValue (fileKey, file.getFullPathName());
    }

    // =====================================================================================
    // De dónde sale
    // =====================================================================================
    MusicPanel::From MusicPanel::from() const { return static_cast<From> (juce::jlimit (1, 4, fromBox.getSelectedId())); }

    const studio::TrackClip* MusicPanel::findRedoClip (int* track) const
    {
        if (! redoClip)
            return nullptr;
        for (int t = 0; t < studio.getNumTracks(); ++t)
            for (const auto& clip : studio.getTrack (t).clips)
                if (clip.uid == redoClip->clipUid)
                {
                    if (track != nullptr)
                        *track = t;
                    return &clip;
                }
        return nullptr;
    }

    void MusicPanel::fromChanged()
    {
        const auto now = from();
        introLabel.setText (now == From::nothing ? u ("Un modelo de IA hace música nueva a partir de lo que escribas. Funciona en tu tarjeta gráfica, sin enviar nada. "
                                                      "Cada toma sale distinta y va a una pista nueva.")
                          : now == From::tracks  ? u ("Un modelo de IA vuelve a tocar tus pistas con un sonido más real. Funciona en tu tarjeta gráfica, sin enviar nada. "
                                                      "Cada toma sale distinta y va a una pista nueva: las tuyas no se cambian.")
                          : now == From::redo    ? u ("Un modelo de IA rehace un trozo de la toma y lo encaja con lo de alrededor, que no se cambia. Funciona en tu tarjeta gráfica, sin enviar nada. "
                                                      "Las tomas nuevas van encima, en la misma pista.")
                                                 : u ("Un modelo de IA vuelve a tocar un audio tuyo con otro sonido. Funciona en tu tarjeta gráfica, sin enviar nada. "
                                                      "Cada toma sale distinta y va a una pista nueva: el archivo no se cambia."), juce::dontSendNotification);
        const auto show = [] (bool visible, std::initializer_list<juce::Component*> list) { for (auto* c : list) c->setVisible (visible); };
        show (now == From::tracks, { &sourceLabel, &sourceBox, &rangeLabel, &rangeBox, &muteToggle });
        show (now != From::nothing, { &fidelityLabel, &fidelity });
        show (now == From::tracks || now == From::file, { &holdLabel, &hold });
        show (now == From::redo, { &redoFromLabel, &redoFrom, &redoLengthLabel, &redoLength });
        show (now == From::file, { &fitToggle });
        show (now == From::file, { &fileLabel, &fileBox, &browseButton, &startLabel, &startSlider });
        show (now == From::nothing, { &keyLabel, &keyBox, &tempoToggle });
        show (now == From::nothing || now == From::file, { &lengthLabel, &lengthSlider, &placeLabel, &placeBox, &barsLabel });
        showLength();
        refresh();
        resized();
    }

    std::int64_t MusicPanel::placeAt() const
    {
        return placeBox.getSelectedId() == 2 ? 0 : placeBox.getSelectedId() == 3 ? studio.getLoopStart() : studio.getPosition();
    }

    /** La música nueva puesta en el bucle dura lo que él, si cabe en lo que admite el modelo. */
    bool MusicPanel::fillsLoop() const
    {
        const double rate = studio.getSampleRate();
        const double seconds = rate > 0.0 ? static_cast<double> (studio.getLoopEnd() - studio.getLoopStart()) / rate : 0.0;
        return from() == From::nothing && placeBox.getSelectedId() == 3 && seconds >= generation::shortestMusic && seconds <= generation::longestMusic;
    }

    double MusicPanel::newSeconds() const
    {
        const double rate = studio.getSampleRate();
        if (fillsLoop())
            return static_cast<double> (studio.getLoopEnd() - studio.getLoopStart()) / rate;
        const double wanted = lengthSlider.getValue();
        if (! tempoToggle.getToggleState() || rate <= 0.0)
            return wanted;
        const auto& map = studio.getTempoMap();
        const double first = map.beatAt (placeAt(), rate), start = map.secondsAtBeat (first);
        const int perBar = std::max (1, map.beatsPerBarOfBar (map.positionAtBeat (first).bar));
        const double bars = std::max (1.0, std::round ((map.beatAtSeconds (start + wanted) - first) / perBar));
        const double seconds = map.secondsAtBeat (first + bars * perBar) - start;
        return seconds >= generation::shortestMusic && seconds <= generation::longestMusic ? seconds : wanted;
    }

    void MusicPanel::showLength()
    {
        juce::String text;
        if (from() == From::file)
        {
            if (fileSeconds > 0.0)
            {
                const double left = std::max (0.0, fileSeconds - startSlider.getValue());
                text = u ("El archivo dura ") + clock (fileSeconds)
                     + (left < generation::shortestMusic ? u (": quedan menos de 10 segundos desde ahí") : left < lengthSlider.getValue() ? u ("; se usa hasta el final") : juce::String());
            }
        }
        else if (from() == From::nothing)
        {
            const double seconds = newSeconds();
            text = clock (seconds);
            if (tempoToggle.getToggleState() && studio.getSampleRate() > 0.0)
            {
                const auto& map = studio.getTempoMap();
                const double first = map.beatAt (placeAt(), studio.getSampleRate());
                const int perBar = std::max (1, map.beatsPerBarOfBar (map.positionAtBeat (first).bar));
                text << juce::String::fromUTF8 (" · ") << juce::String (juce::roundToInt ((map.beatAtSeconds (map.secondsAtBeat (first) + seconds) - first) / perBar)) << u (" compases");
            }
        }
        barsLabel.setText (text, juce::dontSendNotification);
        lengthSlider.setEnabled (! fillsLoop());
    }

    void MusicPanel::chooseFile()
    {
        const auto folder = file.existsAsFile() ? file.getParentDirectory() : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> (u ("Elige el audio de base"), folder, practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, weak] (const juce::FileChooser& fc)
        {
            if (weak.lock() != nullptr && fc.getResult().existsAsFile())
                showFolder (fc.getResult().getParentDirectory(), fc.getResult());
        });
    }

    void MusicPanel::showFolder (const juce::File& folder, const juce::File& selected)
    {
        constexpr std::size_t most = 500;           // una carpeta enorme no cabe en una lista
        folderFiles.clear();
        for (const auto& f : folder.findChildFiles (juce::File::findFiles, false))
            if (isAudioFile (f))
                folderFiles.push_back (f);
        std::sort (folderFiles.begin(), folderFiles.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
        if (folderFiles.size() > most)
            folderFiles.resize (most);
        // Un vídeo, o lo que se haya quedado fuera de la lista, también vale
        if (std::find (folderFiles.begin(), folderFiles.end(), selected) == folderFiles.end())
            folderFiles.insert (folderFiles.begin(), selected);
        fileBox.clear (juce::dontSendNotification);
        for (std::size_t i = 0; i < folderFiles.size(); ++i)
            fileBox.addItem (folderFiles[i].getFileName(), static_cast<int> (i) + 1);
        const auto at = std::find (folderFiles.begin(), folderFiles.end(), selected) - folderFiles.begin();
        fileBox.setSelectedId (static_cast<int> (at) + 1, juce::dontSendNotification);
        fileBox.setTooltip (folder.getFullPathName());
        setFile (selected);
    }

    void MusicPanel::setFile (const juce::File& f)
    {
        file = f;
        fileSeconds = 0.0;
        if (const std::unique_ptr<juce::AudioFormatReader> reader (studio.getFormatManager().createReaderFor (f)); reader != nullptr && reader->sampleRate > 0.0)
            fileSeconds = static_cast<double> (reader->lengthInSamples) / reader->sampleRate;
        startSlider.setRange (0.0, std::max (1.0, (fileSeconds > 0.0 ? fileSeconds : longestFile) - generation::shortestMusic), 1.0);
        startSlider.setValue (0.0, juce::dontSendNotification);
        showLength();
        refresh();
    }

    bool MusicPanel::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return ! busy && std::any_of (files.begin(), files.end(), [] (const juce::String& f) { return isAudioFile (fileFromPath (f)); });
    }
    void MusicPanel::fileDragEnter (const juce::StringArray&, int, int) { dropping = true; repaint(); }
    void MusicPanel::fileDragExit (const juce::StringArray&)            { dropping = false; repaint(); }
    void MusicPanel::filesDropped (const juce::StringArray& files, int, int)
    {
        dropping = false;
        repaint();
        for (const auto& path : files)
            if (const auto f = fileFromPath (path); isAudioFile (f))
            {
                fromBox.setSelectedId (static_cast<int> (From::file), juce::dontSendNotification);
                fromChanged();
                showFolder (f.getParentDirectory(), f);
                return;
            }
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
        generateButton.setEnabled (installed && ! busy && styleEditor.getText().trim().isNotEmpty() && (from() != From::file || file != juce::File()));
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
        const auto request = std::make_shared<generation::MusicRequest>();
        request->style = styleEditor.getText().trim();
        request->fidelity = fidelity.getValue() / 100.0;
        request->melodyHold = hold.getValue() / 100.0;
        request->lyrics = lyricsEditor.getText().trim();
        request->language = generation::lyricsLanguages()[static_cast<std::size_t> (std::max (0, languageBox.getSelectedId() - 1))].code;
        for (int i = 0; i < takesBox.getSelectedId(); ++i)
            request->seeds.push_back (static_cast<juce::uint32> (juce::Random::getSystemRandom().nextInt64()));
        const auto& map = studio.getTempoMap();
        const double rate = studio.getSampleRate();
        if (rate <= 0.0)
        {
            showMessage (title, u ("No hay dispositivo de audio activo."), true);
            return;
        }
        // El tempo, solo si es el mismo en todo el tramo
        const auto useSongTempo = [&] (double fromBeat, double toBeat)
        {
            if (const double bpm = map.bpmAtSeconds (map.secondsAtBeat (fromBeat)); std::abs (bpm - map.bpmAtSeconds (map.secondsAtBeat (toBeat))) < 0.01)
                request->bpm = bpm;
            request->beatsPerBar = map.beatsPerBarOfBar (map.positionAtBeat (fromBeat).bar);
        };
        const auto fail = [this, title] (const juce::String& error)
        {
            busy = false;
            refresh();
            if (error.isNotEmpty() && error != u ("Cancelado.") && error != u ("Exportación cancelada."))
                showMessage (title, error, true);
        };
        std::weak_ptr<bool> weak = alive;
        rememberSettings();

        if (from() == From::nothing)
        {
            request->mode = generation::MusicMode::create;
            request->seconds = newSeconds();
            const auto position = placeAt();
            if (tempoToggle.getToggleState())
            {
                const double first = map.beatAt (position, rate);
                useSongTempo (first, map.beatAtSeconds (map.secondsAtBeat (first) + request->seconds - 0.001));
            }
            if (const int k = keyBox.getSelectedId() - 2; k >= 0)
                request->key = generation::musicKey ({ k % 12, k >= 12 });
            studio.stop();
            busy = true;
            refresh();
            start (request, *install, position, {}, true);
            return;
        }

        if (from() == From::redo)
        {
            generateRedo (request, *install, fail);
            return;
        }

        if (from() == From::file)
        {
            const auto position = placeAt();
            request->sourceName = file.getFileName();
            busy = true;
            refresh();
            runStudioJob (u ("Leyendo el archivo..."),
                [request, map, position, rate, fit = fitToggle.getToggleState(), source = file, ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder")), first = startSlider.getValue(), length = lengthSlider.getValue()]
                (const std::function<bool (double)>& keepGoing) -> juce::String
                {
                    juce::String error;
                    const auto track = practice::loadTrack (source, ffmpeg, error, [&keepGoing] { return ! keepGoing (0.3); });
                    if (track == nullptr)
                        return error.isNotEmpty() ? error : u ("Cancelado.");
                    request->source = generation::sourceFrom (track->data(), track->sampleRate, first, length);
                    if (const auto problem = generation::checkRequest (*request); problem.isNotEmpty() || ! fit)
                        return problem;
                    if (! keepGoing (0.7))
                        return u ("Cancelado.");
                    // Se estira antes de generar: el modelo lo vuelve a tocar todo, y lo que deje el estirado no se oye
                    const double at = static_cast<double> (position) / rate;
                    auto fitted = generation::fitToTempo (request->source, map, at);
                    if (fitted.error.isNotEmpty())
                        return fitted.error;
                    request->source = std::move (fitted.audio);
                    const double end = at + request->source.getNumSamples() / generation::musicRate - 0.001;
                    if (std::abs (map.bpmAtSeconds (at) - map.bpmAtSeconds (end)) < 0.01)
                        request->bpm = map.bpmAtSeconds (at);
                    request->beatsPerBar = map.beatsPerBarOfBar (map.positionAtBeat (map.beatAtSeconds (at)).bar);
                    return generation::checkRequest (*request);
                },
                [this, weak, fail, install = *install, request, position] (const juce::String& error)
                {
                    if (weak.lock() == nullptr)
                        return;
                    if (error.isNotEmpty())
                        fail (error);
                    else
                        start (request, install, position, {}, true);
                });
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
        useSongTempo (map.beatAt (range.from, rate), map.beatAt (range.to - 1, rate));
        busy = true;
        refresh();
        // Primero, el audio de las pistas (con el motor del estudio); después, el modelo, que ya no lo necesita
        runStudioJob (u ("Preparando el audio de las pistas..."),
            [&engine = studio, tracks, range, request] (const std::function<bool (double)>& keepGoing) { return generation::renderSource (engine, tracks, range, request->source, keepGoing); },
            [this, weak, fail, install = *install, request, ids, range, mute = muteToggle.getToggleState()] (const juce::String& error)
            {
                if (weak.lock() == nullptr)
                    return;
                if (error.isNotEmpty())
                    fail (error);
                else
                    start (request, install, range.from, ids, mute);
            });
    }

    void MusicPanel::generateRedo (std::shared_ptr<generation::MusicRequest> request, generation::MusicInstall install, std::function<void (const juce::String&)> fail)
    {
        const auto* clip = findRedoClip();
        const double rate = studio.getSampleRate();
        const auto data = clip != nullptr ? studio.getClip (clip->clipId) : nullptr;
        if (data == nullptr)
        {
            fail (u ("La toma ya no existe."));
            return;
        }
        const auto from = clip->start + static_cast<std::int64_t> (redoFrom.getValue() * rate);
        const auto to = from + static_cast<std::int64_t> (redoLength.getValue() * rate);
        const auto plan = std::make_shared<generation::RedoPlan>();
        if (const auto error = generation::planRedo (*data, *clip, from, to, *plan); error.isNotEmpty())
        {
            fail (error);
            return;
        }
        request->mode = generation::MusicMode::redo;
        request->source = std::move (plan->source);
        request->redoFrom = plan->from;
        request->redoTo = plan->to;
        studio.stop();
        busy = true;
        refresh();
        const auto* info = install.info;
        std::weak_ptr<bool> weak = alive;
        auto* job = new GenerateJob (std::move (install), request, [this, weak, info, request, position = plan->position] (juce::String failure, juce::String warning, std::vector<generation::MusicTake> takes)
        {
            if (weak.lock() == nullptr)
                return;
            int track = -1;
            if (failure.isEmpty() && (studio.getProjectFolder() != project || findRedoClip (&track) == nullptr))
                failure = u ("La toma ya no existe.");
            if (failure.isEmpty())
                failure = generation::placeRedo (studio, takes, *request, *info, track, position);
            busy = false;
            refresh();
            const auto title = u ("Música con IA");
            if (failure.isNotEmpty())
            {
                if (failure != u ("Cancelado."))
                    showMessage (title, failure, true);
                return;
            }
            showMessage (title, juce::String (static_cast<int> (takes.size())) + u (" tomas encima de la tuya: suena la primera. Para oír otra, clic derecho en el trozo → Elegir toma para este trozo. Con Ctrl+Z vuelve lo de antes.")
                                    + (warning.isNotEmpty() ? "\n\n" + warning : juce::String()), warning.isNotEmpty());
        });
        job->launchThread();
    }

    /** El modelo, en su hilo; al terminar, las tomas van a pistas nuevas. */
    void MusicPanel::start (std::shared_ptr<generation::MusicRequest> request, generation::MusicInstall install, std::int64_t position, const std::vector<int>& sourceIds, bool mute)
    {
        const auto* info = install.info;
        std::weak_ptr<bool> weak = alive;
        auto* job = new GenerateJob (std::move (install), request, [this, weak, info, request, position, sourceIds, mute] (juce::String failure, juce::String warning, std::vector<generation::MusicTake> takes)
        {
            if (weak.lock() == nullptr)
                return;
            const auto title = u ("Música con IA");
            if (failure.isEmpty() && studio.getProjectFolder() != project)
                failure = u ("El proyecto ha cambiado: las tomas no se han puesto en ninguna pista.");
            std::vector<generation::PlacedMusic> placed;
            if (failure.isEmpty())
                failure = generation::placeMusic (studio, takes, *request, *info, "IA", position, sourceIds, mute, placed);
            busy = false;
            refresh();
            if (failure.isNotEmpty())
            {
                if (failure != u ("Cancelado."))
                    showMessage (title, failure, true);
                return;
            }
            showMessage (title, juce::String (static_cast<int> (placed.size())) + u (" tomas en pistas nuevas. Escúchalas una a una (quita el silencio a la que quieras oír) y borra las que no te gusten.")
                                    + (warning.isNotEmpty() ? "\n\n" + warning : juce::String()), warning.isNotEmpty());
        });
        job->launchThread();
    }

    // =====================================================================================
    void MusicPanel::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
        ui::drawPlate (g, getLocalBounds().reduced (6).toFloat(), true, 10.0f);
    }

    void MusicPanel::paintOverChildren (juce::Graphics& g)
    {
        if (! dropping)
            return;
        g.setColour (ui::Colours::verdigris);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (8.0f), 9.0f, 3.0f);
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

        const auto pair = [] (juce::Rectangle<int> r, juce::Component& label, juce::Component& control)
        {
            label.setBounds (r.removeFromLeft (labelWidth));
            control.setBounds (r);
        };
        pair (area.removeFromTop (rowHeight), fromLabel, fromBox);
        area.removeFromTop (gap);

        const auto now = from();
        const int rows = now == From::file ? 6 : now == From::redo ? 3 : 4;
        auto controls = area.removeFromBottom (rows * rowHeight + (rows - 1) * gap);
        const auto row = [&controls] { const auto r = controls.removeFromTop (rowHeight); controls.removeFromTop (gap); return r; };
        const auto halves = [&row]
        {
            auto r = row();
            const auto left = r.removeFromLeft (r.getWidth() / 2 - 8);
            r.removeFromLeft (16);
            return std::pair (left, r);
        };
        const auto two = [&halves, &pair] (juce::Component& l1, juce::Component& c1, juce::Component& l2, juce::Component& c2)
        {
            const auto [left, right] = halves();
            pair (left, l1, c1);
            pair (right, l2, c2);
        };
        two (modelLabel, modelBox, takesLabel, takesBox);
        if (now == From::tracks)
        {
            two (sourceLabel, sourceBox, rangeLabel, rangeBox);
            two (fidelityLabel, fidelity, holdLabel, hold);
            muteToggle.setBounds (row());
        }
        else if (now == From::file)
        {
            auto r = row();
            browseButton.setBounds (r.removeFromRight (130).withTrimmedLeft (8));
            pair (r, fileLabel, fileBox);
            two (startLabel, startSlider, lengthLabel, lengthSlider);
            const auto [left, right] = halves();
            pair (left, placeLabel, placeBox);
            barsLabel.setBounds (right);
            two (fidelityLabel, fidelity, holdLabel, hold);
            fitToggle.setBounds (row());
        }
        else if (now == From::redo)
        {
            two (redoFromLabel, redoFrom, redoLengthLabel, redoLength);
            const auto [left, right] = halves();
            pair (left, fidelityLabel, fidelity);
            juce::ignoreUnused (right);
        }
        else
        {
            const auto [left, right] = halves();
            pair (left, lengthLabel, lengthSlider);
            barsLabel.setBounds (right);
            two (placeLabel, placeBox, keyLabel, keyBox);
            tempoToggle.setBounds (row());
        }
        area.removeFromBottom (10);
        auto words = area.removeFromRight (area.getWidth() / 2 - 6);
        area.removeFromRight (12);
        styleLabel.setBounds (area.removeFromTop (24));
        styleEditor.setBounds (area);
        auto heading = words.removeFromTop (24);
        languageBox.setBounds (heading.removeFromRight (112).withTrimmedBottom (2));
        lyricsLabel.setBounds (heading);
        lyricsEditor.setBounds (words);
    }
}
