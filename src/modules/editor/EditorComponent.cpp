#include "modules/editor/EditorComponent.h"
#include "keys/Shortcuts.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "practice/TrackLoader.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace amt::modules
{
    namespace edit = dsp::edit;

    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        namespace Keys
        {
            constexpr const char* folder = "editor.folder";
            constexpr const char* gain = "editor.gainDb";
            constexpr const char* peak = "editor.peakDb";
            constexpr const char* lufs = "editor.lufs";
            constexpr const char* silence = "editor.silenceSeconds";
            constexpr const char* reduction = "editor.denoiseReduction";
            constexpr const char* sensitivity = "editor.denoiseSensitivity";
            constexpr const char* clicks = "editor.clickSensitivity";
            constexpr const char* humReduction = "editor.humReduction";
            constexpr const char* reverbAmount = "editor.reverbAmount";
            constexpr const char* spectralShown = "editor.spectral";
            constexpr const char* fadeCurve = "editor.fadeCurve";
            constexpr const char* monitorDb = "editor.monitorDb";
            constexpr const char* processOpen = "editor.processOpen";
        }

        juce::String number (double v, int decimals)
        {
            if (decimals <= 0)
                return juce::String (juce::roundToInt (v));
            return juce::String (v, decimals).replaceCharacter ('.', ',');
        }

        double parseNumber (const juce::String& text, double fallback)
        {
            const auto t = text.trim().replaceCharacter (',', '.');
            if (t.isEmpty() || ! t.containsAnyOf ("0123456789"))
                return fallback;
            const double v = t.getDoubleValue();
            return std::isfinite (v) ? v : fallback;
        }

        juce::File editedFolder()
        {
            auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Editados");
            f.createDirectory();
            return f;
        }

        juce::File uniqueFile (const juce::File& folder, const juce::String& base, const juce::String& extension)
        {
            auto f = folder.getChildFile (juce::File::createLegalFileName (base + extension));
            for (int i = 2; f.exists() && i < 1000; ++i)
                f = folder.getChildFile (juce::File::createLegalFileName (base + " " + juce::String (i) + extension));
            return f;
        }

        juce::int64 bytesOf (const juce::AudioBuffer<float>& b)
        {
            return static_cast<juce::int64> (b.getNumSamples()) * b.getNumChannels() * static_cast<juce::int64> (sizeof (float));
        }

        /** Cambia la frecuencia de muestreo para pegar entre archivos distintos. */
        edit::Channels resample (const edit::Channels& in, double fromRate, double toRate)
        {
            if (in.empty() || fromRate <= 0.0 || toRate <= 0.0 || std::abs (fromRate - toRate) < 0.5)
                return in;
            return editorfx::resample (in, fromRate / toRate);
        }
    }

    // =====================================================================================
    /** Forma de onda con zoom, regla de tiempo, selección, cursor y posición de reproducción. */
    class EditorComponent::Waveform final : public juce::Component
    {
    public:
        explicit Waveform (EditorComponent& o) : owner (o) {}

        double viewStart = 0.0;            // primera muestra visible
        double samplesPerPixel = 1.0;

        double sampleAt (float x) const { return viewStart + static_cast<double> (x) * samplesPerPixel; }
        float xOf (double sample) const { return static_cast<float> ((sample - viewStart) / samplesPerPixel); }
        double visibleSamples() const { return samplesPerPixel * std::max (1, getWidth()); }

        void clampView()
        {
            const double length = static_cast<double> (owner.getLength());
            const double minSpp = 1.0 / 32.0;                 // hasta 32 píxeles por muestra
            const double maxSpp = std::max (minSpp, length / std::max (1, getWidth()));
            samplesPerPixel = juce::jlimit (minSpp, std::max (minSpp, maxSpp), samplesPerPixel);
            viewStart = juce::jlimit (0.0, std::max (0.0, length - visibleSamples()), viewStart);
        }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds().toFloat();
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (area, 6.0f);
            if (owner.audio == nullptr)
            {
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (15.0f));
                g.drawFittedText (owner.busy ? u ("Abriendo...") : u ("Abre un archivo o arrástralo aquí (WAV, FLAC, MP3, M4A, vídeo...)"),
                                  getLocalBounds().reduced (12), juce::Justification::centred, 2);
                return;
            }
            const auto& a = *owner.audio;
            const int w = getWidth();
            const float rulerH = 20.0f;
            paintRuler (g, area.removeFromTop (rulerH));

            const int channels = a.getNumChannels();
            const float laneH = area.getHeight() / static_cast<float> (std::max (1, channels));

            // Selección (debajo de la onda)
            if (! owner.selection.isEmpty())
            {
                const float x0 = juce::jlimit (0.0f, static_cast<float> (w), xOf (static_cast<double> (owner.selection.start)));
                const float x1 = juce::jlimit (0.0f, static_cast<float> (w), xOf (static_cast<double> (owner.selection.end)));
                g.setColour (ui::Colours::verdigris.withAlpha (0.22f));
                g.fillRect (x0, area.getY(), std::max (1.0f, x1 - x0), area.getHeight());
            }

            for (int c = 0; c < channels; ++c)
            {
                const auto lane = juce::Rectangle<float> (area.getX(), area.getY() + laneH * static_cast<float> (c), area.getWidth(), laneH);
                const float mid = lane.getCentreY(), half = lane.getHeight() * 0.45f;
                g.setColour (ui::Colours::outline);
                g.drawHorizontalLine (static_cast<int> (mid), 0.0f, static_cast<float> (w));
                if (c > 0)
                {
                    g.setColour (ui::Colours::outline.withAlpha (0.7f));
                    g.drawHorizontalLine (static_cast<int> (lane.getY()), 0.0f, static_cast<float> (w));
                }
                const auto* data = a.getReadPointer (c);
                const auto n = static_cast<double> (a.getNumSamples());
                if (samplesPerPixel < 1.0)
                {
                    // Muy de cerca: línea que une las muestras (y puntos si caben)
                    juce::Path p;
                    const auto first = static_cast<int> (std::floor (viewStart));
                    const auto last = std::min (a.getNumSamples() - 1, static_cast<int> (std::ceil (viewStart + visibleSamples())) + 1);
                    for (int i = std::max (0, first); i <= last; ++i)
                    {
                        const float x = xOf (i), y = mid - data[i] * half;
                        if (i == std::max (0, first)) p.startNewSubPath (x, y);
                        else p.lineTo (x, y);
                        if (samplesPerPixel < 0.2)
                        {
                            g.setColour (ui::Colours::amber);
                            g.fillEllipse (x - 2.0f, y - 2.0f, 4.0f, 4.0f);
                        }
                    }
                    g.setColour (ui::Colours::amber);
                    g.strokePath (p, juce::PathStrokeType (1.3f));
                    continue;
                }
                g.setColour (ui::Colours::amber.withAlpha (0.9f));
                const auto& mins = owner.peakMin[static_cast<size_t> (c)];
                const auto& maxs = owner.peakMax[static_cast<size_t> (c)];
                for (int x = 0; x < w; ++x)
                {
                    const double s0 = viewStart + x * samplesPerPixel;
                    const double s1 = std::min (n, s0 + samplesPerPixel);
                    if (s0 >= n)
                        break;
                    float lo = 1.0f, hi = -1.0f;
                    if (samplesPerPixel < peakBin * 2.0)
                    {
                        for (auto i = static_cast<int> (s0); i < static_cast<int> (std::ceil (s1)); ++i)
                        {
                            lo = std::min (lo, data[i]);
                            hi = std::max (hi, data[i]);
                        }
                    }
                    else
                    {
                        const auto b0 = static_cast<size_t> (s0 / peakBin);
                        const auto b1 = std::min (mins.size(), static_cast<size_t> (std::ceil (s1 / peakBin)));
                        for (size_t b = b0; b < b1; ++b)
                        {
                            lo = std::min (lo, mins[b]);
                            hi = std::max (hi, maxs[b]);
                        }
                    }
                    if (hi < lo)
                        continue;
                    const float y0 = mid - juce::jlimit (-1.0f, 1.0f, hi) * half;
                    const float y1 = mid - juce::jlimit (-1.0f, 1.0f, lo) * half;
                    g.fillRect (static_cast<float> (x), y0, 1.0f, std::max (1.0f, y1 - y0));
                }
            }

            // Bordes de la selección, cursor y reproducción
            if (! owner.selection.isEmpty())
            {
                g.setColour (ui::Colours::verdigris);
                g.fillRect (xOf (static_cast<double> (owner.selection.start)) - 0.5f, area.getY(), 1.0f, area.getHeight());
                g.fillRect (xOf (static_cast<double> (owner.selection.end)) - 0.5f, area.getY(), 1.0f, area.getHeight());
            }
            g.setColour (ui::Colours::brassLight);
            g.fillRect (xOf (static_cast<double> (owner.cursor)) - 0.5f, 0.0f, 1.0f, area.getBottom());
            if (owner.player.isPlaying())
            {
                const float x = xOf (owner.player.getPosition() * owner.sampleRate);
                g.setColour (ui::Colours::text);
                g.fillRect (x - 1.0f, 0.0f, 2.0f, area.getBottom());
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (owner.audio == nullptr || owner.busy)
                return;
            const auto s = clampSample (sampleAt (e.position.x));
            if (e.mods.isShiftDown())
            {
                anchor = owner.selection.isEmpty() ? owner.cursor
                                                   : (std::abs (s - owner.selection.start) < std::abs (s - owner.selection.end) ? owner.selection.end
                                                                                                                              : owner.selection.start);
                owner.setSelection (std::min (anchor, s), std::max (anchor, s));
            }
            else
            {
                anchor = s;
                dragged = false;
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (owner.audio == nullptr || owner.busy)
                return;
            if (e.getDistanceFromDragStart() < 3 && ! dragged)
                return;
            dragged = true;
            // Al arrastrar fuera de la vista, se desplaza
            if (e.position.x < 0.0f) viewStart -= samplesPerPixel * 12.0;
            if (e.position.x > static_cast<float> (getWidth())) viewStart += samplesPerPixel * 12.0;
            clampView();
            const auto s = clampSample (sampleAt (juce::jlimit (0.0f, static_cast<float> (getWidth()), e.position.x)));
            owner.setSelection (std::min (anchor, s), std::max (anchor, s));
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (owner.audio == nullptr || owner.busy || e.mods.isShiftDown())
                return;
            if (! dragged)
            {
                owner.clearSelection();
                owner.setCursor (anchor);
            }
            dragged = false;
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            if (owner.audio != nullptr && ! owner.busy)
                owner.setSelection (0, owner.getLength());
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            if (owner.audio == nullptr)
                return;
            const float delta = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
            if (e.mods.isCommandDown() || e.mods.isAltDown())
                owner.zoom (delta > 0.0f ? 0.7 : 1.0 / 0.7, sampleAt (e.position.x));
            else
            {
                viewStart -= static_cast<double> (delta) * visibleSamples() * 0.5;
                clampView();
                owner.refreshAll();
            }
        }

    private:
        juce::int64 clampSample (double s) const
        {
            return juce::jlimit (juce::int64 (0), owner.getLength(), static_cast<juce::int64> (std::llround (s)));
        }

        void paintRuler (juce::Graphics& g, juce::Rectangle<float> r)
        {
            g.setColour (ui::Colours::panel);
            g.fillRect (r);
            const double secondsPerPixel = samplesPerPixel / owner.sampleRate;
            static const double steps[] = { 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600 };
            double step = steps[std::size (steps) - 1];
            for (double s : steps)
                if (s / secondsPerPixel >= 80.0) { step = s; break; }
            const double t0 = viewStart / owner.sampleRate, t1 = (viewStart + visibleSamples()) / owner.sampleRate;
            g.setFont (ui::makeFont (11.0f));
            for (double t = std::floor (t0 / step) * step; t <= t1; t += step)
            {
                const float x = xOf (t * owner.sampleRate);
                if (x < 0.0f) continue;
                g.setColour (ui::Colours::outline);
                g.fillRect (x, r.getBottom() - 6.0f, 1.0f, 6.0f);
                g.setColour (ui::Colours::textDim);
                const int decimals = step < 0.01 ? 3 : step < 0.1 ? 2 : step < 1.0 ? 1 : 0;
                const int minutes = static_cast<int> (t / 60.0);
                const double secs = t - minutes * 60.0;
                juce::String text = juce::String (minutes) + ":" + (decimals == 0 ? juce::String (juce::roundToInt (secs)).paddedLeft ('0', 2)
                                                                               : number (secs, decimals).paddedLeft ('0', 3 + decimals));
                g.drawText (text, juce::Rectangle<float> (x + 3.0f, r.getY(), 70.0f, r.getHeight() - 2.0f), juce::Justification::centredLeft);
            }
        }

        EditorComponent& owner;
        juce::int64 anchor = 0;
        bool dragged = false;
    };

    // =====================================================================================
    /** Trabajo con ventana de progreso (abrir, guardar, quitar ruido, lotes). */
    class EditorComponent::Job final : public juce::ThreadWithProgressWindow
    {
    public:
        Job (const juce::String& title, std::function<juce::String (Job&)> w, std::function<void (juce::String, bool)> d)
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
        std::function<juce::String (Job&)> work;
        std::function<void (juce::String, bool)> done;
        juce::String result;
    };

    // =====================================================================================
    EditorComponent::EditorComponent (AudioEngine& e, library::LibraryManager& lib, juce::PropertiesFile& s)
        : engine (e), library (lib), player (e.getEditorPlayer()), settings (s)
    {
        setWantsKeyboardFocus (true);
        waveform = std::make_unique<Waveform> (*this);
        addAndMakeVisible (*waveform);
        spectral = std::make_unique<SpectralPanel> (settings);
        spectral->onApply = [this] (dsp::spectral::Settings o) { applySpectral (spectral->getShapes(), o); };
        spectral->onSelection = [this] (double from, double to)
        {
            const juce::ScopedValueSetter<bool> scoped (fromSpectral, true);
            if (to > from)
                setSelection (static_cast<juce::int64> (from), static_cast<juce::int64> (to));
            else
                clearSelection();
        };
        spectral->onCursor = [this] (double sample) { setCursor (static_cast<juce::int64> (sample)); };
        spectral->onZoom = [this] (double factor, double anchor) { zoom (factor, anchor); };
        spectral->onScroll = [this] (double samples)
        {
            waveform->viewStart += samples;
            waveform->clampView();
            refreshAll();
        };
        addChildComponent (*spectral);
        spectral->setVisible (settings.getBoolValue (Keys::spectralShown, false));
        scrollBar.setAutoHide (false);
        scrollBar.setColour (juce::ScrollBar::thumbColourId, ui::Colours::brassDark);
        addAndMakeVisible (scrollBar);
        struct ScrollListener final : juce::ScrollBar::Listener
        {
            explicit ScrollListener (EditorComponent& o) : owner (o) {}
            void scrollBarMoved (juce::ScrollBar*, double start) override
            {
                if (std::abs (owner.waveform->viewStart - start) > 0.5)
                {
                    owner.waveform->viewStart = start;
                    owner.waveform->clampView();
                    owner.waveform->repaint();
                    owner.spectral->setView (owner.waveform->viewStart, owner.waveform->samplesPerPixel);
                }
            }
            EditorComponent& owner;
        };
        scrollListener = std::make_unique<ScrollListener> (*this);
        scrollBar.addListener (scrollListener.get());

        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        infoLabel.setFont (ui::makeFont (13.0f));
        infoLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        timeLabel.setFont (ui::displayFont (22.0f));
        timeLabel.setColour (juce::Label::textColourId, ui::Colours::amber);
        timeLabel.setJustificationType (juce::Justification::centredRight);
        selectionLabel.setFont (ui::makeFont (13.0f));
        selectionLabel.setColour (juce::Label::textColourId, ui::Colours::verdigris);
        selectionLabel.setJustificationType (juce::Justification::centredRight);
        statusLabel.setFont (ui::makeFont (13.0f));
        statusLabel.setColour (juce::Label::textColourId, ui::Colours::verdigris);
        hintLabel.setFont (ui::makeFont (12.5f));
        hintLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        keyTexts.watch ([this]
        {
            hintLabel.setText (keys::shortcuts().fill ("editor", u ("Arrastra para seleccionar · Mayús+clic amplía · doble clic: todo · Ctrl+rueda: zoom · "
                                                                   "{play}: reproducir · {undo} / {redo}: deshacer/rehacer")), juce::dontSendNotification);
        });
        for (auto* l : { &titleLabel, &infoLabel, &timeLabel, &selectionLabel, &statusLabel, &hintLabel })
            addAndMakeVisible (*l);

        struct Tool { juce::Button* b; const char* text; const char* tip; std::function<void()> action; };
        const std::vector<Tool> tools = {
            { &openButton, nullptr, "Abrir un archivo (Ctrl+O)", [this] { openDialog(); } },
            { &saveButton, nullptr, "Guardar (Ctrl+S)", [this] { save(); } },
            { &saveAsButton, "Guardar como...", "Guardar en otro archivo o formato (Ctrl+Mayús+S)", [this] { showSaveAsMenu(); } },
            { &batchButton, "Lote...", "Procesar muchos archivos a la vez: normalizar, quitar continua y silencios, fundidos, mono o estéreo", [this] { askBatch(); } },
            { &playButton, nullptr, "Reproducir desde el cursor / pausa (Espacio)", [this] { togglePlay(); } },
            { &playSelectionButton, "Selección", "Reproducir solo la selección (Mayús+Espacio)", [this] { playSelection(); } },
            { &backButton, nullptr, "Al principio (Inicio)", [this] { setCursor (0); } },
            { &undoButton, nullptr, "Deshacer (Ctrl+Z)", [this] { undo(); } },
            { &redoButton, nullptr, "Rehacer (Ctrl+Y)", [this] { redo(); } },
            { &cutButton, "Cortar", "Cortar la selección (Ctrl+X)", [this] { cut(); } },
            { &copyButton, "Copiar", "Copiar la selección (Ctrl+C)", [this] { copy(); } },
            { &pasteButton, "Pegar", "Pegar en el cursor; si hay selección, la sustituye (Ctrl+V)", [this] { paste(); } },
            { &deleteButton, "Borrar", "Quitar la selección y juntar lo de los lados (Supr)", [this] { deleteSelection(); } },
            { &cropButton, "Recortar", "Dejar solo la selección (Ctrl+T)", [this] { cropToSelection(); } },
            { &silenceButton, "Silencio", "Poner en silencio la selección sin cambiar la duración (Ctrl+L)", [this] { silenceSelection(); } },
            { &fadeInButton, "Fundido entrada", "Subir de 0 a todo el volumen a lo largo de la selección", [this] {
                  fade (true, static_cast<edit::FadeCurve> (juce::jlimit (0, 2, settings.getIntValue (Keys::fadeCurve, 1)))); } },
            { &fadeOutButton, "Fundido salida", "Bajar a 0 a lo largo de la selección", [this] {
                  fade (false, static_cast<edit::FadeCurve> (juce::jlimit (0, 2, settings.getIntValue (Keys::fadeCurve, 1)))); } },
            { &normalizeButton, "Normalizar...", "Llevar el pico o la sonoridad a un valor (la selección o todo)", [this] { askNormalize(); } },
            { &noiseButton, "Quitar ruido...", "Aprende el ruido de un tramo donde solo haya ruido y quítalo del resto", [this] { askDenoise(); } },
            { &repairButton, "Reparar...", "Quitar clics y crujidos, rehacer un corte, quitar el zumbido de la red eléctrica y quitar la reverberación", [this] { showRepairMenu(); } },
            { &spectralButton, "Espectro", "Ver las frecuencias y cambiar solo unas durante un rato: una tos, un pitido, un golpe en el micro", [this] { showSpectral (! isSpectralShown()); } },
            { &effectsButton, "Más...", "Volumen, dar la vuelta, polaridad, continua, mono/estéreo, insertar silencio y curva de los fundidos", [this] { showEffectsMenu(); } },
            { &zoomInButton, "+", "Acercar (+ o Ctrl+rueda)", [this] { zoom (0.5, waveform->viewStart + waveform->visibleSamples() * 0.5); } },
            { &zoomOutButton, "-", "Alejar (- o Ctrl+rueda)", [this] { zoom (2.0, waveform->viewStart + waveform->visibleSamples() * 0.5); } },
            { &zoomFitButton, "Todo", "Ver el archivo entero (0)", [this] { zoomToFit(); } },
            { &zoomSelButton, "Sel.", "Ajustar la vista a la selección", [this] { zoomToSelection(); } },
        };
        for (const auto& t : tools)
        {
            if (t.text != nullptr)
                t.b->setButtonText (juce::String::fromUTF8 (amt::i18n::tr (t.text)));
            t.b->setTooltip (juce::String::fromUTF8 (amt::i18n::tr (t.tip)));
            t.b->onClick = t.action;
            t.b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*t.b);
        }
        ui::setPrimary (playButton);
        ui::setHelp (*waveform, u ("Forma de onda\nArrastra para seleccionar un tramo, Mayús+clic para ampliarlo y doble clic para todo. "
                                   "Clic: mueve el cursor (donde se pega y desde donde suena). Ctrl+rueda acerca y aleja; la rueda sola se desplaza."));
        ui::setHelp (noiseButton, u ("Quitar ruido\n1. Selecciona un tramo donde solo se oiga el ruido (un segundo basta) y pulsa «Aprender el ruido».\n"
                                     "2. Selecciona lo que quieras limpiar (o nada, para todo) y pulsa «Quitar ruido». "
                                     "Mejor poco que mucho: de más, la voz suena a agua."));
        ui::setHelp (repairButton, u ("Reparar\nClics: chasquidos de vinilo o de cortes digitales; solo cambia lo que está roto. "
                                      "Rehacer: selecciona un corte de hasta 20 ms y lo reconstruye con lo de los lados. "
                                      "Zumbido: busca los 50 o 60 Hz de la red y sus armónicos y los baja sin tocar lo demás."));
        ui::setHelp (normalizeButton, u ("Normalizar\nPico: el punto más alto llega al valor pedido. Sonoridad: lo que se oye (LUFS) llega al valor "
                                         "pedido, con un limitador de pico real para no pasar del techo."));

        // Volumen de escucha (no cambia el archivo)
        monitorLabel.setText (u ("Escucha"), juce::dontSendNotification);
        monitorLabel.setFont (ui::makeFont (12.5f));
        monitorLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        monitorLabel.setJustificationType (juce::Justification::centredRight);
        monitorSlider.setRange (-40.0, 6.0, 0.5);
        monitorSlider.setTextValueSuffix (" dB");
        monitorSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
        monitorSlider.setDoubleClickReturnValue (true, 0.0);
        monitorSlider.setValue (juce::jlimit (-40.0, 6.0, settings.getDoubleValue (Keys::monitorDb, 0.0)), juce::dontSendNotification);
        monitorSlider.onValueChange = [this] { setMonitorDb (monitorSlider.getValue()); };
        monitorSlider.setWantsKeyboardFocus (false);
        ui::setHelp (monitorSlider, u ("Volumen de escucha\nSolo cambia lo fuerte que se oye al reproducir; el archivo no cambia. "
                                       "Para cambiar el volumen del archivo, usa el mando «Volumen» del panel Procesar y «Aplicar»."));
        addAndMakeVisible (monitorLabel);
        addAndMakeVisible (monitorSlider);
        setMonitorDb (monitorSlider.getValue());

        // Panel «Procesar» con la pedalera del editor
        processPanel = std::make_unique<EditorProcessPanel> (engine.getStudio(), library);
        chainHost.chain = &engine.getEditorChain();
        chainHost.description = u ("Se oyen al reproducir (con «Escuchar con los cambios») y se escriben con «Aplicar»");
        chainHost.sampleRate = [this] { return engine.getDeviceSampleRate() > 0.0 ? engine.getDeviceSampleRate() : sampleRate; };
        chainHost.changed = [this] { refreshProcessPanel(); };
        chainHost.loadPreset = [this] (const juce::XmlElement& xml) { loadChainPreset (xml); };
        processPanel->getPedalboard().setExternal (chainHost);
        processPanel->onChange = [this] { updatePreview(); refreshProcessPanel(); };
        processPanel->onPreviewToggled = [this] { updatePreview(); refreshProcessPanel(); };
        processPanel->onApply = [this] { applyProcessing(); };
        processPanel->onReset = [this] { resetProcessing(); };
        processPanel->onCollapseChanged = [this]
        {
            settings.setValue (Keys::processOpen, ! processPanel->isCollapsed());
            resized();
        };
        processPanel->setCollapsed (! settings.getBoolValue (Keys::processOpen, true));
        addAndMakeVisible (*processPanel);

        updatePreview();
        refreshAll();
        startTimerHz (30);
    }

    EditorComponent::~EditorComponent()
    {
        *alive = false;
        stopTimer();
        scrollBar.removeListener (scrollListener.get());
        player.pause();
        player.setTrack (nullptr).reset();
        player.setTempo (1.0);
        player.setPitch (0.0);
        player.setSpeed (1.0);
        engine.setEditorPreview (false);
        processPanel->getPedalboard().detach();
        engine.getEditorChain().clear();
    }

    void EditorComponent::saveOnExit() {}

    void EditorComponent::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon,
                                                title, text);
    }

    // =====================================================================================
    edit::Channels EditorComponent::toChannels (const juce::AudioBuffer<float>& b)
    {
        edit::Channels out (static_cast<size_t> (b.getNumChannels()));
        for (int c = 0; c < b.getNumChannels(); ++c)
            out[static_cast<size_t> (c)].assign (b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
        return out;
    }

    void EditorComponent::setAudio (std::shared_ptr<const juce::AudioBuffer<float>> newAudio, double newSampleRate)
    {
        audio = std::move (newAudio);
        sampleRate = newSampleRate;
        const auto length = getLength();
        selection.start = std::min (selection.start, length);
        selection.end = std::min (selection.end, length);
        cursor = std::min (cursor, length);
        computePeaks();
        publishMaterial();
        waveform->clampView();
    }

    void EditorComponent::computePeaks()
    {
        peakMin.clear();
        peakMax.clear();
        if (audio == nullptr)
            return;
        const int n = audio->getNumSamples();
        for (int c = 0; c < audio->getNumChannels(); ++c)
        {
            const auto* d = audio->getReadPointer (c);
            std::vector<float> lo, hi;
            lo.reserve (static_cast<size_t> (n / peakBin + 1));
            hi.reserve (static_cast<size_t> (n / peakBin + 1));
            for (int start = 0; start < n; start += peakBin)
            {
                const auto range = juce::FloatVectorOperations::findMinAndMax (d + start, std::min (peakBin, n - start));
                lo.push_back (range.getStart());
                hi.push_back (range.getEnd());
            }
            peakMin.push_back (std::move (lo));
            peakMax.push_back (std::move (hi));
        }
    }

    void EditorComponent::publishMaterial()
    {
        if (audio == nullptr)
        {
            player.replaceTrack (nullptr).reset();
            return;
        }
        auto t = std::make_unique<practice::Track>();
        t->shared = audio;
        t->sampleRate = sampleRate;
        t->originalChannels = audio->getNumChannels();
        player.replaceTrack (std::move (t)).reset();
    }

    void EditorComponent::setDocument (juce::AudioBuffer<float> newAudio, double newSampleRate, const juce::String& newName, const juce::File& file)
    {
        stopPlayback();
        undoStack.clear();
        redoStack.clear();
        selection = {};
        cursor = 0;
        currentFile = file;
        name = newName.isNotEmpty() ? newName : u ("Sin título");
        dirty = false;
        setAudio (std::make_shared<const juce::AudioBuffer<float>> (std::move (newAudio)), newSampleRate);
        player.seek (0.0);
        zoomToFit();
        refreshAll();
    }

    // =====================================================================================
    void EditorComponent::setSelection (juce::int64 start, juce::int64 end)
    {
        const auto length = getLength();
        selection.start = juce::jlimit (juce::int64 (0), length, std::min (start, end));
        selection.end = juce::jlimit (juce::int64 (0), length, std::max (start, end));
        if (! selection.isEmpty())
            cursor = selection.start;
        if (! fromSpectral)
            spectral->forgetShapes();
        refreshAll();
    }

    void EditorComponent::clearSelection()
    {
        selection = {};
        if (! fromSpectral)
            spectral->forgetShapes();
        refreshAll();
    }

    void EditorComponent::setCursor (juce::int64 sample)
    {
        cursor = juce::jlimit (juce::int64 (0), getLength(), sample);
        playStop = -1;
        player.seek (static_cast<double> (cursor) / sampleRate);
        // Que el cursor se vea
        const double x = static_cast<double> (cursor);
        if (x < waveform->viewStart || x > waveform->viewStart + waveform->visibleSamples())
        {
            waveform->viewStart = x - waveform->visibleSamples() * 0.1;
            waveform->clampView();
        }
        refreshAll();
    }

    std::pair<std::size_t, std::size_t> EditorComponent::rangeOrAll() const
    {
        if (selection.isEmpty())
            return { 0, static_cast<std::size_t> (getLength()) };
        return { static_cast<std::size_t> (selection.start), static_cast<std::size_t> (selection.end) };
    }

    bool EditorComponent::needsSelection()
    {
        if (audio == nullptr || busy)
            return false;
        if (selection.isEmpty())
        {
            statusLabel.setText (u ("Primero selecciona un tramo: arrastra sobre la onda."), juce::dontSendNotification);
            return false;
        }
        return true;
    }

    // =====================================================================================
    void EditorComponent::pushUndo (const juce::String& actionName)
    {
        UndoState st;
        st.audio = audio;
        st.sampleRate = sampleRate;
        st.selection = selection;
        st.cursor = cursor;
        st.dirty = dirty;
        st.name = actionName;
        undoStack.push_back (std::move (st));
        redoStack.clear();
        trimUndo();
    }

    void EditorComponent::trimUndo()
    {
        // Límite de memoria (el documento actual no cuenta) y, como mucho, 200 pasos
        juce::int64 total = 0;
        for (const auto& st : undoStack)
            total += bytesOf (*st.audio);
        for (const auto& st : redoStack)
            total += bytesOf (*st.audio);
        while ((total > undoMemoryLimit || undoStack.size() > 200) && ! undoStack.empty())
        {
            total -= bytesOf (*undoStack.front().audio);
            undoStack.pop_front();
        }
    }

    void EditorComponent::commit (const juce::String& actionName, edit::Channels&& channels, Selection newSelection, juce::int64 newCursor)
    {
        pushUndo (actionName);
        const auto length = static_cast<int> (edit::length (channels));
        auto buffer = std::make_shared<juce::AudioBuffer<float>> (static_cast<int> (channels.size()), length);
        for (size_t c = 0; c < channels.size(); ++c)
            buffer->copyFrom (static_cast<int> (c), 0, channels[c].data(), length);
        channels.clear();
        const bool wasPlaying = player.isPlaying();
        selection = newSelection;
        cursor = newCursor;
        dirty = true;
        setAudio (std::move (buffer), sampleRate);
        if (! wasPlaying)
            player.seek (static_cast<double> (cursor) / sampleRate);
        statusLabel.setText (actionName, juce::dontSendNotification);
        refreshAll();
    }

    bool EditorComponent::applyEdit (const juce::String& actionName, const EditFn& fn)
    {
        if (audio == nullptr || busy)
            return false;
        auto channels = toChannels (*audio);
        auto newSelection = selection;
        auto newCursor = cursor;
        if (! fn (channels, newSelection, newCursor))
            return false;
        if (edit::length (channels) > static_cast<std::size_t> (std::numeric_limits<int>::max() - 1))
        {
            showMessage (u ("Editor"), u ("El archivo quedaría demasiado largo."), true);
            return false;
        }
        const auto length = static_cast<juce::int64> (edit::length (channels));
        newSelection.start = juce::jlimit (juce::int64 (0), length, newSelection.start);
        newSelection.end = juce::jlimit (newSelection.start, length, newSelection.end);
        commit (actionName, std::move (channels), newSelection, juce::jlimit (juce::int64 (0), length, newCursor));
        return true;
    }

    bool EditorComponent::undo()
    {
        if (undoStack.empty() || busy)
            return false;
        UndoState current { audio, sampleRate, selection, cursor, dirty, undoStack.back().name };
        auto st = std::move (undoStack.back());
        undoStack.pop_back();
        redoStack.push_back (std::move (current));
        selection = st.selection;
        cursor = st.cursor;
        dirty = st.dirty;
        setAudio (st.audio, st.sampleRate);
        player.seek (static_cast<double> (cursor) / sampleRate);
        statusLabel.setText (u ("Deshecho: ") + st.name, juce::dontSendNotification);
        refreshAll();
        return true;
    }

    bool EditorComponent::redo()
    {
        if (redoStack.empty() || busy)
            return false;
        auto st = std::move (redoStack.back());
        redoStack.pop_back();
        undoStack.push_back ({ audio, sampleRate, selection, cursor, dirty, st.name });
        selection = st.selection;
        cursor = st.cursor;
        dirty = st.dirty;
        setAudio (st.audio, st.sampleRate);
        player.seek (static_cast<double> (cursor) / sampleRate);
        statusLabel.setText (u ("Rehecho: ") + st.name, juce::dontSendNotification);
        refreshAll();
        return true;
    }

    // =====================================================================================
    bool EditorComponent::copy()
    {
        if (! needsSelection())
            return false;
        clipboard = edit::copyRange (toChannels (*audio), static_cast<std::size_t> (selection.start), static_cast<std::size_t> (selection.end));
        clipboardRate = sampleRate;
        statusLabel.setText (u ("Copiado: ") + number (static_cast<double> (selection.length()) / sampleRate, 3) + " s", juce::dontSendNotification);
        refreshAll();
        return true;
    }

    bool EditorComponent::cut()
    {
        if (! needsSelection() || ! copy())
            return false;
        return applyEdit (u ("Cortar"), [] (edit::Channels& a, Selection& sel, juce::int64& cur)
        {
            edit::eraseRange (a, static_cast<std::size_t> (sel.start), static_cast<std::size_t> (sel.end));
            cur = sel.start;
            sel = {};
            return true;
        });
    }

    bool EditorComponent::paste()
    {
        if (audio == nullptr || busy || clipboard.empty())
            return false;
        const auto clip = resample (clipboard, clipboardRate, sampleRate);
        return applyEdit (u ("Pegar"), [&clip] (edit::Channels& a, Selection& sel, juce::int64& cur)
        {
            juce::int64 at = cur;
            if (! sel.isEmpty())
            {
                edit::eraseRange (a, static_cast<std::size_t> (sel.start), static_cast<std::size_t> (sel.end));
                at = sel.start;
            }
            edit::insert (a, static_cast<std::size_t> (at), clip);
            const auto n = static_cast<juce::int64> (edit::length (clip));
            sel = { at, at + n };            // lo pegado queda seleccionado
            cur = at + n;
            return true;
        });
    }

    bool EditorComponent::deleteSelection()
    {
        if (! needsSelection())
            return false;
        return applyEdit (u ("Borrar"), [] (edit::Channels& a, Selection& sel, juce::int64& cur)
        {
            edit::eraseRange (a, static_cast<std::size_t> (sel.start), static_cast<std::size_t> (sel.end));
            cur = sel.start;
            sel = {};
            return true;
        });
    }

    bool EditorComponent::cropToSelection()
    {
        if (! needsSelection())
            return false;
        return applyEdit (u ("Recortar"), [] (edit::Channels& a, Selection& sel, juce::int64& cur)
        {
            edit::cropTo (a, static_cast<std::size_t> (sel.start), static_cast<std::size_t> (sel.end));
            sel = {};
            cur = 0;
            return true;
        });
    }

    bool EditorComponent::silenceSelection()
    {
        if (! needsSelection())
            return false;
        return applyEdit (u ("Silencio"), [] (edit::Channels& a, Selection& sel, juce::int64&)
        {
            edit::silence (a, static_cast<std::size_t> (sel.start), static_cast<std::size_t> (sel.end));
            return true;
        });
    }

    bool EditorComponent::insertSilence (double seconds)
    {
        if (audio == nullptr || busy || ! (seconds > 0.0) || seconds > 3600.0)
            return false;
        const auto count = static_cast<std::size_t> (std::llround (seconds * sampleRate));
        return applyEdit (u ("Insertar silencio"), [count] (edit::Channels& a, Selection& sel, juce::int64& cur)
        {
            edit::insertSilence (a, static_cast<std::size_t> (cur), count);
            sel = { cur, cur + static_cast<juce::int64> (count) };
            return true;
        });
    }

    bool EditorComponent::fade (bool fadeIn, edit::FadeCurve curve)
    {
        if (! needsSelection())
            return false;
        return applyEdit (fadeIn ? u ("Fundido de entrada") : u ("Fundido de salida"), [fadeIn, curve] (edit::Channels& a, Selection& sel, juce::int64&)
        {
            edit::fade (a, static_cast<std::size_t> (sel.start), static_cast<std::size_t> (sel.end), fadeIn, curve);
            return true;
        });
    }

    bool EditorComponent::changeGain (double db)
    {
        if (audio == nullptr || busy || ! std::isfinite (db) || std::abs (db) > 60.0)
            return false;
        const auto range = rangeOrAll();
        const auto from = range.first, to = range.second;
        return applyEdit (u ("Volumen ") + (db >= 0.0 ? "+" : "") + number (db, 1) + " dB", [db, from, to] (edit::Channels& a, Selection&, juce::int64&)
        {
            edit::gain (a, from, to, db);
            return true;
        });
    }

    bool EditorComponent::normalizePeak (double targetDb)
    {
        if (audio == nullptr || busy || ! std::isfinite (targetDb) || targetDb > 0.0 || targetDb < -60.0)
            return false;
        const auto range = rangeOrAll();
        const auto from = range.first, to = range.second;
        return applyEdit (u ("Normalizar a ") + number (targetDb, 1) + " dBFS", [targetDb, from, to] (edit::Channels& a, Selection&, juce::int64&)
        {
            if (edit::peakDb (a, from, to) <= -99.0)
                return false;
            edit::normalizePeak (a, from, to, targetDb);
            return true;
        });
    }

    bool EditorComponent::reverse()
    {
        if (audio == nullptr || busy)
            return false;
        const auto range = rangeOrAll();
        const auto from = range.first, to = range.second;
        return applyEdit (u ("Dar la vuelta"), [from, to] (edit::Channels& a, Selection&, juce::int64&)
        {
            edit::reverse (a, from, to);
            return true;
        });
    }

    bool EditorComponent::invert()
    {
        if (audio == nullptr || busy)
            return false;
        const auto range = rangeOrAll();
        const auto from = range.first, to = range.second;
        return applyEdit (u ("Invertir la polaridad"), [from, to] (edit::Channels& a, Selection&, juce::int64&)
        {
            edit::invert (a, from, to);
            return true;
        });
    }

    bool EditorComponent::removeDc()
    {
        if (audio == nullptr || busy)
            return false;
        const double sr = sampleRate;
        return applyEdit (u ("Quitar la continua"), [sr] (edit::Channels& a, Selection&, juce::int64&)
        {
            edit::removeDc (a, sr);
            return true;
        });
    }

    bool EditorComponent::setChannelCount (int channels)
    {
        if (audio == nullptr || busy || (channels != 1 && channels != 2) || audio->getNumChannels() == channels)
            return false;
        return applyEdit (channels == 1 ? u ("Pasar a mono") : u ("Pasar a estéreo"), [channels] (edit::Channels& a, Selection&, juce::int64&)
        {
            edit::setChannelCount (a, channels);
            return true;
        });
    }

    bool EditorComponent::learnNoise()
    {
        if (! needsSelection())
            return false;
        const auto fft = 2048;
        if (selection.length() < fft)
        {
            showMessage (u ("Quitar ruido"), u ("El tramo de ruido es demasiado corto: selecciona al menos ") + number (fft / sampleRate * 1000.0, 0)
                                                 + u (" ms (mejor medio segundo o más)."));
            return false;
        }
        noiseProfile = edit::learnNoise (toChannels (*audio), static_cast<std::size_t> (selection.start), static_cast<std::size_t> (selection.end), fft);
        statusLabel.setText (noiseProfile.isValid() ? u ("Ruido aprendido. Ahora selecciona lo que quieras limpiar (o nada, para todo) y quítalo.")
                                                    : u ("No se ha podido aprender el ruido."),
                             juce::dontSendNotification);
        refreshAll();
        return noiseProfile.isValid();
    }

    bool EditorComponent::denoise (const edit::DenoiseSettings& s, bool background)
    {
        if (audio == nullptr || busy || ! noiseProfile.isValid())
            return false;
        const auto range = rangeOrAll();
        const auto from = range.first, to = range.second;
        const auto profile = noiseProfile;
        const auto actionName = u ("Quitar ruido (") + number (s.reductionDb, 0) + " dB)";
        return runLongEdit (actionName, u ("Quitando el ruido..."), background, [from, to, profile, s] (edit::Channels& a, const auto& keepGoing)
        {
            return edit::denoise (a, from, to, profile, s, keepGoing);
        });
    }

    bool EditorComponent::normalizeLoudness (double targetLufs, double ceilingDbTp, bool background)
    {
        if (audio == nullptr || busy || ! std::isfinite (targetLufs) || targetLufs > 0.0 || targetLufs < -50.0
            || ! std::isfinite (ceilingDbTp) || ceilingDbTp > 0.0 || ceilingDbTp < -12.0)
            return false;
        const auto range = rangeOrAll();
        const auto from = range.first, to = range.second;
        const double sr = sampleRate;
        const auto actionName = u ("Normalizar a ") + number (targetLufs, 1) + " LUFS";
        return runLongEdit (actionName, u ("Normalizando la sonoridad..."), background,
                            [from, to, sr, targetLufs, ceilingDbTp] (edit::Channels& a, const auto& keepGoing)
        {
            return edit::normalizeLoudness (a, from, to, sr, targetLufs, ceilingDbTp, keepGoing);
        });
    }

    bool EditorComponent::runLongEdit (const juce::String& actionName, const juce::String& title, bool background, LongEdit work,
                                       std::function<void (bool, bool)> finished)
    {
        if (audio == nullptr || busy)
            return false;
        if (! background)
        {
            const bool ok = applyEdit (actionName, [&] (edit::Channels& a, Selection&, juce::int64&) { return work (a, [] (double) { return true; }); });
            if (finished)
                finished (ok, false);
            return ok;
        }
        auto source = audio;
        auto result = std::make_shared<edit::Channels>();
        auto worked = std::make_shared<bool> (false);
        busy = true;
        stopPlayback();
        refreshAll();
        std::weak_ptr<bool> weak = alive;
        auto* job = new Job (title,
            [source, result, worked, work = std::move (work)] (Job& j)
            {
                *result = toChannels (*source);
                *worked = work (*result, [&j] (double p) { return j.keepGoing (p); });
                return juce::String();
            },
            [this, weak, result, worked, actionName, source, finished = std::move (finished)] (juce::String, bool cancelled)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                const bool applied = ! cancelled && *worked && source == audio;
                if (applied)
                    commit (actionName, std::move (*result), selection, cursor);
                refreshAll();
                if (finished)
                    finished (applied, cancelled);
            });
        job->launchThread();
        return true;
    }

    // =====================================================================================
    // Reparar
    // =====================================================================================
    bool EditorComponent::removeClicks (const dsp::repair::ClickSettings& s, bool background)
    {
        if (audio == nullptr || busy)
            return false;
        const auto range = rangeOrAll();
        auto report = std::make_shared<dsp::repair::ClickReport>();
        return runLongEdit (u ("Quitar clics"), u ("Buscando clics..."), background,
            [range, s, report, sr = sampleRate] (edit::Channels& a, const auto& keepGoing)
            {
                return dsp::repair::removeClicks (a, range.first, range.second, sr, s, report.get(), keepGoing) && report->clicks > 0;
            },
            [this, report] (bool applied, bool cancelled)
            {
                if (cancelled)
                    return;
                statusLabel.setText (applied ? u ("Clics reparados: ") + juce::String (static_cast<juce::int64> (report->clicks))
                                             : u ("No se han encontrado clics. Con más sensibilidad se buscan también los más finos."),
                                     juce::dontSendNotification);
            });
    }

    bool EditorComponent::rebuildSelection()
    {
        if (! needsSelection())
            return false;
        const auto from = static_cast<std::size_t> (selection.start), to = static_cast<std::size_t> (selection.end);
        const bool ok = applyEdit (u ("Rehacer el corte"), [&] (edit::Channels& a, Selection&, juce::int64&)
        {
            return dsp::repair::rebuild (a, from, to, sampleRate);
        });
        if (! ok)
            showMessage (u ("Rehacer el corte"), u ("La selección tiene que durar como mucho 20 ms y tener sonido a los dos lados. "
                                                   "Acerca la vista con Ctrl+rueda para ajustarla al corte."));
        return ok;
    }

    bool EditorComponent::removeHum (const dsp::repair::HumSettings& s, bool background)
    {
        if (audio == nullptr || busy || ! s.hum.found())
            return false;
        const auto range = rangeOrAll();
        return runLongEdit (u ("Quitar zumbido (") + number (s.hum.frequency, 2) + " Hz)", u ("Quitando el zumbido..."), background,
            [range, s, sr = sampleRate] (edit::Channels& a, const auto& keepGoing)
            {
                return dsp::repair::removeHum (a, range.first, range.second, sr, s, keepGoing);
            });
    }

    bool EditorComponent::removeReverb (const dsp::DereverbSettings& s, bool background)
    {
        if (audio == nullptr || busy)
            return false;
        const auto range = rangeOrAll();
        return runLongEdit (u ("Quitar reverberación"), u ("Quitando la reverberación..."), background,
            [range, s, sr = sampleRate] (edit::Channels& a, const auto& keepGoing) { return dsp::removeReverb (a, range.first, range.second, sr, s, keepGoing); },
            [this] (bool applied, bool cancelled)
            {
                if (! applied && ! cancelled)
                    statusLabel.setText (u ("La selección es demasiado corta para quitarle la reverberación."), juce::dontSendNotification);
            });
    }

    void EditorComponent::showSpectral (bool show)
    {
        if (show == isSpectralShown())
            return;
        spectral->setVisible (show);
        settings.setValue (Keys::spectralShown, show);
        if (! show)
            spectral->clearShapes();
        resized();
    }

    bool EditorComponent::applySpectral (const std::vector<dsp::spectral::Shape>& shapes, const dsp::spectral::Settings& s, bool background)
    {
        if (audio == nullptr || busy || shapes.empty())
            return false;
        using dsp::spectral::Operation;
        const auto actionName = s.operation == Operation::heal ? u ("Rellenar en el espectro") : s.operation == Operation::isolate ? u ("Dejar solo lo elegido")
                                : s.gainDb <= -80.0 ? u ("Borrar en el espectro") : u ("Volumen en el espectro");
        return runLongEdit (actionName, u ("Cambiando el espectro..."), background,
            [shapes, s, sr = sampleRate] (edit::Channels& a, const auto& keepGoing) { return dsp::spectral::apply (a, sr, shapes, s, keepGoing); },
            [this, s] (bool applied, bool cancelled)
            {
                if (! applied && ! cancelled)
                    statusLabel.setText (s.operation == Operation::heal ? u ("Para rellenar, elige como mucho 20 segundos.") : u ("Ahí no hay nada que cambiar."), juce::dontSendNotification);
            });
    }

    void EditorComponent::measureReverbThenAsk()
    {
        if (audio == nullptr || busy)
            return;
        const auto range = rangeOrAll();
        auto source = audio;
        auto seconds = std::make_shared<double> (0.0);
        busy = true;
        refreshAll();
        std::weak_ptr<bool> weak = alive;
        auto* job = new Job (u ("Midiendo la sala..."),
            [source, seconds, range, sr = sampleRate] (Job& j)
            {
                j.keepGoing (-1.0);
                *seconds = dsp::estimateReverbTime (toChannels (*source), range.first, range.second, sr);
                return juce::String();
            },
            [this, weak, seconds, source] (juce::String, bool cancelled)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                refreshAll();
                if (! cancelled && source == audio)
                    askReverb (*seconds);
            });
        job->launchThread();
    }

    void EditorComponent::askReverb (double measured)
    {
        const auto text = (measured > 0.0 ? u ("La sala tarda unos ") + number (measured, 1) + u (" s en apagarse. El valor sale de medirlo; puedes cambiarlo.")
                                          : u ("No se ha podido medir la sala. Indica lo que tarda en apagarse: 0,3-0,6 s en una habitación, 1-2 s en un local grande."))
                        + "\n\n" + u ("Funciona mejor con una voz o un instrumento solos que con una mezcla. Compara con Deshacer.");
        auto* w = new juce::AlertWindow (u ("Quitar la reverberación"), text, juce::MessageBoxIconType::QuestionIcon, this);
        w->addTextEditor ("amount", number (settings.getDoubleValue (Keys::reverbAmount, 70.0), 0), u ("Cantidad (10-100 %):"));
        w->addTextEditor ("decay", number (measured > 0.0 ? measured : 0.6, 1), u ("Duración de la sala (0,1-8 s):"));
        w->addButton (u ("Quitar reverberación"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int result)
        {
            if (weak.lock() == nullptr || result != 1)
                return;
            const double percent = juce::jlimit (10.0, 100.0, parseNumber (w->getTextEditorContents ("amount"), 70.0));
            settings.setValue (Keys::reverbAmount, percent);
            removeReverb ({ percent / 100.0, juce::jlimit (0.1, 8.0, parseNumber (w->getTextEditorContents ("decay"), 0.6)) });
        }), true);
    }

    void EditorComponent::showRepairMenu()
    {
        if (audio == nullptr || busy)
            return;
        const auto scope = selection.isEmpty() ? u (" (todo)") : u (" (selección)");
        juce::PopupMenu menu;
        menu.addItem (1, u ("Quitar clics y crujidos...") + scope);
        menu.addItem (2, u ("Rehacer la selección (un corte de hasta 20 ms)"), ! selection.isEmpty());
        menu.addSeparator();
        menu.addItem (3, u ("Quitar el zumbido de la red...") + scope);
        menu.addItem (4, u ("Quitar la reverberación...") + scope);
        std::weak_ptr<bool> weak = alive;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&repairButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr)
                return;
            switch (r)
            {
                case 1: askClicks(); break;
                case 2: rebuildSelection(); break;
                case 3: findHumThenAsk(); break;
                case 4: measureReverbThenAsk(); break;
                default: break;
            }
        });
    }

    void EditorComponent::askClicks()
    {
        auto* w = new juce::AlertWindow (u ("Quitar clics y crujidos"),
                                         u ("Sensibilidad: con 1 solo se quitan los chasquidos evidentes; con 10, también el crujido fino de un vinilo "
                                            "(puede tocar algún ataque). Compara con Deshacer."),
                                         juce::MessageBoxIconType::QuestionIcon, this);
        w->addTextEditor ("sensitivity", number (settings.getDoubleValue (Keys::clicks, 5.0), 0), u ("Sensibilidad (1-10):"));
        w->addButton (u ("Quitar clics"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int result)
        {
            if (weak.lock() == nullptr || result != 1)
                return;
            dsp::repair::ClickSettings s;
            s.sensitivity = juce::jlimit (1.0, 10.0, parseNumber (w->getTextEditorContents ("sensitivity"), 5.0));
            settings.setValue (Keys::clicks, s.sensitivity);
            removeClicks (s);
        }), true);
    }

    void EditorComponent::findHumThenAsk()
    {
        if (audio == nullptr || busy)
            return;
        const auto range = rangeOrAll();
        auto source = audio;
        auto hum = std::make_shared<dsp::repair::Hum>();
        busy = true;
        refreshAll();
        std::weak_ptr<bool> weak = alive;
        auto* job = new Job (u ("Buscando el zumbido..."),
            [source, hum, range, sr = sampleRate] (Job& j)
            {
                j.keepGoing (-1.0);
                *hum = dsp::repair::findHum (toChannels (*source), range.first, range.second, sr);
                return juce::String();
            },
            [this, weak, hum, source] (juce::String, bool cancelled)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                refreshAll();
                if (! cancelled && source == audio)
                    askHum (*hum);
            });
        job->launchThread();
    }

    void EditorComponent::askHum (const dsp::repair::Hum& found)
    {
        const auto text = found.found()
            ? u ("Hay un zumbido fijo de ") + number (found.frequency, 2) + u (" Hz. Estos valores salen de medirlo; puedes cambiarlos.")
            : u ("No se ha encontrado un zumbido claro. Si lo oyes, indica la frecuencia de la red: 50 Hz en Europa, 60 Hz en Norteamérica.");
        auto* w = new juce::AlertWindow (u ("Quitar el zumbido de la red"), text, juce::MessageBoxIconType::QuestionIcon, this);
        w->addTextEditor ("frequency", number (found.found() ? found.frequency : 50.0, 2), u ("Frecuencia (Hz):"));
        w->addTextEditor ("harmonics", juce::String (found.found() ? found.harmonics.back() : 8), u ("Armónicos (1-40):"));
        w->addTextEditor ("reduction", number (settings.getDoubleValue (Keys::humReduction, 40.0), 0), u ("Reducción (3-80 dB):"));
        w->addButton (u ("Quitar zumbido"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int result)
        {
            if (weak.lock() == nullptr || result != 1)
                return;
            dsp::repair::HumSettings s;
            s.hum = dsp::repair::Hum::upTo (juce::jlimit (20.0, 500.0, parseNumber (w->getTextEditorContents ("frequency"), 50.0)),
                                            juce::jlimit (1, dsp::repair::maxHarmonics, w->getTextEditorContents ("harmonics").getIntValue()));
            s.reductionDb = juce::jlimit (3.0, 80.0, parseNumber (w->getTextEditorContents ("reduction"), 40.0));
            settings.setValue (Keys::humReduction, s.reductionDb);
            removeHum (s);
        }), true);
    }

    // =====================================================================================
    void EditorComponent::showEffectsMenu()
    {
        if (audio == nullptr || busy)
            return;
        const bool sel = ! selection.isEmpty();
        const auto scope = sel ? u (" (selección)") : u (" (todo)");
        juce::PopupMenu curves;
        const int curve = settings.getIntValue (Keys::fadeCurve, 1);
        curves.addItem (20, u ("Lineal"), true, curve == 0);
        curves.addItem (21, u ("Igual potencia (natural)"), true, curve == 1);
        curves.addItem (22, u ("Logarítmica (en dB: lenta al principio)"), true, curve == 2);

        juce::PopupMenu menu;
        menu.addItem (1, u ("Volumen...") + scope);
        menu.addItem (2, u ("Dar la vuelta") + scope);
        menu.addItem (3, u ("Invertir la polaridad") + scope);
        menu.addItem (4, u ("Quitar la continua (todo)"));
        menu.addSeparator();
        menu.addItem (5, u ("Pasar a mono"), audio->getNumChannels() == 2);
        menu.addItem (6, u ("Pasar a estéreo"), audio->getNumChannels() == 1);
        menu.addSeparator();
        menu.addItem (7, u ("Insertar silencio en el cursor..."));
        menu.addItem (8, u ("Seleccionar todo (Ctrl+A)"));
        menu.addSubMenu (u ("Curva de los fundidos"), curves);
        std::weak_ptr<bool> weak = alive;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&effectsButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr)
                return;
            switch (r)
            {
                case 1: askGain(); break;
                case 2: reverse(); break;
                case 3: invert(); break;
                case 4: removeDc(); break;
                case 5: setChannelCount (1); break;
                case 6: setChannelCount (2); break;
                case 7: askInsertSilence(); break;
                case 8: setSelection (0, getLength()); break;
                case 20: case 21: case 22: settings.setValue (Keys::fadeCurve, r - 20); break;
                default: break;
            }
        });
    }

    void EditorComponent::askGain()
    {
        auto* w = new juce::AlertWindow (u ("Volumen"), u ("Cuántos dB subir (positivo) o bajar (negativo). +6 dB es el doble de amplitud."),
                                         juce::MessageBoxIconType::QuestionIcon, this);
        w->addTextEditor ("db", number (settings.getDoubleValue (Keys::gain, -3.0), 1), u ("dB:"));
        w->addButton (u ("Aplicar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int r)
        {
            if (weak.lock() == nullptr || r != 1)
                return;
            const double db = juce::jlimit (-60.0, 60.0, parseNumber (w->getTextEditorContents ("db"), 0.0));
            settings.setValue (Keys::gain, db);
            if (std::abs (db) > 0.0)
                changeGain (db);
        }), true);
    }

    void EditorComponent::askNormalize()
    {
        if (audio == nullptr || busy)
            return;
        auto* w = new juce::AlertWindow (u ("Normalizar"),
                                         (selection.isEmpty() ? u ("Se aplica a todo el archivo.") : u ("Se aplica a la selección.")) + "\n"
                                             + u ("Pico: el punto más alto llega al valor. Sonoridad: lo que se oye llega al valor, con limitador de pico real a -1 dBTP."),
                                         juce::MessageBoxIconType::QuestionIcon, this);
        w->addComboBox ("mode", { u ("Pico (dBFS)"), u ("Sonoridad (LUFS)") }, u ("Modo:"));
        w->addTextEditor ("peak", number (settings.getDoubleValue (Keys::peak, -1.0), 1), u ("Pico (dBFS):"));
        w->addTextEditor ("lufs", number (settings.getDoubleValue (Keys::lufs, -14.0), 1), u ("Sonoridad (LUFS): -14 plataformas, -16 podcast, -23 radio y TV"));
        w->addButton (u ("Aplicar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int r)
        {
            if (weak.lock() == nullptr || r != 1)
                return;
            const double peak = juce::jlimit (-60.0, 0.0, parseNumber (w->getTextEditorContents ("peak"), -1.0));
            const double lufs = juce::jlimit (-50.0, -5.0, parseNumber (w->getTextEditorContents ("lufs"), -14.0));
            settings.setValue (Keys::peak, peak);
            settings.setValue (Keys::lufs, lufs);
            if (w->getComboBoxComponent ("mode")->getSelectedItemIndex() == 1)
                normalizeLoudness (lufs, -1.0);
            else
                normalizePeak (peak);
        }), true);
    }

    void EditorComponent::askInsertSilence()
    {
        auto* w = new juce::AlertWindow (u ("Insertar silencio"), u ("Segundos de silencio que se meten en el cursor (lo de después se retrasa)."),
                                         juce::MessageBoxIconType::QuestionIcon, this);
        w->addTextEditor ("s", number (settings.getDoubleValue (Keys::silence, 1.0), 2), u ("Segundos:"));
        w->addButton (u ("Insertar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int r)
        {
            if (weak.lock() == nullptr || r != 1)
                return;
            const double s = juce::jlimit (0.0, 3600.0, parseNumber (w->getTextEditorContents ("s"), 0.0));
            settings.setValue (Keys::silence, s);
            if (s > 0.0)
                insertSilence (s);
        }), true);
    }

    void EditorComponent::askDenoise()
    {
        if (audio == nullptr || busy)
            return;
        juce::PopupMenu menu;
        menu.addItem (1, u ("1. Aprender el ruido de la selección"), ! selection.isEmpty());
        menu.addItem (2, u ("2. Quitar ruido...") + (selection.isEmpty() ? u (" (todo)") : u (" (selección)")), noiseProfile.isValid());
        if (! noiseProfile.isValid())
            menu.addItem (3, u ("Aún no hay ruido aprendido: selecciona un tramo con solo ruido"), false);
        std::weak_ptr<bool> weak = alive;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&noiseButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr)
                return;
            if (r == 1)
                learnNoise();
            if (r != 2)
                return;
            auto* w = new juce::AlertWindow (u ("Quitar ruido"),
                                             u ("Reducción: cuánto se baja el ruido como mucho. Sensibilidad: más, quita más (y más riesgo de que suene a agua)."),
                                             juce::MessageBoxIconType::QuestionIcon, this);
            w->addTextEditor ("reduction", number (settings.getDoubleValue (Keys::reduction, 12.0), 0), u ("Reducción (3-40 dB):"));
            w->addTextEditor ("sensitivity", number (settings.getDoubleValue (Keys::sensitivity, 2.0), 1), u ("Sensibilidad (1-4):"));
            w->addButton (u ("Quitar ruido"), 1, juce::KeyPress (juce::KeyPress::returnKey));
            w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
            w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int result)
            {
                if (weak.lock() == nullptr || result != 1)
                    return;
                edit::DenoiseSettings s;
                s.reductionDb = juce::jlimit (3.0, 40.0, parseNumber (w->getTextEditorContents ("reduction"), 12.0));
                s.sensitivity = juce::jlimit (1.0, 4.0, parseNumber (w->getTextEditorContents ("sensitivity"), 2.0));
                settings.setValue (Keys::reduction, s.reductionDb);
                settings.setValue (Keys::sensitivity, s.sensitivity);
                denoise (s);
            }), true);
        });
    }

    // =====================================================================================
    void EditorComponent::openDialog()
    {
        if (busy)
            return;
        auto folder = fileFromPath (settings.getValue (Keys::folder));
        if (! folder.isDirectory())
            folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> (u ("Abrir un archivo de audio"), folder, practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this, weak] (const juce::FileChooser& fc)
            {
                if (weak.lock() != nullptr && fc.getResult() != juce::File())
                    open (fc.getResult());
            });
    }

    bool EditorComponent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return ! busy && files.size() == 1 && juce::File (files[0]).existsAsFile();
    }

    void EditorComponent::filesDropped (const juce::StringArray& files, int, int)
    {
        if (! files.isEmpty())
            open (juce::File (files[0]));
    }

    void EditorComponent::confirmDiscard (std::function<void()> then)
    {
        if (! hasUnsavedChanges())
        {
            then();
            return;
        }
        std::weak_ptr<bool> weak = alive;
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                                               .withTitle (u ("Cambios sin guardar"))
                                                               .withMessage (u ("«") + name + u ("» tiene cambios sin guardar. ¿Descartarlos?"))
                                                               .withButton (u ("Descartar"))
                                                               .withButton (u ("Cancelar"))
                                                               .withAssociatedComponent (this),
                                      [weak, then] (int r)
                                      {
                                          if (weak.lock() != nullptr && r == 1)
                                              then();
                                      });
    }

    void EditorComponent::open (const juce::File& file)
    {
        if (busy || ! file.existsAsFile())
            return;
        std::weak_ptr<bool> weak = alive;
        confirmDiscard ([this, weak, file]
        {
            if (weak.lock() != nullptr)
                openNow (file);
        });
    }

    void EditorComponent::openNow (const juce::File& file)
    {
        busy = true;
        stopPlayback();
        settings.setValue (Keys::folder, file.getParentDirectory().getFullPathName());
        refreshAll();
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        auto loaded = std::make_shared<std::unique_ptr<practice::Track>>();
        std::weak_ptr<bool> weak = alive;
        auto* job = new Job (u ("Abriendo..."),
            [file, ffmpeg, loaded] (Job& j)
            {
                juce::String error;
                j.status (u ("Leyendo ") + file.getFileName() + "...");
                *loaded = practice::loadTrack (file, ffmpeg, error, [&j] { return ! j.keepGoing (-1.0); });
                if (*loaded == nullptr)
                    return error.isNotEmpty() ? error : u ("Cancelado.");
                return juce::String();
            },
            [this, weak, file, loaded] (juce::String error, bool cancelled)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                if (*loaded != nullptr && error.isEmpty() && ! cancelled)
                {
                    auto& track = **loaded;
                    if (track.originalChannels == 1)
                        track.audio.setSize (1, track.audio.getNumSamples(), true);     // un archivo mono sigue siendo mono
                    // Solo se guarda encima si es un formato que sabemos escribir
                    const auto ext = file.getFileExtension().toLowerCase();
                    const bool writable = ext == ".wav" || ext == ".flac" || ext == ".mp3";
                    setDocument (std::move (track.audio), track.sampleRate, file.getFileNameWithoutExtension(), writable ? file : juce::File());
                    if (! writable)
                        statusLabel.setText (u ("Este formato se guarda con «Guardar como...» (WAV, FLAC o MP3)."), juce::dontSendNotification);
                }
                else if (! cancelled && error != u ("Cancelado."))
                    showMessage (u ("Editor de audio"), file.getFileName() + ": " + error, true);
                refreshAll();
            });
        job->launchThread();
    }

    juce::String EditorComponent::saveTo (const juce::File& file, media::AudioFileFormat format)
    {
        if (audio == nullptr)
            return u ("No hay audio.");
        juce::String notice;
        auto error = media::writeAudioFile (toChannels (*audio), sampleRate, file, format, {}, &notice,
                                            fileFromPath (settings.getValue ("converter.ffmpegFolder")));
        if (error.isEmpty())
        {
            dirty = false;
            if (notice.isEmpty())
            {
                currentFile = file;
                name = file.getFileNameWithoutExtension();
            }
            refreshAll();
        }
        return error.isNotEmpty() ? error : notice;
    }

    void EditorComponent::saveInBackground (const juce::File& file, media::AudioFileFormat format)
    {
        if (audio == nullptr || busy)
            return;
        busy = true;
        refreshAll();
        auto source = audio;
        const double sr = sampleRate;
        auto notice = std::make_shared<juce::String>();
        std::weak_ptr<bool> weak = alive;
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        auto* job = new Job (u ("Guardando..."),
            [source, sr, file, format, notice, ffmpeg] (Job& j)
            {
                return media::writeAudioFile (toChannels (*source), sr, file, format, [&j] (double p) { return j.keepGoing (p); }, notice.get(), ffmpeg);
            },
            [this, weak, file, source, notice] (juce::String error, bool cancelled)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                if (cancelled)
                    statusLabel.setText (u ("Guardado cancelado."), juce::dontSendNotification);
                else if (error.isNotEmpty())
                    showMessage (u ("Guardar"), error, true);
                else
                {
                    if (source == audio)
                        dirty = false;
                    if (notice->isNotEmpty())
                        showMessage (u ("Guardar"), *notice);
                    else
                    {
                        currentFile = file;
                        name = file.getFileNameWithoutExtension();
                        statusLabel.setText (u ("Guardado: ") + file.getFullPathName(), juce::dontSendNotification);
                    }
                }
                refreshAll();
            });
        job->launchThread();
    }

    void EditorComponent::save()
    {
        if (audio == nullptr || busy)
            return;
        if (currentFile == juce::File())
        {
            showSaveAsMenu();
            return;
        }
        saveInBackground (currentFile, media::formatForFile (currentFile));
    }

    void EditorComponent::showSaveAsMenu()
    {
        if (audio == nullptr || busy)
            return;
        juce::PopupMenu menu;
        menu.addSectionHeader (u ("Guardar como..."));
        menu.addItem (1, u ("WAV 24 bits (sin pérdidas)"));
        menu.addItem (2, u ("WAV 16 bits con tramado (CD)"));
        menu.addItem (3, u ("FLAC 24 bits (sin pérdidas, ocupa menos)"));
        menu.addItem (4, u ("MP3 320 kbps (con FFmpeg)"));
        std::weak_ptr<bool> weak = alive;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&saveAsButton), [this, weak] (int r)
        {
            if (weak.lock() != nullptr && r >= 1 && r <= 4)
                saveAs (static_cast<media::AudioFileFormat> (r - 1));
        });
    }

    void EditorComponent::saveAs (media::AudioFileFormat format)
    {
        const auto ext = media::extensionFor (format);
        const auto folder = currentFile != juce::File() ? currentFile.getParentDirectory() : editedFolder();
        const auto suggested = uniqueFile (folder, name + u (" (editado)"), ext);
        chooser = std::make_unique<juce::FileChooser> (u ("Guardar como"), suggested, "*" + ext);
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak, format, ext] (const juce::FileChooser& fc)
            {
                if (weak.lock() == nullptr || fc.getResult() == juce::File())
                    return;
                saveInBackground (fc.getResult().withFileExtension (ext.substring (1)), format);
            });
    }

    // =====================================================================================
    juce::String EditorComponent::processFiles (const juce::Array<juce::File>& files, const juce::File& outputFolder,
                                                const edit::BatchSettings& s, media::AudioFileFormat format, const juce::File& ffmpegFolder,
                                                const std::function<bool (double, const juce::String&)>& progress, int* succeeded)
    {
        if (! outputFolder.createDirectory())
            return u ("No se puede crear la carpeta ") + outputFolder.getFullPathName();
        int ok = 0;
        juce::String summary;
        for (int i = 0; i < files.size(); ++i)
        {
            const auto& file = files.getReference (i);
            const double base = static_cast<double> (i) / files.size(), span = 1.0 / files.size();
            const auto label = juce::String (i + 1) + "/" + juce::String (files.size()) + ": " + file.getFileName();
            if (progress && ! progress (base, label))
                return u ("Cancelado.");
            juce::String error;
            auto track = practice::loadTrack (file, ffmpegFolder, error, [&] { return progress && ! progress (base, label); });
            if (track == nullptr)
            {
                if (progress && ! progress (base, label))
                    return u ("Cancelado.");
                summary << "\n" << file.getFileName() << ": " << error;
                continue;
            }
            if (track->originalChannels == 1)
                track->audio.setSize (1, track->audio.getNumSamples(), true);
            auto channels = toChannels (track->audio);
            track->audio.setSize (0, 0);
            if (! edit::processBatch (channels, track->sampleRate, s, [&] (double p) { return ! progress || progress (base + span * 0.8 * p, label); }))
                return u ("Cancelado.");
            const auto output = uniqueFile (outputFolder, file.getFileNameWithoutExtension(), media::extensionFor (format));
            juce::String notice;
            error = media::writeAudioFile (std::move (channels), track->sampleRate, output, format,
                                           [&] (double p) { return ! progress || progress (base + span * (0.8 + 0.2 * p), label); }, &notice, ffmpegFolder);
            if (error == u ("Cancelado."))
                return error;
            if (error.isNotEmpty())
                summary << "\n" << file.getFileName() << ": " << error;
            else
            {
                ++ok;
                summary << "\n" << output.getFileName() << (notice.isNotEmpty() ? u (" (en WAV: falta FFmpeg)") : juce::String());
            }
        }
        if (succeeded != nullptr)
            *succeeded = ok;
        return juce::String (ok) + juce::String::fromUTF8 (amt::i18n::tr (" de ")) + juce::String (files.size()) + u (" archivos en ") + outputFolder.getFullPathName() + "\n" + summary;
    }

    void EditorComponent::askBatch()
    {
        if (busy)
            return;
        auto* w = new juce::AlertWindow (u ("Procesar por lotes"),
                                         u ("Se aplica a cada archivo, en este orden: canales, continua, silencios de los extremos, normalizar y fundidos. "
                                            "Los originales no se tocan: los resultados van a Documentos/AudioMasterTool/Editados."),
                                         juce::MessageBoxIconType::QuestionIcon, this);
        w->addComboBox ("normalize", { u ("No normalizar"), u ("Pico a -1 dBFS"), u ("Pico a -0,1 dBFS"), u ("Sonoridad -14 LUFS (plataformas)"),
                                       u ("Sonoridad -16 LUFS (podcast)"), u ("Sonoridad -23 LUFS (radio y TV, EBU R128)") }, u ("Normalizar:"));
        w->addComboBox ("channels", { u ("Canales como estén"), u ("Pasar a mono"), u ("Pasar a estéreo") }, u ("Canales:"));
        w->addComboBox ("dc", { u ("No"), u ("Sí") }, u ("Quitar la continua:"));
        w->addComboBox ("trim", { u ("No"), u ("Sí (por debajo de -60 dB, deja 50 ms)") }, u ("Quitar silencios del principio y del final:"));
        w->addTextEditor ("fadeIn", "0", u ("Fundido de entrada (ms):"));
        w->addTextEditor ("fadeOut", "0", u ("Fundido de salida (ms):"));
        w->addComboBox ("format", { media::labelFor (media::AudioFileFormat::wav24), media::labelFor (media::AudioFileFormat::wav16),
                                    media::labelFor (media::AudioFileFormat::flac), media::labelFor (media::AudioFileFormat::mp3) }, u ("Guardar en:"));
        w->getComboBoxComponent ("normalize")->setSelectedItemIndex (3);
        w->addButton (u ("Elegir archivos..."), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w] (int r)
        {
            if (weak.lock() == nullptr || r != 1)
                return;
            edit::BatchSettings s;
            switch (w->getComboBoxComponent ("normalize")->getSelectedItemIndex())
            {
                case 1: s.normalize = edit::BatchSettings::Normalize::peak; s.peakDb = -1.0; break;
                case 2: s.normalize = edit::BatchSettings::Normalize::peak; s.peakDb = -0.1; break;
                case 3: s.normalize = edit::BatchSettings::Normalize::loudness; s.targetLufs = -14.0; break;
                case 4: s.normalize = edit::BatchSettings::Normalize::loudness; s.targetLufs = -16.0; break;
                case 5: s.normalize = edit::BatchSettings::Normalize::loudness; s.targetLufs = -23.0; break;
                default: break;
            }
            s.channels = w->getComboBoxComponent ("channels")->getSelectedItemIndex();
            s.removeDc = w->getComboBoxComponent ("dc")->getSelectedItemIndex() == 1;
            s.trimSilence = w->getComboBoxComponent ("trim")->getSelectedItemIndex() == 1;
            s.fadeInMs = juce::jlimit (0.0, 60000.0, parseNumber (w->getTextEditorContents ("fadeIn"), 0.0));
            s.fadeOutMs = juce::jlimit (0.0, 60000.0, parseNumber (w->getTextEditorContents ("fadeOut"), 0.0));
            const auto format = static_cast<media::AudioFileFormat> (juce::jlimit (0, 3, w->getComboBoxComponent ("format")->getSelectedItemIndex()));

            chooser = std::make_unique<juce::FileChooser> (u ("Elige los archivos del lote"), fileFromPath (settings.getValue (Keys::folder)),
                                                           practice::trackPatterns());
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::canSelectMultipleItems,
                [this, weak, s, format] (const juce::FileChooser& fc)
                {
                    if (weak.lock() == nullptr || fc.getResults().isEmpty())
                        return;
                    const auto files = fc.getResults();
                    const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
                    const auto folder = editedFolder().getChildFile (juce::Time::getCurrentTime().formatted ("Lote %Y-%m-%d %H-%M-%S"));
                    auto summary = std::make_shared<juce::String>();
                    auto* job = new Job (u ("Procesando el lote..."),
                        [files, folder, s, format, ffmpeg, summary] (Job& j)
                        {
                            *summary = processFiles (files, folder, s, format, ffmpeg, [&j] (double p, const juce::String& label)
                            {
                                j.status (label);
                                return j.keepGoing (p);
                            });
                            return *summary == u ("Cancelado.") ? *summary : juce::String();
                        },
                        [this, weak, summary] (juce::String error, bool cancelled)
                        {
                            if (weak.lock() == nullptr)
                                return;
                            if (cancelled || error == u ("Cancelado."))
                                showMessage (u ("Lote"), u ("Cancelado. Los archivos ya terminados se han guardado."));
                            else
                                showMessage (u ("Lote"), *summary);
                        });
                    job->launchThread();
                });
        }), true);
    }

    // =====================================================================================
    void EditorComponent::togglePlay()
    {
        if (audio == nullptr)
        {
            openDialog();
            return;
        }
        if (player.isPlaying())
        {
            stopPlayback();
            return;
        }
        if (engine.getStudio().getSampleRate() <= 0.0)
        {
            showMessage (u ("Editor de audio"), u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
            return;
        }
        playStop = -1;
        player.seek (static_cast<double> (cursor >= getLength() ? 0 : cursor) / sampleRate);
        player.play();
        refreshAll();
    }

    void EditorComponent::playSelection()
    {
        if (audio == nullptr || selection.isEmpty())
        {
            togglePlay();
            return;
        }
        if (engine.getStudio().getSampleRate() <= 0.0)
        {
            showMessage (u ("Editor de audio"), u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
            return;
        }
        player.seek (static_cast<double> (selection.start) / sampleRate);
        playStop = selection.end;
        player.play();
        refreshAll();
    }

    void EditorComponent::stopPlayback()
    {
        player.pause();
        playStop = -1;
        refreshAll();
    }

    void EditorComponent::zoom (double factor, double anchorSample)
    {
        if (audio == nullptr)
            return;
        auto& wf = *waveform;
        const double anchorX = (anchorSample - wf.viewStart) / wf.samplesPerPixel;
        wf.samplesPerPixel *= factor;
        wf.clampView();
        wf.viewStart = anchorSample - anchorX * wf.samplesPerPixel;
        wf.clampView();
        refreshAll();
    }

    void EditorComponent::zoomToFit()
    {
        waveform->viewStart = 0.0;
        waveform->samplesPerPixel = 1e12;
        waveform->clampView();
        refreshAll();
    }

    void EditorComponent::zoomToSelection()
    {
        if (audio == nullptr || selection.isEmpty())
            return;
        const double margin = static_cast<double> (selection.length()) * 0.05;
        waveform->samplesPerPixel = (static_cast<double> (selection.length()) + 2.0 * margin) / std::max (1, waveform->getWidth());
        waveform->viewStart = static_cast<double> (selection.start) - margin;
        waveform->clampView();
        refreshAll();
    }

    bool EditorComponent::keyPressed (const juce::KeyPress& key)
    {
        const auto command = keys::find ("editor", key);
        if (command == "open")    { openDialog(); return true; }
        if (command == "save")    { save(); return true; }
        if (command == "save.as") { showSaveAsMenu(); return true; }
        if (audio == nullptr)
            return false;
        if (key == juce::KeyPress::escapeKey) { clearSelection(); return true; }
        const auto moveCursor = [this] (double samples) { setCursor (static_cast<juce::int64> (static_cast<double> (cursor) + samples)); };
        if (command == "play")                { togglePlay(); return true; }
        if (command == "play.selection")      { playSelection(); return true; }
        if (command == "undo")                { undo(); return true; }
        if (command == "redo")                { redo(); return true; }
        if (command == "cut")                 { cut(); return true; }
        if (command == "copy")                { copy(); return true; }
        if (command == "paste")               { paste(); return true; }
        if (command == "select.all")          { setSelection (0, getLength()); return true; }
        if (command == "crop")                { cropToSelection(); return true; }
        if (command == "silence")             { silenceSelection(); return true; }
        if (command == "delete")
        {
            // Con algo elegido en el espectro, se borra eso y no el rato entero
            if (isSpectralShown() && ! spectral->getShapes().empty())
            {
                auto o = spectral->getSettings (dsp::spectral::Operation::gain);
                o.gainDb = -100.0;
                applySpectral (spectral->getShapes(), o);
            }
            else
                deleteSelection();
            return true;
        }
        if (command == "start")               { setCursor (0); return true; }
        if (command == "end")                 { setCursor (getLength()); return true; }
        if (command == "zoom.in")             { zoom (0.5, static_cast<double> (cursor)); return true; }
        if (command == "zoom.out")            { zoom (2.0, static_cast<double> (cursor)); return true; }
        if (command == "zoom.fit")            { zoomToFit(); return true; }
        if (command == "left")                { moveCursor (-sampleRate); return true; }
        if (command == "right")               { moveCursor (sampleRate); return true; }
        if (command == "fine.left")           { moveCursor (-waveform->samplesPerPixel); return true; }
        if (command == "fine.right")          { moveCursor (waveform->samplesPerPixel); return true; }
        return false;
    }

    // =====================================================================================
    juce::String EditorComponent::timeText (juce::int64 sample, bool precise) const
    {
        const double t = static_cast<double> (sample) / sampleRate;
        const int minutes = static_cast<int> (t / 60.0);
        const double secs = t - minutes * 60.0;
        if (! precise)
            return juce::String (minutes) + ":" + juce::String (static_cast<int> (secs)).paddedLeft ('0', 2);
        return juce::String (minutes) + ":" + number (secs, 3).paddedLeft ('0', 6);
    }

    void EditorComponent::timerCallback()
    {
        if (player.isPlaying())
        {
            const auto pos = static_cast<juce::int64> (player.getPosition() * sampleRate);
            if (playStop >= 0 && pos >= playStop)
            {
                player.pause();
                player.seek (static_cast<double> (selection.isEmpty() ? cursor : selection.start) / sampleRate);
                playStop = -1;
                refreshAll();
            }
            else
            {
                // La vista sigue a la reproducción
                const double x = player.getPosition() * sampleRate;
                if (x > waveform->viewStart + waveform->visibleSamples() * 0.95 || x < waveform->viewStart)
                {
                    waveform->viewStart = x - waveform->visibleSamples() * 0.05;
                    waveform->clampView();
                    scrollBar.setCurrentRange (waveform->viewStart, waveform->visibleSamples(), juce::dontSendNotification);
                }
                waveform->repaint();
                spectral->setView (waveform->viewStart, waveform->samplesPerPixel);
                spectral->setPositions (static_cast<double> (cursor), x);
                timeLabel.setText (timeText (static_cast<juce::int64> (x)), juce::dontSendNotification);
            }
        }
        if (playButton.getToggleState() != player.isPlaying())
        {
            if (! player.isPlaying())
                playStop = -1;
            refreshAll();
        }
    }

    void EditorComponent::refreshAll()
    {
        const bool has = audio != nullptr;
        const bool idle = has && ! busy;
        const bool sel = idle && ! selection.isEmpty();
        titleLabel.setText (busy && ! has ? u ("Abriendo...") : has ? (dirty ? u ("● ") : juce::String()) + name : u ("Editor de audio"),
                            juce::dontSendNotification);
        if (has)
        {
            const auto channels = audio->getNumChannels();
            infoLabel.setText (number (sampleRate / 1000.0, std::abs (sampleRate - std::round (sampleRate / 1000.0) * 1000.0) < 0.5 ? 0 : 1) + " kHz · "
                                   + (channels == 1 ? u ("mono") : channels == 2 ? u ("estéreo") : juce::String (channels) + u (" canales")) + " · "
                                   + timeText (getLength(), false)
                                   + (currentFile == juce::File() ? u (" · sin archivo") : juce::String())
                                   + (dirty ? u (" · sin guardar") : juce::String()),
                               juce::dontSendNotification);
            if (! player.isPlaying())
                timeLabel.setText (timeText (cursor), juce::dontSendNotification);
            selectionLabel.setText (selection.isEmpty() ? u ("Sin selección")
                                                        : u ("Selección ") + timeText (selection.start) + u (" – ") + timeText (selection.end)
                                                              + " (" + number (static_cast<double> (selection.length()) / sampleRate, 3) + " s)",
                                    juce::dontSendNotification);
        }
        else
        {
            infoLabel.setText (u ("Abre un archivo para cortar, pegar, recortar, hacer fundidos, normalizar o quitar ruido."), juce::dontSendNotification);
            timeLabel.setText ("0:00,000", juce::dontSendNotification);
            selectionLabel.setText ({}, juce::dontSendNotification);
        }

        openButton.setEnabled (! busy);
        batchButton.setEnabled (! busy);
        saveButton.setEnabled (idle);
        saveAsButton.setEnabled (idle);
        playButton.setEnabled (has);
        backButton.setEnabled (has);
        playSelectionButton.setEnabled (sel);
        undoButton.setEnabled (idle && canUndo());
        redoButton.setEnabled (idle && canRedo());
        undoButton.setTooltip (keys::shortcuts().withKey (canUndo() ? u ("Deshacer: ") + undoStack.back().name + " (Ctrl+Z)" : u ("Deshacer (Ctrl+Z)"), "editor", "undo"));
        redoButton.setTooltip (keys::shortcuts().withKey (canRedo() ? u ("Rehacer: ") + redoStack.back().name + " (Ctrl+Y)" : u ("Rehacer (Ctrl+Y)"), "editor", "redo"));
        for (auto* b : { &cutButton, &copyButton, &deleteButton, &cropButton, &silenceButton, &fadeInButton, &fadeOutButton, &zoomSelButton })
            b->setEnabled (sel);
        pasteButton.setEnabled (idle && ! clipboard.empty());
        for (auto* b : { &normalizeButton, &noiseButton, &repairButton, &effectsButton, &zoomInButton, &zoomOutButton, &zoomFitButton })
            b->setEnabled (idle);
        playButton.setIcon (player.isPlaying() ? ui::Icon::stop : ui::Icon::play);
        playButton.setToggleState (player.isPlaying(), juce::dontSendNotification);

        if (has)
        {
            scrollBar.setRangeLimits (0.0, std::max (1.0, static_cast<double> (getLength())), juce::dontSendNotification);
            scrollBar.setCurrentRange (waveform->viewStart, waveform->visibleSamples(), juce::dontSendNotification);
        }
        scrollBar.setVisible (has);
        waveform->repaint();
        spectralButton.setToggleState (isSpectralShown(), juce::dontSendNotification);
        spectral->setAudio (audio, sampleRate);
        spectral->setView (waveform->viewStart, waveform->samplesPerPixel);
        spectral->setBusy (busy);
        spectral->setPositions (static_cast<double> (cursor), player.isPlaying() ? player.getPosition() * sampleRate : -1.0);
        refreshProcessPanel();
    }

    // =====================================================================================
    // Panel «Procesar»
    // =====================================================================================
    editorfx::Settings EditorComponent::getProcessSettings() const
    {
        return processPanel->getSettings();
    }

    void EditorComponent::setProcessSettings (const editorfx::Settings& s)
    {
        processPanel->setSettings (s);
        updatePreview();
        refreshProcessPanel();
    }

    bool EditorComponent::isPreviewOn() const
    {
        return processPanel->isPreviewOn();
    }

    void EditorComponent::setPreviewOn (bool on)
    {
        processPanel->setPreviewOn (on);
        updatePreview();
        refreshProcessPanel();
    }

    bool EditorComponent::processingHasChanges() const
    {
        return ! processPanel->getSettings().isNeutral() || editorfx::chainIsActive (engine.getEditorChain());
    }

    void EditorComponent::setMonitorDb (double db)
    {
        db = juce::jlimit (-40.0, 6.0, std::isfinite (db) ? db : 0.0);
        settings.setValue (Keys::monitorDb, db);
        player.setVolume (static_cast<float> (juce::Decibels::decibelsToGain (db, -40.0)));
    }

    void EditorComponent::updatePreview()
    {
        if (processPanel == nullptr)
            return;
        const auto s = processPanel->getSettings();
        // Solo mientras la página está a la vista: así la pedalera no gasta procesador desde otras páginas
        const bool on = processPanel->isPreviewOn() && isVisible();
        player.setTempo (on ? s.tempo : 1.0);
        player.setPitch (on ? s.semitones : 0.0);
        player.setSpeed (on ? s.speed : 1.0);
        engine.setEditorPreviewGain (static_cast<float> (juce::Decibels::decibelsToGain (s.gainDb, -200.0)),
                                     audio != nullptr && audio->getNumChannels() == 2 ? static_cast<float> (s.pan) : 0.0f);
        engine.setEditorPreview (on);
    }

    void EditorComponent::visibilityChanged()
    {
        if (! isVisible() && processPanel != nullptr)
            processPanel->hideEffectsWindow();
        updatePreview();
    }

    void EditorComponent::refreshProcessPanel()
    {
        if (processPanel == nullptr)
            return;
        const bool has = audio != nullptr;
        processPanel->update (has, has && audio->getNumChannels() == 2, ! selection.isEmpty(), has && ! busy, processingHasChanges());
        const auto& chain = engine.getEditorChain();
        juce::StringArray active;
        for (int i = 0; i < chain.size(); ++i)
            if (auto* slot = chain.getSlot (i); slot != nullptr && ! slot->isBypassed())
                active.add (slot->getName());
        processPanel->setEffectsSummary (active, chain.size());
    }

    void EditorComponent::resetProcessing()
    {
        if (busy)
            return;
        processPanel->setSettings ({});
        loadChainPreset (juce::XmlElement ("CHAIN"));
        updatePreview();
        refreshProcessPanel();
        statusLabel.setText (u ("Procesar: todo a su valor neutro y sin efectos."), juce::dontSendNotification);
    }

    void EditorComponent::loadChainPreset (const juce::XmlElement& chainXml)
    {
        auto& pedalboard = processPanel->getPedalboard();
        auto& chain = engine.getEditorChain();
        pedalboard.detach();                 // suelta los pedales antes de quitarlos de la cadena
        chain.clear();
        auto pending = chain.restoreBuiltins (chainXml);
        pedalboard.setExternal (chainHost);

        const double sr = engine.getDeviceSampleRate() > 0.0 ? engine.getDeviceSampleRate() : 48000.0;
        const int bs = std::min (512, studio::StudioEngine::maxChunk);
        std::weak_ptr<bool> weak = alive;
        for (size_t k = 0; k < pending.size(); ++k)
        {
            const int token = pending[k].token;
            const auto identifier = pending[k].identifier;
            const auto pluginName = pending[k].state->getStringAttribute ("name", identifier);
            auto* target = &chain;
            library.loadEffectPlugin (identifier, sr, bs,
                [this, weak, target, token, identifier, pluginName] (std::unique_ptr<juce::AudioPluginInstance> plugin, const juce::String& error)
                {
                    if (weak.lock() == nullptr)
                        return;
                    if (plugin == nullptr)
                    {
                        target->failPlugin (token, error);
                        processPanel->getPedalboard().refresh();
                        showMessage (u ("Efectos"), u ("No se pudo cargar el efecto «") + pluginName + u ("»: ") + error, true);
                        return;
                    }
                    auto slot = std::make_shared<std::unique_ptr<fx::PluginSlot>> (std::make_unique<fx::PluginSlot> (std::move (plugin), identifier));
                    // Mientras se aplica (la cadena está fuera de línea) se espera a que termine
                    insertPluginWhenIdle (target, token, std::move (slot));
                });
        }
        updatePreview();
        refreshProcessPanel();
    }

    void EditorComponent::insertPluginWhenIdle (fx::EffectChain* target, int token, std::shared_ptr<std::unique_ptr<fx::PluginSlot>> slot)
    {
        if (slot == nullptr || *slot == nullptr || target != &engine.getEditorChain())
            return;
        if (busy)
        {
            std::weak_ptr<bool> weak = alive;
            juce::Timer::callAfterDelay (250, [this, weak, target, token, slot]
            {
                if (weak.lock() != nullptr)
                    insertPluginWhenIdle (target, token, slot);
            });
            return;
        }
        processPanel->getPedalboard().detach();      // suelta el hueco antes de cambiarlo por el plugin
        target->resolvePlugin (token, std::move (*slot));
        processPanel->getPedalboard().setExternal (chainHost);
        updatePreview();
        refreshProcessPanel();
    }

    juce::String EditorComponent::processRange (const juce::AudioBuffer<float>& source, std::size_t from, std::size_t to, double sr,
                                                const editorfx::Settings& settingsIn, AudioEngine* chainOwner, bool withTail,
                                                edit::Channels& result, const std::function<bool (double)>& keepGoing)
    {
        const auto s = settingsIn.clamped();
        to = std::min (to, static_cast<std::size_t> (source.getNumSamples()));
        if (from >= to)
            return u ("No hay audio en el tramo.");
        edit::Channels segment;
        for (int c = 0; c < source.getNumChannels(); ++c)
        {
            const float* d = source.getReadPointer (c);
            segment.emplace_back (d + from, d + to);
        }
        const bool timeStage = ! s.timePitchIsNeutral();
        const double timeShare = timeStage && chainOwner != nullptr ? 0.5 : 1.0;
        edit::Channels shaped;
        auto error = editorfx::timePitch (segment, sr, s, shaped, [&keepGoing, timeShare] (double p) { return ! keepGoing || keepGoing (p * timeShare); });
        if (error.isNotEmpty())
            return error;
        segment.clear();
        if (chainOwner != nullptr)
        {
            AudioEngine::EditorChainLease lease (*chainOwner);
            const double base = timeStage ? 0.5 : 0.0;
            error = editorfx::applyChain (lease.chain(), shaped, sr, withTail,
                                          [&keepGoing, base] (double p) { return ! keepGoing || keepGoing (base + (1.0 - base) * p); });
            if (error.isNotEmpty())
                return error;
        }
        editorfx::applyGainPan (shaped, s.gainDb, s.pan);
        result = std::move (shaped);
        return {};
    }

    bool EditorComponent::applyProcessing (bool background)
    {
        if (audio == nullptr || busy)
            return false;
        const auto s = processPanel->getSettings();
        const bool useChain = editorfx::chainIsActive (engine.getEditorChain());
        if (s.isNeutral() && ! useChain)
        {
            statusLabel.setText (u ("No hay nada que aplicar: mueve un mando o añade un efecto."), juce::dontSendNotification);
            return false;
        }
        const auto range = rangeOrAll();
        const auto from = range.first, to = range.second;
        if (! s.timePitchIsNeutral() && static_cast<double> (to - from) < sampleRate * 0.05)
        {
            showMessage (u ("Procesar"), u ("Para cambiar el tempo, el tono o la velocidad, selecciona al menos 50 ms."), true);
            return false;
        }
        // La cola de los efectos (reverb, eco) se añade solo si se procesa hasta el final del archivo
        const bool withTail = useChain && to == static_cast<std::size_t> (getLength());
        const auto actionName = editorfx::describe (s, &engine.getEditorChain());
        auto* chainOwner = useChain ? &engine : nullptr;

        auto finish = [this, from, to, actionName] (edit::Channels&& processed)
        {
            auto channels = toChannels (*audio);
            edit::eraseRange (channels, from, to);
            const auto n = static_cast<juce::int64> (edit::length (processed));
            edit::insert (channels, from, processed);
            if (edit::length (channels) > static_cast<std::size_t> (std::numeric_limits<int>::max() - 1))
            {
                showMessage (u ("Procesar"), u ("El archivo quedaría demasiado largo."), true);
                return;
            }
            const auto start = static_cast<juce::int64> (from);
            commit (actionName, std::move (channels), { start, start + n }, start);
            // Lo aplicado ya está en el archivo: se deja de escuchar el panel para no oírlo dos veces
            processPanel->setPreviewOn (false);
            updatePreview();
            refreshProcessPanel();
            statusLabel.setText (actionName + u (". La escucha previa se ha apagado para no oírlo dos veces."), juce::dontSendNotification);
        };

        if (! background)
        {
            edit::Channels processed;
            const auto error = processRange (*audio, from, to, sampleRate, s, chainOwner, withTail, processed, {});
            if (error.isNotEmpty())
            {
                showMessage (u ("Procesar"), error, true);
                return false;
            }
            finish (std::move (processed));
            return true;
        }

        auto source = audio;
        const double sr = sampleRate;
        auto result = std::make_shared<edit::Channels>();
        busy = true;
        stopPlayback();
        refreshAll();
        std::weak_ptr<bool> weak = alive;
        auto* job = new Job (u ("Procesando..."),
            [source, from, to, sr, s, chainOwner, withTail, result] (Job& j)
            {
                return processRange (*source, from, to, sr, s, chainOwner, withTail, *result, [&j] (double p) { return j.keepGoing (p); });
            },
            [this, weak, result, source, finish] (juce::String error, bool cancelled) mutable
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                if (! cancelled && error.isEmpty() && source == audio)
                    finish (std::move (*result));
                else if (! cancelled && error.isNotEmpty() && error != u ("Cancelado."))
                    showMessage (u ("Procesar"), error, true);
                refreshAll();
            });
        job->launchThread();
        return true;
    }

    // =====================================================================================
    void EditorComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().reduced (16, 10).toFloat(), true, 10.0f);
    }

    void EditorComponent::resized()
    {
        auto r = getLocalBounds().reduced (34, 24);
        auto top = r.removeFromTop (36);
        openButton.setBounds (top.removeFromLeft (40));
        top.removeFromLeft (4);
        saveButton.setBounds (top.removeFromLeft (40));
        top.removeFromLeft (4);
        saveAsButton.setBounds (top.removeFromLeft (120));
        top.removeFromLeft (4);
        batchButton.setBounds (top.removeFromLeft (80));
        top.removeFromLeft (12);
        timeLabel.setBounds (top.removeFromRight (150));
        top.removeFromRight (12);
        monitorSlider.setBounds (top.removeFromRight (std::min (190, std::max (120, top.getWidth() / 3))).reduced (0, 6));
        monitorLabel.setBounds (top.removeFromRight (60));
        titleLabel.setBounds (top);
        auto info = r.removeFromTop (22);
        selectionLabel.setBounds (info.removeFromRight (juce::jmin (380, info.getWidth() / 2)));
        infoLabel.setBounds (info);
        r.removeFromTop (6);

        // Transporte y zoom
        auto transport = r.removeFromTop (34);
        backButton.setBounds (transport.removeFromLeft (36));
        transport.removeFromLeft (4);
        playButton.setBounds (transport.removeFromLeft (48));
        transport.removeFromLeft (4);
        playSelectionButton.setBounds (transport.removeFromLeft (90));
        transport.removeFromLeft (12);
        undoButton.setBounds (transport.removeFromLeft (36));
        transport.removeFromLeft (4);
        redoButton.setBounds (transport.removeFromLeft (36));

        for (auto* b : { &zoomSelButton, &zoomFitButton, &zoomOutButton, &zoomInButton })
        {
            b->setBounds (transport.removeFromRight (b == &zoomSelButton || b == &zoomFitButton ? 52 : 34));
            transport.removeFromRight (4);
        }
        transport.removeFromRight (8);
        statusLabel.setBounds (transport.withTrimmedLeft (12));
        r.removeFromTop (6);

        // Barra de edición (se reparte el ancho; en pantallas estrechas pasa a dos filas)
        const std::vector<std::pair<juce::Button*, int>> editButtons = {
            { &cutButton, 70 }, { &copyButton, 70 }, { &pasteButton, 64 }, { &deleteButton, 64 }, { &cropButton, 76 }, { &silenceButton, 72 },
            { &fadeInButton, 118 }, { &fadeOutButton, 110 }, { &normalizeButton, 104 }, { &noiseButton, 112 }, { &repairButton, 88 }, { &spectralButton, 84 }, { &effectsButton, 70 },
        };
        int total = 0;
        for (const auto& [b, w] : editButtons)
            total += w + 4;
        const bool twoRows = total > r.getWidth();
        auto row = r.removeFromTop (32);
        for (size_t i = 0; i < editButtons.size(); ++i)
        {
            const auto& [b, w] = editButtons[i];
            if (twoRows && i == 6)
            {
                r.removeFromTop (4);
                row = r.removeFromTop (32);
            }
            b->setBounds (row.removeFromLeft (w));
            row.removeFromLeft (4);
        }
        r.removeFromTop (8);

        hintLabel.setBounds (r.removeFromBottom (20));
        r.removeFromBottom (4);
        if (processPanel != nullptr)
            processPanel->setBounds (r.removeFromBottom (processPanel->isCollapsed() ? EditorProcessPanel::collapsedHeight : EditorProcessPanel::openHeight));
        r.removeFromBottom (6);
        scrollBar.setBounds (r.removeFromBottom (14));
        r.removeFromBottom (2);
        // Si se veía el archivo entero, se sigue viendo entero con el nuevo tamaño
        const bool wasFit = audio != nullptr && waveform->getWidth() > 0 && waveform->visibleSamples() >= static_cast<double> (getLength()) - 1.0;
        if (isSpectralShown())
        {
            auto below = r;
            r = below.removeFromTop (std::clamp (below.getHeight() / 5, 56, 130));
            below.removeFromTop (6);
            spectral->setBounds (below);
        }
        waveform->setBounds (r);
        if (wasFit)
            waveform->samplesPerPixel = 1e12;
        waveform->clampView();
        refreshAll();
    }
}
