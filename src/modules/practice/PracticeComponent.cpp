#include "modules/practice/PracticeComponent.h"
#include "keys/Shortcuts.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "practice/TrackLoader.h"
#include "studio/AudioClip.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        namespace Keys
        {
            constexpr const char* file = "practice.file";
            constexpr const char* tempo = "practice.tempo";
            constexpr const char* pitch = "practice.pitch";
            constexpr const char* cents = "practice.cents";
            constexpr const char* volume = "practice.volume";
            constexpr const char* trainer = "practice.trainer";
        }

        juce::String formatTime (double seconds, bool tenths = true)
        {
            seconds = std::max (0.0, seconds);
            const int minutes = static_cast<int> (seconds / 60.0);
            const double rest = seconds - minutes * 60.0;
            if (tenths)
                return juce::String (minutes) + ":" + (rest < 10.0 ? "0" : "") + juce::String (rest, 1);
            return juce::String (minutes) + ":" + juce::String (static_cast<int> (rest)).paddedLeft ('0', 2);
        }

        juce::File exportsFolder()
        {
            auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Exportaciones");
            f.createDirectory();
            return f;
        }
    }

    // =====================================================================================
    class PracticeComponent::RenderJob final : public juce::ThreadWithProgressWindow
    {
    public:
        struct Request
        {
            const practice::Track* track;
            double rate, tempo, pitch, from, to;
        };

        RenderJob (Request r, std::function<void (juce::AudioBuffer<float>&, juce::String)> f)
            : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Generando el audio...")), true, true),
              request (r), done (std::move (f)) {}

        void run() override
        {
            error = practice::PracticePlayer::render (*request.track, request.rate, request.tempo, request.pitch,
                                                     request.from, request.to, buffer, [this] (double p)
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
        Request request;
        std::function<void (juce::AudioBuffer<float>&, juce::String)> done;
        juce::AudioBuffer<float> buffer;
        juce::String error;
    };

    // =====================================================================================
    /** Forma de onda: clic para ir a un punto, arrastrar para marcar el bucle A-B. */
    class PracticeComponent::Waveform final : public juce::Component
    {
    public:
        explicit Waveform (PracticeComponent& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            const auto area = getLocalBounds().toFloat();
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (area, 6.0f);
            const auto* track = owner.player.getTrack();
            if (track == nullptr)
            {
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (15.0f));
                g.drawText (owner.loading ? u ("Cargando...") : u ("Abre una canción o arrástrala aquí (WAV, MP3, FLAC, OGG, M4A, vídeo...)"),
                            getLocalBounds(), juce::Justification::centred);
                return;
            }
            const double length = track->lengthSeconds();
            const float w = area.getWidth();
            const float mid = area.getCentreY();
            const float h = area.getHeight() * 0.42f;

            // Bucle
            if (owner.loopB > owner.loopA)
            {
                const float xa = timeToX (owner.loopA, length), xb = timeToX (owner.loopB, length);
                g.setColour ((owner.loopOn ? ui::Colours::verdigris : ui::Colours::textDim).withAlpha (0.16f));
                g.fillRect (xa, 0.0f, xb - xa, area.getHeight());
                g.setColour (owner.loopOn ? ui::Colours::verdigris : ui::Colours::textDim);
                g.fillRect (xa - 1.0f, 0.0f, 2.0f, area.getHeight());
                g.fillRect (xb - 1.0f, 0.0f, 2.0f, area.getHeight());
                g.setFont (ui::makeFont (12.0f, true));
                g.drawText ("A", juce::Rectangle<float> (xa + 3.0f, 2.0f, 14.0f, 14.0f), juce::Justification::centredLeft);
                g.drawText ("B", juce::Rectangle<float> (xb - 15.0f, 2.0f, 14.0f, 14.0f), juce::Justification::centredRight);
            }

            // Onda: una barra por píxel con el máximo de las barras que caen en él
            const auto& peaks = track->peaks;
            const double binsPerPixel = static_cast<double> (peaks.size()) / std::max (1.0f, w);
            const float played = timeToX (owner.player.getPosition(), length);
            for (int x = 0; x < static_cast<int> (w); ++x)
            {
                const auto from = static_cast<size_t> (x * binsPerPixel);
                const auto to = std::min (peaks.size(), static_cast<size_t> ((x + 1) * binsPerPixel) + 1);
                float peak = 0.0f;
                for (size_t b = from; b < to; ++b)
                    peak = std::max (peak, peaks[b]);
                const float bar = std::max (1.0f, peak * h);
                g.setColour (static_cast<float> (x) < played ? ui::Colours::amber : ui::Colours::brassDark.brighter (0.3f));
                g.fillRect (static_cast<float> (x), mid - bar, 1.0f, bar * 2.0f);
            }

            // Regla de tiempo
            g.setFont (ui::makeFont (11.0f));
            g.setColour (ui::Colours::textDim);
            const double step = length > 600.0 ? 60.0 : length > 240.0 ? 30.0 : length > 60.0 ? 10.0 : 5.0;
            for (double t = step; t < length; t += step)
            {
                const float x = timeToX (t, length);
                g.fillRect (x, area.getBottom() - 6.0f, 1.0f, 6.0f);
                g.drawText (formatTime (t, false), juce::Rectangle<float> (x + 2.0f, area.getBottom() - 16.0f, 40.0f, 12.0f), juce::Justification::centredLeft);
            }

            // Posición
            g.setColour (ui::Colours::text);
            g.fillRect (played - 1.0f, 0.0f, 2.0f, area.getHeight());
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragStart = e.position.x;
            dragging = false;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            const auto* track = owner.player.getTrack();
            if (track == nullptr || std::abs (e.position.x - dragStart) < 5.0f)
                return;
            dragging = true;
            const double length = track->lengthSeconds();
            owner.setLoopPoints (xToTime (dragStart, length), xToTime (e.position.x, length), true);
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            const auto* track = owner.player.getTrack();
            if (track == nullptr || dragging)
                return;
            owner.player.seek (xToTime (e.position.x, track->lengthSeconds()));
            repaint();
        }

    private:
        float timeToX (double t, double length) const
        {
            return length > 0.0 ? static_cast<float> (t / length) * static_cast<float> (getWidth()) : 0.0f;
        }
        double xToTime (float x, double length) const
        {
            return juce::jlimit (0.0, length, static_cast<double> (x) / std::max (1, getWidth()) * length);
        }

        PracticeComponent& owner;
        float dragStart = 0.0f;
        bool dragging = false;
    };

    // =====================================================================================
    PracticeComponent::PracticeComponent (AudioEngine& e, juce::PropertiesFile& s)
        : engine (e), player (e.getPracticePlayer()), settings (s)
    {
        setWantsKeyboardFocus (true);
        waveform = std::make_unique<Waveform> (*this);
        addAndMakeVisible (*waveform);

        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        timeLabel.setFont (ui::displayFont (22.0f));
        timeLabel.setColour (juce::Label::textColourId, ui::Colours::amber);
        timeLabel.setJustificationType (juce::Justification::centredRight);
        hintLabel.setFont (ui::makeFont (13.0f));
        hintLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        keyTexts.watch ([this] { hintLabel.setText (keys::shortcuts().fill ("practice", u ("{play}: reproducir · {a} y {b}: marcar A y B · {loop}: bucle · {back} {forward}: 5 s · {faster} {slower}: tempo ±5 % · arrastra sobre la onda para marcar un tramo")), juce::dontSendNotification); });
        for (auto* l : { &titleLabel, &timeLabel, &hintLabel })
            addAndMakeVisible (*l);

        struct Caption { juce::Label* label; const char* text; };
        for (const auto& c : { Caption { &tempoCaption, "TEMPO" }, Caption { &pitchCaption, "TONO (SEMITONOS)" },
                               Caption { &centsCaption, "AFINAR (CENTS)" }, Caption { &volumeCaption, "VOLUMEN" },
                               Caption { &trainerCaption, "SUBIR EL TEMPO EN CADA VUELTA" } })
        {
            ui::styleSectionHeader (*c.label, u (c.text));
            addAndMakeVisible (*c.label);
        }

        auto setupSlider = [this] (juce::Slider& sl, double lo, double hi, double step, const juce::String& suffix)
        {
            sl.setSliderStyle (juce::Slider::LinearHorizontal);
            sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 24);
            sl.setRange (lo, hi, step);
            sl.setTextValueSuffix (suffix);
            addAndMakeVisible (sl);
        };
        setupSlider (tempoSlider, 25.0, 200.0, 1.0, " %");
        setupSlider (pitchSlider, -12.0, 12.0, 1.0, {});
        setupSlider (centsSlider, -50.0, 50.0, 1.0, {});
        setupSlider (volumeSlider, 0.0, 150.0, 1.0, " %");
        tempoSlider.setDoubleClickReturnValue (true, 100.0);
        pitchSlider.setDoubleClickReturnValue (true, 0.0);
        centsSlider.setDoubleClickReturnValue (true, 0.0);
        volumeSlider.setDoubleClickReturnValue (true, 100.0);
        tempoSlider.onValueChange = [this] { player.setTempo (tempoSlider.getValue() / 100.0); };
        pitchSlider.onValueChange = [this] { applyPitch(); };
        centsSlider.onValueChange = [this] { applyPitch(); };
        volumeSlider.onValueChange = [this] { player.setVolume (static_cast<float> (volumeSlider.getValue() / 100.0)); };

        trainerBox.addItem (u ("No"), 1);
        trainerBox.addItem (u ("+1 % por vuelta, hasta 100 %"), 2);
        trainerBox.addItem (u ("+2 % por vuelta, hasta 100 %"), 3);
        trainerBox.addItem (u ("+5 % por vuelta, hasta 100 %"), 4);
        trainerBox.setTooltip (u ("Empieza lento y deja que el bucle acelere solo cada vez que se repite"));
        addAndMakeVisible (trainerBox);

        struct Tool { juce::Button* b; const char* text; const char* tip; std::function<void()> action; };
        const std::vector<Tool> tools = {
            { &openButton, nullptr, "Abrir canción (WAV, MP3, FLAC, OGG, M4A, vídeo...)", [this] { openDialog(); } },
            { &exportButton, nullptr, "Guardar con este tempo y tono: WAV o al estudio", [this] { showExportMenu(); } },
            { &playButton, nullptr, "Reproducir / pausa (Espacio)", [this] { togglePlay(); } },
            { &backButton, nullptr, "Al principio (o al punto A si hay bucle)", [this] { player.seek (loopOn ? loopA : 0.0); } },
            { &rewindButton, "\xe2\x88\x92" "5 s", "Atrás 5 segundos (←)", [this] { seekRelative (-5.0); } },
            { &forwardButton, "+5 s", "Adelante 5 segundos (→)", [this] { seekRelative (5.0); } },
            { &aButton, "A", "Marcar el inicio del bucle donde suena ahora ([)", [this] { setA(); } },
            { &bButton, "B", "Marcar el final del bucle donde suena ahora (])", [this] { setB(); } },
            { &loopButton, "Bucle", "Repetir el tramo A-B (L)", [this] { loopOn = ! loopOn; applyLoop(); } },
            { &clearLoopButton, "Quitar", "Quitar el bucle", [this] { loopA = loopB = 0.0; loopOn = false; applyLoop(); } },
            { &tempoDown, "\xe2\x88\x92" "5 %", "Más lento (↓)", [this] { applyTempo (player.getTempo() - 0.05); } },
            { &tempoUp, "+5 %", "Más rápido (↑)", [this] { applyTempo (player.getTempo() + 0.05); } },
            { &tempoReset, "100 %", "Tempo original", [this] { applyTempo (1.0); } },
            { &pitchReset, "0", "Tono original", [this] { pitchSlider.setValue (0.0); centsSlider.setValue (0.0); } },
        };
        for (const auto& t : tools)
        {
            if (t.text != nullptr)
                t.b->setButtonText (u (t.text));
            t.b->setTooltip (u (t.tip));
            t.b->onClick = t.action;
            t.b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*t.b);
        }
        ui::setPrimary (playButton);

        tempoSlider.setValue (settings.getDoubleValue (Keys::tempo, 100.0));
        pitchSlider.setValue (settings.getDoubleValue (Keys::pitch, 0.0));
        centsSlider.setValue (settings.getDoubleValue (Keys::cents, 0.0));
        volumeSlider.setValue (settings.getDoubleValue (Keys::volume, 100.0));
        trainerBox.setSelectedId (settings.getIntValue (Keys::trainer, 1), juce::dontSendNotification);
        player.setTempo (tempoSlider.getValue() / 100.0);
        applyPitch();
        player.setVolume (static_cast<float> (volumeSlider.getValue() / 100.0));

        const auto last = settings.getValue (Keys::file);
        if (player.getTrack() == nullptr && isFullPath (last) && juce::File (last).existsAsFile())
            load (juce::File (last));
        refreshControls();
        startTimerHz (30);
    }

    PracticeComponent::~PracticeComponent()
    {
        *alive = false;
        stopTimer();
        player.pause();
    }

    void PracticeComponent::saveOnExit()
    {
        if (const auto* t = player.getTrack())
            settings.setValue (Keys::file, t->file.getFullPathName());
        settings.setValue (Keys::tempo, tempoSlider.getValue());
        settings.setValue (Keys::pitch, pitchSlider.getValue());
        settings.setValue (Keys::cents, centsSlider.getValue());
        settings.setValue (Keys::volume, volumeSlider.getValue());
        settings.setValue (Keys::trainer, trainerBox.getSelectedId());
    }

    // =====================================================================================
    void PracticeComponent::openDialog()
    {
        if (loading || busy)
            return;
        const auto* t = player.getTrack();
        const auto folder = t != nullptr ? t->file.getParentDirectory() : juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> (u ("Abrir canción"), folder, practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() != nullptr && fc.getResult() != juce::File())
                    load (fc.getResult());
            });
    }

    bool PracticeComponent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return files.size() == 1 && juce::File (files[0]).existsAsFile();
    }

    void PracticeComponent::filesDropped (const juce::StringArray& files, int, int)
    {
        if (! files.isEmpty())
            load (juce::File (files[0]));
    }

    void PracticeComponent::load (const juce::File& file)
    {
        if (loading || busy)
            return;
        loading = true;
        player.pause();
        refreshControls();
        waveform->repaint();
        const auto ffmpegFolder = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        std::weak_ptr<bool> weak = alive;
        juce::Thread::launch ([this, weak, file, ffmpegFolder]
        {
            juce::String error;
            auto track = practice::loadTrack (file, ffmpegFolder, error, [weak] { return weak.lock() == nullptr; });
            auto shared = std::make_shared<std::unique_ptr<practice::Track>> (std::move (track));
            juce::MessageManager::callAsync ([this, weak, shared, error, file]
            {
                if (weak.lock() == nullptr)
                    return;
                loading = false;
                if (*shared == nullptr)
                {
                    showMessage (u ("Abrir canción"), file.getFileName() + ": " + error, true);
                }
                else
                {
                    auto old = player.setTrack (std::move (*shared));
                    old.reset();
                    loopA = loopB = 0.0;
                    loopOn = false;
                    applyLoop();
                    settings.setValue (Keys::file, file.getFullPathName());
                }
                refreshControls();
                waveform->repaint();
            });
        });
    }

    void PracticeComponent::setTrack (std::unique_ptr<practice::Track> track)
    {
        if (track == nullptr || loading || busy)
            return;
        player.pause();
        auto old = player.setTrack (std::move (track));
        old.reset();
        loopA = loopB = 0.0;
        loopOn = false;
        applyLoop();
        refreshControls();
        waveform->repaint();
    }

    // =====================================================================================
    void PracticeComponent::togglePlay()
    {
        if (player.getTrack() == nullptr)
        {
            openDialog();
            return;
        }
        if (player.isPlaying())
        {
            player.pause();
        }
        else
        {
            if (engine.getStudio().getSampleRate() <= 0.0)
            {
                showMessage (u ("Práctica"), u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
                return;
            }
            player.play();
        }
        refreshControls();
    }

    void PracticeComponent::seekRelative (double seconds)
    {
        if (player.getTrack() != nullptr)
            player.seek (player.getPosition() + seconds);
    }

    void PracticeComponent::setA()
    {
        if (player.getTrack() == nullptr)
            return;
        loopA = player.getPosition();
        if (loopB <= loopA + 0.05)
            loopB = std::min (player.getTrack()->lengthSeconds(), loopA + 4.0);
        applyLoop();
    }

    void PracticeComponent::setB()
    {
        if (player.getTrack() == nullptr)
            return;
        loopB = player.getPosition();
        if (loopB <= loopA + 0.05)
            loopA = std::max (0.0, loopB - 4.0);
        loopOn = true;
        applyLoop();
    }

    void PracticeComponent::setLoopPoints (double a, double b, bool enabled)
    {
        loopA = std::min (a, b);
        loopB = std::max (a, b);
        loopOn = enabled;
        applyLoop();
    }

    void PracticeComponent::applyLoop()
    {
        if (loopB - loopA < 0.05)
            loopOn = false;
        player.setLoop (loopA, loopB, loopOn);
        lastLoopCount = 0;
        refreshControls();
        waveform->repaint();
    }

    void PracticeComponent::applyTempo (double ratio)
    {
        tempoSlider.setValue (juce::jlimit (25.0, 200.0, std::round (ratio * 100.0)));
    }

    void PracticeComponent::applyPitch()
    {
        player.setPitch (pitchSlider.getValue() + centsSlider.getValue() / 100.0);
    }

    // =====================================================================================
    void PracticeComponent::showExportMenu()
    {
        if (player.getTrack() == nullptr || busy)
            return;
        juce::PopupMenu m;
        m.addItem (1, u ("WAV con este tempo y tono (canción entera)..."));
        m.addItem (2, u ("WAV solo del tramo A-B..."), loopB > loopA + 0.05);
        m.addSeparator();
        m.addItem (3, u ("Al estudio (canción entera)"));
        m.addItem (4, u ("Al estudio (solo el tramo A-B)"), loopB > loopA + 0.05);
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr || r <= 0)
                return;
            exportAudio (r >= 3, r == 2 || r == 4);
        });
    }

    void PracticeComponent::exportAudio (bool toStudio, bool onlyLoop)
    {
        const auto* track = player.getTrack();
        if (track == nullptr || busy)
            return;
        auto& studio = engine.getStudio();
        if (toStudio)
        {
            if (studio.getSampleRate() <= 0.0)
            {
                showMessage (u ("Al estudio"), u ("Hace falta un dispositivo de audio activo."));
                return;
            }
            if (! studio.hasProject())
            {
                showMessage (u ("Al estudio"), u ("Abre o crea primero un proyecto en la página Estudio."));
                return;
            }
            if (studio.isRecording() || studio.isExporting())
            {
                showMessage (u ("Al estudio"), u ("El estudio está grabando o exportando; espera a que termine."));
                return;
            }
        }
        const double tempo = tempoSlider.getValue() / 100.0;
        const double pitch = pitchSlider.getValue() + centsSlider.getValue() / 100.0;
        const double from = onlyLoop ? loopA : 0.0;
        const double to = onlyLoop ? loopB : 0.0;
        const double outRate = toStudio ? studio.getSampleRate() : track->sampleRate;
        juce::String suffix;
        if (std::abs (tempo - 1.0) > 1e-6)
            suffix << " " << juce::roundToInt (tempo * 100.0) << "%";
        if (std::abs (pitch) > 1e-6)
            suffix << " " << (pitch > 0 ? "+" : "") << juce::String (pitch, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".") << "st";

        std::weak_ptr<bool> weak = alive;
        auto start = [this, weak, track, outRate, tempo, pitch, from, to] (std::function<void (juce::AudioBuffer<float>&)> done)
        {
            busy = true;
            player.pause();
            refreshControls();
            auto* job = new RenderJob ({ track, outRate, tempo, pitch, from, to }, [this, weak, done] (juce::AudioBuffer<float>& buffer, juce::String error)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                refreshControls();
                if (error.isNotEmpty())
                {
                    showMessage (u ("Guardar"), error, true);
                    return;
                }
                done (buffer);
            });
            job->launchThread();
        };

        if (toStudio)
        {
            const auto name = track->name + suffix;
            start ([this, name] (juce::AudioBuffer<float>& buffer)
            {
                const auto error = engine.getStudio().addRenderedClip (name, buffer, 0);
                if (error.isNotEmpty())
                    showMessage (u ("Al estudio"), error, true);
                else
                {
                    engine.getStudio().saveProject();
                    showMessage (u ("Al estudio"), u ("Añadida la pista «") + name + u ("» al proyecto, desde el principio."));
                }
            });
            return;
        }

        chooser = std::make_unique<juce::FileChooser> (u ("Guardar audio"),
                                                       exportsFolder().getChildFile (juce::File::createLegalFileName (track->name + suffix) + ".wav"), "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak, start, outRate] (const juce::FileChooser& fc)
            {
                auto file = fc.getResult();
                if (weak.lock() == nullptr || file == juce::File())
                    return;
                file = file.withFileExtension (".wav");
                start ([this, file, outRate] (juce::AudioBuffer<float>& buffer)
                {
                    const auto error = studio::writeWav (file, buffer, outRate);
                    if (error.isNotEmpty())
                        showMessage (u ("Guardar"), error, true);
                    else
                        showMessage (u ("Guardar"), u ("Audio guardado en:\n") + file.getFullPathName());
                });
            });
    }

    // =====================================================================================
    bool PracticeComponent::keyPressed (const juce::KeyPress& key)
    {
        const auto command = keys::find ("practice", key);
        if (command == "play")       { togglePlay(); return true; }
        if (command == "back")       { seekRelative (-5.0); return true; }
        if (command == "forward")    { seekRelative (5.0); return true; }
        if (command == "faster")     { applyTempo (player.getTempo() + 0.05); return true; }
        if (command == "slower")     { applyTempo (player.getTempo() - 0.05); return true; }
        if (command == "start")      { player.seek (loopOn ? loopA : 0.0); return true; }
        if (command == "a")          { setA(); return true; }
        if (command == "b")          { setB(); return true; }
        if (command == "loop")       { loopOn = ! loopOn; applyLoop(); return true; }
        if (command == "pitch.up")   { pitchSlider.setValue (pitchSlider.getValue() + 1.0); return true; }
        if (command == "pitch.down") { pitchSlider.setValue (pitchSlider.getValue() - 1.0); return true; }
        if (command == "open")       { openDialog(); return true; }
        return false;
    }

    void PracticeComponent::timerCallback()
    {
        const auto* track = player.getTrack();
        if (track != nullptr)
        {
            timeLabel.setText (formatTime (player.getPosition()) + " / " + formatTime (track->lengthSeconds()), juce::dontSendNotification);
            // Entrenador de tempo: sube en cada vuelta del bucle hasta el 100 %
            const int count = player.getLoopCount();
            if (loopOn && count > lastLoopCount)
            {
                const double steps[] = { 0.0, 0.0, 0.01, 0.02, 0.05 };
                const double inc = steps[juce::jlimit (0, 4, trainerBox.getSelectedId())];
                if (inc > 0.0 && player.getTempo() < 1.0)
                    applyTempo (std::min (1.0, player.getTempo() + inc * (count - lastLoopCount)));
            }
            lastLoopCount = count;
            if (player.isPlaying())
                waveform->repaint();
        }
        if (playButton.getToggleState() != player.isPlaying())
            refreshControls();
    }

    void PracticeComponent::refreshControls()
    {
        const auto* track = player.getTrack();
        const bool has = track != nullptr && ! loading && ! busy;
        titleLabel.setText (loading ? u ("Cargando...") : track != nullptr ? track->name : u ("Ninguna canción"), juce::dontSendNotification);
        if (track == nullptr)
            timeLabel.setText ("0:00.0 / 0:00.0", juce::dontSendNotification);
        playButton.setIcon (player.isPlaying() ? ui::Icon::stop : ui::Icon::play);
        playButton.setToggleState (player.isPlaying(), juce::dontSendNotification);
        loopButton.setToggleState (loopOn, juce::dontSendNotification);
        for (auto* b : std::initializer_list<juce::Component*> { &exportButton, &playButton, &backButton, &rewindButton, &forwardButton,
                                                                  &aButton, &bButton, &loopButton, &clearLoopButton })
            b->setEnabled (has);
        openButton.setEnabled (! loading && ! busy);
        loopButton.setButtonText (loopB > loopA + 0.05 ? u ("Bucle ") + formatTime (loopA) + u ("–") + formatTime (loopB) : u ("Bucle"));
    }

    void PracticeComponent::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon, title, text);
    }

    // =====================================================================================
    void PracticeComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().reduced (16, 10).toFloat(), true, 10.0f);
    }

    void PracticeComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 24);

        auto top = area.removeFromTop (36);
        openButton.setBounds (top.removeFromLeft (40));
        top.removeFromLeft (6);
        exportButton.setBounds (top.removeFromLeft (40));
        top.removeFromLeft (12);
        timeLabel.setBounds (top.removeFromRight (220));
        titleLabel.setBounds (top);

        area.removeFromTop (10);
        hintLabel.setBounds (area.removeFromBottom (22));
        area.removeFromBottom (8);

        // Controles abajo
        auto controls = area.removeFromBottom (std::min (230, area.getHeight() / 2));
        area.removeFromBottom (12);

        auto transport = area.removeFromBottom (40);
        auto place = [&transport] (juce::Component& c, int w) { c.setBounds (transport.removeFromLeft (w)); transport.removeFromLeft (6); };
        place (backButton, 40);
        place (rewindButton, 58);
        place (playButton, 56);
        place (forwardButton, 58);
        transport.removeFromLeft (18);
        place (aButton, 40);
        place (bButton, 40);
        place (loopButton, std::min (260, std::max (110, transport.getWidth() - 120)));
        place (clearLoopButton, 70);
        area.removeFromBottom (10);
        waveform->setBounds (area);

        const int colW = (controls.getWidth() - 24) / 2;
        auto left = controls.removeFromLeft (colW);
        controls.removeFromLeft (24);
        auto right = controls;

        auto row = [] (juce::Rectangle<int>& col, juce::Label& caption, int height)
        {
            caption.setBounds (col.removeFromTop (20));
            col.removeFromTop (4);
            auto r = col.removeFromTop (height);
            col.removeFromTop (12);
            return r;
        };
        {
            auto r = row (left, tempoCaption, 30);
            tempoReset.setBounds (r.removeFromRight (62));
            r.removeFromRight (4);
            tempoUp.setBounds (r.removeFromRight (54));
            r.removeFromRight (4);
            tempoDown.setBounds (r.removeFromRight (54));
            r.removeFromRight (8);
            tempoSlider.setBounds (r);
        }
        {
            auto r = row (left, trainerCaption, 30);
            trainerBox.setBounds (r.removeFromLeft (std::min (300, r.getWidth())));
        }
        {
            auto r = row (left, volumeCaption, 30);
            volumeSlider.setBounds (r);
        }
        {
            auto r = row (right, pitchCaption, 30);
            pitchReset.setBounds (r.removeFromRight (44));
            r.removeFromRight (8);
            pitchSlider.setBounds (r);
        }
        {
            auto r = row (right, centsCaption, 30);
            centsSlider.setBounds (r);
        }
    }
}
