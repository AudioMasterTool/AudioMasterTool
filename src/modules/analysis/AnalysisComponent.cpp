#include "modules/analysis/AnalysisComponent.h"
#include "keys/Shortcuts.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "practice/TrackLoader.h"
#include "score/LeadSheet.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String s8 (const std::string& text) { return juce::String::fromUTF8 (text.c_str()); }

        namespace Keys
        {
            constexpr const char* detail = "analysis.detail";
            constexpr const char* naming = "analysis.naming";
            constexpr const char* speed = "analysis.speed";
            constexpr const char* folder = "analysis.folder";
            constexpr const char* audioFollows = "analysis.audioFollowsTranspose";
            constexpr const char* to440 = "analysis.to440";
        }

        /** Número con coma decimal. */
        juce::String number (double value, int decimals)
        {
            if (decimals <= 0)
                return juce::String (juce::roundToInt (value));
            return juce::String (value, decimals).replaceCharacter ('.', ',');
        }

        juce::String formatTime (double seconds, bool tenths = true)
        {
            seconds = std::max (0.0, seconds);
            const int minutes = static_cast<int> (seconds / 60.0);
            const double rest = seconds - minutes * 60.0;
            if (tenths)
                return juce::String (minutes) + ":" + (rest < 10.0 ? "0" : "") + number (rest, 1);
            return juce::String (minutes) + ":" + juce::String (static_cast<int> (rest)).paddedLeft ('0', 2);
        }

        juce::String confidenceWord (double c)
        {
            return c >= 0.6 ? u ("detección segura") : c >= 0.25 ? u ("detección probable") : u ("detección dudosa");
        }

        juce::Colour qualityColour (const dsp::Chord& c)
        {
            if (c.none)
                return ui::Colours::outline;
            switch (c.quality)
            {
                case dsp::ChordQuality::major:      return ui::Colours::brass;
                case dsp::ChordQuality::minor:      return ui::Colours::verdigris;
                case dsp::ChordQuality::dominant7:  return ui::Colours::copper;
                case dsp::ChordQuality::major7:     return ui::Colours::brassLight;
                case dsp::ChordQuality::minor7:     return ui::Colours::verdigris.brighter (0.4f);
                case dsp::ChordQuality::diminished: return ui::Colours::bad;
                case dsp::ChordQuality::sus4:       return ui::Colours::textDim;
            }
            return ui::Colours::brass;
        }

        juce::File exportsFolder()
        {
            auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Exportaciones");
            f.createDirectory();
            return f;
        }

        /** Índice del último pulso que empieza en o antes de t (-1 si ninguno). */
        int beatIndexAt (const std::vector<double>& beats, double t)
        {
            const auto it = std::upper_bound (beats.begin(), beats.end(), t);
            return static_cast<int> (it - beats.begin()) - 1;
        }
    }

    // =====================================================================================
    /** Tarjeta de un resultado: título, valor grande, detalle y botones propios. */
    class AnalysisComponent::Card final : public juce::Component
    {
    public:
        explicit Card (const juce::String& captionText) : caption (captionText) {}

        void setTexts (const juce::String& newValue, const juce::String& newDetail)
        {
            value = newValue;
            detail = newDetail;
            repaint();
        }

        const juce::String& getValue() const noexcept { return value; }

        void addButton (juce::Button& b)
        {
            buttons.push_back (&b);
            addAndMakeVisible (b);
        }

        void paint (juce::Graphics& g) override
        {
            const auto area = getLocalBounds().toFloat();
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (area, 6.0f);
            g.setColour (ui::Colours::outline);
            g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);

            auto inner = getLocalBounds().reduced (10, 6);
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (11.5f, true));
            g.drawText (caption, inner.removeFromTop (16), juce::Justification::centredLeft);
            g.setColour (value == u ("—") ? ui::Colours::textDim : ui::Colours::amber);
            g.setFont (ui::displayFont (24.0f));
            g.drawFittedText (value, inner.removeFromTop (30), juce::Justification::centredLeft, 1, 0.6f);
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (12.0f));
            auto detailArea = inner;
            if (! buttons.empty())
                detailArea.removeFromRight (static_cast<int> (buttons.size()) * 38);
            g.drawFittedText (detail, detailArea, juce::Justification::topLeft, 2, 0.75f);
        }

        void resized() override
        {
            auto row = getLocalBounds().reduced (8, 8).removeFromBottom (26);
            for (auto it = buttons.rbegin(); it != buttons.rend(); ++it)
            {
                (*it)->setBounds (row.removeFromRight (34));
                row.removeFromRight (4);
            }
        }

    private:
        juce::String caption, value { u ("—") }, detail;
        std::vector<juce::Button*> buttons;
    };

    // =====================================================================================
    /** Línea de tiempo: compases y pulsos, acordes y forma de onda. Clic para ir a un punto. */
    class AnalysisComponent::Timeline final : public juce::Component
    {
    public:
        explicit Timeline (AnalysisComponent& o) : owner (o) {}

        double getPixelsPerSecond() const noexcept { return pixelsPerSecond; }

        void updateSize()
        {
            const auto* parent = getParentComponent();
            const int visibleWidth = parent != nullptr ? parent->getWidth() : 600;
            const int height = parent != nullptr ? parent->getHeight() : 200;
            const double duration = owner.analysis != nullptr ? owner.analysis->duration : 0.0;
            setSize (std::max (visibleWidth, static_cast<int> (std::ceil (duration * pixelsPerSecond)) + 2), height);
        }

        /** Cambia el zoom manteniendo el instante 'anchorTime' en la misma posición de la pantalla. */
        void zoom (double factor, double anchorTime, int anchorScreenX)
        {
            pixelsPerSecond = juce::jlimit (8.0, 400.0, pixelsPerSecond * factor);
            updateSize();
            if (auto* vp = findParentComponentOfClass<juce::Viewport>())
                vp->setViewPosition (juce::jmax (0, static_cast<int> (anchorTime * pixelsPerSecond) - anchorScreenX), 0);
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            const auto bounds = getLocalBounds();
            g.fillAll (ui::Colours::recess);
            const auto* a = owner.analysis.get();
            const auto* track = owner.player.getTrack();
            if (a == nullptr)
            {
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (15.0f));
                const auto* parent = getParentComponent();
                const auto visible = parent != nullptr ? parent->getLocalBounds() : bounds;
                g.drawFittedText (owner.busy ? u ("Analizando...")
                                             : u ("Abre una canción o arrástrala aquí: tempo, compás, tonalidad, acordes y sonoridad"),
                                  visible.reduced (20), juce::Justification::centred, 2);
                return;
            }

            const auto clip = g.getClipBounds();
            const double pps = pixelsPerSecond;
            const double t0 = clip.getX() / pps - 1.0, t1 = clip.getRight() / pps + 1.0;
            const float h = static_cast<float> (bounds.getHeight());
            constexpr float rulerH = 22.0f, chordTop = 24.0f, chordH = 46.0f;
            const float waveTop = chordTop + chordH + 6.0f;
            const double position = owner.player.getPosition();

            // Forma de onda
            if (track != nullptr && ! track->peaks.empty())
            {
                const double binsPerSecond = track->sampleRate / practice::Track::peakBin;
                const float mid = waveTop + (h - waveTop) * 0.5f;
                const float amp = (h - waveTop) * 0.45f;
                for (int x = std::max (0, clip.getX()); x < std::min (bounds.getWidth(), clip.getRight()); ++x)
                {
                    const double t = x / pps;
                    const auto from = static_cast<size_t> (t * binsPerSecond);
                    const auto to = std::min (track->peaks.size(), static_cast<size_t> ((t + 1.0 / pps) * binsPerSecond) + 1);
                    float peak = 0.0f;
                    for (size_t b = from; b < to; ++b)
                        peak = std::max (peak, track->peaks[b]);
                    const float bar = std::max (1.0f, peak * amp);
                    g.setColour (t < position ? ui::Colours::amber.withAlpha (0.8f) : ui::Colours::brassDark.brighter (0.2f));
                    g.fillRect (static_cast<float> (x), mid - bar, 1.0f, bar * 2.0f);
                }
            }

            // Pulsos y compases
            const int m = std::max (1, a->meter.beatsPerBar);
            const int downbeat = a->meter.downbeat;
            g.setFont (ui::makeFont (11.0f, true));
            for (size_t i = 0; i < a->beats.size(); ++i)
            {
                const double t = a->beats[i];
                if (t < t0 || t > t1)
                    continue;
                const float x = static_cast<float> (t * pps);
                const int rel = static_cast<int> (i) - downbeat;
                const bool barStart = rel >= 0 && rel % m == 0;
                if (barStart)
                {
                    g.setColour (ui::Colours::brass.withAlpha (0.45f));
                    g.fillRect (x, 0.0f, 1.0f, h);
                    g.setColour (ui::Colours::brassLight);
                    g.drawText (juce::String (rel / m + 1), juce::Rectangle<float> (x + 3.0f, 3.0f, 40.0f, 16.0f), juce::Justification::centredLeft);
                }
                else if (pps * 60.0 / std::max (1.0, a->bpm) > 6.0)
                {
                    g.setColour (ui::Colours::outline);
                    g.fillRect (x, rulerH - 7.0f, 1.0f, 7.0f);
                    g.fillRect (x, waveTop, 1.0f, h - waveTop);
                }
            }
            if (a->beats.empty())
            {
                // Sin pulso: marcas de tiempo
                g.setColour (ui::Colours::textDim);
                const double step = pps > 40.0 ? 5.0 : 15.0;
                for (double t = std::floor (std::max (0.0, t0) / step) * step; t < t1; t += step)
                {
                    const float x = static_cast<float> (t * pps);
                    g.fillRect (x, rulerH - 7.0f, 1.0f, 7.0f);
                    g.drawText (formatTime (t, false), juce::Rectangle<float> (x + 3.0f, 3.0f, 50.0f, 16.0f), juce::Justification::centredLeft);
                }
            }

            // Acordes
            const auto current = dsp::chordAt (a->chords, position);
            for (const auto& span : a->chords)
            {
                if (span.end < t0 || span.start > t1 || span.chord.none)
                    continue;
                const float x0 = static_cast<float> (span.start * pps), x1 = static_cast<float> (span.end * pps);
                auto block = juce::Rectangle<float> (x0 + 1.0f, chordTop, std::max (2.0f, x1 - x0 - 2.0f), chordH);
                const bool playing = position >= span.start && position < span.end && span.chord == current;
                g.setColour (playing ? ui::Colours::panelRaised.brighter (0.25f) : ui::Colours::panelRaised);
                g.fillRoundedRectangle (block, 4.0f);
                g.setColour (qualityColour (span.chord));
                g.fillRect (block.removeFromLeft (3.0f));
                if (playing)
                {
                    g.setColour (ui::Colours::amber);
                    g.drawRoundedRectangle (juce::Rectangle<float> (x0 + 1.0f, chordTop, std::max (2.0f, x1 - x0 - 2.0f), chordH), 4.0f, 1.5f);
                }
                if (block.getWidth() > 14.0f)
                {
                    g.setColour (playing ? ui::Colours::amber : ui::Colours::text);
                    g.setFont (ui::makeFont (block.getWidth() > 46.0f ? 17.0f : 13.0f, true));
                    g.drawFittedText (owner.displayName (span.chord), block.reduced (4.0f, 2.0f).toNearestInt(),
                                      juce::Justification::centredLeft, 1, 0.5f);
                }
            }

            // Posición
            g.setColour (ui::Colours::text);
            g.fillRect (static_cast<float> (position * pps) - 1.0f, 0.0f, 2.0f, h);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            downX = e.position.x;
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (owner.analysis != nullptr && std::abs (e.position.x - downX) < 5.0f)
                owner.seek (e.position.x / pixelsPerSecond);
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            if (e.mods.isCommandDown() && owner.analysis != nullptr)
            {
                const auto* vp = findParentComponentOfClass<juce::Viewport>();
                const int screenX = vp != nullptr ? static_cast<int> (e.position.x) - vp->getViewPositionX() : 0;
                zoom (wheel.deltaY > 0.0f ? 1.25 : 0.8, e.position.x / pixelsPerSecond, screenX);
                return;
            }
            juce::Component::mouseWheelMove (e, wheel);
        }

    private:
        AnalysisComponent& owner;
        double pixelsPerSecond = 60.0;
        float downX = 0.0f;
    };

    // =====================================================================================
    class AnalysisComponent::AnalyseJob final : public juce::ThreadWithProgressWindow
    {
    public:
        using Done = std::function<void (std::unique_ptr<practice::Track>, std::unique_ptr<dsp::SongAnalysis>, juce::String, bool)>;

        AnalyseJob (juce::File f, juce::File ffmpeg, dsp::ChordDetail d, Done done)
            : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Analizando la canción...")), true, true),
              file (std::move (f)), ffmpegFolder (std::move (ffmpeg)), detail (d), onDone (std::move (done)) {}

        void run() override
        {
            setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Leyendo ")) + file.getFileName() + "...");
            setProgress (0.02);
            track = practice::loadTrack (file, ffmpegFolder, error, [this] { return threadShouldExit(); });
            if (track == nullptr || threadShouldExit())
                return;

            setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Escuchando tempo, acordes y sonoridad...")));
            const auto& audio = track->audio;
            // Un archivo mono se carga duplicado en dos canales; para la sonoridad (BS.1770) cuenta como uno
            std::vector<const float*> channels;
            const int used = track->originalChannels == 1 ? 1 : audio.getNumChannels();
            for (int c = 0; c < used; ++c)
                channels.push_back (audio.getReadPointer (c));
            dsp::SongAnalysisOptions options;
            options.detail = detail;
            auto analysed = dsp::analyseSong (channels.data(), static_cast<int> (channels.size()),
                                             static_cast<std::size_t> (audio.getNumSamples()), track->sampleRate, options,
                                             [this] (double p)
                                             {
                                                 setProgress (0.1 + 0.9 * p);
                                                 return ! threadShouldExit();
                                             });
            if (threadShouldExit())
                return;
            if (! analysed.valid)
            {
                error = juce::String::fromUTF8 (amt::i18n::tr ("No se ha podido analizar el audio (¿está vacío o es demasiado corto?)."));
                return;
            }
            result = std::make_unique<dsp::SongAnalysis> (std::move (analysed));
        }

        void threadComplete (bool cancelled) override
        {
            if (onDone)
                onDone (std::move (track), std::move (result), error, cancelled);
            delete this;
        }

    private:
        juce::File file, ffmpegFolder;
        dsp::ChordDetail detail;
        Done onDone;
        std::unique_ptr<practice::Track> track;
        std::unique_ptr<dsp::SongAnalysis> result;
        juce::String error;
    };

    // =====================================================================================
    AnalysisComponent::AnalysisComponent (AudioEngine& e, juce::PropertiesFile& s)
        : engine (e), player (e.getAnalysisPlayer()), settings (s)
    {
        setWantsKeyboardFocus (true);

        timeline = std::make_unique<Timeline> (*this);
        viewport.setViewedComponent (timeline.get(), false);
        viewport.setScrollBarsShown (false, true);
        viewport.setScrollBarThickness (10);
        addAndMakeVisible (viewport);

        sheetView.setMultiLine (true, false);
        sheetView.setReadOnly (true);
        sheetView.setScrollbarsShown (true);
        sheetView.setCaretVisible (false);
        sheetView.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 15.0f, juce::Font::plain)));
        sheetView.setColour (juce::TextEditor::backgroundColourId, ui::Colours::recess);
        sheetView.setColour (juce::TextEditor::textColourId, ui::Colours::text);
        addChildComponent (sheetView);

        tempoCard = std::make_unique<Card> (u ("TEMPO"));
        meterCard = std::make_unique<Card> (u ("COMPÁS"));
        keyCard = std::make_unique<Card> (u ("TONALIDAD"));
        tuningCard = std::make_unique<Card> (u ("AFINACIÓN"));
        loudnessCard = std::make_unique<Card> (u ("SONORIDAD"));
        for (auto* c : { tempoCard.get(), meterCard.get(), keyCard.get(), tuningCard.get(), loudnessCard.get() })
            addAndMakeVisible (*c);
        tempoCard->addButton (halfButton);
        tempoCard->addButton (doubleButton);
        meterCard->addButton (downbeatLeft);
        meterCard->addButton (downbeatRight);
        meterCard->addButton (meterButton);

        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        timeLabel.setFont (ui::displayFont (22.0f));
        timeLabel.setColour (juce::Label::textColourId, ui::Colours::amber);
        timeLabel.setJustificationType (juce::Justification::centredRight);
        hintLabel.setFont (ui::makeFont (13.0f));
        hintLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        keyTexts.watch ([this] { hintLabel.setText (keys::shortcuts().fill ("analysis", u ("{play}: reproducir · {back} {forward}: 5 s · {transpose.up} {transpose.down}: transportar · {sheet}: hoja de acordes · Ctrl+rueda: zoom · clic en la línea de tiempo para ir ahí")), juce::dontSendNotification); });
        capoLabel.setFont (ui::makeFont (13.0f));
        capoLabel.setColour (juce::Label::textColourId, ui::Colours::verdigris);
        capoLabel.setJustificationType (juce::Justification::centred);
        capoLabel.setMinimumHorizontalScale (0.8f);

        ui::styleSectionHeader (nowCaption, u ("SUENA AHORA"));
        nowLabel.setFont (ui::displayFont (40.0f));
        nowLabel.setColour (juce::Label::textColourId, ui::Colours::amber);
        nowLabel.setJustificationType (juce::Justification::centred);
        nowLabel.setMinimumHorizontalScale (0.5f);
        nextLabel.setFont (ui::makeFont (16.0f, true));
        nextLabel.setColour (juce::Label::textColourId, ui::Colours::text);
        nextLabel.setJustificationType (juce::Justification::centred);
        positionLabel.setFont (ui::makeFont (13.0f));
        positionLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        positionLabel.setJustificationType (juce::Justification::centred);
        for (auto* l : { &titleLabel, &timeLabel, &hintLabel, &capoLabel, &nowCaption, &nowLabel, &nextLabel, &positionLabel })
            addAndMakeVisible (*l);

        ui::styleCaption (speedCaption, u ("Velocidad"));
        ui::styleCaption (transposeCaption, u ("Transportar"));
        ui::styleCaption (detailCaption, u ("Acordes"));
        ui::styleCaption (namingCaption, u ("Notación"));
        transposeValue.setFont (ui::displayFont (20.0f));
        transposeValue.setColour (juce::Label::textColourId, ui::Colours::amber);
        transposeValue.setJustificationType (juce::Justification::centred);
        for (auto* l : { &speedCaption, &transposeCaption, &detailCaption, &namingCaption, &transposeValue })
            addAndMakeVisible (*l);

        for (int pct : { 100, 90, 80, 75, 60, 50 })
            speedBox.addItem (juce::String (pct) + " %", pct);
        speedBox.onChange = [this]
        {
            player.setTempo (speedBox.getSelectedId() / 100.0);
            refreshCards();
        };
        detailBox.addItem (u ("Básicos (mayor y menor)"), 1);
        detailBox.addItem (u ("Con séptimas, sus4 y disminuidos"), 2);
        detailBox.onChange = [this] { setDetail (detailBox.getSelectedId() == 1 ? dsp::ChordDetail::basic : dsp::ChordDetail::full); };
        namingBox.addItem ("C D E", 1);
        namingBox.addItem ("Do Re Mi", 2);
        namingBox.onChange = [this] { setNaming (namingBox.getSelectedId() == 2 ? dsp::NoteNaming::Solfege : dsp::NoteNaming::English); };
        for (auto* b : { &speedBox, &detailBox, &namingBox })
            addAndMakeVisible (*b);

        struct Tool { juce::Button* b; const char* text; const char* tip; std::function<void()> action; };
        const std::vector<Tool> tools = {
            { &openButton, nullptr, "Abrir y analizar una canción (WAV, MP3, FLAC, OGG, M4A, vídeo...) (Ctrl+O)", [this] { openDialog(); } },
            { &exportButton, nullptr, "Guardar la hoja de acordes, los acordes con tiempos (.lab) o llevarlos a Partituras", [this] { showExportMenu(); } },
            { &playButton, nullptr, "Reproducir / pausa (Espacio)", [this] { togglePlay(); } },
            { &backButton, nullptr, "Al principio (Inicio)", [this] { seek (0.0); } },
            { &halfButton, "\xc3\x97" "\xc2\xbd", "Mitad de tempo: si el análisis cuenta el doble de pulsos de los que tú sientes", [this] { scaleTempo (0.5); } },
            { &doubleButton, "\xc3\x97" "2", "Doble de tempo: si el análisis cuenta la mitad de pulsos de los que tú sientes", [this] { scaleTempo (2.0); } },
            { &meterButton, "3/4", "Cambiar entre 4/4 y 3/4", [this] { if (analysis != nullptr) setBeatsPerBar (analysis->meter.beatsPerBar == 3 ? 4 : 3); } },
            { &downbeatLeft, "\xe2\x97\x80", "El «1» de cada compás, un pulso antes", [this] { shiftDownbeat (-1); } },
            { &downbeatRight, "\xe2\x96\xb6", "El «1» de cada compás, un pulso después", [this] { shiftDownbeat (1); } },
            { &transposeDown, "\xe2\x88\x92", "Bajar un semitono los acordes (y el audio, si está marcado) (−)", [this] { setTranspose (transpose - 1); } },
            { &transposeUp, "+", "Subir un semitono los acordes (y el audio, si está marcado) (+)", [this] { setTranspose (transpose + 1); } },
            { &timelineButton, "Línea de tiempo", "Ver los acordes sobre la forma de onda", [this] { showSheet = false; refreshAll(); } },
            { &sheetButton, "Hoja de acordes", "Ver los acordes por compases, como texto que se puede copiar (T)", [this] { showSheet = true; refreshAll(); } },
            { &zoomOut, "\xe2\x88\x92", "Alejar (Ctrl+rueda)", [this] { timeline->zoom (0.8, (viewport.getViewPositionX() + viewport.getWidth() / 2) / timeline->getPixelsPerSecond(), viewport.getWidth() / 2); } },
            { &zoomIn, "+", "Acercar (Ctrl+rueda)", [this] { timeline->zoom (1.25, (viewport.getViewPositionX() + viewport.getWidth() / 2) / timeline->getPixelsPerSecond(), viewport.getWidth() / 2); } },
        };
        for (const auto& t : tools)
        {
            if (t.text != nullptr)
                t.b->setButtonText (u (t.text));
            t.b->setTooltip (u (t.tip));
            t.b->onClick = t.action;
            t.b->setWantsKeyboardFocus (false);
            if (t.b->getParentComponent() == nullptr)
                addAndMakeVisible (*t.b);
        }
        ui::setPrimary (playButton);
        timelineButton.setClickingTogglesState (false);
        sheetButton.setClickingTogglesState (false);

        // Tono del audio: sigue al transporte y/o se lleva a La 440
        audioFollowsToggle.setButtonText (u ("También el audio"));
        audioFollowsToggle.setTooltip (u ("Cambia el tono de la canción con los acordes (para cantarla o tocarla en otra tonalidad)"));
        to440Toggle.setButtonText (u ("Afinar a La 440"));
        to440Toggle.setTooltip (u ("Corrige la afinación de la grabación para tocar encima con el instrumento afinado a 440 Hz"));
        for (auto* t : { &audioFollowsToggle, &to440Toggle })
        {
            t->setWantsKeyboardFocus (false);
            t->onClick = [this] { applyPitch(); };
            addAndMakeVisible (*t);
        }

        // Ayuda contextual (Alt)
        ui::setHelp (*tempoCard, u ("Tempo\nPulsos por minuto de la canción. Si sientes el doble o la mitad, usa ×2 o ÷2: los acordes se recolocan."));
        ui::setHelp (*meterCard, u ("Compás\n4/4 o 3/4 según dónde cambian los acordes y dónde caen los golpes fuertes. Si el «1» está desplazado, muévelo con ◀ ▶."));
        ui::setHelp (*keyCard, u ("Tonalidad\nLa más probable y la alternativa (a menudo su relativa: Do mayor / La menor). Se calcula con las notas que más suenan y los acordes."));
        ui::setHelp (*tuningCard, u ("Afinación\nA cuántos hercios está el La de la grabación. Si no es 440, afina tu instrumento a ese valor (en el Afinador) o marca «Afinar a La 440»."));
        ui::setHelp (*loudnessCard, u ("Sonoridad\nSonoridad integrada (LUFS, la medida de Spotify o YouTube), pico real (dBTP) y rango de sonoridad (LRA): cuánto varía entre partes suaves y fuertes."));
        ui::setHelp (viewport, u ("Línea de tiempo\nCompases numerados, los acordes y la forma de onda. Clic para ir a ese punto, rueda para desplazarte y Ctrl+rueda para acercar o alejar."));
        ui::setHelp (sheetView, u ("Hoja de acordes\nUn compás por casilla y cuatro por línea; el punto (.) significa que sigue el mismo acorde. Se puede seleccionar y copiar."));
        ui::setHelp (nowLabel, u ("Acorde que suena\nEl acorde de este momento, con el siguiente debajo y el compás y tiempo en el que estás."));
        ui::setHelp (capoLabel, u ("Cejilla\nSi la canción tiene acordes incómodos en la guitarra, la cejilla que deja más posturas abiertas (Do, Re, Mi, Sol, La, Lam, Rem, Mim...)."));
        ui::setHelp (detailBox, u ("Tipo de acordes\nBásicos: solo mayores y menores (más fiable). Con séptimas: también 7, maj7, m7, sus4, disminuidos e inversiones (C/E)."));
        ui::setHelp (speedBox, u ("Velocidad\nReproduce más despacio sin cambiar el tono, para sacar los cambios de acorde."));

        // Ajustes guardados
        const int savedSpeed = settings.getIntValue (Keys::speed, 100);
        speedBox.setSelectedId (speedBox.indexOfItemId (savedSpeed) >= 0 ? savedSpeed : 100, juce::dontSendNotification);
        player.setTempo (speedBox.getSelectedId() / 100.0);
        detailBox.setSelectedId (settings.getIntValue (Keys::detail, 2) == 1 ? 1 : 2, juce::dontSendNotification);
        const int savedNaming = settings.getIntValue (Keys::naming, settings.getIntValue ("tuner.naming", 1));
        naming = savedNaming == 2 ? dsp::NoteNaming::Solfege : dsp::NoteNaming::English;
        namingBox.setSelectedId (savedNaming == 2 ? 2 : 1, juce::dontSendNotification);
        audioFollowsToggle.setToggleState (settings.getBoolValue (Keys::audioFollows, true), juce::dontSendNotification);
        to440Toggle.setToggleState (settings.getBoolValue (Keys::to440, false), juce::dontSendNotification);
        applyPitch();

        refreshAll();
        startTimerHz (30);
    }

    AnalysisComponent::~AnalysisComponent()
    {
        *alive = false;
        stopTimer();
        player.pause();
    }

    void AnalysisComponent::saveOnExit()
    {
        settings.setValue (Keys::speed, speedBox.getSelectedId());
        settings.setValue (Keys::detail, detailBox.getSelectedId());
        settings.setValue (Keys::naming, namingBox.getSelectedId());
        settings.setValue (Keys::audioFollows, audioFollowsToggle.getToggleState());
        settings.setValue (Keys::to440, to440Toggle.getToggleState());
    }

    // =====================================================================================
    void AnalysisComponent::openDialog()
    {
        if (busy)
            return;
        auto folder = fileFromPath (settings.getValue (Keys::folder));
        if (! folder.isDirectory())
            folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> (u ("Analizar una canción"), folder, practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() != nullptr && fc.getResult() != juce::File())
                    analyse (fc.getResult());
            });
    }

    bool AnalysisComponent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return ! busy && files.size() == 1 && juce::File (files[0]).existsAsFile();
    }

    void AnalysisComponent::filesDropped (const juce::StringArray& files, int, int)
    {
        if (! files.isEmpty())
            analyse (juce::File (files[0]));
    }

    void AnalysisComponent::analyse (const juce::File& file)
    {
        if (busy || ! file.existsAsFile())
            return;
        busy = true;
        player.pause();
        settings.setValue (Keys::folder, file.getParentDirectory().getFullPathName());
        refreshAll();
        const auto detail = detailBox.getSelectedId() == 1 ? dsp::ChordDetail::basic : dsp::ChordDetail::full;
        std::weak_ptr<bool> weak = alive;
        auto* job = new AnalyseJob (file, fileFromPath (settings.getValue ("converter.ffmpegFolder")), detail,
            [this, weak, file] (std::unique_ptr<practice::Track> track, std::unique_ptr<dsp::SongAnalysis> result,
                                juce::String error, bool cancelled)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                if (track != nullptr && result != nullptr && ! cancelled)
                    setResult (std::move (track), std::move (result), file);
                else if (! cancelled)
                    showMessage (u ("Analizar"), file.getFileName() + ": " + (error.isNotEmpty() ? error : u ("no se ha podido abrir.")), true);
                refreshAll();
            });
        job->launchThread();
    }

    void AnalysisComponent::setResult (std::unique_ptr<practice::Track> track, std::unique_ptr<dsp::SongAnalysis> result, const juce::File& file)
    {
        player.pause();
        auto old = player.setTrack (std::move (track));
        old.reset();
        analysis = std::move (result);
        currentFile = file;
        songName = file.getFileNameWithoutExtension();
        transpose = 0;
        applyPitch();
        player.seek (0.0);
        viewport.setViewPosition (0, 0);
        refreshAll();
    }

    // =====================================================================================
    void AnalysisComponent::setTranspose (int semitones)
    {
        transpose = juce::jlimit (-11, 11, semitones);
        applyPitch();
        refreshAll();
    }

    void AnalysisComponent::applyPitch()
    {
        double pitch = 0.0;
        if (audioFollowsToggle.getToggleState())
            pitch += transpose;
        if (to440Toggle.getToggleState() && analysis != nullptr)
            pitch -= analysis->tuningCents / 100.0;
        player.setPitch (pitch);
    }

    void AnalysisComponent::setDetail (dsp::ChordDetail detail)
    {
        detailBox.setSelectedId (detail == dsp::ChordDetail::basic ? 1 : 2, juce::dontSendNotification);
        if (analysis != nullptr && analysis->detail != detail)
            dsp::reanalyseChords (*analysis, detail);
        refreshAll();
    }

    void AnalysisComponent::setNaming (dsp::NoteNaming n)
    {
        naming = n;
        namingBox.setSelectedId (n == dsp::NoteNaming::Solfege ? 2 : 1, juce::dontSendNotification);
        refreshAll();
    }

    void AnalysisComponent::scaleTempo (double factor)
    {
        if (analysis == nullptr || analysis->beats.size() < 4)
            return;
        if (factor > 1.0 && analysis->bpm * factor > 320.0)
            return;
        if (factor < 1.0 && analysis->bpm * factor < 30.0)
            return;
        dsp::rescaleTempo (*analysis, factor);
        refreshAll();
    }

    void AnalysisComponent::setBeatsPerBar (int beats)
    {
        if (analysis == nullptr || analysis->beats.empty())
            return;
        analysis->meter.beatsPerBar = juce::jlimit (2, 12, beats);
        analysis->meter.downbeat %= analysis->meter.beatsPerBar;
        refreshAll();
    }

    void AnalysisComponent::shiftDownbeat (int direction)
    {
        if (analysis == nullptr || analysis->beats.empty())
            return;
        const int m = std::max (1, analysis->meter.beatsPerBar);
        analysis->meter.downbeat = ((analysis->meter.downbeat + direction) % m + m) % m;
        refreshAll();
    }

    // =====================================================================================
    bool AnalysisComponent::useFlats() const
    {
        return displayKey().usesFlats();
    }

    dsp::Key AnalysisComponent::displayKey() const
    {
        return analysis != nullptr ? analysis->key.key.transposed (transpose) : dsp::Key {};
    }

    juce::String AnalysisComponent::displayName (const dsp::Chord& chord) const
    {
        return s8 (dsp::chordName (chord.transposed (transpose), naming, useFlats()));
    }

    juce::String AnalysisComponent::chordNameAt (double seconds) const
    {
        return analysis != nullptr ? displayName (dsp::chordAt (analysis->chords, seconds)) : juce::String();
    }

    juce::StringArray AnalysisComponent::getCardValues() const
    {
        juce::StringArray values;
        for (const auto* c : { tempoCard.get(), meterCard.get(), keyCard.get(), tuningCard.get(), loudnessCard.get() })
            values.add (c->getValue());
        return values;
    }

    juce::String AnalysisComponent::getSheetText (int barsPerLine) const
    {
        if (analysis == nullptr)
            return {};
        const auto& a = *analysis;
        juce::String text;
        text << songName << "\n";
        text << u ("Tonalidad: ") << s8 (dsp::keyName (displayKey()));
        if (transpose != 0)
            text << u (" (transportada ") << (transpose > 0 ? "+" : "") << transpose << u (" desde ") << s8 (dsp::keyName (a.key.key)) << ")";
        if (a.bpm > 0.0)
            text << u (" · Tempo: ") << juce::roundToInt (a.bpm) << " BPM";
        if (! a.beats.empty())
            text << u (" · Compás: ") << a.meter.beatsPerBar << "/4";
        text << "\n";
        if (capoLabel.getText().isNotEmpty())
            text << capoLabel.getText() << "\n";
        text << "\n";
        dsp::SheetOptions options;
        options.naming = naming;
        options.flats = useFlats();
        options.transpose = transpose;
        options.barsPerLine = barsPerLine;
        text << s8 (dsp::chordSheet (a.chords, a.beats, a.meter.beatsPerBar, a.meter.downbeat, options));
        return text;
    }

    score::Score AnalysisComponent::makeScore() const
    {
        score::LeadSheetOptions options;
        if (analysis != nullptr)
        {
            options.title = (songName + u (" (acordes)")).toStdString();
            options.bpm = analysis->bpm > 0.0 ? analysis->bpm : 100.0;
            options.beatsPerBar = analysis->meter.beatsPerBar;
            options.downbeat = analysis->meter.downbeat;
            options.key = analysis->key.key;
            options.transpose = transpose;
            options.naming = naming;
            return score::makeLeadSheet (analysis->chords, analysis->beats, options);
        }
        return score::makeLeadSheet ({}, {}, options);
    }

    bool AnalysisComponent::exportText (const juce::File& file, bool lab) const
    {
        if (analysis == nullptr)
            return false;
        const auto text = lab ? s8 (dsp::chordLab (analysis->chords, transpose)) : getSheetText();
        return file.replaceWithText (text, false, false, "\r\n");
    }

    void AnalysisComponent::showExportMenu()
    {
        if (analysis == nullptr || busy)
            return;
        const bool hasBeats = analysis->beats.size() >= 2;
        juce::PopupMenu menu;
        menu.addItem (1, u ("Guardar la hoja de acordes (.txt)..."));
        menu.addItem (2, u ("Guardar los acordes con tiempos (.lab)..."));
        menu.addItem (3, u ("Copiar la hoja de acordes"));
        menu.addSeparator();
        menu.addItem (4, u ("Llevar los acordes a Partituras (cifrado, piano y bajo)"), hasBeats && onScore != nullptr);
        menu.addItem (5, u ("Abrir la canción en Práctica"), onPractice != nullptr && currentFile.existsAsFile());
        std::weak_ptr<bool> weak = alive;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&exportButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr || analysis == nullptr)
                return;
            if (r == 1 || r == 2)
                chooseExportFile (r == 2);
            else if (r == 3)
                juce::SystemClipboard::copyTextToClipboard (getSheetText());
            else if (r == 4 && onScore)
                onScore (makeScore());
            else if (r == 5 && onPractice)
                onPractice (currentFile);
        });
    }

    void AnalysisComponent::chooseExportFile (bool lab)
    {
        const auto name = juce::File::createLegalFileName (songName + (lab ? u (" - acordes.lab") : u (" - acordes.txt")));
        chooser = std::make_unique<juce::FileChooser> (lab ? u ("Guardar los acordes con tiempos") : u ("Guardar la hoja de acordes"),
                                                       exportsFolder().getChildFile (name), lab ? "*.lab" : "*.txt");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak, lab] (const juce::FileChooser& fc)
            {
                if (weak.lock() == nullptr || fc.getResult() == juce::File())
                    return;
                auto file = fc.getResult();
                if (! file.hasFileExtension (lab ? "lab" : "txt"))
                    file = file.withFileExtension (lab ? "lab" : "txt");
                if (! exportText (file, lab))
                    showMessage (u ("Guardar"), u ("No se ha podido escribir ") + file.getFullPathName(), true);
            });
    }

    // =====================================================================================
    void AnalysisComponent::togglePlay()
    {
        if (analysis == nullptr || player.getTrack() == nullptr)
        {
            openDialog();
            return;
        }
        if (player.isPlaying())
            player.pause();
        else
        {
            if (engine.getStudio().getSampleRate() <= 0.0)
            {
                showMessage (u ("Analizar"), u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
                return;
            }
            player.play();
        }
        refreshNowPlaying();
    }

    void AnalysisComponent::seek (double seconds)
    {
        if (player.getTrack() == nullptr)
            return;
        player.seek (juce::jlimit (0.0, player.getTrack()->lengthSeconds(), seconds));
        refreshNowPlaying();
        timeline->repaint();
    }

    bool AnalysisComponent::keyPressed (const juce::KeyPress& key)
    {
        const auto command = keys::find ("analysis", key);
        if (command == "open")           { openDialog(); return true; }
        if (command == "play")           { togglePlay(); return true; }
        if (command == "start")          { seek (0.0); return true; }
        if (command == "back")           { seek (player.getPosition() - 5.0); return true; }
        if (command == "forward")        { seek (player.getPosition() + 5.0); return true; }
        if (command == "transpose.up")   { setTranspose (transpose + 1); return true; }
        if (command == "transpose.down") { setTranspose (transpose - 1); return true; }
        if (command == "sheet")          { showSheet = ! showSheet; refreshAll(); return true; }
        return false;
    }

    // =====================================================================================
    void AnalysisComponent::refreshAll()
    {
        const bool has = analysis != nullptr && ! busy;
        titleLabel.setText (busy ? u ("Analizando...") : has ? songName : u ("Ninguna canción"), juce::dontSendNotification);
        for (auto* b : std::initializer_list<juce::Component*> { &exportButton, &playButton, &backButton, &transposeDown, &transposeUp,
                                                                  &timelineButton, &sheetButton, &zoomIn, &zoomOut, &detailBox })
            b->setEnabled (has);
        const bool hasBeats = has && analysis->beats.size() >= 4;
        for (auto* b : { &halfButton, &doubleButton, &meterButton, &downbeatLeft, &downbeatRight })
            b->setEnabled (hasBeats);
        openButton.setEnabled (! busy);
        transposeValue.setText (transpose == 0 ? juce::String ("0") : (transpose > 0 ? "+" : u ("\xe2\x88\x92")) + juce::String (std::abs (transpose)),
                                juce::dontSendNotification);
        meterButton.setButtonText (has && analysis->meter.beatsPerBar == 3 ? "4/4" : "3/4");
        timelineButton.setToggleState (! showSheet, juce::dontSendNotification);
        sheetButton.setToggleState (showSheet, juce::dontSendNotification);
        ui::setPrimary (timelineButton, ! showSheet);
        ui::setPrimary (sheetButton, showSheet);

        // Cejilla (sobre los acordes transportados)
        juce::String capoText;
        if (has && ! analysis->chords.empty())
        {
            auto chords = analysis->chords;
            for (auto& c : chords)
                c.chord = c.chord.transposed (transpose);
            const auto capo = dsp::suggestCapo (chords);
            if (capo.fret > 0 && capo.easyShare - capo.easyShareWithout >= 0.15)
            {
                // Las posturas más usadas con esa cejilla
                std::map<std::string, double> shapes;
                for (const auto& c : chords)
                    if (! c.chord.none)
                        shapes[dsp::chordName (c.chord.transposed (-capo.fret), naming, false)] += c.duration();
                std::vector<std::pair<std::string, double>> sorted (shapes.begin(), shapes.end());
                std::sort (sorted.begin(), sorted.end(), [] (const auto& x, const auto& y) { return x.second > y.second; });
                juce::StringArray names;
                for (size_t i = 0; i < std::min<size_t> (4, sorted.size()); ++i)
                    names.add (s8 (sorted[i].first));
                capoText << u ("Guitarra: cejilla en el traste ") << capo.fret << u (" y toca ") << names.joinIntoString (", ")
                         << (sorted.size() > 4 ? u ("...") : juce::String());
            }
        }
        capoLabel.setText (capoText, juce::dontSendNotification);

        viewport.setVisible (! showSheet);
        sheetView.setVisible (showSheet);
        timeline->updateSize();
        timeline->repaint();
        refreshCards();
        refreshSheet();
        refreshNowPlaying();
    }

    void AnalysisComponent::refreshCards()
    {
        if (analysis == nullptr)
        {
            for (auto* c : { tempoCard.get(), meterCard.get(), keyCard.get(), tuningCard.get(), loudnessCard.get() })
                c->setTexts (u ("—"), {});
            return;
        }
        const auto& a = *analysis;
        const int speed = speedBox.getSelectedId();
        if (a.bpm > 0.0)
        {
            juce::String detail = confidenceWord (a.tempoConfidence).substring (0, 1).toUpperCase() + confidenceWord (a.tempoConfidence).substring (1);
            if (speed != 100)
                detail << u (" · al ") << speed << " %: " << number (a.bpm * speed / 100.0, 1);
            tempoCard->setTexts (number (a.bpm, 1) + " BPM", detail);
        }
        else
            tempoCard->setTexts (u ("—"), u ("Sin pulso claro"));

        if (a.beats.size() >= 4)
            meterCard->setTexts (juce::String (a.meter.beatsPerBar) + "/4",
                                 u ("Ajusta el «1» con ◀ ▶"));
        else
            meterCard->setTexts (u ("—"), {});

        const auto key = displayKey();
        juce::String keyDetail = u ("o ") + s8 (dsp::keyName (a.key.alternative.transposed (transpose))) + u (" · ") + confidenceWord (a.key.confidence);
        if (transpose != 0)
            keyDetail = u ("Original: ") + s8 (dsp::keyName (a.key.key)) + u (" · ") + keyDetail;
        keyCard->setTexts (s8 (dsp::keyName (key)), keyDetail);

        const int cents = juce::roundToInt (a.tuningCents);
        juce::String tuningDetail = (cents > 0 ? "+" : cents < 0 ? u ("\xe2\x88\x92") : juce::String()) + juce::String (std::abs (cents)) + u (" cents respecto a 440");
        if (std::abs (cents) >= 10)
            tuningDetail << u (" · afina a ") << number (a.referenceA4(), 1) << " Hz";
        tuningCard->setTexts (u ("La4 = ") + number (a.referenceA4(), 1) + " Hz", tuningDetail);

        if (a.integratedLufs > -70.0)
            loudnessCard->setTexts (number (a.integratedLufs, 1) + " LUFS",
                                    u ("Pico real ") + number (a.truePeakDb, 1) + u (" dBTP · LRA ") + number (a.loudnessRangeLu, 1) + " LU");
        else
            loudnessCard->setTexts (u ("—"), u ("Silencio"));
    }

    void AnalysisComponent::refreshSheet()
    {
        if (! showSheet || analysis == nullptr)
            return;
        // Tantos compases por línea como quepan (el archivo exportado siempre lleva 4)
        const auto font = sheetView.getFont();
        const float charWidth = std::max (1.0f, juce::GlyphArrangement::getStringWidth (font, "0000000000") / 10.0f);
        const int columns = static_cast<int> ((static_cast<float> (sheetView.getWidth()) - 30.0f) / charWidth);
        size_t longest = 4;
        for (const auto& c : analysis->chords)
            longest = std::max (longest, dsp::chordName (c.chord.transposed (transpose), naming, useFlats()).size());
        const int barWidth = 2 + static_cast<int> (longest + 2) * std::max (1, analysis->meter.beatsPerBar);
        const int bars = juce::jlimit (1, 8, (columns - 6) / std::max (1, barWidth));
        const auto text = getSheetText (bars);
        if (sheetView.getText() != text)
            sheetView.setText (text, false);
    }

    void AnalysisComponent::refreshNowPlaying()
    {
        const auto* track = player.getTrack();
        const double position = player.getPosition();
        timeLabel.setText (track != nullptr && analysis != nullptr ? formatTime (position) + " / " + formatTime (track->lengthSeconds())
                                                                   : juce::String ("0:00,0 / 0:00,0"),
                           juce::dontSendNotification);
        playButton.setIcon (player.isPlaying() ? ui::Icon::stop : ui::Icon::play);
        playButton.setToggleState (player.isPlaying(), juce::dontSendNotification);

        if (analysis == nullptr)
        {
            nowLabel.setText (u ("—"), juce::dontSendNotification);
            nextLabel.setText ({}, juce::dontSendNotification);
            positionLabel.setText ({}, juce::dontSendNotification);
            return;
        }
        const auto& a = *analysis;
        const auto current = dsp::chordAt (a.chords, position);
        nowLabel.setText (current.none ? u ("—") : displayName (current), juce::dontSendNotification);

        juce::String next;
        for (const auto& span : a.chords)
            if (span.start > position && ! span.chord.none && ! (span.chord == current))
            {
                next = u ("Después: ") + displayName (span.chord) + u (" (en ") + number (span.start - position, 1) + " s)";
                break;
            }
        nextLabel.setText (next, juce::dontSendNotification);

        juce::String where;
        const int i = beatIndexAt (a.beats, position);
        if (i >= 0 && ! a.beats.empty())
        {
            const int m = std::max (1, a.meter.beatsPerBar);
            const int rel = i - a.meter.downbeat;
            if (rel < 0)
                where = u ("Anacrusa");
            else
                where << u ("Compás ") << (rel / m + 1) << u (" · tiempo ") << (rel % m + 1) << juce::String::fromUTF8 (amt::i18n::tr (" de ")) << m;
        }
        positionLabel.setText (where, juce::dontSendNotification);
    }

    void AnalysisComponent::timerCallback()
    {
        if (analysis == nullptr)
        {
            if (playButton.getToggleState())
                refreshNowPlaying();
            return;
        }
        if (player.isPlaying())
        {
            // Seguir la posición
            const int x = static_cast<int> (player.getPosition() * timeline->getPixelsPerSecond());
            const int left = viewport.getViewPositionX();
            const int width = viewport.getWidth();
            if (x < left || x > left + width * 85 / 100)
                viewport.setViewPosition (std::max (0, x - width * 15 / 100), 0);
            timeline->repaint (viewport.getViewArea());
            refreshNowPlaying();
        }
        else if (playButton.getToggleState())
            refreshNowPlaying();
    }

    void AnalysisComponent::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon, title, text);
    }

    // =====================================================================================
    void AnalysisComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().reduced (16, 10).toFloat(), true, 10.0f);
        // Fondo del panel "suena ahora"
        const auto now = nowCaption.getBounds().getUnion (capoLabel.getBounds()).expanded (8, 8).toFloat();
        if (! now.isEmpty())
        {
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (now, 6.0f);
            g.setColour (ui::Colours::outline);
            g.drawRoundedRectangle (now.reduced (0.5f), 6.0f, 1.0f);
        }
    }

    void AnalysisComponent::resized()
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

        // Tarjetas
        auto cards = area.removeFromTop (100);
        const int gap = 10;
        const int cardW = (cards.getWidth() - 4 * gap) / 5;
        for (auto* c : { tempoCard.get(), meterCard.get(), keyCard.get(), tuningCard.get(), loudnessCard.get() })
        {
            c->setBounds (cards.removeFromLeft (cardW));
            cards.removeFromLeft (gap);
        }
        area.removeFromTop (12);

        hintLabel.setBounds (area.removeFromBottom (20));
        area.removeFromBottom (6);

        // Controles (dos filas)
        auto row2 = area.removeFromBottom (30);
        area.removeFromBottom (8);
        auto row1 = area.removeFromBottom (36);
        area.removeFromBottom (10);

        auto place = [] (juce::Rectangle<int>& r, juce::Component& c, int w, int after = 6) { c.setBounds (r.removeFromLeft (w)); r.removeFromLeft (after); };
        place (row1, backButton, 40);
        place (row1, playButton, 56, 16);
        place (row1, speedCaption, 70, 2);
        place (row1, speedBox, 90, 18);
        place (row1, transposeCaption, 86, 2);
        place (row1, transposeDown, 34, 2);
        place (row1, transposeValue, 42, 2);
        place (row1, transposeUp, 34, 12);
        place (row1, audioFollowsToggle, std::min (230, std::max (0, row1.getWidth() / 2)), 6);
        place (row1, to440Toggle, std::min (160, std::max (0, row1.getWidth())), 0);

        zoomIn.setBounds (row2.removeFromRight (34));
        row2.removeFromRight (4);
        zoomOut.setBounds (row2.removeFromRight (34));
        row2.removeFromRight (12);
        sheetButton.setBounds (row2.removeFromRight (140));
        row2.removeFromRight (4);
        timelineButton.setBounds (row2.removeFromRight (140));
        row2.removeFromRight (16);
        place (row2, detailCaption, 62, 2);
        place (row2, detailBox, juce::jlimit (120, 250, row2.getWidth() - 186), 14);
        place (row2, namingCaption, 70, 2);
        place (row2, namingBox, 100, 14);

        // Panel "suena ahora" a la derecha de la línea de tiempo
        auto now = area.removeFromRight (std::min (240, area.getWidth() / 4)).reduced (8, 8);
        area.removeFromRight (10);
        nowCaption.setBounds (now.removeFromTop (20));
        capoLabel.setBounds (now.removeFromBottom (36));
        now.removeFromBottom (4);
        positionLabel.setBounds (now.removeFromBottom (20));
        nextLabel.setBounds (now.removeFromBottom (24));
        nowLabel.setBounds (now);

        viewport.setBounds (area);
        sheetView.setBounds (area);
        timeline->updateSize();
        repaint();
    }
}
