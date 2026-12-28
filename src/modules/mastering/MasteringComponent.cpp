#include "modules/mastering/MasteringComponent.h"
#include "keys/Shortcuts.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "media/AudioFileWriter.h"
#include "practice/TrackLoader.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    namespace ms = dsp::mastering;

    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        namespace Keys
        {
            constexpr const char* state = "mastering.state";
            constexpr const char* folder = "mastering.folder";
            constexpr const char* match = "mastering.matchLoudness";
            constexpr const char* advanced = "mastering.advanced";
            constexpr const char* advancedMode = "mastering.advancedMode";
        }

        enum ControlId { highPass, low, lowMid, presence, air, match, multiband, glue, warmth, width, monoBass, clip, numControls };

        struct ControlInfo { const char* name; double min, max, step; const char* suffix; const char* help; };
        const ControlInfo controlInfo[numControls] = {
            { "Paso alto", 0.0, 120.0, 1.0, " Hz", "Quita subgraves que no se oyen pero gastan volumen (0 = apagado). 25-40 Hz para música, 70-90 Hz para voz." },
            { "Graves", -6.0, 6.0, 0.1, " dB", "Estantería de graves a 90 Hz: cuerpo del bombo y del bajo." },
            { "Barro", -6.0, 6.0, 0.1, " dB", "Medios-graves (300 Hz). Bajarlo un poco limpia mezclas turbias." },
            { "Presencia", -6.0, 6.0, 0.1, " dB", "3 kHz: voz y guitarras al frente. Con cuidado: de más, cansa." },
            { "Aire", -6.0, 6.0, 0.1, " dB", "Estantería de agudos a 12 kHz: brillo y sensación de espacio." },
            { "Igualar", 0.0, 100.0, 1.0, " %", "Cuánto se acerca el tono al de la canción de referencia (curva de ±6 dB como mucho, sin cambiar el volumen)." },
            { "Multibanda", 0.0, 100.0, 1.0, " %", "Compresión por bandas (graves, medios y agudos): controla lo que sobresale en cada zona sin tocar el resto." },
            { "Pegamento", 0.0, 100.0, 1.0, " %", "Compresor de bus lento: une la mezcla y le da pegada." },
            { "Calidez", 0.0, 100.0, 1.0, " %", "Saturación suave tipo cinta (con sobremuestreo x4): redondea los picos y añade armónicos." },
            { "Anchura", 0.0, 200.0, 1.0, " %", "Imagen estéreo: 100 % = igual, menos = más estrecha, más = más ancha. Pasarse da problemas en mono." },
            { "Graves mono", 0.0, 200.0, 5.0, " Hz", "Por debajo de esta frecuencia los graves van al centro: más pegada y sin problemas en vinilo o altavoces mono (0 = apagado)." },
            { "Recorte", 0.0, 12.0, 0.1, " dB", "Recorta la punta de los golpes antes del limitador (hasta tantos dB): un máster fuerte sin que el limitador aplaste toda la mezcla. De 3 a 6 dB suele bastar; con más, se oye." },
        };

        double ceilingFor (int id) { return id == 2 ? -2.0 : id == 3 ? -0.5 : -1.0; }

        juce::String number (double v, int decimals)
        {
            return juce::String (v, decimals).replaceCharacter ('.', ',');
        }

        juce::String dbText (double v, const char* unit)
        {
            if (v <= -99.0)
                return u ("—");
            return number (v, 1) + " " + u (unit);
        }

        juce::File defaultFolder()
        {
            auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Masterizados");
            f.createDirectory();
            return f;
        }

        std::vector<float> peaksOf (const juce::AudioBuffer<float>& b, int bin)
        {
            std::vector<float> peaks;
            for (int start = 0; start < b.getNumSamples(); start += bin)
            {
                float p = 0.0f;
                const int n = std::min (bin, b.getNumSamples() - start);
                for (int c = 0; c < b.getNumChannels(); ++c)
                    p = std::max (p, b.getMagnitude (c, start, n));
                peaks.push_back (std::min (1.0f, p));
            }
            return peaks;
        }

        juce::File uniqueFile (const juce::File& folder, const juce::String& base, const juce::String& extension)
        {
            auto f = folder.getChildFile (juce::File::createLegalFileName (base + extension));
            for (int i = 2; f.exists() && i < 1000; ++i)
                f = folder.getChildFile (juce::File::createLegalFileName (base + " " + juce::String (i) + extension));
            return f;
        }

        constexpr int peakBin = 512;
    }

    std::vector<float> peaksOfForTest (const juce::AudioBuffer<float>& audio)
    {
        return peaksOf (audio, peakBin);
    }

    // =====================================================================================
    /** Hilo que masteriza con los últimos ajustes pedidos (cancela lo anterior si llega algo nuevo). */
    class MasteringComponent::Renderer final : private juce::Thread
    {
    public:
        struct Job
        {
            int generation = 0;
            std::shared_ptr<const juce::AudioBuffer<float>> audio;
            double sampleRate = 44100.0;
            ms::Settings settings;
            std::vector<double> matchDb;
        };
        using Done = std::function<void (int, std::shared_ptr<juce::AudioBuffer<float>>, ms::Report, std::vector<float>)>;

        Renderer (std::atomic<double>& p, Done d) : juce::Thread ("Masterizar"), progress (p), done (std::move (d)) {}
        ~Renderer() override { stopThread (10000); }

        void request (Job job)
        {
            {
                const juce::ScopedLock sl (lock);
                pending = std::make_unique<Job> (std::move (job));
                latest = pending->generation;
            }
            if (! isThreadRunning())
                startThread();
            notify();
        }

    private:
        void run() override
        {
            while (! threadShouldExit())
            {
                std::unique_ptr<Job> job;
                {
                    const juce::ScopedLock sl (lock);
                    job = std::move (pending);
                }
                if (job == nullptr)
                {
                    wait (-1);
                    continue;
                }
                const auto& in = *job->audio;
                std::vector<const float*> ch;
                for (int c = 0; c < in.getNumChannels(); ++c)
                    ch.push_back (in.getReadPointer (c));
                std::vector<std::vector<float>> out;
                ms::Report rep;
                const int gen = job->generation;
                const bool ok = ms::process (ch.data(), static_cast<int> (ch.size()), static_cast<std::size_t> (in.getNumSamples()),
                                             job->sampleRate, job->settings, job->matchDb.empty() ? nullptr : &job->matchDb, out, &rep,
                                             [this, gen] (double p)
                                             {
                                                 progress.store (p);
                                                 const juce::ScopedLock sl (lock);
                                                 return ! threadShouldExit() && latest == gen;
                                             });
                if (! ok || threadShouldExit())
                    continue;
                auto result = std::make_shared<juce::AudioBuffer<float>> (static_cast<int> (out.size()), in.getNumSamples());
                for (size_t c = 0; c < out.size(); ++c)
                    result->copyFrom (static_cast<int> (c), 0, out[c].data(), in.getNumSamples());
                auto peaks = peaksOf (*result, peakBin);
                done (gen, std::move (result), rep, std::move (peaks));
            }
        }

        std::atomic<double>& progress;
        Done done;
        juce::CriticalSection lock;
        std::unique_ptr<Job> pending;
        int latest = 0;
    };

    // =====================================================================================
    /** Forma de onda: original (contorno) y masterizada (relleno), con la posición. */
    class MasteringComponent::Waveform final : public juce::Component
    {
    public:
        explicit Waveform (MasteringComponent& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            const auto area = getLocalBounds().toFloat();
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (area, 6.0f);
            if (owner.original == nullptr)
            {
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (15.0f));
                g.drawFittedText (owner.loading ? u ("Abriendo...") : u ("Abre una mezcla o arrástrala aquí (WAV, FLAC, MP3, M4A...)"),
                                  getLocalBounds().reduced (12), juce::Justification::centred, 2);
                return;
            }
            const double length = owner.original->getNumSamples() / owner.sampleRate;
            const float mid = area.getCentreY(), h = area.getHeight() * 0.46f;
            const int w = getWidth();
            auto draw = [&] (const std::vector<float>& peaks, juce::Colour colour, bool outline)
            {
                if (peaks.empty())
                    return;
                const double perPixel = static_cast<double> (peaks.size()) / std::max (1, w);
                juce::Path p;
                for (int x = 0; x < w; ++x)
                {
                    const auto from = static_cast<size_t> (x * perPixel);
                    const auto to = std::min (peaks.size(), static_cast<size_t> ((x + 1) * perPixel) + 1);
                    float peak = 0.0f;
                    for (size_t b = from; b < to; ++b)
                        peak = std::max (peak, peaks[b]);
                    if (outline)
                    {
                        if (x == 0) p.startNewSubPath (0.0f, mid - peak * h);
                        else p.lineTo (static_cast<float> (x), mid - peak * h);
                    }
                    else
                    {
                        g.setColour (colour);
                        g.fillRect (static_cast<float> (x), mid - peak * h, 1.0f, std::max (1.0f, peak * h * 2.0f));
                    }
                }
                if (outline)
                {
                    g.setColour (colour);
                    g.strokePath (p, juce::PathStrokeType (1.2f));
                    p.applyTransform (juce::AffineTransform::verticalFlip (mid * 2.0f));
                    g.strokePath (p, juce::PathStrokeType (1.2f));
                }
            };
            const bool listeningProcessed = owner.player.isListeningProcessed() && owner.processed != nullptr;
            draw (owner.processedPeaks, (listeningProcessed ? ui::Colours::amber : ui::Colours::brassDark).withAlpha (0.85f), false);
            draw (owner.originalPeaks, listeningProcessed ? ui::Colours::textDim : ui::Colours::verdigris, true);
            // Techo
            if (owner.processed != nullptr)
            {
                const auto ceilingGain = static_cast<float> (std::pow (10.0, owner.currentSettings().ceilingDbTp / 20.0));
                g.setColour (ui::Colours::bad.withAlpha (0.5f));
                g.drawHorizontalLine (static_cast<int> (mid - ceilingGain * h), 0.0f, static_cast<float> (w));
                g.drawHorizontalLine (static_cast<int> (mid + ceilingGain * h), 0.0f, static_cast<float> (w));
            }
            const float x = static_cast<float> (owner.player.getPosition() / std::max (0.001, length) * w);
            g.setColour (ui::Colours::text);
            g.fillRect (x - 1.0f, 0.0f, 2.0f, area.getHeight());
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (owner.original == nullptr)
                return;
            const double length = owner.original->getNumSamples() / owner.sampleRate;
            owner.player.seek (juce::jlimit (0.0, length, e.position.x / std::max (1, getWidth()) * length));
            repaint();
        }

    private:
        MasteringComponent& owner;
    };

    // =====================================================================================
    /** Antes y después: sonoridad, pico real, rango, PLR y lo que hace el limitador. */
    class MasteringComponent::ReportPanel final : public juce::Component
    {
    public:
        explicit ReportPanel (MasteringComponent& o) : owner (o) {}

        void paint (juce::Graphics& g) override
        {
            const auto area = getLocalBounds().toFloat();
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (area, 6.0f);
            g.setColour (ui::Colours::outline);
            g.drawRoundedRectangle (area.reduced (0.5f), 6.0f, 1.0f);

            auto r = getLocalBounds().reduced (12, 8);
            const int nameW = r.getWidth() < 300 ? 76 : 110;
            const int col = (r.getWidth() - nameW) / 2;
            auto header = r.removeFromTop (18);
            g.setFont (ui::makeFont (11.5f, true));
            g.setColour (ui::Colours::textDim);
            header.removeFromLeft (nameW);
            g.drawText (u ("ANTES"), header.removeFromLeft (col), juce::Justification::centredRight);
            g.drawText (u ("DESPUÉS"), header, juce::Justification::centredRight);

            const auto& rep = owner.report;
            const bool has = owner.processed != nullptr;
            struct Row { const char* name; juce::String before, after; };
            const Row rows[] = {
                { "Sonoridad", dbText (rep.inLufs, "LUFS"), has ? dbText (rep.outLufs, "LUFS") : u ("—") },
                { "Pico real", dbText (rep.inTruePeak, "dBTP"), has ? dbText (rep.outTruePeak, "dBTP") : u ("—") },
                { "Rango (LRA)", number (rep.inRange, 1) + " LU", has ? number (rep.outRange, 1) + " LU" : u ("—") },
                { "PLR", rep.inLufs > -99.0 ? number (rep.inTruePeak - rep.inLufs, 1) + " dB" : u ("—"),
                  has ? number (rep.outTruePeak - rep.outLufs, 1) + " dB" : u ("—") },
            };
            for (const auto& row : rows)
            {
                auto line = r.removeFromTop (24);
                g.setFont (ui::makeFont (13.0f));
                g.setColour (ui::Colours::textDim);
                g.drawFittedText (u (row.name), line.removeFromLeft (nameW), juce::Justification::centredLeft, 1, 0.7f);
                g.setColour (ui::Colours::text);
                g.setFont (ui::displayFont (col < 110 ? 14.0f : 17.0f));
                g.drawFittedText (row.before, line.removeFromLeft (col), juce::Justification::centredRight, 1, 0.6f);
                g.setColour (ui::Colours::amber);
                g.drawFittedText (row.after, line, juce::Justification::centredRight, 1, 0.6f);
            }
            r.removeFromTop (6);
            g.setFont (ui::makeFont (12.5f));
            g.setColour (ui::Colours::textDim);
            if (has)
                g.drawFittedText (u ("Limitador: ") + number (rep.limiterMaxDb, 1) + u (" dB como mucho, ") + number (rep.limiterAverageDb, 1)
                                      + u (" dB de media · Pegamento: ") + number (rep.glueMaxDb, 1) + u (" dB · Ganancia: ")
                                      + (rep.gainDb >= 0.0 ? "+" : "") + number (rep.gainDb, 1) + " dB"
                                      + (rep.clipMaxDb > 0.0 ? u (" · Recorte: ") + number (rep.clipMaxDb, 1) + " dB" : juce::String()),
                                  r, juce::Justification::topLeft, 2, 0.8f);
        }

    private:
        MasteringComponent& owner;
    };

    // =====================================================================================
    /** Trabajo con ventana de progreso: abrir una canción (y su espectro), exportar o un lote. */
    class MasteringComponent::FileJob final : public juce::ThreadWithProgressWindow
    {
    public:
        FileJob (const juce::String& title, std::function<juce::String (FileJob&)> w, std::function<void (juce::String, bool)> d)
            : juce::ThreadWithProgressWindow (title, true, true), work (std::move (w)), done (std::move (d)) {}

        void run() override { result = work (*this); }
        void threadComplete (bool cancelled) override
        {
            if (done)
                done (result, cancelled);
            delete this;
        }
        bool keepGoing (double p)
        {
            setProgress (p);
            return ! threadShouldExit();
        }
        void status (const juce::String& s) { setStatusMessage (s); }

    private:
        std::function<juce::String (FileJob&)> work;
        std::function<void (juce::String, bool)> done;
        juce::String result;
    };

    // =====================================================================================
    juce::String MasteringComponent::extensionFor (Format format)
    {
        return media::extensionFor (format);
    }

    juce::String MasteringComponent::renderToFile (const juce::AudioBuffer<float>& source, double sr, const ms::Settings& s,
                                                   const std::vector<double>* matchCurveDb, const juce::File& output, Format format,
                                                   ms::Report* rep, const std::function<bool (double)>& progress,
                                                   const juce::File& ffmpegFolder)
    {
        std::vector<const float*> ch;
        for (int c = 0; c < source.getNumChannels(); ++c)
            ch.push_back (source.getReadPointer (c));
        std::vector<std::vector<float>> out;
        if (! ms::process (ch.data(), static_cast<int> (ch.size()), static_cast<std::size_t> (source.getNumSamples()), sr, s,
                           matchCurveDb, out, rep, [&progress] (double p) { return ! progress || progress (0.85 * p); }))
            return u ("Cancelado.");
        juce::String notice;
        auto error = media::writeAudioFile (std::move (out), sr, output, format,
                                            [&progress] (double p) { return ! progress || progress (0.85 + 0.15 * p); }, &notice, ffmpegFolder);
        return error.isNotEmpty() ? error : notice;
    }

    // =====================================================================================
    MasteringComponent::MasteringComponent (AudioEngine& e, juce::PropertiesFile& s, Place p)
        : engine (e), place (p), player (p != Place::page ? e.getStudioMasteringPlayer() : e.getMasteringPlayer()), settings (s)
    {
        setWantsKeyboardFocus (true);
        std::weak_ptr<bool> weak = alive;
        renderer = std::make_unique<Renderer> (renderProgress,
            [this, weak] (int gen, std::shared_ptr<juce::AudioBuffer<float>> result, ms::Report rep, std::vector<float> peaks)
            {
                juce::MessageManager::callAsync ([this, weak, gen, result, rep, peaks]
                {
                    if (weak.lock() != nullptr)
                        renderFinished (gen, result, rep, peaks);
                });
            });

        waveform = std::make_unique<Waveform> (*this);
        reportPanel = std::make_unique<ReportPanel> (*this);
        addAndMakeVisible (*waveform);
        addAndMakeVisible (*reportPanel);

        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        timeLabel.setFont (ui::displayFont (22.0f));
        timeLabel.setColour (juce::Label::textColourId, ui::Colours::amber);
        timeLabel.setJustificationType (juce::Justification::centredRight);
        statusLabel.setFont (ui::makeFont (13.0f));
        statusLabel.setColour (juce::Label::textColourId, ui::Colours::verdigris);
        warningsLabel.setFont (ui::makeFont (12.5f));
        warningsLabel.setColour (juce::Label::textColourId, ui::Colours::warning);
        warningsLabel.setJustificationType (juce::Justification::topLeft);
        hintLabel.setFont (ui::makeFont (13.0f));
        hintLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        keyTexts.watch ([this]
        {
            const auto& all = keys::shortcuts();
            openButton.setTooltip (all.withKey (u ("Abrir una mezcla (Ctrl+O)"), "mastering", "open"));
            playButton.setTooltip (all.withKey (u ("Reproducir / pausa (Espacio)"), "mastering", "play"));
            originalButton.setTooltip (all.withKey (u ("Escuchar la mezcla tal cual (A)"), "mastering", "compare"));
            masteredButton.setTooltip (all.withKey (u ("Escuchar el resultado (A)"), "mastering", "compare"));
            hintLabel.setText (keys::shortcuts().fill ("mastering", u ("{play}: reproducir · {compare}: original / masterizada · {back} {forward}: 5 s · los cambios se aplican solos en unos segundos")), juce::dontSendNotification);
        });
        referenceLabel.setFont (ui::makeFont (13.0f));
        referenceLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        referenceLabel.setMinimumHorizontalScale (0.7f);
        for (auto* l : { &titleLabel, &timeLabel, &statusLabel, &warningsLabel, &hintLabel, &referenceLabel })
            addAndMakeVisible (*l);

        ui::styleCaption (presetCaption, u ("Estilo"));
        ui::styleCaption (targetCaption, u ("Volumen final"));
        ui::styleCaption (ceilingCaption, u ("Techo"));
        ui::styleSectionHeader (cleanHeader, u ("LIMPIEZA Y TONO"));
        ui::styleSectionHeader (matchHeader, u ("IGUALAR A UNA REFERENCIA"));
        ui::styleSectionHeader (dynamicsHeader, u ("DINÁMICA Y COLOR"));
        ui::styleSectionHeader (stereoHeader, u ("ESTÉREO"));
        for (auto* l : { &presetCaption, &targetCaption, &ceilingCaption, &cleanHeader, &matchHeader, &dynamicsHeader, &stereoHeader })
            addAndMakeVisible (*l);

        const auto& presets = ms::presets();
        for (size_t i = 0; i < presets.size(); ++i)
            presetBox.addItem (u (presets[i].name), static_cast<int> (i) + 1);
        presetBox.addItem (u ("Personalizado"), 100);
        presetBox.onChange = [this]
        {
            if (presetBox.getSelectedId() > 0 && presetBox.getSelectedId() < 100)
                applyPreset (presetBox.getSelectedId() - 1);
        };
        const auto& targets = ms::loudnessTargets();
        for (size_t i = 0; i < targets.size(); ++i)
            targetBox.addItem (u (targets[i].name), static_cast<int> (i) + 1);
        targetBox.addItem (u ("Sin cambiar el volumen (solo el techo)"), 50);
        targetBox.onChange = [this] { scheduleRender(); };
        ceilingBox.addItem (u ("-1 dBTP (recomendado)"), 1);
        ceilingBox.addItem (u ("-2 dBTP (MP3/AAC de poca calidad)"), 2);
        ceilingBox.addItem (u ("-0,5 dBTP"), 3);
        ceilingBox.onChange = [this] { scheduleRender(); };
        for (auto* b : { &presetBox, &targetBox, &ceilingBox })
            addAndMakeVisible (*b);

        for (int i = 0; i < numControls; ++i)
        {
            auto c = std::make_unique<Control>();
            const auto& info = controlInfo[i];
            c->slider.setSliderStyle (juce::Slider::LinearHorizontal);
            c->slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
            c->slider.setRange (info.min, info.max, info.step);
            c->slider.setTextValueSuffix (u (info.suffix));
            c->slider.onValueChange = [this]
            {
                presetBox.setSelectedId (100, juce::dontSendNotification);
                scheduleRender();
            };
            ui::styleCaption (c->caption, u (info.name));
            ui::setHelp (c->slider, u (info.name) + "\n" + u (info.help));
            addAndMakeVisible (c->slider);
            addAndMakeVisible (c->caption);
            controls.push_back (std::move (c));
        }
        controls[width]->slider.setDoubleClickReturnValue (true, 100.0);
        for (int id : { low, lowMid, presence, air })
            controls[static_cast<size_t> (id)]->slider.setDoubleClickReturnValue (true, 0.0);

        struct Tool { juce::Button* b; const char* text; const char* tip; std::function<void()> action; };
        const std::vector<Tool> tools = {
            { &openButton, nullptr, "Abrir una mezcla (Ctrl+O)", [this] { openDialog(); } },
            { &exportButton, nullptr, "Exportar la canción masterizada (WAV, FLAC o MP3)", [this] { showExportMenu (false); } },
            { &batchButton, "Lote...", "Masterizar varias canciones con estos ajustes (cada una llega a la sonoridad pedida)", [this] { showExportMenu (true); } },
            { &playButton, nullptr, "Reproducir / pausa (Espacio)", [this] { togglePlay(); } },
            { &backButton, nullptr, "Al principio", [this] { player.seek (0.0); waveform->repaint(); } },
            { &referenceButton, "Referencia...", "Elegir una canción que suene como quieres: se iguala el tono (no el volumen)", [this] { chooseReference(); } },
            { &referenceClear, "Quitar", "Dejar de igualar a la referencia", [this] { clearReference(); } },
            { &originalButton, "Original", "Escuchar la mezcla tal cual (A)", [this] { setListenProcessed (false); } },
            { &masteredButton, "Masterizada", "Escuchar el resultado (A)", [this] { setListenProcessed (true); } },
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
        matchToggle.setButtonText (u ("Igualar volumen al comparar"));
        matchToggle.setTooltip (u ("Original y masterizada suenan igual de fuerte: así se compara el sonido y no el volumen (lo más fuerte siempre parece mejor)"));
        matchToggle.setWantsKeyboardFocus (false);
        matchToggle.onClick = [this] { player.setMatchLoudness (matchToggle.getToggleState()); };
        addAndMakeVisible (matchToggle);

        ui::setHelp (presetBox, u ("Estilo\nAjustes de partida para cada tipo de música. Después puedes mover cualquier mando."));
        ui::setHelp (targetBox, u ("Volumen final\nSonoridad integrada a la que se lleva la canción. Las plataformas suelen bajar lo que pase de unos -14 LUFS, así que más fuerte no siempre suena más fuerte."));
        ui::setHelp (ceilingBox, u ("Techo\nPico real máximo (medido entre muestras, como BS.1770). -1 dBTP evita distorsión al pasar a MP3 o AAC."));
        ui::setHelp (*reportPanel, u ("Antes y después\nSonoridad integrada, pico real, rango de sonoridad (LRA) y PLR (pico menos sonoridad: cuánto espacio les queda a los golpes)."));
        ui::setHelp (*waveform, u ("Forma de onda\nContorno: la original. Relleno: la masterizada. Líneas rojas: el techo. Clic para ir a ese punto."));

        advancedPanel = std::make_unique<MasteringAdvancedPanel>();
        advancedPanel->onChange = [this] { scheduleRender(); };
        advancedPanel->onCopyFromSimple = [this] { copyFromSimple(); };
        advancedPanel->onSavePreset = [this] { saveAdvancedPreset(); };
        advancedPanel->onLoadPreset = [this] { loadAdvancedPreset(); };
        advancedView.setViewedComponent (advancedPanel.get(), false);
        advancedView.setScrollBarsShown (true, false);
        addChildComponent (advancedView);
        modeButton.setButtonText (u ("Avanzado"));
        modeButton.setTooltip (u ("Panel avanzado: ecualizador paramétrico, multibanda con cruces, umbrales y tiempos, compresor de bus, saturación, imagen por bandas y limitador exacto"));
        modeButton.setWantsKeyboardFocus (false);
        modeButton.onClick = [this] { setAdvancedMode (! advancedMode); };
        addAndMakeVisible (modeButton);
        ui::setHelp (modeButton, u ("Modo avanzado\nPara quien sabe de masterización: cada etapa con todos sus parámetros. «Partir del modo sencillo» copia lo que hace el modo sencillo, con los umbrales que calculó para esta canción."));

        applyButton.setWantsKeyboardFocus (false);
        applyButton.onClick = [this]
        {
            if (processed != nullptr && ! rendering && ! stale && onApply)
            {
                player.pause();
                const bool measured = report.inLufs > -70.0 && report.outLufs > -70.0;
                onApply (processed, keepLevelToggle.getToggleState() && measured ? report.inLufs - report.outLufs : 0.0);
            }
        };
        keepLevelToggle.setButtonText (u ("Con el volumen que tenía"));
        keepLevelToggle.setTooltip (u ("Masterizar sube el volumen. Con esto, la pista sigue igual de fuerte que antes y no se descoloca en la mezcla"));
        keepLevelToggle.setToggleState (true, juce::dontSendNotification);
        keepLevelToggle.setWantsKeyboardFocus (false);
        addChildComponent (applyButton);
        addChildComponent (keepLevelToggle);
        if (place != Place::page)
        {
            openButton.setVisible (false);
            batchButton.setVisible (false);
        }

        loadState();
        player.setMatchLoudness (matchToggle.getToggleState());
        player.setListenProcessed (true);
        refreshAll();
        startTimerHz (20);
    }

    MasteringComponent::~MasteringComponent()
    {
        *alive = false;
        stopTimer();
        player.pause();
        renderer.reset();
        player.setMaterial (nullptr).reset();
    }

    void MasteringComponent::saveOnExit()
    {
        saveState();
    }

    void MasteringComponent::saveState()
    {
        const auto s = currentSettings();
        auto* obj = new juce::DynamicObject();
        obj->setProperty ("preset", presetBox.getSelectedId());
        obj->setProperty ("target", targetBox.getSelectedId());
        obj->setProperty ("ceiling", ceilingBox.getSelectedId());
        const double values[numControls] = { s.highPassHz, s.lowDb, s.lowMidDb, s.presenceDb, s.airDb, s.matchAmount * 100.0,
                                             s.multiband * 100.0, s.glue * 100.0, s.warmth * 100.0, s.width * 100.0, s.monoBassHz, s.clipDb };
        juce::Array<juce::var> list;
        for (double v : values)
            list.add (v);
        obj->setProperty ("controls", list);
        settings.setValue (key (Keys::state), juce::JSON::toString (juce::var (obj), true));
        settings.setValue (key (Keys::match), matchToggle.getToggleState());
        settings.setValue (key (Keys::advanced), juce::JSON::toString (MasteringAdvancedPanel::toVar (advancedPanel->getAdvanced(), advancedPanel->getNormalize(),
                                                                                           advancedPanel->getTargetLufs(), advancedPanel->getCeiling()), true));
        settings.setValue (key (Keys::advancedMode), advancedMode);
    }

    void MasteringComponent::loadState()
    {
        {
            ms::Advanced a;
            bool normalize = true;
            double target = -14.0, ceiling = -1.0;
            if (MasteringAdvancedPanel::fromVar (juce::JSON::parse (settings.getValue (key (Keys::advanced))), a, normalize, target, ceiling))
            {
                advancedPanel->setAdvanced (a);
                advancedPanel->setLoudness (normalize, target, ceiling);
            }
        }
        matchToggle.setToggleState (settings.getBoolValue (key (Keys::match), true), juce::dontSendNotification);
        const auto state = juce::JSON::parse (settings.getValue (key (Keys::state)));
        if (auto* list = state["controls"].getArray(); list != nullptr && (list->size() == numControls || list->size() == clip))     // sin «Recorte»: guardado con una versión anterior
        {
            for (int i = 0; i < list->size(); ++i)
                controls[static_cast<size_t> (i)]->slider.setValue (static_cast<double> ((*list)[i]), juce::dontSendNotification);
            presetBox.setSelectedId (static_cast<int> (state["preset"]) > 0 ? static_cast<int> (state["preset"]) : 100, juce::dontSendNotification);
            const int target = static_cast<int> (state["target"]);
            targetBox.setSelectedId (targetBox.indexOfItemId (target) >= 0 ? target : 1, juce::dontSendNotification);
            const int ceiling = static_cast<int> (state["ceiling"]);
            ceilingBox.setSelectedId (ceiling >= 1 && ceiling <= 3 ? ceiling : 1, juce::dontSendNotification);
        }
        else
        {
            ceilingBox.setSelectedId (1, juce::dontSendNotification);
            applyPreset (1);   // Pop / rock
        }
        if (settings.getBoolValue (key (Keys::advancedMode), false))
            setAdvancedMode (true);
    }

    // =====================================================================================
    ms::Settings MasteringComponent::currentSettings() const
    {
        auto v = [this] (int id) { return controls[static_cast<size_t> (id)]->slider.getValue(); };
        ms::Settings s;
        s.highPassHz = v (highPass);
        s.lowDb = v (low);
        s.lowMidDb = v (lowMid);
        s.presenceDb = v (presence);
        s.airDb = v (air);
        s.matchAmount = matchDb.empty() ? 0.0 : v (match) / 100.0;
        s.multiband = v (multiband) / 100.0;
        s.glue = v (glue) / 100.0;
        s.warmth = v (warmth) / 100.0;
        s.width = v (width) / 100.0;
        s.monoBassHz = v (monoBass);
        s.clipDb = v (clip);
        const int target = targetBox.getSelectedId();
        s.normalize = target != 50;
        const auto& targets = ms::loudnessTargets();
        if (target >= 1 && target <= static_cast<int> (targets.size()))
            s.targetLufs = targets[static_cast<size_t> (target - 1)].lufs;
        s.ceilingDbTp = ceilingFor (ceilingBox.getSelectedId());
        if (advancedMode && advancedPanel != nullptr)
        {
            s.advanced = advancedPanel->getAdvanced();
            s.normalize = advancedPanel->getNormalize();
            s.targetLufs = advancedPanel->getTargetLufs();
            s.ceilingDbTp = advancedPanel->getCeiling();
        }
        return s;
    }

    void MasteringComponent::setAdvancedMode (bool shouldBeAdvanced)
    {
        if (advancedMode == shouldBeAdvanced)
            return;
        if (shouldBeAdvanced && ! settings.containsKey (key (Keys::advanced)) && ! hasSimpleEffective)
        {
            // Primera vez: parte de lo que hace el modo sencillo
            const auto s = currentSettings();
            advancedPanel->setAdvanced (ms::advancedFromSimple (s));
            advancedPanel->setLoudness (s.normalize, s.targetLufs, s.ceilingDbTp);
        }
        advancedMode = shouldBeAdvanced;
        modeButton.setButtonText (advancedMode ? u ("Sencillo") : u ("Avanzado"));
        ui::setPrimary (modeButton, advancedMode);
        resized();
        refreshAll();
        scheduleRender();
    }

    void MasteringComponent::copyFromSimple()
    {
        auto simple = currentSettings();
        simple.advanced.enabled = false;
        if (advancedMode)
        {
            // Los mandos sencillos siguen ahí aunque estén ocultos
            simple.advanced = {};
        }
        const auto a = hasSimpleEffective ? lastSimpleEffective : ms::advancedFromSimple (simple);
        advancedPanel->setAdvanced (a);
        const int targetId = targetBox.getSelectedId();
        const auto& targets = ms::loudnessTargets();
        const double target = targetId >= 1 && targetId <= static_cast<int> (targets.size()) ? targets[static_cast<size_t> (targetId - 1)].lufs : -14.0;
        advancedPanel->setLoudness (targetId != 50, target, ceilingFor (ceilingBox.getSelectedId()));
        scheduleRender();
    }

    void MasteringComponent::saveAdvancedPreset()
    {
        auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile (u ("Presets de máster"));
        folder.createDirectory();
        chooser = std::make_unique<juce::FileChooser> (u ("Guardar preset de máster"), folder.getChildFile (u ("Mi máster.amtmaster")), "*.amtmaster");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() == nullptr || fc.getResult() == juce::File())
                    return;
                const auto file = fc.getResult().withFileExtension ("amtmaster");
                const auto json = juce::JSON::toString (MasteringAdvancedPanel::toVar (advancedPanel->getAdvanced(), advancedPanel->getNormalize(),
                                                                                       advancedPanel->getTargetLufs(), advancedPanel->getCeiling()));
                if (! file.replaceWithText (json))
                    showMessage (u ("Preset"), u ("No se puede escribir ") + file.getFullPathName(), true);
            });
    }

    void MasteringComponent::loadAdvancedPreset()
    {
        auto folder = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile (u ("Presets de máster"));
        chooser = std::make_unique<juce::FileChooser> (u ("Cargar preset de máster"), folder, "*.amtmaster");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() == nullptr || fc.getResult() == juce::File())
                    return;
                ms::Advanced a;
                bool normalize = true;
                double target = -14.0, ceiling = -1.0;
                // Los presets son JSON pequeños: se rechaza cualquier archivo grande o que no sea nuestro
                if (fc.getResult().getSize() > 64 * 1024
                    || ! MasteringAdvancedPanel::fromVar (juce::JSON::parse (fc.getResult().loadFileAsString()), a, normalize, target, ceiling))
                {
                    showMessage (u ("Preset"), u ("No es un preset de máster de AudioMasterTool."), true);
                    return;
                }
                advancedPanel->setAdvanced (a);
                advancedPanel->setLoudness (normalize, target, ceiling);
                scheduleRender();
            });
    }

    void MasteringComponent::applySettings (const ms::Settings& s)
    {
        const double values[numControls] = { s.highPassHz, s.lowDb, s.lowMidDb, s.presenceDb, s.airDb,
                                             controls[match]->slider.getValue(), s.multiband * 100.0, s.glue * 100.0,
                                             s.warmth * 100.0, s.width * 100.0, s.monoBassHz, s.clipDb };
        for (int i = 0; i < numControls; ++i)
            controls[static_cast<size_t> (i)]->slider.setValue (values[i], juce::dontSendNotification);
        int targetId = s.normalize ? 1 : 50;
        const auto& targets = ms::loudnessTargets();
        for (size_t i = 0; i < targets.size(); ++i)
            if (s.normalize && std::abs (targets[i].lufs - s.targetLufs) < 0.01)
                targetId = static_cast<int> (i) + 1;
        targetBox.setSelectedId (targetId, juce::dontSendNotification);
        ceilingBox.setSelectedId (s.ceilingDbTp <= -1.5 ? 2 : s.ceilingDbTp > -0.75 ? 3 : 1, juce::dontSendNotification);
        scheduleRender();
    }

    void MasteringComponent::applyPreset (int index)
    {
        const auto& presets = ms::presets();
        if (index < 0 || index >= static_cast<int> (presets.size()))
            return;
        presetBox.setSelectedId (index + 1, juce::dontSendNotification);
        applySettings (presets[static_cast<size_t> (index)].settings);
        presetBox.setSelectedId (index + 1, juce::dontSendNotification);
        presetBox.setTooltip (u (presets[static_cast<size_t> (index)].description));
    }

    // =====================================================================================
    void MasteringComponent::openDialog()
    {
        if (loading)
            return;
        auto folder = fileFromPath (settings.getValue (Keys::folder));
        if (! folder.isDirectory())
            folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> (u ("Masterizar una mezcla"), folder, practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() != nullptr && fc.getResult() != juce::File())
                    open (fc.getResult());
            });
    }

    bool MasteringComponent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return place == Place::page && ! loading && files.size() == 1 && juce::File (files[0]).existsAsFile();
    }

    void MasteringComponent::filesDropped (const juce::StringArray& files, int, int)
    {
        if (! files.isEmpty())
            open (juce::File (files[0]));
    }

    void MasteringComponent::open (const juce::File& file)
    {
        if (loading || ! file.existsAsFile())
            return;
        settings.setValue (Keys::folder, file.getParentDirectory().getFullPathName());
        currentFile = file;
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        openWith (file.getFileNameWithoutExtension(), [file, ffmpeg] (FileJob& j, std::shared_ptr<const juce::AudioBuffer<float>>& audio, double& rate)
        {
            juce::String error;
            j.status (u ("Leyendo ") + file.getFileName() + "...");
            const auto track = practice::loadTrack (file, ffmpeg, error, [&j] { return ! j.keepGoing (0.3); });
            if (track == nullptr)
                return error.isNotEmpty() ? error : u ("Cancelado.");
            rate = track->sampleRate;
            audio = std::make_shared<const juce::AudioBuffer<float>> (std::move (track->audio));
            return juce::String();
        });
    }

    void MasteringComponent::openAudio (std::shared_ptr<const juce::AudioBuffer<float>> given, double givenRate, const juce::String& name)
    {
        if (loading || given == nullptr || given->getNumSamples() == 0)
            return;
        openWith (name, [given, givenRate] (FileJob&, std::shared_ptr<const juce::AudioBuffer<float>>& audio, double& rate)
        {
            audio = given;
            rate = givenRate;
            return juce::String();
        });
    }

    void MasteringComponent::setApply (const juce::String& buttonText, std::function<void (std::shared_ptr<const juce::AudioBuffer<float>>, double)> action)
    {
        onApply = std::move (action);
        applyButton.setButtonText (buttonText);
        applyButton.setVisible (onApply != nullptr);
        keepLevelToggle.setVisible (onApply != nullptr);
        ui::setPrimary (applyButton);
        resized();
        refreshAll();
    }

    void MasteringComponent::openWith (const juce::String& name, std::function<juce::String (FileJob&, std::shared_ptr<const juce::AudioBuffer<float>>&, double&)> load)
    {
        loading = true;
        player.pause();
        refreshAll();
        struct Loaded
        {
            std::shared_ptr<const juce::AudioBuffer<float>> audio;
            double rate = 0.0;
            ms::Spectrum spectrum;
            ms::Report report;
        };
        const auto loaded = std::make_shared<Loaded>();
        std::weak_ptr<bool> weak = alive;
        auto* job = new FileJob (u ("Abriendo la mezcla..."),
            [load = std::move (load), loaded] (FileJob& j)
            {
                if (const auto error = load (j, loaded->audio, loaded->rate); error.isNotEmpty())
                    return error;
                j.status (u ("Midiendo la sonoridad y el espectro..."));
                const auto& audio = *loaded->audio;
                std::vector<const float*> ch { audio.getReadPointer (0), audio.getReadPointer (std::min (1, audio.getNumChannels() - 1)) };
                loaded->spectrum = ms::averageSpectrum (ch.data(), audio.getNumChannels(), static_cast<std::size_t> (audio.getNumSamples()), loaded->rate);
                j.keepGoing (0.7);
                ms::measure (ch.data(), audio.getNumChannels(), static_cast<std::size_t> (audio.getNumSamples()), loaded->rate,
                             loaded->report.inLufs, loaded->report.inTruePeak, loaded->report.inRange);
                return juce::String();
            },
            [this, weak, name, loaded] (juce::String error, bool cancelled)
            {
                if (weak.lock() == nullptr)
                    return;
                loading = false;
                if (loaded->audio != nullptr && error.isEmpty() && ! cancelled)
                {
                    sampleRate = loaded->rate;
                    original = loaded->audio;
                    originalPeaks = peaksOf (*original, peakBin);
                    processed.reset();
                    processedPeaks.clear();
                    songName = name;
                    sourceSpectrum = loaded->spectrum;
                    report = loaded->report;
                    if (! referenceSpectrum.empty())
                        matchDb = ms::matchCurve (sourceSpectrum, referenceSpectrum);
                    player.seek (0.0);
                    publishMaterial();
                    startRender();
                }
                else if (! cancelled && error != u ("Cancelado."))
                    showMessage (u ("Masterizar"), name + ": " + error, true);
                refreshAll();
            });
        job->launchThread();
    }

    void MasteringComponent::chooseReference()
    {
        chooser = std::make_unique<juce::FileChooser> (u ("Canción de referencia"), fileFromPath (settings.getValue (Keys::folder)),
                                                       practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() != nullptr && fc.getResult() != juce::File())
                    loadReference (fc.getResult());
            });
    }

    void MasteringComponent::loadReference (const juce::File& file)
    {
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        auto spectrum = std::make_shared<ms::Spectrum>();
        std::weak_ptr<bool> weak = alive;
        auto* job = new FileJob (u ("Analizando la referencia..."),
            [file, ffmpeg, spectrum] (FileJob& j)
            {
                juce::String error;
                auto track = practice::loadTrack (file, ffmpeg, error, [&j] { return ! j.keepGoing (0.4); });
                if (track == nullptr)
                    return error.isNotEmpty() ? error : u ("Cancelado.");
                const auto& audio = track->audio;
                std::vector<const float*> ch { audio.getReadPointer (0), audio.getReadPointer (std::min (1, audio.getNumChannels() - 1)) };
                *spectrum = ms::averageSpectrum (ch.data(), audio.getNumChannels(), static_cast<std::size_t> (audio.getNumSamples()), track->sampleRate);
                return juce::String();
            },
            [this, weak, file, spectrum] (juce::String error, bool cancelled)
            {
                if (weak.lock() == nullptr || cancelled)
                    return;
                if (error.isNotEmpty())
                {
                    showMessage (u ("Referencia"), file.getFileName() + ": " + error, true);
                    return;
                }
                referenceSpectrum = *spectrum;
                referenceName = file.getFileNameWithoutExtension();
                if (! sourceSpectrum.empty())
                    matchDb = ms::matchCurve (sourceSpectrum, referenceSpectrum);
                if (controls[match]->slider.getValue() <= 0.0)
                    controls[match]->slider.setValue (70.0, juce::dontSendNotification);
                refreshAll();
                scheduleRender();
            });
        job->launchThread();
    }

    void MasteringComponent::clearReference()
    {
        referenceSpectrum.clear();
        matchDb.clear();
        referenceName.clear();
        refreshAll();
        scheduleRender();
    }

    // =====================================================================================
    void MasteringComponent::scheduleRender()
    {
        stale = true;
        renderPending = true;
        startTimer (500);      // espera a que se deje de mover el mando
        refreshAll();
    }

    void MasteringComponent::startRender()
    {
        renderPending = false;
        if (original == nullptr)
            return;
        Renderer::Job job;
        job.generation = ++generation;
        job.audio = original;
        job.sampleRate = sampleRate;
        job.settings = currentSettings();
        job.matchDb = matchDb;
        rendering = true;
        renderProgress.store (0.0);
        renderer->request (std::move (job));
        refreshAll();
    }

    void MasteringComponent::renderFinished (int gen, std::shared_ptr<juce::AudioBuffer<float>> result, ms::Report newReport, std::vector<float> newPeaks)
    {
        if (gen != generation)
            return;
        rendering = false;
        stale = renderPending;
        processed = std::move (result);
        processedPeaks = std::move (newPeaks);
        report = newReport;
        if (! report.effective.enabled)
        {
            lastSimpleEffective = report.effective;
            hasSimpleEffective = true;
        }
        advancedPanel->setReport (report);
        publishMaterial();
        refreshAll();
    }

    void MasteringComponent::publishMaterial()
    {
        if (original == nullptr)
        {
            player.setMaterial (nullptr).reset();
            return;
        }
        auto m = std::make_unique<practice::ABPlayer::Material>();
        m->original = original;
        m->processed = processed;
        m->sampleRate = sampleRate;
        // Igualar: se baja la más fuerte hasta la otra (nunca se sube nada)
        if (processed != nullptr && report.inLufs > -70.0 && report.outLufs > -70.0)
        {
            const double diff = report.outLufs - report.inLufs;
            m->processedGain = static_cast<float> (std::pow (10.0, -std::max (0.0, diff) / 20.0));
            m->originalGain = static_cast<float> (std::pow (10.0, std::min (0.0, diff) / 20.0));
        }
        player.setMaterial (std::move (m)).reset();
    }

    // =====================================================================================
    void MasteringComponent::showExportMenu (bool batch)
    {
        if (! batch && original == nullptr)
            return;
        juce::PopupMenu menu;
        menu.addSectionHeader (batch ? u ("Masterizar varias canciones a...") : u ("Exportar la canción masterizada a..."));
        menu.addItem (1, u ("WAV 24 bits (para seguir trabajando o distribuir)"));
        menu.addItem (2, u ("WAV 16 bits con tramado (CD)"));
        menu.addItem (3, u ("FLAC 24 bits (sin pérdidas, ocupa menos)"));
        menu.addItem (4, u ("MP3 320 kbps (con FFmpeg)"));
        std::weak_ptr<bool> weak = alive;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (batch ? static_cast<juce::Component*> (&batchButton) : &exportButton),
            [this, weak, batch] (int r)
            {
                if (weak.lock() == nullptr || r < 1 || r > 4)
                    return;
                const auto format = static_cast<Format> (r - 1);
                if (batch)
                    exportBatch (format);
                else
                    exportCurrent (format);
            });
    }

    void MasteringComponent::exportCurrent (Format format)
    {
        if (original == nullptr)
            return;
        const auto suggested = uniqueFile (defaultFolder(), songName + u (" (máster)"), extensionFor (format));
        chooser = std::make_unique<juce::FileChooser> (u ("Exportar la canción masterizada"), suggested, "*" + extensionFor (format));
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak, format] (const juce::FileChooser& fc)
            {
                if (weak.lock() == nullptr || fc.getResult() == juce::File())
                    return;
                const auto output = fc.getResult().withFileExtension (extensionFor (format).substring (1));
                auto source = original;
                const auto s = currentSettings();
                const auto curve = matchDb;
                const double sr = sampleRate;
                auto rep = std::make_shared<ms::Report>();
                const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
                auto* job = new FileJob (u ("Masterizando y guardando..."),
                    [source, s, curve, sr, output, format, rep, ffmpeg] (FileJob& j)
                    {
                        return renderToFile (*source, sr, s, curve.empty() ? nullptr : &curve, output, format, rep.get(),
                                             [&j] (double p) { return j.keepGoing (p); }, ffmpeg);
                    },
                    [this, weak, output, rep] (juce::String error, bool cancelled)
                    {
                        if (weak.lock() == nullptr || cancelled)
                            return;
                        if (error.isNotEmpty())
                            showMessage (u ("Exportar"), error, true);
                        else
                            showMessage (u ("Exportar"), u ("Guardado: ") + output.getFullPathName() + "\n"
                                                             + number (rep->outLufs, 1) + u (" LUFS, pico real ") + number (rep->outTruePeak, 1) + " dBTP.");
                    });
                job->launchThread();
            });
    }

    void MasteringComponent::exportBatch (Format format)
    {
        chooser = std::make_unique<juce::FileChooser> (u ("Elige las canciones del lote"), fileFromPath (settings.getValue (Keys::folder)),
                                                       practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::canSelectMultipleItems,
            [this, weak, format] (const juce::FileChooser& fc)
            {
                if (weak.lock() == nullptr || fc.getResults().isEmpty())
                    return;
                const auto files = fc.getResults();
                const auto s = currentSettings();
                const auto reference = referenceSpectrum;
                const double amount = controls[match]->slider.getValue() / 100.0;
                const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
                const auto folder = defaultFolder().getChildFile (juce::Time::getCurrentTime().formatted ("Lote %Y-%m-%d %H-%M-%S"));
                auto summary = std::make_shared<juce::String>();
                auto* job = new FileJob (u ("Masterizando el lote..."),
                    [files, s, reference, amount, ffmpeg, folder, format, summary] (FileJob& j)
                    {
                        if (! folder.createDirectory())
                            return u ("No se puede crear la carpeta ") + folder.getFullPathName();
                        int ok = 0;
                        for (int i = 0; i < files.size(); ++i)
                        {
                            const auto& file = files.getReference (i);
                            const double base = static_cast<double> (i) / files.size(), span = 1.0 / files.size();
                            j.status (juce::String (i + 1) + "/" + juce::String (files.size()) + ": " + file.getFileName());
                            juce::String error;
                            auto track = practice::loadTrack (file, ffmpeg, error, [&j, base] { return ! j.keepGoing (base); });
                            if (j.keepGoing (base) == false)
                                return u ("Cancelado.");
                            if (track == nullptr)
                            {
                                *summary << "\n" << file.getFileName() << ": " << error;
                                continue;
                            }
                            // Cada canción se iguala a la referencia con su propia curva
                            auto settingsForFile = s;
                            std::vector<double> curve;
                            if (! reference.empty() && amount > 0.0)
                            {
                                const auto& a = track->audio;
                                std::vector<const float*> ch { a.getReadPointer (0), a.getReadPointer (std::min (1, a.getNumChannels() - 1)) };
                                curve = ms::matchCurve (ms::averageSpectrum (ch.data(), a.getNumChannels(), static_cast<std::size_t> (a.getNumSamples()), track->sampleRate),
                                                        reference);
                                settingsForFile.matchAmount = amount;
                            }
                            const auto output = uniqueFile (folder, file.getFileNameWithoutExtension() + u (" (máster)"), extensionFor (format));
                            ms::Report rep;
                            error = renderToFile (track->audio, track->sampleRate, settingsForFile, curve.empty() ? nullptr : &curve, output, format, &rep,
                                                  [&j, base, span] (double p) { return j.keepGoing (base + span * p); }, ffmpeg);
                            if (error == u ("Cancelado."))
                                return error;
                            if (error.isNotEmpty())
                                *summary << "\n" << file.getFileName() << ": " << error;
                            else
                            {
                                ++ok;
                                *summary << "\n" << output.getFileName() << ": " << number (rep.outLufs, 1) << u (" LUFS, ")
                                         << number (rep.outTruePeak, 1) << " dBTP";
                            }
                        }
                        *summary = juce::String (ok) + " de " + juce::String (files.size()) + u (" canciones en ") + folder.getFullPathName() + "\n" + *summary;
                        return juce::String();
                    },
                    [this, weak, summary] (juce::String error, bool cancelled)
                    {
                        if (weak.lock() == nullptr)
                            return;
                        if (cancelled || error == u ("Cancelado."))
                            showMessage (u ("Lote"), u ("Cancelado. Las canciones ya terminadas se han guardado."));
                        else if (error.isNotEmpty())
                            showMessage (u ("Lote"), error, true);
                        else
                            showMessage (u ("Lote"), *summary);
                    });
                job->launchThread();
            });
    }

    // =====================================================================================
    void MasteringComponent::togglePlay()
    {
        if (original == nullptr)
        {
            if (place == Place::page)
                openDialog();
            return;
        }
        if (player.isPlaying())
            player.pause();
        else
        {
            if (engine.getStudio().getSampleRate() <= 0.0)
            {
                showMessage (u ("Masterizar"), u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
                return;
            }
            if (place != Place::page && engine.getStudio().isPlaying() && ! engine.getStudio().isRecording())
                engine.getStudio().stop();
            player.play();
        }
        refreshAll();
    }

    void MasteringComponent::setListenProcessed (bool processedSide)
    {
        player.setListenProcessed (processedSide);
        refreshAll();
    }

    bool MasteringComponent::keyPressed (const juce::KeyPress& key)
    {
        const auto command = keys::find ("mastering", key);
        if (command == "open" && place == Place::page) { openDialog(); return true; }
        if (command == "play")    { togglePlay(); return true; }
        if (command == "compare") { setListenProcessed (! player.isListeningProcessed()); return true; }
        if (original != nullptr && (command == "back" || command == "forward"))
        {
            player.seek (juce::jlimit (0.0, original->getNumSamples() / sampleRate, player.getPosition() + (command == "back" ? -5.0 : 5.0)));
            return true;
        }
        if (command == "start")   { player.seek (0.0); return true; }
        return false;
    }

    void MasteringComponent::timerCallback()
    {
        if (renderPending && getTimerInterval() >= 500)
        {
            startTimerHz (20);
            startRender();
        }
        if (rendering)
            statusLabel.setText (u ("Masterizando... ") + juce::String (juce::roundToInt (renderProgress.load() * 100.0)) + " %",
                                 juce::dontSendNotification);
        if (original != nullptr)
            timeLabel.setText ([this]
            {
                auto fmt = [] (double s) { const int t = static_cast<int> (s); return juce::String (t / 60) + ":" + juce::String (t % 60).paddedLeft ('0', 2); };
                return fmt (player.getPosition()) + " / " + fmt (original->getNumSamples() / sampleRate);
            }(), juce::dontSendNotification);
        if (player.isPlaying())
            waveform->repaint();
        if (playButton.getToggleState() != player.isPlaying())
            refreshAll();
    }

    void MasteringComponent::refreshAll()
    {
        const bool has = original != nullptr && ! loading;
        titleLabel.setText (loading ? u ("Abriendo...") : has ? songName : u ("Ninguna mezcla"), juce::dontSendNotification);
        if (! has)
            timeLabel.setText ("0:00 / 0:00", juce::dontSendNotification);
        exportButton.setEnabled (has);
        applyButton.setEnabled (has && processed != nullptr && ! rendering && ! stale);
        playButton.setEnabled (has);
        backButton.setEnabled (has);
        openButton.setEnabled (! loading);
        playButton.setIcon (player.isPlaying() ? ui::Icon::stop : ui::Icon::play);
        playButton.setToggleState (player.isPlaying(), juce::dontSendNotification);
        const bool listenProcessed = player.isListeningProcessed();
        ui::setPrimary (originalButton, ! listenProcessed);
        ui::setPrimary (masteredButton, listenProcessed);
        masteredButton.setEnabled (has);
        originalButton.setEnabled (has);

        const bool hasReference = ! referenceSpectrum.empty();
        referenceLabel.setText (hasReference ? u ("Referencia: ") + referenceName : u ("Sin referencia: elige una canción que suene como quieres"),
                                juce::dontSendNotification);
        referenceClear.setEnabled (hasReference);
        controls[match]->slider.setEnabled (hasReference);

        if (! has)
            statusLabel.setText ({}, juce::dontSendNotification);
        else if (rendering)
            statusLabel.setText (u ("Masterizando..."), juce::dontSendNotification);
        else if (stale)
            statusLabel.setText (u ("Cambios pendientes: se aplican en un momento"), juce::dontSendNotification);
        else
            statusLabel.setText (u ("Listo: compara con A / Original y Masterizada"), juce::dontSendNotification);

        juce::StringArray warnings;
        if (processed != nullptr)
            for (const auto& w : report.warnings)
                warnings.add (juce::String::fromUTF8 (amt::i18n::tr (w).c_str()));
        warningsLabel.setText (warnings.joinIntoString ("\n"), juce::dontSendNotification);
        reportPanel->repaint();
        waveform->repaint();
    }

    void MasteringComponent::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon, title, text);
    }

    // =====================================================================================
    void MasteringComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().reduced (16, 10).toFloat(), true, 10.0f);
    }

    void MasteringComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 24);

        auto top = area.removeFromTop (36);
        if (place == Place::page)
        {
            openButton.setBounds (top.removeFromLeft (40));
            top.removeFromLeft (6);
        }
        exportButton.setBounds (top.removeFromLeft (40));
        top.removeFromLeft (6);
        if (place == Place::page)
            batchButton.setBounds (top.removeFromLeft (90));
        if (applyButton.isVisible())
        {
            applyButton.setBounds (top.removeFromLeft (190));
            top.removeFromLeft (8);
            keepLevelToggle.setBounds (top.removeFromLeft (220));
        }
        top.removeFromLeft (12);
        timeLabel.setBounds (top.removeFromRight (160));
        titleLabel.setBounds (top);
        area.removeFromTop (8);

        hintLabel.setBounds (area.removeFromBottom (20));
        area.removeFromBottom (6);

        // Fila de estilo (modo sencillo) o de la referencia (avanzado)
        auto styleRow = area.removeFromTop (30);
        auto put = [] (juce::Rectangle<int>& r, juce::Component& c, int w, int after = 8) { c.setBounds (r.removeFromLeft (w)); r.removeFromLeft (after); };
        modeButton.setBounds (styleRow.removeFromRight (110));
        styleRow.removeFromRight (12);
        if (! advancedMode)
        {
            put (styleRow, presetCaption, 46, 2);
            put (styleRow, presetBox, 190, 16);
            put (styleRow, targetCaption, 100, 2);
            put (styleRow, targetBox, juce::jlimit (150, 290, styleRow.getWidth() - 250), 16);
            put (styleRow, ceilingCaption, 46, 2);
            ceilingBox.setBounds (styleRow.removeFromLeft (std::min (220, std::max (0, styleRow.getWidth()))));
        }
        else
        {
            put (styleRow, referenceButton, 110, 6);
            put (styleRow, referenceClear, 70, 8);
            put (styleRow, controls[match]->caption, 70, 2);
            put (styleRow, controls[match]->slider, juce::jlimit (120, 220, styleRow.getWidth() / 3), 8);
            referenceLabel.setBounds (styleRow);
        }
        area.removeFromTop (10);

        // Abajo: transporte
        auto transport = area.removeFromBottom (36);
        put (transport, backButton, 40, 6);
        put (transport, playButton, 56, 16);
        put (transport, originalButton, 110, 4);
        put (transport, masteredButton, 120, 12);
        put (transport, matchToggle, 220, 12);
        statusLabel.setBounds (transport);
        area.removeFromBottom (8);

        // Mandos (o panel avanzado) y antes / después; la forma de onda ocupa el resto
        const int rowH = 28;
        const int blockHeight = advancedMode ? std::max (220, area.getHeight() - 110) : 20 + 7 * rowH + 4 + 20;
        auto block = area.removeFromTop (std::min (blockHeight, area.getHeight()));
        area.removeFromTop (10);
        waveform->setBounds (area);

        auto right = block.removeFromRight (advancedMode ? juce::jlimit (220, 280, block.getWidth() / 4)
                                                         : juce::jlimit (240, 340, block.getWidth() / 3));
        block.removeFromRight (16);
        reportPanel->setBounds (right.removeFromTop (std::min (right.getHeight(), 170)));
        right.removeFromTop (6);
        warningsLabel.setBounds (right);
        layoutControls (block);
    }

    void MasteringComponent::layoutControls (juce::Rectangle<int> area)
    {
        const bool simple = ! advancedMode;
        for (auto* c : std::initializer_list<juce::Component*> { &presetCaption, &presetBox, &targetCaption, &targetBox, &ceilingCaption, &ceilingBox,
                                                                  &cleanHeader, &matchHeader, &dynamicsHeader, &stereoHeader })
            c->setVisible (simple);
        for (int i = 0; i < numControls; ++i)
        {
            controls[static_cast<size_t> (i)]->slider.setVisible (simple || i == match);
            controls[static_cast<size_t> (i)]->caption.setVisible (simple || i == match);
        }
        advancedView.setVisible (advancedMode);
        if (advancedMode)
        {
            advancedView.setBounds (area);
            const int w = area.getWidth() - advancedView.getScrollBarThickness();
            advancedPanel->setSize (w, 10);
            advancedPanel->setSize (w, advancedPanel->preferredHeight());
            return;
        }

        const int rowH = 28;
        const int colGap = 20;
        auto leftCol = area.removeFromLeft ((area.getWidth() - colGap) / 2);
        area.removeFromLeft (colGap);
        auto rightCol = area;
        auto row = [rowH] (juce::Rectangle<int>& col, Control& c)
        {
            auto r = col.removeFromTop (rowH);
            c.caption.setBounds (r.removeFromLeft (92));
            c.slider.setBounds (r);
        };
        cleanHeader.setBounds (leftCol.removeFromTop (20));
        for (int id : { highPass, low, lowMid, presence, air })
            row (leftCol, *controls[static_cast<size_t> (id)]);
        leftCol.removeFromTop (4);
        matchHeader.setBounds (leftCol.removeFromTop (20));
        {
            auto r = leftCol.removeFromTop (rowH);
            referenceButton.setBounds (r.removeFromLeft (110));
            r.removeFromLeft (6);
            referenceClear.setBounds (r.removeFromLeft (70));
            r.removeFromLeft (8);
            referenceLabel.setBounds (r);
        }
        row (leftCol, *controls[match]);

        dynamicsHeader.setBounds (rightCol.removeFromTop (20));
        for (int id : { multiband, glue, warmth, clip })
            row (rightCol, *controls[static_cast<size_t> (id)]);
        rightCol.removeFromTop (4);
        stereoHeader.setBounds (rightCol.removeFromTop (20));
        for (int id : { width, monoBass })
            row (rightCol, *controls[static_cast<size_t> (id)]);
    }
}
