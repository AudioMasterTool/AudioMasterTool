#include "modules/score/ScoreComponent.h"
#include "core/DataFolder.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "keys/Shortcuts.h"
#include "drums/DrumPattern.h"
#include "modules/score/MultiTranscribePanel.h"
#include "modules/score/TranscribePanel.h"
#include "practice/TrackLoader.h"
#include "score/GeneralMidi.h"
#include "score/ScoreFiles.h"
#include "studio/AudioClip.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    using namespace amt::score;

    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String s8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
        std::string toStdString (const juce::String& s) { return s.toStdString(); }

        /** true si las partes tienen los mismos instrumentos en el mismo orden. */
        bool sameInstruments (const Score& a, const Score& b)
        {
            if (a.parts.size() != b.parts.size())
                return false;
            for (size_t i = 0; i < a.parts.size(); ++i)
                if (a.parts[i].instrumentLocation != b.parts[i].instrumentLocation || a.parts[i].kind != b.parts[i].kind)
                    return false;
            return true;
        }

        const char* valueName (NoteValue v)
        {
            switch (v)
            {
                case NoteValue::whole:        return "Redonda";
                case NoteValue::half:         return "Blanca";
                case NoteValue::quarter:      return "Negra";
                case NoteValue::eighth:       return "Corchea";
                case NoteValue::sixteenth:    return "Semicorchea";
                case NoteValue::thirtySecond: return "Fusa";
                case NoteValue::sixtyFourth:  return "Semifusa";
            }
            return "";
        }

        const char* kindName (StaffKind k)
        {
            switch (k)
            {
                case StaffKind::standard:   return "Pentagrama";
                case StaffKind::tablature:  return "Tablatura";
                case StaffKind::percussion: return "Percusión";
            }
            return "";
        }

        const char* keyNames[15] = {
            "7 bemoles (Do♭ mayor / La♭ menor)", "6 bemoles (Sol♭ mayor / Mi♭ menor)", "5 bemoles (Re♭ mayor / Si♭ menor)",
            "4 bemoles (La♭ mayor / Fa menor)", "3 bemoles (Mi♭ mayor / Do menor)", "2 bemoles (Si♭ mayor / Sol menor)",
            "1 bemol (Fa mayor / Re menor)", "Sin alteraciones (Do mayor / La menor)", "1 sostenido (Sol mayor / Mi menor)",
            "2 sostenidos (Re mayor / Si menor)", "3 sostenidos (La mayor / Fa♯ menor)", "4 sostenidos (Mi mayor / Do♯ menor)",
            "5 sostenidos (Si mayor / Sol♯ menor)", "6 sostenidos (Fa♯ mayor / Re♯ menor)", "7 sostenidos (Do♯ mayor / La♯ menor)",
        };

        struct TimeOption { int beats, beatType; };
        const TimeOption timeOptions[] = { { 4, 4 }, { 3, 4 }, { 2, 4 }, { 2, 2 }, { 6, 8 }, { 3, 8 }, { 9, 8 }, { 12, 8 },
                                           { 5, 4 }, { 7, 8 }, { 5, 8 }, { 6, 4 } };

        struct Template { const char* name; std::vector<PartPreset> parts; };
        const std::vector<Template>& templates()
        {
            static const std::vector<Template> list = {
                { "Piano", { PartPreset::piano } },
                { "Voz y piano", { PartPreset::voice, PartPreset::piano } },
                { "Guitarra (pentagrama y tablatura)", { PartPreset::guitar, PartPreset::guitarTab } },
                { "Guitarra (tablatura)", { PartPreset::guitarTab } },
                { "Bajo (tablatura)", { PartPreset::bassTab } },
                { "Batería", { PartPreset::drums } },
                { "Banda: voz, guitarra, bajo y batería", { PartPreset::voice, PartPreset::guitarTab, PartPreset::bassTab, PartPreset::drums } },
                { "Cuarteto de cuerda", { PartPreset::violin, PartPreset::violin, PartPreset::viola, PartPreset::cello } },
                { "Flauta, clarinete y piano", { PartPreset::flute, PartPreset::clarinet, PartPreset::piano } },
            };
            return list;
        }

        juce::File exportsFolder()
        {
            auto f = amt::folders::root().getChildFile ("Exportaciones");
            f.createDirectory();
            return f;
        }

        juce::String safeFileName (const std::string& title)
        {
            auto name = juce::File::createLegalFileName (s8 (title)).trim();
            return name.isEmpty() ? u ("Partitura") : name;
        }

        class RenderScoreJob final : public juce::ThreadWithProgressWindow
        {
        public:
            RenderScoreJob (ScorePlayer& p, double sr, std::function<void (juce::AudioBuffer<float>&, juce::String)> f)
                : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Generando el audio de la partitura...")), true, true),
                  player (p), sampleRate (sr), done (std::move (f)) {}

            void run() override
            {
                error = player.renderOffline (buffer, sampleRate, [this] (double p)
                {
                    setProgress (p);
                    return ! threadShouldExit();
                });
            }

            void threadComplete (bool cancelled) override
            {
                if (cancelled && error.isEmpty())
                    error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
                if (done)
                    done (buffer, error);
                delete this;
            }

        private:
            ScorePlayer& player;
            double sampleRate;
            std::function<void (juce::AudioBuffer<float>&, juce::String)> done;
            juce::AudioBuffer<float> buffer;
            juce::String error;
        };

        /** Carga la grabación y la analiza (tempo + Basic Pitch) en segundo plano. */
        class TranscribeJob final : public juce::ThreadWithProgressWindow
        {
        public:
            using Done = std::function<void (std::shared_ptr<transcription::Analysis>, juce::String)>;
            TranscribeJob (juce::File f, juce::File ffmpeg, std::shared_ptr<transcription::Transcriber> t, Done d)
                : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Transcribiendo...")), true, true),
                  file (std::move (f)), ffmpegFolder (std::move (ffmpeg)), transcriber (std::move (t)), done (std::move (d)) {}

            void run() override
            {
                setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Leyendo la grabación...")));
                setProgress (-1.0);
                auto track = practice::loadTrack (file, ffmpegFolder, error, [this] { return threadShouldExit(); });
                if (track == nullptr)
                    return;
                setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Buscando el tempo y las notas...")));
                auto analysis = std::make_shared<transcription::Analysis>();
                analysis->name = file.getFileNameWithoutExtension();
                error = transcription::analyse (track->audio, track->sampleRate, *transcriber, *analysis, [this] (double p)
                {
                    setProgress (p);
                    return ! threadShouldExit();
                });
                if (error.isEmpty())
                    result = std::move (analysis);
            }

            void threadComplete (bool cancelled) override
            {
                if (cancelled && error.isEmpty())
                    error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
                if (done)
                    done (error.isEmpty() ? result : nullptr, error);
                delete this;
            }

        private:
            juce::File file, ffmpegFolder;
            std::shared_ptr<transcription::Transcriber> transcriber;
            Done done;
            std::shared_ptr<transcription::Analysis> result;
            juce::String error;
        };

        /**
            Carga y analiza varias pistas de una canción en segundo plano: Basic Pitch para las
            que tienen notas, el detector de batería para la batería y el tempo con la mezcla.
        */
        class TranscribeStemsJob final : public juce::ThreadWithProgressWindow
        {
        public:
            using Done = std::function<void (std::shared_ptr<transcription::MultiAnalysis>, juce::String)>;
            TranscribeStemsJob (juce::String song, std::vector<ScoreComponent::StemFile> list, juce::File ffmpeg,
                                std::shared_ptr<transcription::Transcriber> t, Done d)
                : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Transcribiendo pistas...")), true, true),
                  songName (std::move (song)), stems (std::move (list)), ffmpegFolder (std::move (ffmpeg)), transcriber (std::move (t)),
                  done (std::move (d)) {}

            void run() override
            {
                auto analysis = std::make_shared<transcription::MultiAnalysis>();
                analysis->name = songName;
                std::vector<float> mix;   // mono a 22 050 Hz, para el tempo
                const double share = 1.0 / static_cast<double> (std::max<size_t> (1, stems.size()));
                for (size_t i = 0; i < stems.size(); ++i)
                {
                    const auto& stem = stems[i];
                    const double from = static_cast<double> (i) * share;
                    setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Leyendo: ")) + stem.name);
                    setProgress (from);
                    auto track = practice::loadTrack (stem.file, ffmpegFolder, error, [this] { return threadShouldExit(); });
                    if (track == nullptr)
                        return;
                    auto mono = transcription::toModelInput (track->audio, track->sampleRate);
                    if (mix.size() < mono.size())
                        mix.resize (mono.size(), 0.0f);
                    for (size_t k = 0; k < mono.size(); ++k)
                        mix[k] += mono[k];

                    transcription::SourceAnalysis source;
                    source.name = stem.name;
                    source.instrument = stem.instrument;
                    source.drums = stem.drums;
                    setStatusMessage ((stem.drums ? juce::String::fromUTF8 (amt::i18n::tr ("Buscando los golpes: ")) : juce::String::fromUTF8 (amt::i18n::tr ("Buscando las notas: ")))
                                      + stem.name);
                    auto keepGoing = [this, from, share] (double p)
                    {
                        setProgress (from + share * (0.1 + 0.9 * p));
                        return ! threadShouldExit();
                    };
                    if (stem.drums)
                    {
                        // A la frecuencia original (los agudos del charles llegan hasta 16 kHz)
                        std::vector<float> full (static_cast<size_t> (track->audio.getNumSamples()), 0.0f);
                        const int channels = track->audio.getNumChannels();
                        for (int c = 0; c < channels; ++c)
                        {
                            const float* data = track->audio.getReadPointer (c);
                            for (size_t k = 0; k < full.size(); ++k)
                                full[k] += data[k] / static_cast<float> (channels);
                        }
                        source.drumActivations = transcription::analyseDrums (full.data(), full.size(), track->sampleRate, keepGoing);
                        if (source.drumActivations.frames == 0 && threadShouldExit())
                            return;
                    }
                    else
                    {
                        if (auto e = transcriber->load(); e.isNotEmpty())
                        {
                            error = e;
                            return;
                        }
                        error = transcriber->run (mono, source.activations, keepGoing);
                        if (error.isNotEmpty())
                            return;
                    }
                    analysis->seconds = std::max (analysis->seconds, static_cast<double> (mono.size()) / transcription::sampleRate);
                    analysis->sources.push_back (std::move (source));
                }
                if (threadShouldExit())
                    return;
                setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Buscando el tempo...")));
                analysis->rhythm = transcription::detectRhythm (mix, [this] (double p)
                {
                    setProgress (p);
                    return ! threadShouldExit();
                });
                if (threadShouldExit())
                    return;
                result = std::move (analysis);
            }

            void threadComplete (bool cancelled) override
            {
                if (cancelled && error.isEmpty())
                    error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
                if (done)
                    done (error.isEmpty() ? result : nullptr, error);
                delete this;
            }

        private:
            juce::String songName;
            std::vector<ScoreComponent::StemFile> stems;
            juce::File ffmpegFolder;
            std::shared_ptr<transcription::Transcriber> transcriber;
            Done done;
            std::shared_ptr<transcription::MultiAnalysis> result;
            juce::String error;
        };

        void askText (const juce::String& title, const juce::String& message, const juce::String& initial,
                      std::function<void (juce::String)> done)
        {
            auto* w = new juce::AlertWindow (title, message, juce::MessageBoxIconType::NoIcon);
            w->addTextEditor ("t", initial);
            w->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([w, done] (int r)
            {
                if (r == 1 && done)
                    done (w->getTextEditorContents ("t").trim());
            }), true);
        }
    }

    // =====================================================================================
    class ScoreComponent::PluginWindow final : public juce::DocumentWindow
    {
    public:
        PluginWindow (juce::Component* editor, const juce::String& name, std::function<void()> onCloseRequest)
            : juce::DocumentWindow (name, ui::Colours::background, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
              onClose (std::move (onCloseRequest))
        {
            setUsingNativeTitleBar (true);
            setContentOwned (editor, true);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { if (onClose) onClose(); }

    private:
        std::function<void()> onClose;
    };

    // =====================================================================================
    /** Hoja donde se dibuja y edita la partitura. */
    class ScoreComponent::Canvas final : public juce::Component
    {
    public:
        explicit Canvas (ScoreComponent& o) : owner (o)
        {
            setWantsKeyboardFocus (true);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (owner.style.paper);
            Overlay overlay;
            overlay.cursor = owner.cursor;
            overlay.selected = owner.cursor;
            overlay.playTick = owner.playTick;
            paintScore (g, owner.score, owner.layout, owner.style, overlay, g.getClipBounds().toFloat());
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            grabKeyboardFocus();
            if (e.mods.isPopupMenu())
                owner.showContextMenu (e.position);
            else
                owner.clickAt (e.position, e.mods);
        }

        bool keyPressed (const juce::KeyPress& key) override { return owner.handleKey (key); }

    private:
        ScoreComponent& owner;
    };

    // =====================================================================================
    /** Botón de figura (dibuja la nota). */
    class ScoreComponent::DurationButton final : public juce::Button
    {
    public:
        DurationButton (NoteValue v, int shortcut) : juce::Button (u (valueName (v))), value (v)
        {
            setClickingTogglesState (false);
            setTooltip (u (valueName (v)) + u (" (tecla ") + juce::String (shortcut) + ")");
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), over, down);
            const auto colour = getToggleState() ? ui::Colours::textOnBrass : ui::Colours::text;
            g.setColour (colour);
            const auto r = getLocalBounds().toFloat().reduced (4.0f);
            const float cx = r.getCentreX() - 2.0f, cy = r.getBottom() - 6.0f;
            const int v = static_cast<int> (value);
            juce::Path head;
            head.addEllipse (-3.6f, -2.6f, 7.2f, 5.2f);
            head.applyTransform (juce::AffineTransform::rotation (-0.35f).translated (cx, cy));
            if (v <= 1)
                g.strokePath (head, juce::PathStrokeType (1.4f));
            else
                g.fillPath (head);
            if (v >= 1)
            {
                const float sx = cx + 3.2f;
                g.fillRect (sx - 0.6f, cy - 18.0f, 1.2f, 17.0f);
                for (int f = 0; f < v - 2; ++f)
                {
                    juce::Path flag;
                    const float fy = cy - 18.0f + f * 4.0f;
                    flag.startNewSubPath (sx, fy);
                    flag.quadraticTo (sx + 6.0f, fy + 3.0f, sx + 4.5f, fy + 8.0f);
                    g.strokePath (flag, juce::PathStrokeType (1.4f));
                }
            }
        }

        const NoteValue value;
    };

    // =====================================================================================
    /** Fila de una parte: nombre y notación, instrumento, silencio, solo y volumen. */
    class ScoreComponent::PartRow final : public juce::Component
    {
    public:
        PartRow (ScoreComponent& o, int p) : owner (o), part (p)
        {
            for (auto* b : { &nameButton, &instrumentButton, &muteButton, &soloButton })
                addAndMakeVisible (*b);
            muteButton.setButtonText ("M");
            soloButton.setButtonText ("S");
            muteButton.setTooltip (u ("Silenciar la parte"));
            soloButton.setTooltip (u ("Escuchar solo esta parte"));
            muteButton.setClickingTogglesState (true);
            soloButton.setClickingTogglesState (true);
            nameButton.setTooltip (u ("Nombre, notación, clave, afinación y orden de la parte"));
            instrumentButton.setTooltip (u ("Instrumento con el que suena esta parte"));
            nameButton.onClick = [this] { owner.showPartMenu (part, &nameButton); };
            instrumentButton.onClick = [this] { owner.showInstrumentMenu (part, &instrumentButton); };
            muteButton.onClick = [this] { owner.pushUndo(); owner.score.parts[static_cast<size_t> (part)].mute = muteButton.getToggleState(); owner.scoreChanged(); };
            soloButton.onClick = [this] { owner.pushUndo(); owner.score.parts[static_cast<size_t> (part)].solo = soloButton.getToggleState(); owner.scoreChanged(); };
            volume.setSliderStyle (juce::Slider::LinearHorizontal);
            volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            volume.setRange (0.0, 1.0, 0.01);
            volume.setTooltip (u ("Volumen de la parte"));
            volume.onDragEnd = [this] { owner.dirty = true; };
            volume.onValueChange = [this]
            {
                owner.score.parts[static_cast<size_t> (part)].volume = static_cast<float> (volume.getValue());
                owner.engine.getScorePlayer().setScore (owner.score);
            };
            addAndMakeVisible (volume);
            refresh();
        }

        void refresh()
        {
            const auto& p = owner.score.parts[static_cast<size_t> (part)];
            nameButton.setButtonText (s8 (p.name) + u ("  ·  ") + u (kindName (p.kind)));
            juce::String instrument = p.instrumentName.empty()
                ? (p.kind == StaffKind::percussion ? u ("Batería incluida") : u ("Piano eléctrico incluido"))
                : s8 (p.instrumentName);
            if (std::find (owner.loadingParts.begin(), owner.loadingParts.end(), part) != owner.loadingParts.end())
                instrument = u ("Cargando...");
            instrumentButton.setButtonText (instrument);
            muteButton.setToggleState (p.mute, juce::dontSendNotification);
            soloButton.setToggleState (p.solo, juce::dontSendNotification);
            volume.setValue (p.volume, juce::dontSendNotification);
        }

        void paint (juce::Graphics& g) override
        {
            const bool current = owner.cursor.part == part;
            g.setColour (current ? ui::Colours::brass.withAlpha (0.18f) : ui::Colours::panelRaised.withAlpha (0.5f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 6.0f);
            if (current)
            {
                g.setColour (ui::Colours::brass);
                g.fillRoundedRectangle (0.0f, 4.0f, 3.0f, static_cast<float> (getHeight() - 8), 1.5f);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 4);
            nameButton.setBounds (r.removeFromTop (26));
            r.removeFromTop (4);
            auto row = r.removeFromTop (26);
            soloButton.setBounds (row.removeFromRight (28));
            row.removeFromRight (3);
            muteButton.setBounds (row.removeFromRight (28));
            row.removeFromRight (4);
            instrumentButton.setBounds (row);
            r.removeFromTop (2);
            volume.setBounds (r.removeFromTop (20));
        }

        void mouseDown (const juce::MouseEvent&) override
        {
            owner.setCursor ({ part, owner.cursor.measure, 0, 0 });
        }

    private:
        ScoreComponent& owner;
        const int part;
        juce::TextButton nameButton, instrumentButton, muteButton, soloButton;
        juce::Slider volume;
    };

    // =====================================================================================
    ScoreComponent::ScoreComponent (AudioEngine& e, DeviceHub& d, library::LibraryManager& l, juce::PropertiesFile& s)
        : engine (e), devices (d), libraryManager (l), settings (s)
    {
        style.sp = 7.5f;
        canvas = std::make_unique<Canvas> (*this);
        viewport.setViewedComponent (canvas.get(), false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);

        partsViewport.setViewedComponent (&partsHolder, false);
        partsViewport.setScrollBarsShown (true, false);
        addAndMakeVisible (partsViewport);
        ui::styleSectionHeader (partsCaption, u ("PARTES"));
        addAndMakeVisible (partsCaption);

        statusLabel.setFont (ui::makeFont (13.0f));
        statusLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        addAndMakeVisible (statusLabel);
        tempoLabel.setFont (ui::makeFont (14.0f, true));
        tempoLabel.setColour (juce::Label::textColourId, ui::Colours::amber);
        tempoLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (tempoLabel);

        struct Tool { ui::IconTextButton* button; const char* tip; std::function<void()> action; };
        const std::vector<Tool> tools = {
            { &newButton, "Partitura nueva (Ctrl+N)", [this] { confirmDiscard ([this] { newScoreDialog(); }); } },
            { &openButton, "Abrir partitura: MusicXML, .mxl o MIDI (Ctrl+O)", [this] { confirmDiscard ([this] { openFile(); }); } },
            { &saveButton, "Guardar (Ctrl+S). Se guarda en MusicXML, que también abre MuseScore", [this] { saveFile (false); } },
            { &exportButton, "Exportar: PDF, MusicXML, MIDI, WAV o al estudio", [this] { showExportMenu(); } },
            { &importButton, "Importar: MusicXML, MIDI o el ritmo de la caja de ritmos", [this] { showImportMenu(); } },
            { &playButton, "Reproducir desde el cursor ({play}). Desde el principio: {play.start}", [this] { togglePlay (false); } },
            { &stopButton, "Parar", [this] { engine.getScorePlayer().stop(); } },
            { &recordButton, "Grabar desde un teclado MIDI en la parte del cursor (con clic y un compás de cuenta previa)", [this] { toggleRecord(); } },
            { &loopButton, "Repetir desde el compás del cursor hasta el final", [this] { loopPlayback = ! loopPlayback; refreshToolbar(); } },
            { &clickButton, "Clic de metrónomo al reproducir", [this] { clickPlayback = ! clickPlayback; engine.getScorePlayer().setClickDuringPlayback (clickPlayback); refreshToolbar(); } },
            { &zoomOutButton, "Alejar", [this] { zoom = std::max (0.6f, zoom - 0.15f); style.sp = 7.5f * zoom; scoreChanged(); } },
            { &zoomInButton, "Acercar", [this] { zoom = std::min (2.0f, zoom + 0.15f); style.sp = 7.5f * zoom; scoreChanged(); } },
            { &addPartButton, "Añadir una parte (instrumento)", [this] { addPartMenu(); } },
        };
        for (const auto& t : tools)
        {
            t.button->setTooltip (u (t.tip));
            t.button->onClick = t.action;
            addAndMakeVisible (*t.button);
        }
        ui::setPrimary (playButton);
        std::vector<std::tuple<juce::Button*, const char*, const char*>> withKeys {
            { &newButton, tools[0].tip, "new" }, { &openButton, tools[1].tip, "open" }, { &saveButton, tools[2].tip, "save" }, { &playButton, tools[5].tip, "play" } };

        struct Toggle { juce::TextButton* button; const char* text; const char* tip; std::function<void()> action; };
        const std::vector<Toggle> toggles = {
            { &inputButton, "Escribir (N)", "Escribir notas con el ratón y el teclado. Apagado: solo seleccionar", [this] { noteInput = ! noteInput; refreshToolbar(); updateStatus(); } },
            { &midiStepButton, "MIDI paso a paso", "Escribir con un teclado MIDI: cada nota (o acorde) que tocas se escribe con la figura elegida", [this] { midiStep = ! midiStep; if (midiStep) noteInput = true; refreshToolbar(); updateStatus(); } },
            { &dotButton, "Puntillo", "Puntillo (tecla .)", [this] { duration.dots = duration.dots == 0 ? 1 : 0; applyDurationToSelection(); refreshToolbar(); } },
            { &tupletButton, "Tresillo", "Tresillo (Ctrl+3)", [this] { tupletMode = ! tupletMode; refreshToolbar(); } },
            { &restButton, "Silencio", "Silencio (tecla 0; en tablatura, X)", [this] { writeRest(); } },
            { &tieButton, "Ligadura", "Ligar con la nota siguiente (tecla +)", [this] { pushUndo(); if (toggleTie (score, cursor)) scoreChanged(); } },
            { &voice1Button, "Voz 1", "Voz 1. Para cambiar de voz (tecla V)", [this] { cursor.voice = 0; refreshToolbar(); updateStatus(); canvas->repaint(); } },
            { &voice2Button, "Voz 2", "Voz 2: otra línea en el mismo pentagrama (plicas hacia abajo)", [this] { cursor.voice = 1; refreshToolbar(); updateStatus(); canvas->repaint(); } },
            { &flatButton, "\xe2\x99\xad", "Medio tono abajo (flecha abajo)", [this] { pushUndo(); if (transposeEvent (score, cursor, -1)) { scoreChanged(); if (auto* ev = eventAtCursor()) previewEvent (*ev); } } },
            { &sharpButton, "\xe2\x99\xaf", "Medio tono arriba (flecha arriba)", [this] { pushUndo(); if (transposeEvent (score, cursor, 1)) { scoreChanged(); if (auto* ev = eventAtCursor()) previewEvent (*ev); } } },
            { &respellButton, "Enarm.", "Cambiar la enarmonía: Do# / Reb (tecla J)", [this] { pushUndo(); if (respell (score, cursor)) scoreChanged(); } },
            { &chordButton, "Cifrado", "Acorde (Am7, G/B...) encima del pentagrama (Ctrl+K)", [this] { chordSymbolDialog(); } },
            { &timeButton, "Compás", "Cambiar el compás desde el compás del cursor", [this] { timeSignatureDialog(); } },
            { &keyButton, "Armadura", "Cambiar la armadura desde el compás del cursor", [this] { keySignatureDialog(); } },
            { &tempoButton, "Tempo", "Cambiar el tempo desde el compás del cursor", [this] { tempoDialog(); } },
            { &addMeasureButton, "+ Compás", "Añadir un compás después del cursor", [this] { pushUndo(); insertMeasures (score, cursor.measure + 1, 1); scoreChanged(); } },
            { &removeMeasureButton, "\xe2\x88\x92 Compás", "Borrar el compás del cursor", [this]
                {
                    pushUndo();
                    deleteMeasures (score, cursor.measure, 1);
                    ensureCursorValid();
                    scoreChanged();
                } },
        };
        for (const auto& t : toggles)
        {
            t.button->setButtonText (juce::String::fromUTF8 (amt::i18n::trc ("partitura", t.text)));
            t.button->setTooltip (u (t.tip));
            t.button->onClick = t.action;
            t.button->setWantsKeyboardFocus (false);
            addAndMakeVisible (*t.button);
            for (const auto& [button, command] : { std::pair { &dotButton, "dot" }, std::pair { &tupletButton, "tuplet" }, std::pair { &tieButton, "tie" },
                                                   std::pair { &voice1Button, "voice" }, std::pair { &respellButton, "respell" }, std::pair { &chordButton, "chord" } })
                if (t.button == button)
                    withKeys.push_back ({ button, t.tip, command });
        }
        keyTexts.watch ([this, withKeys, inputText = toggles[0].text]
        {
            const auto& all = keys::shortcuts();
            for (const auto& [button, tip, command] : withKeys)
                button->setTooltip (all.fill ("score", all.withKey (u (tip), "score", command)));
            inputButton.setButtonText (all.withKey (juce::String::fromUTF8 (amt::i18n::trc ("partitura", inputText)), "score", "input"));
        });

        for (int v = 0; v < numNoteValues; ++v)
        {
            auto b = std::make_unique<DurationButton> (static_cast<NoteValue> (v), 7 - v);
            b->setWantsKeyboardFocus (false);
            b->onClick = [this, v]
            {
                duration.value = static_cast<NoteValue> (v);
                applyDurationToSelection();
                refreshToolbar();
            };
            addAndMakeVisible (*b);
            durationButtons.push_back (std::move (b));
        }
        for (auto* b : { &newButton, &openButton, &saveButton, &exportButton, &importButton, &playButton, &stopButton,
                         &recordButton, &loopButton, &clickButton, &zoomOutButton, &zoomInButton, &addPartButton })
            b->setWantsKeyboardFocus (false);

        // Sesión anterior o partitura nueva
        Score initial;
        juce::String error;
        const auto session = sessionFile();
        bool loaded = session.existsAsFile() && loadScoreFile (session, initial, error);
        if (! loaded)
        {
            initial = makeScore ({ makePart (PartPreset::piano) }, 16, 4, 4, 0, 100.0);
            initial.title = toStdString (u ("Partitura nueva"));
        }
        const auto lastPath = settings.getValue ("score.file");
        setScore (std::move (initial), loaded && lastPath.isNotEmpty() && juce::File::isAbsolutePath (lastPath) ? juce::File (lastPath) : juce::File());
        dirty = loaded && settings.getBoolValue ("score.dirty", false);
        startTimerHz (30);
    }

    ScoreComponent::~ScoreComponent()
    {
        *alive = false;
        stopTimer();
        engine.getScorePlayer().stop();
        pluginWindow.reset();
        // Los instrumentos de la biblioteca se quitan antes de que desaparezca la biblioteca
        for (int p = 0; p < maxParts; ++p)
            engine.getScorePlayer().setPartInstrument (p, nullptr).reset();
    }

    juce::File ScoreComponent::scoresFolder() const
    {
        auto f = amt::folders::root().getChildFile ("Partituras");
        f.createDirectory();
        return f;
    }

    juce::File ScoreComponent::sessionFile() const
    {
        return settings.getFile().getParentDirectory().getChildFile ("sesion-partitura.musicxml");
    }

    void ScoreComponent::saveOnExit()
    {
        juce::String error;
        saveScoreFile (sessionFile(), score, error);
        settings.setValue ("score.file", currentFile.getFullPathName());
        settings.setValue ("score.dirty", dirty);
    }

    // =====================================================================================
    void ScoreComponent::setScore (Score newScore, const juce::File& file)
    {
        engine.getScorePlayer().stop();
        pluginWindow.reset();
        normalizeAll (newScore);
        if (newScore.parts.empty())
            addPart (newScore, makePart (PartPreset::piano));
        score = std::move (newScore);
        undoStack.clear();
        redoStack.clear();
        currentFile = file;
        dirty = false;
        cursor = {};
        for (int p = 0; p < maxParts; ++p)
            engine.getScorePlayer().setPartInstrument (p, nullptr).reset();
        loadingParts.clear();
        scoreChanged (true);
        restorePartInstruments();
        dirty = false;
    }

    void ScoreComponent::openScore (Score newScore)
    {
        auto shared = std::make_shared<Score> (std::move (newScore));
        confirmDiscard ([this, shared] { setScore (std::move (*shared), {}); });
    }

    void ScoreComponent::setCursor (Position p)
    {
        cursor = p;
        ensureCursorValid();
        if (score.parts[static_cast<size_t> (cursor.part)].kind == StaffKind::tablature)
            tabString = std::clamp (tabString, 0, static_cast<int> (score.parts[static_cast<size_t> (cursor.part)].tuning.size()) - 1);
        for (auto& r : partRows)
            r->repaint();
        canvas->repaint();
        updateStatus();
        scrollToCursor();
    }

    void ScoreComponent::ensureCursorValid()
    {
        cursor.part = std::clamp (cursor.part, 0, std::max (0, static_cast<int> (score.parts.size()) - 1));
        cursor.measure = std::clamp (cursor.measure, 0, std::max (0, score.numMeasures() - 1));
        cursor.voice = std::clamp (cursor.voice, 0, 1);
        const int length = score.measureLength (cursor.measure);
        cursor.tick = std::clamp (cursor.tick, 0, length - 1);
        // Al inicio de un evento
        if (! score.parts.empty())
        {
            const auto& pm = score.parts[static_cast<size_t> (cursor.part)].measures[static_cast<size_t> (cursor.measure)];
            const auto& v = pm.voices[static_cast<size_t> (cursor.voice)].empty() ? pm.voices[0] : pm.voices[static_cast<size_t> (cursor.voice)];
            const int idx = eventIndexAt (v, cursor.tick);
            if (idx >= 0)
                cursor.tick = eventStart (v, idx);
        }
    }

    void ScoreComponent::pushUndo()
    {
        undoStack.push_back (score);
        if (undoStack.size() > 200)
            undoStack.erase (undoStack.begin());
        redoStack.clear();
    }

    void ScoreComponent::undo()
    {
        if (undoStack.empty())
            return;
        redoStack.push_back (std::move (score));
        score = std::move (undoStack.back());
        undoStack.pop_back();
        afterHistoryChange (redoStack.back());
    }

    void ScoreComponent::redo()
    {
        if (redoStack.empty())
            return;
        undoStack.push_back (std::move (score));
        score = std::move (redoStack.back());
        redoStack.pop_back();
        afterHistoryChange (undoStack.back());
    }

    void ScoreComponent::afterHistoryChange (const Score& previous)
    {
        ensureCursorValid();
        if (! sameInstruments (previous, score))
        {
            // Las partes cambiaron de orden o de instrumento: se vuelven a cargar
            pluginWindow.reset();
            for (int p = 0; p < maxParts; ++p)
                engine.getScorePlayer().setPartInstrument (p, nullptr).reset();
            loadingParts.clear();
            scoreChanged (true);
            restorePartInstruments();
            return;
        }
        scoreChanged (true);
    }

    void ScoreComponent::scoreChanged (bool structure)
    {
        const float width = std::max (400.0f, static_cast<float> (viewport.getWidth() - viewport.getScrollBarThickness()));
        layout = computeLayout (score, width, style);
        canvas->setSize (juce::roundToInt (width), juce::roundToInt (std::max (layout.height, static_cast<float> (viewport.getHeight()))));
        engine.getScorePlayer().setScore (score);
        dirty = true;
        if (structure || partRows.size() != score.parts.size())
            rebuildPartRows();
        else
            for (auto& r : partRows)
                r->refresh();
        tempoLabel.setText (juce::String (juce::roundToInt (score.tempo)) + u (" ppm"), juce::dontSendNotification);
        updateStatus();
        canvas->repaint();
    }

    void ScoreComponent::rebuildPartRows()
    {
        partRows.clear();
        for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
        {
            auto row = std::make_unique<PartRow> (*this, p);
            partsHolder.addAndMakeVisible (*row);
            partRows.push_back (std::move (row));
        }
        resized();
    }

    Event* ScoreComponent::eventAtCursor()
    {
        if (cursor.part >= static_cast<int> (score.parts.size()) || cursor.measure >= score.numMeasures())
            return nullptr;
        auto& voice = score.parts[static_cast<size_t> (cursor.part)].measures[static_cast<size_t> (cursor.measure)].voices[static_cast<size_t> (cursor.voice)];
        const int idx = eventIndexAt (voice, cursor.tick);
        return idx >= 0 ? &voice[static_cast<size_t> (idx)] : nullptr;
    }

    int ScoreComponent::keyAt (int measure) const
    {
        return score.measures[static_cast<size_t> (std::clamp (measure, 0, score.numMeasures() - 1))].keyFifths;
    }

    void ScoreComponent::previewEvent (const Event& e)
    {
        if (e.rest || engine.getScorePlayer().isPlaying())
            return;
        const auto& part = score.parts[static_cast<size_t> (cursor.part)];
        for (const auto& n : e.notes)
            engine.getScorePlayer().preview (cursor.part, part.kind == StaffKind::percussion ? n.midi : n.midi + part.transpose, e.velocity);
    }

    // =====================================================================================
    void ScoreComponent::writeAtCursor (Event event, bool preview)
    {
        event.duration = duration;
        if (tupletMode)
        {
            event.duration.tupletActual = 3;
            event.duration.tupletNormal = 2;
            event.duration.dots = 0;
        }
        pushUndo();
        const auto at = cursor;
        const auto next = write (score, at, event);
        if (! next.has_value())
        {
            undoStack.pop_back();
            showMessage (u ("Partitura"), tupletMode ? u ("El tresillo no cabe antes de la barra de compás.")
                                                    : u ("No se puede escribir aquí."));
            return;
        }
        lastWritten = at;
        cursor = *next;
        ensureCursorValid();
        scoreChanged();
        scrollToCursor();
        if (preview)
            previewEvent (event);
    }

    void ScoreComponent::writePitch (int writtenMidi, bool chord)
    {
        const auto& part = score.parts[static_cast<size_t> (cursor.part)];
        if (part.kind == StaffKind::percussion)
        {
            writeDrum (writtenMidi, chord);
            return;
        }
        Note n = spell (writtenMidi, keyAt (cursor.measure));
        lastPitch = n.midi;
        if (chord)
        {
            pushUndo();
            if (addToChord (score, lastWritten, n))
            {
                scoreChanged();
                engine.getScorePlayer().preview (lastWritten.part, n.midi + part.transpose, 90);
            }
            else
            {
                undoStack.pop_back();
            }
            return;
        }
        Event e;
        e.rest = false;
        e.notes = { n };
        writeAtCursor (e);
    }

    void ScoreComponent::writeLetter (int step, bool chord)
    {
        const int key = keyAt (cursor.measure);
        const int alter = keyAlter (key, step);
        int reference = lastPitch;
        if (chord)
        {
            const auto& v = score.parts[static_cast<size_t> (lastWritten.part)].measures[static_cast<size_t> (std::min (lastWritten.measure, score.numMeasures() - 1))]
                                .voices[static_cast<size_t> (lastWritten.voice)];
            const int idx = eventIndexAt (v, lastWritten.tick);
            if (idx >= 0 && ! v[static_cast<size_t> (idx)].rest)
                reference = v[static_cast<size_t> (idx)].notes.back().midi;
        }
        int best = -1, bestOctave = 4;
        for (int octave = 0; octave <= 9; ++octave)
        {
            const int m = midiFromSpelling (step, alter, octave);
            if (m < 0 || m > 127)
                continue;
            bool better = false;
            if (chord)
                better = m > reference && (best < 0 || m < best);
            else
                better = best < 0 || std::abs (m - reference) < std::abs (best - reference);
            if (better)
            {
                best = m;
                bestOctave = octave;
            }
        }
        if (best < 0)
            return;
        Note n;
        n.midi = best;
        n.step = step;
        n.alter = alter;
        n.octave = bestOctave;
        lastPitch = best;
        const auto& part = score.parts[static_cast<size_t> (cursor.part)];
        if (chord)
        {
            pushUndo();
            if (addToChord (score, lastWritten, n))
            {
                scoreChanged();
                engine.getScorePlayer().preview (lastWritten.part, n.midi + part.transpose, 90);
            }
            else
                undoStack.pop_back();
            return;
        }
        Event e;
        e.rest = false;
        e.notes = { n };
        writeAtCursor (e);
    }

    void ScoreComponent::writeDrum (int midi, bool chord)
    {
        Note n { midi, 0, 0, 4, false, -1 };
        if (chord)
        {
            pushUndo();
            if (addToChord (score, lastWritten, n))
            {
                scoreChanged();
                engine.getScorePlayer().preview (lastWritten.part, midi, 100);
            }
            else
                undoStack.pop_back();
            return;
        }
        Event e;
        e.rest = false;
        e.notes = { n };
        e.velocity = 100;
        writeAtCursor (e);
    }

    void ScoreComponent::writeFret (int digit)
    {
        const auto& part = score.parts[static_cast<size_t> (cursor.part)];
        if (part.kind != StaffKind::tablature || part.tuning.empty())
            return;
        tabString = std::clamp (tabString, 0, static_cast<int> (part.tuning.size()) - 1);
        const double now = juce::Time::getMillisecondCounterHiRes();
        int fret = digit;
        bool combine = false;
        if (now - lastDigitTime < 700.0 && lastDigitFret >= 1 && lastDigitFret * 10 + digit <= part.maxFret)
        {
            fret = lastDigitFret * 10 + digit;
            combine = true;
        }
        lastDigitTime = now;
        lastDigitFret = combine ? -1 : fret;

        const int written = part.tuning[static_cast<size_t> (tabString)] + fret - part.transpose;
        Note n = spell (written, keyAt (cursor.measure));
        n.string = tabString;
        if (combine)
        {
            // Segundo dígito: corrige la nota recién escrita en esa cuerda
            auto& v = score.parts[static_cast<size_t> (lastWritten.part)].measures[static_cast<size_t> (lastWritten.measure)]
                          .voices[static_cast<size_t> (lastWritten.voice)];
            const int idx = eventIndexAt (v, lastWritten.tick);
            if (idx >= 0 && ! v[static_cast<size_t> (idx)].rest)
            {
                pushUndo();
                auto& ev = v[static_cast<size_t> (idx)];
                for (auto& note : ev.notes)
                    if (note.string == tabString)
                    {
                        const bool tie = note.tieToNext;
                        note = n;
                        note.tieToNext = tie;
                    }
                std::sort (ev.notes.begin(), ev.notes.end(), [] (const Note& a, const Note& b) { return a.midi < b.midi; });
                scoreChanged();
                engine.getScorePlayer().preview (lastWritten.part, n.midi + part.transpose, 90);
                return;
            }
        }
        if (juce::ModifierKeys::currentModifiers.isShiftDown())
        {
            pushUndo();
            if (addToChord (score, lastWritten, n))
            {
                scoreChanged();
                engine.getScorePlayer().preview (lastWritten.part, n.midi + part.transpose, 90);
            }
            else
                undoStack.pop_back();
            return;
        }
        Event e;
        e.rest = false;
        e.notes = { n };
        writeAtCursor (e);
    }

    void ScoreComponent::writeRest()
    {
        Event e;
        e.rest = true;
        writeAtCursor (e, false);
    }

    void ScoreComponent::applyDurationToSelection()
    {
        if (noteInput)
            return;
        auto* e = eventAtCursor();
        if (e == nullptr)
            return;
        Event copy = *e;
        copy.duration = duration;
        if (tupletMode)
        {
            copy.duration.tupletActual = 3;
            copy.duration.tupletNormal = 2;
        }
        pushUndo();
        if (write (score, cursor, copy).has_value())
            scoreChanged();
        else
            undoStack.pop_back();
    }

    void ScoreComponent::moveCursor (int direction, bool byMeasure)
    {
        if (byMeasure)
        {
            cursor.measure = std::clamp (cursor.measure + direction, 0, score.numMeasures() - 1);
            cursor.tick = 0;
        }
        else
        {
            cursor = direction > 0 ? nextPosition (score, cursor) : previousPosition (score, cursor);
        }
        ensureCursorValid();
        canvas->repaint();
        updateStatus();
        scrollToCursor();
        if (! noteInput)
            if (auto* e = eventAtCursor())
                previewEvent (*e);
    }

    void ScoreComponent::clickAt (juce::Point<float> point, const juce::ModifierKeys& mods)
    {
        const auto hit = score::hitTest (score, layout, point, cursor.voice);
        if (! hit.valid)
            return;
        cursor = hit.position;
        ensureCursorValid();
        const auto& part = score.parts[static_cast<size_t> (cursor.part)];
        if (part.kind == StaffKind::tablature)
            tabString = std::max (0, hit.string);

        if (noteInput && part.kind == StaffKind::standard)
        {
            int step = 0, octave = 4;
            stepAtStaffPosition (part.clef, hit.staffPosition, step, octave);
            const int alter = keyAlter (keyAt (cursor.measure), step);
            Note n;
            n.step = step;
            n.alter = alter;
            n.octave = octave;
            n.midi = std::clamp (midiFromSpelling (step, alter, octave), 0, 127);
            lastPitch = n.midi;
            if (mods.isShiftDown())
            {
                lastWritten = cursor;
                pushUndo();
                if (addToChord (score, cursor, n))
                {
                    scoreChanged();
                    engine.getScorePlayer().preview (cursor.part, n.midi + part.transpose, 90);
                }
                else
                    undoStack.pop_back();
                return;
            }
            Event e;
            e.rest = false;
            e.notes = { n };
            writeAtCursor (e);
            return;
        }
        if (noteInput && part.kind == StaffKind::percussion)
        {
            const DrumInfo* d = drumForStaffStep (hit.staffPosition);
            for (int delta = 1; d == nullptr && delta < 4; ++delta)
                d = drumForStaffStep (hit.staffPosition + delta) != nullptr ? drumForStaffStep (hit.staffPosition + delta)
                                                                            : drumForStaffStep (hit.staffPosition - delta);
            if (d != nullptr)
            {
                if (mods.isShiftDown())
                {
                    lastWritten = cursor;
                    writeDrum (d->midi, true);
                }
                else
                {
                    writeDrum (d->midi, false);
                }
                return;
            }
        }
        canvas->repaint();
        updateStatus();
        for (auto& r : partRows)
            r->repaint();
        if (auto* e = eventAtCursor(); e != nullptr && ! noteInput)
            previewEvent (*e);
    }

    void ScoreComponent::showContextMenu (juce::Point<float> point)
    {
        const auto hit = score::hitTest (score, layout, point, cursor.voice);
        if (hit.valid)
        {
            cursor = hit.position;
            ensureCursorValid();
            canvas->repaint();
            updateStatus();
        }
        juce::PopupMenu m, velocity;
        const auto* e = eventAtCursor();
        const bool note = e != nullptr && ! e->rest;
        m.addItem (1, u ("Borrar (Supr)"), note);
        m.addItem (2, u ("Ligar con la siguiente (+)"), note);
        m.addItem (3, u ("Cambiar enarmonía (J)"), note);
        const std::pair<const char*, int> dynamics[] = { { "pp", 33 }, { "p", 49 }, { "mp", 64 }, { "mf", 80 }, { "f", 96 }, { "ff", 112 }, { "fff", 127 } };
        for (int i = 0; i < 7; ++i)
            velocity.addItem (20 + i, u (dynamics[i].first), note, note && e->velocity == dynamics[i].second);
        m.addSubMenu (u ("Intensidad de la nota"), velocity, note);
        m.addSeparator();
        m.addItem (4, u ("Cifrado aquí... (Ctrl+K)"));
        m.addItem (5, u ("Cambiar compás..."));
        m.addItem (6, u ("Cambiar armadura..."));
        m.addItem (7, u ("Cambiar tempo..."));
        m.addSeparator();
        m.addItem (8, u ("Insertar compás antes"));
        m.addItem (9, u ("Insertar compás después"));
        m.addItem (10, u ("Borrar este compás"), score.numMeasures() > 1);
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options(), [this, weak, dynamics] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            switch (r)
            {
                case 1: pushUndo(); erase (score, cursor); scoreChanged(); break;
                case 2: pushUndo(); toggleTie (score, cursor); scoreChanged(); break;
                case 3: pushUndo(); respell (score, cursor); scoreChanged(); break;
                case 4: chordSymbolDialog(); break;
                case 5: timeSignatureDialog(); break;
                case 6: keySignatureDialog(); break;
                case 7: tempoDialog(); break;
                case 8: pushUndo(); insertMeasures (score, cursor.measure, 1); scoreChanged(); break;
                case 9: pushUndo(); insertMeasures (score, cursor.measure + 1, 1); scoreChanged(); break;
                case 10: pushUndo(); deleteMeasures (score, cursor.measure, 1); ensureCursorValid(); scoreChanged(); break;
                default:
                    if (r >= 20 && r < 27)
                    {
                        pushUndo();
                        setVelocity (score, cursor, dynamics[r - 20].second);
                        scoreChanged();
                        if (auto* ev = eventAtCursor())
                            previewEvent (*ev);
                    }
                    break;
            }
        });
    }

    // =====================================================================================
    bool ScoreComponent::keyPressed (const juce::KeyPress& key)
    {
        return handleKey (key);
    }

    bool ScoreComponent::handleKey (const juce::KeyPress& key)
    {
        if (score.parts.empty())
            return false;
        const auto mods = key.getModifiers();
        const int code = key.getKeyCode();
        const auto ch = juce::CharacterFunctions::toLowerCase (key.getTextCharacter());
        const auto& part = score.parts[static_cast<size_t> (cursor.part)];
        const bool tab = part.kind == StaffKind::tablature;
        const bool drums = part.kind == StaffKind::percussion;

        const auto command = keys::find ("score", key);
        const auto edit = [this] (auto&& change, bool preview)
        {
            pushUndo();
            if (! change())
            {
                undoStack.pop_back();
                return;
            }
            scoreChanged();
            if (preview)
                if (auto* e = eventAtCursor())
                    previewEvent (*e);
        };
        if (command == "undo")       { undo(); return true; }
        if (command == "redo")       { redo(); return true; }
        if (command == "save")       { saveFile (false); return true; }
        if (command == "save.as")    { saveFile (true); return true; }
        if (command == "open")       { confirmDiscard ([this] { openFile(); }); return true; }
        if (command == "new")        { confirmDiscard ([this] { newScoreDialog(); }); return true; }
        if (command == "chord")      { chordSymbolDialog(); return true; }
        if (command == "tuplet")     { tupletMode = ! tupletMode; refreshToolbar(); return true; }
        if (command == "play")       { togglePlay (false); return true; }
        if (command == "play.start") { togglePlay (true); return true; }
        if (command == "left")       { moveCursor (-1, false); return true; }
        if (command == "right")      { moveCursor (1, false); return true; }
        if (command == "bar.left")   { moveCursor (-1, true); return true; }
        if (command == "bar.right")  { moveCursor (1, true); return true; }
        if (command == "up" || command == "down" || command == "octave.up" || command == "octave.down")
        {
            const int steps = command == "up" ? 1 : command == "down" ? -1 : command == "octave.up" ? 12 : -12;
            edit ([this, steps] { return transposeEvent (score, cursor, steps); }, true);
            return true;
        }
        if (command == "delete")     { edit ([this] { erase (score, cursor); return true; }, false); return true; }
        if (command == "tie")        { edit ([this] { toggleTie (score, cursor); return true; }, false); return true; }
        if (command == "respell" && ! drums) { edit ([this] { return respell (score, cursor); }, false); return true; }
        if (command == "dot")        { duration.dots = duration.dots == 0 ? 1 : 0; applyDurationToSelection(); refreshToolbar(); updateStatus(); return true; }
        if (command == "input" && ! drums) { noteInput = ! noteInput; refreshToolbar(); updateStatus(); return true; }
        if (command == "voice")      { cursor.voice = 1 - cursor.voice; ensureCursorValid(); refreshToolbar(); updateStatus(); canvas->repaint(); return true; }
        if (mods.isCommandDown())
            return false;

        // Duraciones con Alt+1..7 (en cualquier parte) o 1..7 (salvo en tablatura)
        if (code >= '1' && code <= '7' && (mods.isAltDown() || ! tab))
        {
            duration.value = static_cast<NoteValue> (7 - (code - '0'));
            applyDurationToSelection();
            refreshToolbar();
            updateStatus();
            return true;
        }

        if (code == juce::KeyPress::escapeKey)
        {
            if (engine.getScorePlayer().isPlaying())
                engine.getScorePlayer().stop();
            else
                noteInput = false;
            refreshToolbar();
            updateStatus();
            return true;
        }
        // En tablatura: Mayús cambia de cuerda; Alt pasa la nota a otra cuerda
        if (tab && (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey))
        {
            const int dir = code == juce::KeyPress::upKey ? 1 : -1;
            if (mods.isShiftDown())
            {
                tabString = std::clamp (tabString - dir, 0, static_cast<int> (part.tuning.size()) - 1);
                updateStatus();
                return true;
            }
            if (mods.isAltDown())
            {
                edit ([this, dir] { return moveString (score, cursor, -dir); }, false);
                return true;
            }
        }

        if (! noteInput)
            return false;

        if (tab)
        {
            if (code >= '0' && code <= '9') { writeFret (code - '0'); return true; }
            if (ch == 'x') { writeRest(); return true; }
            if (ch >= 'a' && ch <= 'g')
            {
                writeLetter (juce::String ("cdefgab").indexOfChar (ch), mods.isShiftDown());
                return true;
            }
            return false;
        }
        if (code == '0') { writeRest(); return true; }
        if (drums)
        {
            for (const auto& d : drumMap())
                if (d.key != 0 && ch == static_cast<juce::juce_wchar> (d.key))
                {
                    writeDrum (d.midi, mods.isShiftDown());
                    return true;
                }
            return false;
        }
        if (ch >= 'a' && ch <= 'g')
        {
            writeLetter (juce::String ("cdefgab").indexOfChar (ch), mods.isShiftDown());
            return true;
        }
        return false;
    }

    // =====================================================================================
    void ScoreComponent::togglePlay (bool fromStart)
    {
        auto& player = engine.getScorePlayer();
        if (player.isPlaying())
        {
            player.stop();
            return;
        }
        if (engine.getStudio().getSampleRate() <= 0.0)
        {
            showMessage (u ("Partitura"), u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
            return;
        }
        player.setScore (score);
        const int from = fromStart ? 0 : score.measureStart (cursor.measure) + cursor.tick;
        player.play (from, loopPlayback, score.measureStart (cursor.measure), score.totalTicks());
        wasPlaying = true;
        refreshToolbar();
    }

    void ScoreComponent::toggleRecord()
    {
        auto& player = engine.getScorePlayer();
        if (player.isRecording())
        {
            player.stop();
            return;
        }
        if (player.isPlaying())
            player.stop();
        if (engine.getStudio().getSampleRate() <= 0.0)
        {
            showMessage (u ("Grabar"), u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
            return;
        }
        player.setScore (score);
        player.record (score.measureStart (cursor.measure), cursor.part);
        wasRecording = true;
        wasPlaying = true;
        refreshToolbar();
        updateStatus();
    }

    void ScoreComponent::finishRecording()
    {
        auto& player = engine.getScorePlayer();
        auto notes = player.takeRecordedNotes();
        const int part = player.getRecordPart();
        const int startTick = player.getRecordStartTick();
        if (notes.empty() || part < 0 || part >= static_cast<int> (score.parts.size()))
        {
            showMessage (u ("Grabar"), u ("No se ha grabado ninguna nota. Comprueba en «Dispositivos» que el teclado MIDI está activo."));
            return;
        }
        const auto map = tempoMap (score);
        const double base = map.secondsAt (startTick);
        const int shift = score.parts[static_cast<size_t> (part)].kind == StaffKind::percussion ? 0 : score.parts[static_cast<size_t> (part)].transpose;
        std::vector<RawNote> raw;
        for (const auto& n : notes)
        {
            const int start = map.tickAt (base + n.seconds) - startTick;
            const int end = map.tickAt (base + n.seconds + n.length) - startTick;
            raw.push_back ({ std::max (0, start), std::max (1, end - start), std::clamp (n.midi - shift, 0, 127), n.velocity });
        }
        pushUndo();
        placeNotes (score, part, std::move (raw), startTick, true);
        scoreChanged (true);
        updateStatus();
    }

    void ScoreComponent::processMidiInput()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        devices.getScoreQueue().popAll ([this, now] (const midi::MidiEvent& e)
        {
            const auto status = e.data[0] & 0xf0;
            if (status == 0x90 && e.data[2] > 0 && e.size >= 3)
            {
                if (pendingMidi.empty())
                    pendingSince = now;
                pendingMidi.push_back ({ e.data[1], e.data[2] });
            }
        });
        if (pendingMidi.empty())
            return;
        const bool active = noteInput && midiStep && isShowing() && ! engine.getScorePlayer().isRecording();
        if (! active)
        {
            pendingMidi.clear();
            return;
        }
        if (now - pendingSince < 60.0)
            return;   // se esperan las demás notas del acorde
        auto notes = pendingMidi;
        pendingMidi.clear();
        std::sort (notes.begin(), notes.end(), [] (const PendingMidi& a, const PendingMidi& b) { return a.note < b.note; });
        const auto& part = score.parts[static_cast<size_t> (cursor.part)];
        const int shift = part.kind == StaffKind::percussion ? 0 : part.transpose;
        Event e;
        e.rest = false;
        int velocity = 0;
        for (const auto& n : notes)
        {
            Note note = part.kind == StaffKind::percussion ? Note { n.note, 0, 0, 4, false, -1 } : spell (n.note - shift, keyAt (cursor.measure));
            e.notes.push_back (note);
            velocity = std::max (velocity, n.velocity);
        }
        e.velocity = std::clamp (velocity, 1, 127);
        lastPitch = e.notes.back().midi;
        writeAtCursor (e, false);   // ya se ha oído al tocarla
    }

    void ScoreComponent::timerCallback()
    {
        processMidiInput();
        auto& player = engine.getScorePlayer();
        const bool playing = player.isPlaying();
        if (playing)
        {
            playTick = player.getPlayTick();
            canvas->repaint();
            // Seguir la reproducción
            if (playTick >= 0)
            {
                const int m = score.measureAt (playTick);
                if (const auto* sys = layout.systemOf (m))
                {
                    const auto view = viewport.getViewArea();
                    if (sys->bottom > static_cast<float> (view.getBottom()) || sys->top < static_cast<float> (view.getY()))
                        viewport.setViewPosition (0, std::max (0, juce::roundToInt (sys->top) - 10));
                }
            }
            updateStatus();
        }
        else if (wasPlaying)
        {
            wasPlaying = false;
            playTick = -1;
            canvas->repaint();
            if (wasRecording)
            {
                wasRecording = false;
                finishRecording();
            }
            refreshToolbar();
            updateStatus();
        }
        if (playing != playButton.getToggleState())
            refreshToolbar();
    }

    void ScoreComponent::visibilityChanged()
    {
        if (isShowing())
        {
            // Lo que se tocó mientras la página no se veía no se escribe
            devices.getScoreQueue().popAll ([] (const midi::MidiEvent&) {});
            pendingMidi.clear();
            canvas->grabKeyboardFocus();
        }
    }

    // =====================================================================================
    void ScoreComponent::confirmDiscard (std::function<void()> action)
    {
        if (! dirty)
        {
            action();
            return;
        }
        std::weak_ptr<bool> weak = alive;
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Partitura"),
            u ("La partitura tiene cambios sin guardar. ¿Continuar sin guardarlos?"), u ("Continuar"), u ("Cancelar"), this,
            juce::ModalCallbackFunction::create ([weak, action] (int ok)
            {
                if (weak.lock() != nullptr && ok != 0)
                    action();
            }));
    }

    void ScoreComponent::newScoreDialog()
    {
        auto* w = new juce::AlertWindow (u ("Partitura nueva"), {}, juce::MessageBoxIconType::NoIcon);
        w->addTextEditor ("title", u ("Partitura nueva"), u ("Título"));
        w->addTextEditor ("composer", {}, u ("Autor"));
        juce::StringArray templateNames;
        for (const auto& t : templates())
            templateNames.add (u (t.name));
        w->addComboBox ("template", templateNames, u ("Instrumentos"));
        juce::StringArray times;
        for (const auto& t : timeOptions)
            times.add (juce::String (t.beats) + "/" + juce::String (t.beatType));
        w->addComboBox ("time", times, u ("Compás"));
        juce::StringArray keys;
        for (auto* k : keyNames)
            keys.add (u (k));
        w->addComboBox ("key", keys, u ("Armadura"));
        w->getComboBoxComponent ("key")->setSelectedItemIndex (7);
        w->addTextEditor ("tempo", "100", u ("Tempo (negras por minuto)"));
        w->addTextEditor ("measures", "16", u ("Compases"));
        w->addButton (u ("Crear"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int r)
        {
            if (weak.lock() == nullptr || r != 1)
                return;
            const auto& t = templates()[static_cast<size_t> (std::max (0, w->getComboBoxComponent ("template")->getSelectedItemIndex()))];
            const auto& time = timeOptions[std::max (0, w->getComboBoxComponent ("time")->getSelectedItemIndex())];
            const int key = w->getComboBoxComponent ("key")->getSelectedItemIndex() - 7;
            const double tempo = std::clamp (w->getTextEditorContents ("tempo").getDoubleValue(), 20.0, 400.0);
            const int measures = std::clamp (w->getTextEditorContents ("measures").getIntValue(), 1, 500);
            std::vector<Part> parts;
            for (auto preset : t.parts)
                parts.push_back (makePart (preset));
            auto s = makeScore (parts, measures, time.beats, time.beatType, key, tempo);
            const auto title = w->getTextEditorContents ("title").trim();
            s.title = (title.isEmpty() ? u ("Partitura nueva") : title).toStdString();
            s.composer = w->getTextEditorContents ("composer").trim().toStdString();
            setScore (std::move (s), {});
        }), true);
    }

    void ScoreComponent::openFile()
    {
        chooser = std::make_unique<juce::FileChooser> (u ("Abrir partitura"), currentFile.existsAsFile() ? currentFile.getParentDirectory() : scoresFolder(),
                                                       openPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak] (const juce::FileChooser& fc)
            {
                const auto file = fc.getResult();
                if (weak.lock() == nullptr || file == juce::File())
                    return;
                Score loaded;
                juce::String error;
                if (! loadScoreFile (file, loaded, error))
                {
                    showMessage (u ("Abrir"), error, true);
                    return;
                }
                const bool native = file.hasFileExtension ("musicxml;xml;mxl");
                setScore (std::move (loaded), native && ! file.hasFileExtension ("mxl") ? file : juce::File());
            });
    }

    void ScoreComponent::saveFile (bool saveAs)
    {
        if (! saveAs && currentFile != juce::File() && currentFile.hasFileExtension ("musicxml;xml"))
        {
            juce::String error;
            if (saveScoreFile (currentFile, score, error))
            {
                dirty = false;
                updateStatus();
            }
            else
                showMessage (u ("Guardar"), error, true);
            return;
        }
        chooser = std::make_unique<juce::FileChooser> (u ("Guardar partitura"), scoresFolder().getChildFile (safeFileName (score.title) + ".musicxml"),
                                                       "*.musicxml");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak] (const juce::FileChooser& fc)
            {
                auto file = fc.getResult();
                if (weak.lock() == nullptr || file == juce::File())
                    return;
                if (! file.hasFileExtension ("musicxml;xml"))
                    file = file.withFileExtension (".musicxml");
                juce::String error;
                if (saveScoreFile (file, score, error))
                {
                    currentFile = file;
                    dirty = false;
                    updateStatus();
                }
                else
                    showMessage (u ("Guardar"), error, true);
            });
    }

    void ScoreComponent::showExportMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, u ("PDF para imprimir..."));
        m.addItem (2, u ("MusicXML (MuseScore, Sibelius, Finale...)..."));
        m.addItem (3, u ("MIDI..."));
        m.addSeparator();
        m.addItem (4, u ("Audio WAV con los instrumentos elegidos..."));
        m.addItem (5, u ("Al estudio (como pista nueva)"));
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr)
                return;
            if (r == 1) exportTo (".pdf");
            if (r == 2) exportTo (".musicxml");
            if (r == 3) exportTo (".mid");
            if (r == 4) exportAudio (false);
            if (r == 5) exportAudio (true);
        });
    }

    void ScoreComponent::showImportMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, u ("Abrir MusicXML o MIDI..."));
        m.addItem (2, u ("Añadir el ritmo de la caja de ritmos como parte de batería"));
        m.addSeparator();
        m.addItem (3, u ("Transcribir una grabación con IA (audio o vídeo)..."));
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&importButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr)
                return;
            if (r == 1) confirmDiscard ([this] { openFile(); });
            if (r == 2) importFromDrums();
            if (r == 3) chooseTranscription();
        });
    }

    // =====================================================================================
    void ScoreComponent::chooseTranscription()
    {
        chooser = std::make_unique<juce::FileChooser> (u ("Grabación para transcribir"), juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                       practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() != nullptr && fc.getResult() != juce::File())
                    transcribeFile (fc.getResult(), transcription::Instrument::piano);
            });
    }

    void ScoreComponent::closeTranscribePanel()
    {
        if (transcribePanel != nullptr)
            if (auto* dw = transcribePanel->findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState (0);
    }

    void ScoreComponent::transcribeFile (const juce::File& file, transcription::Instrument instrument)
    {
        if (transcribing || ! file.existsAsFile())
            return;
        closeTranscribePanel();
        transcribing = true;
        std::weak_ptr<bool> weak = alive;
        auto* job = new TranscribeJob (file, fileFromPath (settings.getValue ("converter.ffmpegFolder")), transcriber,
            [this, weak, instrument] (std::shared_ptr<transcription::Analysis> analysis, juce::String error)
            {
                if (weak.lock() == nullptr)
                    return;
                transcribing = false;
                if (analysis != nullptr)
                    showTranscribePanel (std::move (analysis), instrument);
                else if (error != u ("Cancelado."))
                    showMessage (u ("Transcribir"), error, true);
            });
        job->launchThread();
    }

    void ScoreComponent::transcribeStems (const juce::String& songName, std::vector<StemFile> stems)
    {
        stems.erase (std::remove_if (stems.begin(), stems.end(), [] (const StemFile& f) { return ! f.file.existsAsFile(); }), stems.end());
        if (transcribing || stems.empty())
            return;
        closeTranscribePanel();
        transcribing = true;
        std::weak_ptr<bool> weak = alive;
        auto* job = new TranscribeStemsJob (songName, std::move (stems), fileFromPath (settings.getValue ("converter.ffmpegFolder")), transcriber,
            [this, weak] (std::shared_ptr<transcription::MultiAnalysis> analysis, juce::String error)
            {
                if (weak.lock() == nullptr)
                    return;
                transcribing = false;
                if (analysis != nullptr)
                    showMultiTranscribePanel (std::move (analysis));
                else if (error != u ("Cancelado."))
                    showMessage (u ("Transcribir"), error, true);
            });
        job->launchThread();
    }

    void ScoreComponent::showTranscribePanel (std::shared_ptr<const transcription::Analysis> analysis, transcription::Instrument instrument)
    {
        auto* panel = new TranscribePanel (std::move (analysis), instrument, score.tempo);
        juce::Component::SafePointer<juce::Component> safePanel (panel);
        auto close = [safePanel]
        {
            if (safePanel != nullptr)
                if (auto* dw = safePanel->findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
        };
        std::weak_ptr<bool> weak = alive;
        panel->onClose = close;
        panel->onNewScore = [this, weak, close] (Score newScore)
        {
            if (weak.lock() == nullptr)
                return;
            confirmDiscard ([this, weak, close, newScore]
            {
                if (weak.lock() == nullptr)
                    return;
                setScore (newScore, juce::File());
                dirty = true;
                updateStatus();
                close();
            });
        };
        panel->onAddParts = [this, weak, close] (std::vector<Part> parts, std::vector<std::vector<RawNote>> notes)
        {
            if (weak.lock() == nullptr)
                return;
            addTranscribedParts (std::move (parts), std::move (notes));
            close();
        };
        launchTranscribeDialog (panel);
    }

    void ScoreComponent::showMultiTranscribePanel (std::shared_ptr<const transcription::MultiAnalysis> analysis)
    {
        auto* panel = new MultiTranscribePanel (std::move (analysis), score.tempo);
        juce::Component::SafePointer<juce::Component> safePanel (panel);
        auto close = [safePanel]
        {
            if (safePanel != nullptr)
                if (auto* dw = safePanel->findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
        };
        std::weak_ptr<bool> weak = alive;
        panel->onClose = close;
        panel->onNewScore = [this, weak, close] (Score newScore)
        {
            if (weak.lock() == nullptr)
                return;
            confirmDiscard ([this, weak, close, newScore]
            {
                if (weak.lock() == nullptr)
                    return;
                setScore (newScore, juce::File());
                dirty = true;
                updateStatus();
                close();
            });
        };
        panel->onAddParts = [this, weak, close] (std::vector<Part> parts, std::vector<std::vector<RawNote>> notes)
        {
            if (weak.lock() == nullptr)
                return;
            addTranscribedParts (std::move (parts), std::move (notes));
            close();
        };
        launchTranscribeDialog (panel);
    }

    void ScoreComponent::launchTranscribeDialog (juce::Component* panel)
    {
        transcribePanel = panel;
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (panel);
        options.dialogTitle = u ("Transcribir a partitura");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.componentToCentreAround = this;
        options.launchAsync();
    }

    void ScoreComponent::addTranscribedParts (std::vector<Part> parts, std::vector<std::vector<RawNote>> notes)
    {
        if (static_cast<int> (score.parts.size() + parts.size()) > maxParts)
        {
            showMessage (u ("Transcribir"), u ("No caben más partes en la partitura (máximo 16)."));
            return;
        }
        pushUndo();
        int first = -1;
        for (size_t i = 0; i < parts.size(); ++i)
        {
            if (! addPart (score, parts[i]))
                break;
            const int index = static_cast<int> (score.parts.size()) - 1;
            if (first < 0)
                first = index;
            engine.getScorePlayer().setPartInstrument (index, nullptr).reset();
            if (i < notes.size())
                placeNotes (score, index, std::move (notes[i]), 0, PlaceOptions { true, true });
        }
        if (first >= 0)
            cursor = { first, 0, 0, 0 };
        scoreChanged (true);
    }

    void ScoreComponent::exportTo (const juce::String& extension)
    {
        chooser = std::make_unique<juce::FileChooser> (u ("Exportar"), exportsFolder().getChildFile (safeFileName (score.title) + extension),
                                                       "*" + extension);
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak, extension] (const juce::FileChooser& fc)
            {
                auto file = fc.getResult();
                if (weak.lock() == nullptr || file == juce::File())
                    return;
                file = file.withFileExtension (extension);
                juce::String error;
                const bool ok = extension == ".pdf" ? exportScorePdf (score, file, error) : saveScoreFile (file, score, error);
                if (ok)
                    showMessage (u ("Exportar"), u ("Guardado en:\n") + file.getFullPathName());
                else
                    showMessage (u ("Exportar"), error, true);
            });
    }

    void ScoreComponent::exportAudio (bool toStudio)
    {
        const double sr = engine.getStudio().getSampleRate();
        if (sr <= 0.0)
        {
            showMessage (u ("Exportar"), u ("Hace falta un dispositivo de audio activo para generar el sonido."));
            return;
        }
        auto& studio = engine.getStudio();
        if (toStudio && ! studio.hasProject())
        {
            showMessage (u ("Al estudio"), u ("Abre o crea primero un proyecto en la página Estudio."));
            return;
        }
        if (toStudio && (studio.isRecording() || studio.isExporting()))
        {
            showMessage (u ("Al estudio"), u ("El estudio está grabando o exportando; espera a que termine."));
            return;
        }
        if (! loadingParts.empty())
        {
            showMessage (u ("Exportar"), u ("Espera a que terminen de cargarse los instrumentos."));
            return;
        }
        engine.getScorePlayer().stop();
        engine.getScorePlayer().setScore (score);
        std::weak_ptr<bool> weak = alive;
        auto render = [this, weak, sr] (std::function<void (juce::AudioBuffer<float>&)> done)
        {
            auto* job = new RenderScoreJob (engine.getScorePlayer(), sr, [this, weak, done] (juce::AudioBuffer<float>& buffer, juce::String error)
            {
                if (weak.lock() == nullptr)
                    return;
                if (error.isNotEmpty())
                {
                    showMessage (u ("Exportar"), error, true);
                    return;
                }
                done (buffer);
            });
            job->launchThread();
        };

        if (toStudio)
        {
            render ([this] (juce::AudioBuffer<float>& buffer)
            {
                auto& st = engine.getStudio();
                const bool emptyProject = st.getProjectLength() <= 0;
                const auto error = st.addRenderedClip (s8 (score.title), buffer, 0);
                if (error.isNotEmpty())
                {
                    showMessage (u ("Al estudio"), error, true);
                    return;
                }
                if (emptyProject)
                {
                    st.setTempo (score.tempo);
                    if (score.measures.front().beatType == 4)
                        st.setBeatsPerBar (score.measures.front().beats);
                }
                st.saveProject();
                showMessage (u ("Al estudio"), u ("Añadida la pista «") + s8 (score.title) + u ("» al proyecto, desde el compás 1."));
            });
            return;
        }

        chooser = std::make_unique<juce::FileChooser> (u ("Exportar audio"), exportsFolder().getChildFile (safeFileName (score.title) + ".wav"), "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak, render, sr] (const juce::FileChooser& fc)
            {
                auto file = fc.getResult();
                if (weak.lock() == nullptr || file == juce::File())
                    return;
                file = file.withFileExtension (".wav");
                render ([this, file, sr] (juce::AudioBuffer<float>& buffer)
                {
                    const auto error = studio::writeWav (file, buffer, sr);
                    if (error.isNotEmpty())
                        showMessage (u ("Exportar"), error, true);
                    else
                        showMessage (u ("Exportar"), u ("Audio guardado en:\n") + file.getFullPathName());
                });
            });
    }

    void ScoreComponent::importFromDrums()
    {
        const auto song = engine.getDrums().getSong();
        // Tramos: en modo canción la secuencia; si no, el patrón actual
        std::vector<std::pair<int, int>> segments;   // (patrón, repeticiones)
        if (song.songMode && ! song.sequence.empty())
            for (const auto& s : song.sequence)
                segments.push_back ({ s.pattern, std::max (1, s.repeats) });
        else
            segments.push_back ({ song.currentPattern, 1 });

        bool anyHit = false;
        for (const auto& [pattern, repeats] : segments)
            anyHit = anyHit || ! song.patterns[static_cast<size_t> (pattern)].isEmpty();
        if (! anyHit)
        {
            showMessage (u ("Caja de ritmos"), u ("El ritmo de la caja de ritmos está vacío."));
            return;
        }
        if (static_cast<int> (score.parts.size()) >= maxParts)
        {
            showMessage (u ("Caja de ritmos"), u ("La partitura ya tiene el máximo de partes (16)."));
            return;
        }

        pushUndo();
        // ¿La partitura está vacía? Entonces adopta el compás y el tempo del ritmo
        bool emptyScore = true;
        for (const auto& p : score.parts)
            for (const auto& m : p.measures)
                for (const auto& e : m.voices[0])
                    emptyScore = emptyScore && e.rest;

        std::vector<RawNote> notes;
        double offsetQuarters = 0.0;
        std::vector<MeasureInfo> measures;
        for (const auto& [patternIndex, repeats] : segments)
        {
            const auto& pattern = song.patterns[static_cast<size_t> (patternIndex)];
            const auto& shape = pattern.shape;
            for (int r = 0; r < repeats; ++r)
            {
                for (int b = 0; b < shape.bars; ++b)
                {
                    MeasureInfo info;
                    info.beats = shape.beatsPerBar;
                    info.beatType = shape.beatUnit;
                    measures.push_back (info);
                }
                for (int lane = 0; lane < static_cast<int> (song.lanes.size()); ++lane)
                {
                    if (! song.laneAudible (lane))
                        continue;
                    for (int step = 0; step < shape.numSteps(); ++step)
                    {
                        const int v = pattern.get (lane, step);
                        if (v <= 0)
                            continue;
                        const double q = offsetQuarters + step * shape.stepQuarters();   // sin swing: la partitura va a rejilla
                        notes.push_back ({ static_cast<int> (std::lround (q * ticksPerQuarter)),
                                           std::max (1, static_cast<int> (std::lround (shape.stepQuarters() * ticksPerQuarter))),
                                           song.lanes[static_cast<size_t> (lane)].note, v });
                    }
                }
                offsetQuarters += shape.lengthQuarters();
            }
        }

        if (emptyScore)
        {
            score.tempo = song.tempo;
            const int count = std::max (static_cast<int> (measures.size()), score.numMeasures());
            for (int m = 0; m < count && m < maxMeasures; ++m)
            {
                MeasureInfo info = m < static_cast<int> (measures.size()) ? measures[static_cast<size_t> (m)] : measures.back();
                info.keyFifths = score.measures.front().keyFifths;
                if (m < score.numMeasures())
                    score.measures[static_cast<size_t> (m)] = info;
                else
                    score.measures.push_back (info);
            }
            normalizeAll (score);
        }
        auto part = makePart (PartPreset::drums);
        part.name = toStdString (u ("Batería (caja de ritmos)"));
        addPart (score, part);
        const int index = static_cast<int> (score.parts.size()) - 1;
        engine.getScorePlayer().setPartInstrument (index, nullptr).reset();
        placeNotes (score, index, std::move (notes), 0, true);
        cursor = { index, 0, 0, 0 };
        scoreChanged (true);
        showMessage (u ("Caja de ritmos"), emptyScore ? u ("Ritmo añadido. La partitura ha adoptado su compás y su tempo.")
                                                       : u ("Ritmo añadido como parte nueva desde el compás 1."));
    }

    void ScoreComponent::chordSymbolDialog()
    {
        std::string current;
        for (const auto& c : score.parts[static_cast<size_t> (cursor.part)].measures[static_cast<size_t> (cursor.measure)].chords)
            if (c.tick == cursor.tick)
                current = c.text;
        std::weak_ptr<bool> weak = alive;
        askText (u ("Cifrado"), u ("Acorde en esta posición (por ejemplo C, Am7, F#m7b5, G/B). Vacío para quitarlo."), s8 (current),
                 [this, weak] (juce::String text)
                 {
                     if (weak.lock() == nullptr)
                         return;
                     pushUndo();
                     setChordSymbol (score, cursor.part, cursor.measure, cursor.tick, text.toStdString());
                     scoreChanged();
                 });
    }

    void ScoreComponent::timeSignatureDialog()
    {
        auto* w = new juce::AlertWindow (u ("Compás"), u ("Desde el compás ") + juce::String (cursor.measure + 1) + u (" hasta el siguiente cambio."),
                                         juce::MessageBoxIconType::NoIcon);
        const auto& info = score.measures[static_cast<size_t> (cursor.measure)];
        w->addTextEditor ("beats", juce::String (info.beats), u ("Tiempos (1 a 32)"));
        w->addComboBox ("type", { "2", "4", "8", "16" }, u ("Figura del tiempo"));
        const int typeIndex = info.beatType == 2 ? 0 : info.beatType == 8 ? 2 : info.beatType == 16 ? 3 : 1;
        w->getComboBoxComponent ("type")->setSelectedItemIndex (typeIndex);
        w->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int r)
        {
            if (weak.lock() == nullptr || r != 1)
                return;
            const int beats = std::clamp (w->getTextEditorContents ("beats").getIntValue(), 1, 32);
            const int type = w->getComboBoxComponent ("type")->getText().getIntValue();
            pushUndo();
            setTimeSignature (score, cursor.measure, beats, type);
            ensureCursorValid();
            scoreChanged();
        }), true);
    }

    void ScoreComponent::keySignatureDialog()
    {
        auto* w = new juce::AlertWindow (u ("Armadura"), u ("Desde el compás ") + juce::String (cursor.measure + 1) + u (" hasta el siguiente cambio. Las notas no cambian de altura."),
                                         juce::MessageBoxIconType::NoIcon);
        juce::StringArray keys;
        for (auto* k : keyNames)
            keys.add (u (k));
        w->addComboBox ("key", keys, u ("Armadura"));
        w->getComboBoxComponent ("key")->setSelectedItemIndex (keyAt (cursor.measure) + 7);
        w->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int r)
        {
            if (weak.lock() == nullptr || r != 1)
                return;
            pushUndo();
            const int fifths = w->getComboBoxComponent ("key")->getSelectedItemIndex() - 7;
            setKeySignature (score, cursor.measure, fifths);
            // Renombrar las notas según la armadura nueva (misma altura)
            for (auto& part : score.parts)
            {
                if (part.kind == StaffKind::percussion)
                    continue;
                for (int m = cursor.measure; m < score.numMeasures(); ++m)
                    for (auto& voice : part.measures[static_cast<size_t> (m)].voices)
                        for (auto& e : voice)
                            for (auto& n : e.notes)
                            {
                                const auto respelled = spell (n.midi, score.measures[static_cast<size_t> (m)].keyFifths);
                                n.step = respelled.step;
                                n.alter = respelled.alter;
                                n.octave = respelled.octave;
                            }
            }
            scoreChanged();
        }), true);
    }

    void ScoreComponent::tempoDialog()
    {
        const auto& info = score.measures[static_cast<size_t> (cursor.measure)];
        const double current = cursor.measure == 0 ? score.tempo : (info.tempo > 0.0 ? info.tempo : tempoMap (score).points.back().bpm);
        std::weak_ptr<bool> weak = alive;
        askText (u ("Tempo"), u ("Negras por minuto desde el compás ") + juce::String (cursor.measure + 1)
                                  + u (" (20 a 400). En un compás que no es el primero, 0 quita el cambio."),
                 juce::String (current, 1).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."),
                 [this, weak] (juce::String text)
                 {
                     if (weak.lock() == nullptr || text.isEmpty())
                         return;
                     const double t = text.replaceCharacter (',', '.').getDoubleValue();
                     if (std::abs (t) > 1e-9 && (t < 20.0 || t > 400.0))
                     {
                         showMessage (u ("Tempo"), u ("El tempo debe estar entre 20 y 400."));
                         return;
                     }
                     pushUndo();
                     setTempo (score, cursor.measure, t);
                     scoreChanged();
                 });
    }

    // =====================================================================================
    void ScoreComponent::addPartMenu()
    {
        if (static_cast<int> (score.parts.size()) >= maxParts)
        {
            showMessage (u ("Partes"), u ("La partitura ya tiene el máximo de partes (16)."));
            return;
        }
        juce::PopupMenu m;
        for (int p = 0; p < numPartPresets; ++p)
            m.addItem (1 + p, u (partPresetName (static_cast<PartPreset> (p))));
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&addPartButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            pushUndo();
            if (addPart (score, makePart (static_cast<PartPreset> (r - 1))))
            {
                const int index = static_cast<int> (score.parts.size()) - 1;
                engine.getScorePlayer().setPartInstrument (index, nullptr).reset();
                cursor = { index, cursor.measure, 0, 0 };
                ensureCursorValid();
                scoreChanged (true);
            }
        });
    }

    void ScoreComponent::remapInstruments (const std::vector<int>& newToOld)
    {
        pluginWindow.reset();
        auto leftovers = engine.getScorePlayer().remapParts (newToOld);
        leftovers.clear();
    }

    void ScoreComponent::showPartMenu (int part, juce::Component* target)
    {
        const auto& p = score.parts[static_cast<size_t> (part)];
        juce::PopupMenu m, notation, clef, tuning, transposition, program;
        notation.addItem (10, u ("Pentagrama"), true, p.kind == StaffKind::standard);
        notation.addItem (11, u ("Tablatura"), true, p.kind == StaffKind::tablature);
        notation.addItem (12, u ("Percusión"), true, p.kind == StaffKind::percussion);
        const std::pair<Clef, const char*> clefs[] = { { Clef::treble, "Sol" }, { Clef::treble8vb, "Sol octava baja (guitarra, tenor)" },
                                                       { Clef::bass, "Fa" }, { Clef::alto, "Do en 3.ª (viola)" }, { Clef::tenor, "Do en 4.ª" } };
        for (int i = 0; i < 5; ++i)
            clef.addItem (20 + i, u (clefs[i].second), p.kind == StaffKind::standard, p.clef == clefs[i].first);
        const auto& tunings = tuningPresets();
        for (int i = 0; i < static_cast<int> (tunings.size()); ++i)
            tuning.addItem (30 + i, u (tunings[static_cast<size_t> (i)].name), true, p.tuning == tunings[static_cast<size_t> (i)].strings);
        const std::pair<int, const char*> transpositions[] = { { 0, "Ninguna (suena como se escribe)" }, { -2, "En Si♭ (clarinete, trompeta, saxo tenor -14)" },
                                                               { -9, "En Mi♭ (saxo alto)" }, { -7, "En Fa (trompa)" }, { -12, "Suena una octava más grave (bajo, contrabajo)" },
                                                               { 12, "Suena una octava más aguda (flautín, glockenspiel)" }, { -14, "Saxo tenor (Si♭ + octava)" } };
        for (int i = 0; i < 7; ++i)
            transposition.addItem (50 + i, u (transpositions[i].second), p.kind != StaffKind::percussion, p.transpose == transpositions[i].first);
        for (int f = 0; f < 16; ++f)
        {
            juce::PopupMenu family;
            for (int k = 0; k < 8; ++k)
                family.addItem (100 + f * 8 + k, juce::String (f * 8 + k + 1) + "  " + generalMidiProgramName (f * 8 + k), true, p.midiProgram == f * 8 + k);
            program.addSubMenu (u (generalMidiFamilyName (f)), family);
        }

        m.addSectionHeader (s8 (p.name));
        m.addItem (1, u ("Renombrar..."));
        m.addSubMenu (u ("Notación"), notation);
        m.addSubMenu (u ("Clave"), clef, p.kind == StaffKind::standard);
        m.addSubMenu (u ("Afinación (tablatura)"), tuning, p.kind == StaffKind::tablature);
        m.addSubMenu (u ("Transposición"), transposition, p.kind != StaffKind::percussion);
        m.addSubMenu (u ("Programa General MIDI (MIDI y SoundFont)"), program, p.kind != StaffKind::percussion);
        m.addSeparator();
        m.addItem (2, u ("Subir"), part > 0);
        m.addItem (3, u ("Bajar"), part + 1 < static_cast<int> (score.parts.size()));
        m.addItem (4, u ("Duplicar"), static_cast<int> (score.parts.size()) < maxParts);
        m.addItem (5, u ("Eliminar parte"), score.parts.size() > 1);

        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, weak, part, clefs, transpositions] (int r)
        {
            if (weak.lock() == nullptr || r <= 0 || part >= static_cast<int> (score.parts.size()))
                return;
            auto& partRef = score.parts[static_cast<size_t> (part)];
            if (r == 1)
            {
                askText (u ("Renombrar"), u ("Nombre de la parte"), s8 (partRef.name), [this, weak, part] (juce::String name)
                {
                    if (weak.lock() == nullptr || name.isEmpty() || part >= static_cast<int> (score.parts.size()))
                        return;
                    pushUndo();
                    score.parts[static_cast<size_t> (part)].name = name.substring (0, 40).toStdString();
                    score.parts[static_cast<size_t> (part)].abbreviation = name.substring (0, 4).toStdString() + ".";
                    scoreChanged (true);
                });
                return;
            }
            pushUndo();
            const int n = static_cast<int> (score.parts.size());
            if (r == 2 || r == 3)
            {
                const int to = r == 2 ? part - 1 : part + 1;
                std::vector<int> order (static_cast<size_t> (n));
                for (int i = 0; i < n; ++i)
                    order[static_cast<size_t> (i)] = i;
                std::swap (order[static_cast<size_t> (part)], order[static_cast<size_t> (to)]);
                movePart (score, part, to);
                remapInstruments (order);
                cursor.part = to;
            }
            else if (r == 4)
            {
                auto copy = partRef;
                copy.name += toStdString (u (" (copia)"));
                copy.instrumentKind.clear();
                copy.instrumentLocation.clear();
                copy.instrumentName.clear();
                score.parts.push_back (copy);
                engine.getScorePlayer().setPartInstrument (n, nullptr).reset();
            }
            else if (r == 5)
            {
                std::vector<int> order;
                for (int i = 0; i < n; ++i)
                    if (i != part)
                        order.push_back (i);
                removePart (score, part);
                remapInstruments (order);
                ensureCursorValid();
            }
            else if (r >= 10 && r <= 12)
            {
                partRef.kind = r == 10 ? StaffKind::standard : r == 11 ? StaffKind::tablature : StaffKind::percussion;
                if (partRef.kind == StaffKind::tablature && partRef.tuning.empty())
                    partRef.tuning = tuningPresets()[0].strings;
                if (partRef.kind == StaffKind::standard)
                    partRef.clef = Clef::treble;
                normalizeAll (score);
            }
            else if (r >= 20 && r < 25)
                partRef.clef = clefs[r - 20].first;
            else if (r >= 30 && r < 30 + static_cast<int> (tuningPresets().size()))
            {
                partRef.tuning = tuningPresets()[static_cast<size_t> (r - 30)].strings;
                for (auto& pm : partRef.measures)
                    for (auto& v : pm.voices)
                        for (auto& e : v)
                            for (auto& note : e.notes)
                                note.string = -1;
            }
            else if (r >= 50 && r < 57)
                partRef.transpose = transpositions[r - 50].first;
            else if (r >= 100 && r < 228)
            {
                partRef.midiProgram = r - 100;
                if (auto* inst = engine.getScorePlayer().getPartInstrument (part))
                    inst->selectGeneralMidiProgram (partRef.midiProgram);
            }
            scoreChanged (true);
        });
    }

    void ScoreComponent::showInstrumentMenu (int part, juce::Component* target)
    {
        const auto& p = score.parts[static_cast<size_t> (part)];
        juce::PopupMenu m, sfz, sf2, vst;
        m.addItem (1, p.kind == StaffKind::percussion ? u ("Batería incluida (sintetizada)") : u ("Piano eléctrico incluido"), true, p.instrumentLocation.empty());
        std::vector<library::LibraryEntry> entries;
        for (const auto& e : libraryManager.index().entries())
        {
            if (! library::isPlayable (e.kind))
                continue;
            entries.push_back (e);
            const int id = 1000 + static_cast<int> (entries.size()) - 1;
            const auto name = s8 (e.name) + (e.favourite ? u (" ★") : juce::String());
            const bool ticked = e.location == p.instrumentLocation;
            if (e.kind == library::EntryKind::sfz)                   sfz.addItem (id, name, true, ticked);
            else if (e.kind == library::EntryKind::sf2)              sf2.addItem (id, name, true, ticked);
            else if (e.kind == library::EntryKind::pluginInstrument) vst.addItem (id, name, true, ticked);
        }
        m.addSeparator();
        if (entries.empty())
            m.addItem (999, u ("No hay instrumentos: descárgalos en Biblioteca o escanea en Instrumentos"), false);
        if (sfz.getNumItems() > 0) m.addSubMenu (u ("SFZ"), sfz);
        if (sf2.getNumItems() > 0) m.addSubMenu (u ("SoundFont (usa el programa General MIDI de la parte)"), sf2);
        if (vst.getNumItems() > 0) m.addSubMenu (u ("Plugins VST3"), vst);
        auto* inst = engine.getScorePlayer().getPartInstrument (part);
        if (inst != nullptr)
        {
            m.addSeparator();
            const auto programs = inst->programNames();
            if (programs.size() > 1)
            {
                juce::PopupMenu prog;
                for (int i = 0; i < std::min (programs.size(), 512); ++i)
                    prog.addItem (2000 + i, programs[i], true, inst->currentProgram() == i);
                m.addSubMenu (u ("Programa del instrumento"), prog);
            }
            m.addItem (2, u ("Abrir la ventana del plugin"), inst->hasEditor());
        }
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, weak, part, entries] (int r)
        {
            if (weak.lock() == nullptr || r <= 0 || part >= static_cast<int> (score.parts.size()))
                return;
            auto& partRef = score.parts[static_cast<size_t> (part)];
            if (r == 1)
            {
                pluginWindow.reset();
                engine.getScorePlayer().setPartInstrument (part, nullptr).reset();
                partRef.instrumentKind.clear();
                partRef.instrumentLocation.clear();
                partRef.instrumentName.clear();
                scoreChanged();
                return;
            }
            if (r == 2)
            {
                openPluginEditor (part);
                return;
            }
            if (r >= 2000)
            {
                if (auto* i = engine.getScorePlayer().getPartInstrument (part))
                    i->selectProgram (r - 2000);
                dirty = true;
                return;
            }
            if (r >= 1000 && r - 1000 < static_cast<int> (entries.size()))
                loadPartInstrument (part, entries[static_cast<size_t> (r - 1000)]);
        });
    }

    void ScoreComponent::loadPartInstrument (int part, const library::LibraryEntry& entry)
    {
        const double sr = engine.getStudio().getSampleRate() > 0.0 ? engine.getStudio().getSampleRate() : 48000.0;
        if (std::find (loadingParts.begin(), loadingParts.end(), part) == loadingParts.end())
            loadingParts.push_back (part);
        if (part < static_cast<int> (partRows.size()))
            partRows[static_cast<size_t> (part)]->refresh();
        const auto partName = score.parts[static_cast<size_t> (part)].name;
        std::weak_ptr<bool> weak = alive;
        libraryManager.loadInstrument (entry, sr, 512,
            [this, weak, part, partName, entry] (std::unique_ptr<instruments::Instrument> instrument, const juce::String& error)
            {
                if (weak.lock() == nullptr)
                    return;
                loadingParts.erase (std::remove (loadingParts.begin(), loadingParts.end(), part), loadingParts.end());
                // La parte pudo cambiar mientras se cargaba
                if (part >= static_cast<int> (score.parts.size()) || score.parts[static_cast<size_t> (part)].name != partName)
                {
                    rebuildPartRows();
                    return;
                }
                auto& p = score.parts[static_cast<size_t> (part)];
                if (instrument == nullptr)
                {
                    showMessage (u ("Instrumento"), u ("No se pudo cargar ") + s8 (entry.name) + ": " + error, true);
                    p.instrumentKind.clear();
                    p.instrumentLocation.clear();
                    p.instrumentName.clear();
                    partRows[static_cast<size_t> (part)]->refresh();
                    return;
                }
                if (p.kind != StaffKind::percussion)
                    instrument->selectGeneralMidiProgram (p.midiProgram);
                if (pluginWindow != nullptr)
                    pluginWindow.reset();
                auto old = engine.getScorePlayer().setPartInstrument (part, std::move (instrument));
                old.reset();
                p.instrumentKind = std::to_string (static_cast<int> (entry.kind));
                p.instrumentLocation = entry.location;
                p.instrumentName = entry.name;
                dirty = true;
                partRows[static_cast<size_t> (part)]->refresh();
            });
    }

    void ScoreComponent::restorePartInstruments()
    {
        juce::StringArray missing;
        for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
        {
            auto& part = score.parts[static_cast<size_t> (p)];
            if (part.instrumentLocation.empty())
                continue;
            const auto kind = static_cast<library::EntryKind> (std::atoi (part.instrumentKind.c_str()));
            if (const auto* entry = libraryManager.find (kind, part.instrumentLocation))
            {
                loadPartInstrument (p, *entry);
            }
            else
            {
                missing.add (s8 (part.name) + ": " + s8 (part.instrumentName));
                part.instrumentKind.clear();
                part.instrumentLocation.clear();
                part.instrumentName.clear();
            }
        }
        if (! missing.isEmpty())
            showMessage (u ("Instrumentos"), u ("Estos instrumentos no están en la biblioteca de este equipo y se usará el sonido incluido:\n")
                                                 + missing.joinIntoString ("\n"));
        rebuildPartRows();
    }

    void ScoreComponent::openPluginEditor (int part)
    {
        auto* inst = engine.getScorePlayer().getPartInstrument (part);
        if (inst == nullptr || ! inst->hasEditor())
            return;
        auto* editor = inst->createEditor();
        if (editor == nullptr)
            return;
        std::weak_ptr<bool> weak = alive;
        pluginWindow = std::make_unique<PluginWindow> (editor, inst->name(), [this, weak]
        {
            if (weak.lock() != nullptr)
                juce::MessageManager::callAsync ([this, weak] { if (weak.lock() != nullptr) pluginWindow.reset(); });
        });
    }

    // =====================================================================================
    void ScoreComponent::refreshToolbar()
    {
        const auto& player = engine.getScorePlayer();
        playButton.setToggleState (player.isPlaying() && ! player.isRecording(), juce::dontSendNotification);
        recordButton.setToggleState (player.isRecording(), juce::dontSendNotification);
        loopButton.setToggleState (loopPlayback, juce::dontSendNotification);
        clickButton.setToggleState (clickPlayback, juce::dontSendNotification);
        inputButton.setToggleState (noteInput, juce::dontSendNotification);
        midiStepButton.setToggleState (midiStep, juce::dontSendNotification);
        dotButton.setToggleState (duration.dots > 0, juce::dontSendNotification);
        tupletButton.setToggleState (tupletMode, juce::dontSendNotification);
        voice1Button.setToggleState (cursor.voice == 0, juce::dontSendNotification);
        voice2Button.setToggleState (cursor.voice == 1, juce::dontSendNotification);
        for (auto& b : durationButtons)
            b->setToggleState (b->value == duration.value, juce::dontSendNotification);
        for (auto& b : durationButtons)
            b->repaint();
    }

    void ScoreComponent::updateStatus()
    {
        if (score.parts.empty())
            return;
        const auto& part = score.parts[static_cast<size_t> (cursor.part)];
        const auto& info = score.measures[static_cast<size_t> (cursor.measure)];
        const int beatTicks = ticksPerWhole / std::max (1, info.beatType);
        juce::String text;
        if (engine.getScorePlayer().isRecording())
        {
            const int t = engine.getScorePlayer().getPlayTick();
            text = t < 0 ? u ("Cuenta previa...") : u ("Grabando en «") + s8 (score.parts[static_cast<size_t> (engine.getScorePlayer().getRecordPart())].name)
                                                     + u ("»  ·  compás ") + juce::String (score.measureAt (t) + 1) + u ("  ·  Para con Espacio o ■");
        }
        else
        {
            text << s8 (score.title) << (dirty ? " *" : "") << u ("  ·  ") << s8 (part.name)
                 << u ("  ·  compás ") << (cursor.measure + 1) << u (", pulso ") << (cursor.tick / beatTicks + 1)
                 << u ("  ·  voz ") << (cursor.voice + 1) << u ("  ·  ") << u (valueName (duration.value))
                 << (duration.dots > 0 ? u (" con puntillo") : juce::String()) << (tupletMode ? u (" en tresillo") : juce::String());
            if (part.kind == StaffKind::tablature)
                text << u ("  ·  cuerda ") << (tabString + 1);
            if (! noteInput)
                text << u ("  ·  Selección (N para escribir)");
            else if (part.kind == StaffKind::tablature)
                text << u ("  ·  Cifras: traste · Mayús+↑↓: cuerda · X: silencio");
            else if (part.kind == StaffKind::percussion)
                text << u ("  ·  B bombo · S caja · H charles · O abierto · P pie · C crash · R ride · T/M/L toms · F base");
            else
                text << u ("  ·  A–G: notas · Mayús: acorde · ↑↓: semitono · 0: silencio");
        }
        statusLabel.setText (text, juce::dontSendNotification);
    }

    void ScoreComponent::scrollToCursor()
    {
        const auto r = cursorBounds (score, layout, cursor);
        if (r.isEmpty())
            return;
        const auto view = viewport.getViewArea();
        if (r.getY() < static_cast<float> (view.getY()) || r.getBottom() > static_cast<float> (view.getBottom()))
            viewport.setViewPosition (0, std::max (0, juce::roundToInt (r.getY()) - view.getHeight() / 3));
    }

    void ScoreComponent::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon, title, text);
    }

    void ScoreComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().reduced (16, 10).toFloat(), true, 10.0f);
        ui::drawRecess (g, viewport.getBounds().toFloat().expanded (3.0f), 6.0f);
    }

    void ScoreComponent::resized()
    {
        auto area = getLocalBounds().reduced (28, 20);

        // Barra de herramientas en filas de 34 px que se reparten según el ancho
        struct Item { juce::Component* c; int width; int gapBefore; };
        std::vector<Item> items;
        for (auto* b : { &newButton, &openButton, &saveButton, &exportButton, &importButton })
            items.push_back ({ b, 38, b == &newButton ? 0 : 4 });
        for (auto* b : { &playButton, &stopButton, &recordButton, &loopButton, &clickButton })
            items.push_back ({ b, 38, b == &playButton ? 12 : 4 });
        items.push_back ({ &tempoLabel, 72, 4 });
        for (auto* b : { &chordButton, &timeButton, &keyButton, &tempoButton, &addMeasureButton, &removeMeasureButton })
            items.push_back ({ b, 84, b == &chordButton ? 12 : 4 });
        items.push_back ({ &zoomOutButton, 32, 12 });
        items.push_back ({ &zoomInButton, 32, 4 });
        items.push_back ({ nullptr, 0, 0 });   // salto de fila
        items.push_back ({ &inputButton, 92, 0 });
        items.push_back ({ &midiStepButton, 118, 4 });
        for (size_t k = 0; k < durationButtons.size(); ++k)
            items.push_back ({ durationButtons[k].get(), 30, k == 0 ? 12 : 4 });
        for (auto* b : { &dotButton, &tupletButton, &restButton, &tieButton })
            items.push_back ({ b, 68, b == &dotButton ? 12 : 4 });
        items.push_back ({ &voice1Button, 50, 12 });
        items.push_back ({ &voice2Button, 50, 4 });
        items.push_back ({ &flatButton, 30, 12 });
        items.push_back ({ &sharpButton, 30, 4 });
        items.push_back ({ &respellButton, 56, 4 });

        int x = area.getX(), y = area.getY();
        const int right = area.getRight();
        bool rowEmpty = true;
        for (const auto& it : items)
        {
            if (it.c == nullptr)
            {
                if (! rowEmpty)
                {
                    y += 40;
                    x = area.getX();
                    rowEmpty = true;
                }
                continue;
            }
            const int gap = rowEmpty ? 0 : it.gapBefore;
            if (! rowEmpty && x + gap + it.width > right)
            {
                y += 40;
                x = area.getX();
                rowEmpty = true;
            }
            x += rowEmpty ? 0 : gap;
            it.c->setBounds (x, y, it.width, 34);
            x += it.width;
            rowEmpty = false;
        }
        area.setTop (y + 42);

        // Estado abajo
        statusLabel.setBounds (area.removeFromBottom (22));
        area.removeFromBottom (4);

        // Panel de partes a la izquierda
        auto side = area.removeFromLeft (area.getWidth() < 900 ? 220 : 270);
        area.removeFromLeft (10);
        auto header = side.removeFromTop (26);
        addPartButton.setBounds (header.removeFromRight (30));
        partsCaption.setBounds (header);
        side.removeFromTop (4);
        partsViewport.setBounds (side);
        const int rowH = 92;
        partsHolder.setSize (side.getWidth() - partsViewport.getScrollBarThickness(), static_cast<int> (partRows.size()) * rowH);
        for (int i = 0; i < static_cast<int> (partRows.size()); ++i)
            partRows[static_cast<size_t> (i)]->setBounds (0, i * rowH, partsHolder.getWidth(), rowH - 4);

        const bool widthChanged = viewport.getWidth() != area.getWidth();
        viewport.setBounds (area);
        if (widthChanged || canvas->getWidth() == 0)
        {
            const float width = std::max (400.0f, static_cast<float> (viewport.getWidth() - viewport.getScrollBarThickness()));
            layout = computeLayout (score, width, style);
            canvas->setSize (juce::roundToInt (width), juce::roundToInt (std::max (layout.height, static_cast<float> (viewport.getHeight()))));
        }
    }
}
