#include "modules/studio/ElasticEditor.h"
#include "i18n/I18n.h"
#include "keys/Shortcuts.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        struct Grid { const char* name; double beats; };
        constexpr Grid grids[] { { "Negras (1/4)", 1.0 }, { "Corcheas (1/8)", 0.5 }, { "Tresillos de corchea (1/8 T)", 1.0 / 3.0 },
                                 { "Semicorcheas (1/16)", 0.25 }, { "Tresillos de semicorchea (1/16 T)", 1.0 / 6.0 }, { "Fusas (1/32)", 0.125 } };
        constexpr int rulerHeight = 22, handleHeight = 14;
    }

    // =====================================================================================
    class ElasticEditor::View final : public juce::Component
    {
    public:
        explicit View (ElasticEditor& o) : owner (o) {}

        double pixelsPerSecond = 150.0;

        double samplesPerPixel() const { return owner.sampleRate / pixelsPerSecond; }
        float xOf (double sample) const { return static_cast<float> (sample / samplesPerPixel()); }
        double sampleAt (float x) const { return static_cast<double> (x) * samplesPerPixel(); }

        void updateLayout()
        {
            const int width = std::max (owner.viewport.getMaximumVisibleWidth(), static_cast<int> (std::ceil (xOf (static_cast<double> (owner.length)))) + 1);
            setSize (width, std::max (80, owner.viewport.getMaximumVisibleHeight()));
        }

        int markerAt (juce::Point<float> p) const
        {
            int best = -1;
            float distance = 6.0f;
            for (int i = 0; i < static_cast<int> (owner.markers.size()); ++i)
                if (const float d = std::abs (xOf (static_cast<double> (owner.markers[static_cast<size_t> (i)].target)) - p.x); d < distance)
                {
                    distance = d;
                    best = i;
                }
            return best;
        }

        /** El golpe sin marca que hay ahí (muestra de lo grabado), o -1. */
        std::int64_t hitAt (float x) const
        {
            std::int64_t best = -1;
            float distance = 6.0f;
            for (const auto& h : owner.hits)
                if (const float d = std::abs (xOf (shownAt (h.sample)) - x); d < distance)
                {
                    distance = d;
                    best = h.sample;
                }
            return best;
        }

        /** Dónde suena ahora una muestra de lo grabado. */
        double shownAt (std::int64_t source) const
        {
            studio::WarpMarker before { 0, 0 }, after { owner.length, owner.length };
            for (const auto& m : owner.markers)
            {
                if (m.source <= source)
                    before = m;
                else
                {
                    after = m;
                    break;
                }
            }
            const auto span = static_cast<double> (after.source - before.source);
            return static_cast<double> (before.target)
                   + (span > 0.0 ? static_cast<double> (source - before.source) / span : 0.0) * static_cast<double> (after.target - before.target);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (ui::Colours::recess);
            const auto clip = g.getClipBounds();
            const auto lane = getLocalBounds().withTrimmedTop (rulerHeight).toFloat();

            // La rejilla de la canción
            const auto& map = owner.studio.getTempoMap();
            const double origin = static_cast<double> (owner.start) / owner.sampleRate;
            const double from = origin + sampleAt (static_cast<float> (clip.getX())) / owner.sampleRate, to = origin + sampleAt (static_cast<float> (clip.getRight())) / owner.sampleRate;
            g.setColour (ui::Colours::panel);
            g.fillRect (clip.getX(), 0, clip.getWidth(), rulerHeight);
            g.setFont (ui::makeFont (11.0f));
            const double cell = owner.gridBeats() * 60.0 / map.bpmAtSeconds (origin) * pixelsPerSecond;
            map.forEachLine (from, to, cell >= 5.0 ? owner.gridBeats() : 0.0, [&] (double seconds, studio::TempoMap::Line line, std::int64_t bar)
            {
                const float x = static_cast<float> ((seconds - origin) * pixelsPerSecond);
                const bool isBar = line == studio::TempoMap::Line::bar;
                g.setColour (ui::Colours::outline.withAlpha (isBar ? 0.95f : line == studio::TempoMap::Line::beat ? 0.6f : 0.32f));
                g.fillRect (x, isBar ? 0.0f : static_cast<float> (rulerHeight), 1.0f, static_cast<float> (getHeight()));
                if (isBar)
                {
                    g.setColour (ui::Colours::textDim);
                    g.drawText (juce::String (bar), juce::Rectangle<float> (x + 4.0f, 0.0f, 50.0f, static_cast<float> (rulerHeight)), juce::Justification::centredLeft);
                }
            });

            // La onda, ya con las marcas en su sitio
            const float middle = lane.getCentreY(), half = lane.getHeight() * 0.42f;
            const int last = std::min (clip.getRight(), static_cast<int> (std::ceil (xOf (static_cast<double> (owner.length)))));
            double a = studio::warpedSource (owner.markers, owner.length, sampleAt (static_cast<float> (clip.getX())));
            for (int x = clip.getX(); x < last; ++x)
            {
                const double b = studio::warpedSource (owner.markers, owner.length, sampleAt (static_cast<float> (x + 1)));
                const auto first = static_cast<size_t> (std::max (0.0, a) / samplesPerPeak);
                const auto end = std::max (first + 1, static_cast<size_t> (std::max (0.0, b) / samplesPerPeak));
                float low = 0.0f, high = 0.0f;
                for (size_t i = first; i < end && i < owner.peakLow.size(); ++i)
                {
                    low = std::min (low, owner.peakLow[i]);
                    high = std::max (high, owner.peakHigh[i]);
                }
                // El color dice cuánto se estira: más frío, más despacio; más cálido, más deprisa
                const double rate = (b - a) / samplesPerPixel();
                const auto colour = std::abs (rate - 1.0) < 0.004 ? ui::Colours::amber
                                    : ui::Colours::amber.interpolatedWith (rate < 1.0 ? ui::Colours::verdigris : ui::Colours::warning, static_cast<float> (std::min (1.0, std::abs (std::log2 (std::max (0.05, rate))) * 2.0 + 0.25)));
                g.setColour (colour.withAlpha (0.9f));
                g.fillRect (static_cast<float> (x), middle - high * half, 1.0f, std::max (1.0f, (high - low) * half));
                a = b;
            }

            // Los golpes encontrados
            for (const auto& h : owner.hits)
            {
                const float x = xOf (shownAt (h.sample));
                if (x < static_cast<float> (clip.getX()) - 2.0f || x > static_cast<float> (clip.getRight()) + 2.0f)
                    continue;
                g.setColour (ui::Colours::textDim.withAlpha (0.35f + 0.5f * static_cast<float> (h.strength)));
                g.fillRect (x - 0.5f, lane.getBottom() - 12.0f, 1.0f, 12.0f);
            }

            for (int i = 0; i < static_cast<int> (owner.markers.size()); ++i)
            {
                const auto& m = owner.markers[static_cast<size_t> (i)];
                const float x = xOf (static_cast<double> (m.target)), was = xOf (static_cast<double> (m.source));
                if (std::max (x, was) < static_cast<float> (clip.getX()) - 10.0f || std::min (x, was) > static_cast<float> (clip.getRight()) + 10.0f)
                    continue;
                const auto colour = i == owner.selected ? ui::Colours::text : ui::Colours::brassLight;
                if (std::abs (x - was) > 1.5f)
                {
                    g.setColour (colour.withAlpha (0.35f));
                    g.drawLine (was, lane.getBottom(), x, lane.getY() + static_cast<float> (handleHeight), 1.0f);
                }
                g.setColour (colour);
                g.fillRect (x - 0.75f, lane.getY(), 1.5f, lane.getHeight());
                juce::Path handle;
                handle.addTriangle (x - 6.0f, lane.getY(), x + 6.0f, lane.getY(), x, lane.getY() + static_cast<float> (handleHeight));
                g.fillPath (handle);
            }
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            setMouseCursor (markerAt (e.position) >= 0 || hitAt (e.position.x) >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            owner.grabKeyboardFocus();
            moved = false;
            fresh = -1;
            owner.selected = markerAt (e.position);
            if (e.mods.isPopupMenu())
            {
                removeSelected();
                return;
            }
            if (owner.selected < 0)
                fresh = hitAt (e.position.x);       // se convierte en marca al arrastrarlo
            owner.refresh();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (owner.busy || e.mods.isPopupMenu() || (! moved && std::abs (e.getDistanceFromDragStartX()) < 2) || (owner.selected < 0 && fresh < 0))
                return;
            if (! moved)
            {
                owner.pushHistory();
                moved = true;
            }
            if (owner.selected < 0)
            {
                owner.selected = addMarker (fresh);
                if (owner.selected < 0)
                    return;
            }
            double target = sampleAt (e.position.x);
            if (! e.mods.isShiftDown())
            {
                // Se pega a la rejilla si pasa cerca
                const auto& map = owner.studio.getTempoMap();
                const double beat = map.beatAtSeconds ((static_cast<double> (owner.start) + target) / owner.sampleRate);
                const double line = map.secondsAtBeat (map.snapBeat (beat, owner.gridBeats())) * owner.sampleRate - static_cast<double> (owner.start);
                if (std::abs (line - target) / samplesPerPixel() < 8.0)
                    target = line;
            }
            studio::moveMarker (owner.markers, static_cast<size_t> (owner.selected), static_cast<std::int64_t> (std::llround (target)), owner.length);
            owner.refresh();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (owner.busy)
                return;
            if (markerAt (e.position) >= 0)
            {
                owner.selected = markerAt (e.position);
                removeSelected();
                return;
            }
            const auto hit = hitAt (e.position.x);
            owner.pushHistory();
            owner.selected = addMarker (hit >= 0 ? hit : static_cast<std::int64_t> (std::llround (studio::warpedSource (owner.markers, owner.length, sampleAt (e.position.x)))));
            owner.refresh();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            if (e.mods.isCommandDown())
                owner.zoom.setValue (owner.zoom.getValue() * (wheel.deltaY > 0.0f ? 1.25 : 0.8));
            else
                owner.viewport.setViewPosition (std::max (0, owner.viewport.getViewPositionX() - juce::roundToInt ((std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY) * 400.0f)), 0);
        }

        void removeSelected()
        {
            if (owner.busy || ! juce::isPositiveAndBelow (owner.selected, static_cast<int> (owner.markers.size())))
                return;
            owner.pushHistory();
            owner.markers.erase (owner.markers.begin() + owner.selected);
            owner.selected = -1;
            owner.refresh();
        }

    private:
        /** Una marca que de momento no mueve nada. Devuelve su sitio, o -1 si está pegada a otra. */
        int addMarker (std::int64_t source)
        {
            auto next = owner.markers;
            next.push_back ({ source, static_cast<std::int64_t> (std::llround (shownAt (source))) });
            next = studio::tidyMarkers (std::move (next), owner.length);
            if (next.size() != owner.markers.size() + 1)
                return -1;
            owner.markers = std::move (next);
            const auto found = std::find_if (owner.markers.begin(), owner.markers.end(), [source] (const auto& m) { return m.source == source; });
            return found != owner.markers.end() ? static_cast<int> (found - owner.markers.begin()) : -1;
        }

        ElasticEditor& owner;
        bool moved = false;
        std::int64_t fresh = -1;
    };

    // =====================================================================================
    ElasticEditor::ElasticEditor (studio::StudioEngine& s, int track, int clipIndex, RunJob run) : studio (s), runJob (std::move (run))
    {
        setWantsKeyboardFocus (true);
        Member main;
        if (! juce::isPositiveAndBelow (track, studio.getNumTracks()) || ! juce::isPositiveAndBelow (clipIndex, static_cast<int> (studio.getTrack (track).clips.size())))
            error = u ("La toma ya no existe.");
        else if (const auto locked = studio.clipsLocked (track); locked.isNotEmpty())
            error = locked;
        else if (const auto clip = studio.getTrack (track).clips[static_cast<size_t> (clipIndex)]; ! loadMember (track, clip, main, &markers))
            error = u ("La toma ya no existe.");
        else
        {
            sampleRate = main.source->sampleRate > 0.0 ? main.source->sampleRate : studio.getSampleRate();
            start = clip.start;
            length = clip.length;
            members.push_back (std::move (main));
            if (clip.group != 0)
                for (int t = 0; t < studio.getNumTracks(); ++t)
                    for (const auto& other : studio.getTrack (t).clips)
                        if (Member m; other.uid != clip.uid && other.group == clip.group && other.start == clip.start && other.length == clip.length
                                      && studio.clipsLocked (t).isEmpty() && loadMember (t, other, m, nullptr))
                            members.push_back (std::move (m));
            if (static_cast<double> (length) / sampleRate > 20.0 * 60.0)
                error = u ("La toma es demasiado larga para el audio elástico: divídela en trozos de menos de 20 minutos.");
            else
                loadPeaks();
        }

        title.setFont (ui::makeFont (18.0f, true));
        title.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        title.setText (u ("Audio elástico: ") + (members.empty() ? juce::String() : members.front().sourceFile.getFileNameWithoutExtension()), juce::dontSendNotification);
        info.setFont (ui::makeFont (13.0f));
        info.setColour (juce::Label::textColourId, ui::Colours::textDim);
        const auto label = [this] (juce::Label& l, const juce::String& text)
        {
            l.setText (text, juce::dontSendNotification);
            l.setFont (ui::makeFont (13.0f));
            l.setColour (juce::Label::textColourId, ui::Colours::textDim);
            addAndMakeVisible (l);
        };
        label (sensitivityLabel, u ("Sensibilidad"));
        label (gridLabel, u ("Rejilla"));
        label (strengthLabel, juce::String::fromUTF8 (amt::i18n::trc ("audio", "Fuerza")));
        label (swingLabel, u ("Swing"));
        label (zoomLabel, u ("Zoom"));
        addAndMakeVisible (title);
        addAndMakeVisible (info);

        const auto percent = [this] (juce::Slider& slider, double value, const juce::String& help)
        {
            slider.setRange (0.0, 100.0, 1.0);
            slider.setValue (value, juce::dontSendNotification);
            slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 48, 22);
            ui::setHelp (slider, help);
            addAndMakeVisible (slider);
        };
        percent (sensitivity, 50.0, u ("Sensibilidad\nMás alta encuentra también los golpes suaves; más baja, solo los claros. Los golpes se ven como rayas abajo."));
        percent (strength, 100.0, u ("Fuerza\nCuánto se acerca cada golpe a la rejilla: con 100 % cae justo encima; con menos, se corrige sin perder del todo lo tocado."));
        percent (swing, 0.0, u ("Swing\nRetrasa las líneas pares de la rejilla: 0 % recto, 100 % a tresillo."));
        sensitivity.onValueChange = [this] { findHits(); refresh(); };
        for (int i = 0; i < static_cast<int> (std::size (grids)); ++i)
            gridBox.addItem (u (grids[i].name), i + 1);
        gridBox.setSelectedId (4, juce::dontSendNotification);
        gridBox.onChange = [this] { refresh(); };
        ui::setHelp (gridBox, u ("Rejilla\nA qué se llevan los golpes. Elige la figura más rápida que se toque: con una demasiado fina, un golpe tarde se va a la línea de al lado."));
        addAndMakeVisible (gridBox);

        keepAttacks.setButtonText (u ("Conservar los ataques"));
        keepAttacks.setToggleState (true, juce::dontSendNotification);
        ui::setHelp (keepAttacks, u ("Conservar los ataques\nEl principio de cada golpe se copia sin estirar, para que no pierda pegada. Quítalo con sonidos largos y ligados, como una cuerda o un coro."));
        addAndMakeVisible (keepAttacks);

        zoom.setRange (10.0, 2000.0);
        zoom.setSkewFactorFromMidPoint (150.0);
        zoom.setValue (150.0, juce::dontSendNotification);
        zoom.onValueChange = [this]
        {
            // El centro de lo que se ve se queda en su sitio
            const double centre = view->sampleAt (static_cast<float> (viewport.getViewPositionX() + viewport.getMaximumVisibleWidth() / 2));
            view->pixelsPerSecond = zoom.getValue();
            view->updateLayout();
            viewport.setViewPosition (std::max (0, juce::roundToInt (view->xOf (centre)) - viewport.getMaximumVisibleWidth() / 2), 0);
            view->repaint();
        };
        ui::setHelp (zoom, u ("Zoom\nAcerca o aleja la vista en el tiempo."));
        addAndMakeVisible (zoom);

        const auto button = [this] (juce::TextButton& b, const juce::String& text, std::function<void()> click, const juce::String& help)
        {
            b.setButtonText (text);
            b.onClick = std::move (click);
            b.setWantsKeyboardFocus (false);
            if (help.isNotEmpty())
                ui::setHelp (b, help);
            addAndMakeVisible (b);
        };
        button (quantizeButton, u ("Cuantizar"), [this] { quantize(); }, u ("Cuantizar\nPone una marca en cada golpe y la lleva a la línea más cercana de la rejilla. No suena hasta que pulses Aplicar."));
        button (resetButton, u ("Como se tocó"), [this] { resetMarkers(); }, u ("Como se tocó\nQuita todas las marcas."));
        button (splitButton, u ("Dividir en los golpes"), [this] { splitAtHits(); }, u ("Dividir en los golpes\nParte la toma en trozos, uno por golpe, sin estirar nada. Se puede deshacer en el Estudio."));
        button (applyButton, u ("Aplicar"), [this] { apply (false); }, u ("Aplicar\nCrea la toma con los cambios y la pone en la pista. El original no se toca y en el estudio se puede deshacer (Ctrl+Z)."));
        ui::setPrimary (applyButton);
        button (playButton, u ("Aplicar y escuchar"), [this] { apply (true); }, {});
        button (closeButton, u ("Cerrar"), [this] { if (onClose) onClose(); }, {});

        view = std::make_unique<View> (*this);
        ui::setHelp (*view, u ("Audio elástico\nCada triángulo es una marca: arrástrala y el audio de los lados se estira o se encoge sin cambiar de tono (Mayús: sin pegarse a la rejilla). "
                               "Las rayas de abajo son los golpes encontrados: arrastra una y se convierte en marca. Doble clic pone o quita una marca. Ctrl+rueda: zoom. "
                               "En verde, lo que se estira; en naranja, lo que se encoge."));
        viewport.setViewedComponent (view.get(), false);
        viewport.setScrollBarsShown (false, true);
        addAndMakeVisible (viewport);
        findHits();
        setSize (1040, 480);
        refresh();
    }

    ElasticEditor::~ElasticEditor()
    {
        *alive = false;
        viewport.setViewedComponent (nullptr, false);
    }

    bool ElasticEditor::loadMember (int, const studio::TrackClip& clip, Member& m, std::vector<studio::WarpMarker>* saved)
    {
        const auto data = studio.getClip (clip.clipId);
        if (data == nullptr || data->isMidi())
            return false;
        m.uid = clip.uid;
        m.placed = clip;
        m.source = data;
        m.sourceFile = data->file;
        m.offset = clip.offset;
        // Ya se había movido: se vuelve a partir de lo grabado, si la toma no se ha recortado desde entonces
        const auto xml = juce::XmlDocument::parse (sidecarFor (data->file));
        if (xml == nullptr || ! xml->hasTagName ("AUDIOWARP") || clip.offset != 0 || clip.length != data->length())
            return true;
        const auto file = studio.getProjectFolder().getChildFile (xml->getStringAttribute ("source"));
        const auto offset = static_cast<std::int64_t> (xml->getDoubleAttribute ("offset"));
        juce::String problem;
        if (! file.isAChildOf (studio.getProjectFolder()) || ! file.existsAsFile() || std::abs (xml->getDoubleAttribute ("sampleRate") - data->sampleRate) > 0.5
            || static_cast<std::int64_t> (xml->getDoubleAttribute ("length")) != clip.length)
            return true;
        const auto original = studio.loadProjectAudio (file, problem);
        if (original == nullptr || original->isMidi() || offset < 0 || offset + clip.length > original->length())
            return true;
        m.source = original;
        m.sourceFile = file;
        m.offset = offset;
        if (saved != nullptr)
        {
            for (const auto* x : xml->getChildWithTagNameIterator ("MARKER"))
                saved->push_back ({ static_cast<std::int64_t> (x->getDoubleAttribute ("source")), static_cast<std::int64_t> (x->getDoubleAttribute ("target")) });
            *saved = studio::tidyMarkers (std::move (*saved), clip.length);
        }
        return true;
    }

    void ElasticEditor::loadPeaks()
    {
        mono.assign (static_cast<size_t> (length), 0.0f);
        for (const auto& m : members)
        {
            juce::AudioBuffer<float> part;
            constexpr int block = 1 << 18;
            for (std::int64_t at = 0; at < length; at += block)
            {
                const int count = static_cast<int> (std::min<std::int64_t> (block, length - at));
                if (! m.source->read (part, m.offset + at, count))
                {
                    error = u ("Error al leer el audio: ") + m.sourceFile.getFileName();
                    return;
                }
                for (int c = 0; c < part.getNumChannels(); ++c)
                    juce::FloatVectorOperations::addWithMultiply (mono.data() + at, part.getReadPointer (c), 1.0f / static_cast<float> (part.getNumChannels()), count);
            }
        }
        const auto range = juce::FloatVectorOperations::findMinAndMax (mono.data(), static_cast<int> (mono.size()));
        if (const float peak = std::max (std::abs (range.getStart()), std::abs (range.getEnd())); peak > 0.0f)
            juce::FloatVectorOperations::multiply (mono.data(), 1.0f / peak, static_cast<int> (mono.size()));
        peakLow.clear();
        peakHigh.clear();
        for (size_t i = 0; i < mono.size(); i += samplesPerPeak)
        {
            const auto r = juce::FloatVectorOperations::findMinAndMax (mono.data() + i, static_cast<int> (std::min<size_t> (samplesPerPeak, mono.size() - i)));
            peakLow.push_back (r.getStart());
            peakHigh.push_back (r.getEnd());
        }
    }

    void ElasticEditor::findHits()
    {
        hits = error.isEmpty() ? dsp::findTransients (mono.data(), mono.size(), sampleRate, sensitivity.getValue() / 100.0) : std::vector<dsp::Transient>();
    }

    double ElasticEditor::gridBeats() const { return grids[std::clamp (gridBox.getSelectedId() - 1, 0, static_cast<int> (std::size (grids)) - 1)].beats; }

    void ElasticEditor::pushHistory()
    {
        history.push_back (markers);
        if (history.size() > 200)
            history.erase (history.begin());
    }

    bool ElasticEditor::undoEdit()
    {
        if (history.empty() || busy)
            return false;
        markers = std::move (history.back());
        history.pop_back();
        selected = -1;
        refresh();
        return true;
    }

    void ElasticEditor::quantize()
    {
        if (busy || error.isNotEmpty())
            return;
        pushHistory();
        markers = studio::quantizeTransients (hits, studio.getTempoMap(), sampleRate, start, length, { gridBeats(), strength.getValue() / 100.0, swing.getValue() / 100.0, 0.0 });
        selected = -1;
        refresh();
    }

    void ElasticEditor::resetMarkers()
    {
        if (busy || markers.empty())
            return;
        pushHistory();
        markers.clear();
        selected = -1;
        refresh();
    }

    void ElasticEditor::showInfo (const juce::String& extra)
    {
        if (error.isNotEmpty())
        {
            info.setText (error, juce::dontSendNotification);
            return;
        }
        const auto moved = std::count_if (markers.begin(), markers.end(), [] (const auto& m) { return m.moved(); });
        info.setText (juce::String (static_cast<int> (hits.size())) + u (" golpes · ") + juce::String (static_cast<int> (moved)) + u (" marcas movidas")
                          + (members.size() > 1 ? u (" · se mueven juntas las ") + juce::String (static_cast<int> (members.size())) + u (" tomas del grupo") : juce::String()) + extra,
                      juce::dontSendNotification);
    }

    void ElasticEditor::refresh()
    {
        const bool usable = error.isEmpty() && ! busy && ! studio.isRecording();
        for (juce::Component* c : std::initializer_list<juce::Component*> { &quantizeButton, &splitButton })
            c->setEnabled (usable && ! hits.empty());
        resetButton.setEnabled (usable && ! markers.empty());
        applyButton.setEnabled (usable);
        playButton.setEnabled (usable);
        showInfo();
        if (view != nullptr)
        {
            view->updateLayout();
            view->repaint();
        }
    }

    bool ElasticEditor::stillThere() const
    {
        return ! members.empty() && std::all_of (members.begin(), members.end(), [this] (const Member& m)
        {
            const auto at = studio.findClip (m.uid);
            return at.track >= 0 && studio.getTrack (at.track).clips[static_cast<size_t> (at.clip)] == m.placed && studio.clipsLocked (at.track).isEmpty();
        });
    }

    void ElasticEditor::splitAtHits()
    {
        if (busy || error.isNotEmpty())
            return;
        if (studio.isRecording() || ! stillThere())
        {
            showInfo (u (" · la toma ha cambiado en el Estudio: vuelve a abrir la ventana"));
            return;
        }
        if (std::any_of (markers.begin(), markers.end(), [] (const auto& m) { return m.moved(); }))
        {
            showInfo (u (" · hay marcas movidas: aplícalas o quítalas antes de dividir"));
            return;
        }
        std::vector<int> uids;
        for (const auto& m : members)
            uids.push_back (m.uid);
        int cuts = 0;
        studio.asOneUndo ([&]
        {
            // De atrás adelante: el trozo de la izquierda es el que conserva el identificador
            for (auto h = hits.rbegin(); h != hits.rend(); ++h)
                cuts += studio.splitClips (uids, start + h->sample) > 0 ? 1 : 0;
        });
        if (cuts > 0 && onClose)
            onClose();
        else
            showInfo (u (" · no hay dónde dividir"));
    }

    void ElasticEditor::apply (bool thenPlay)
    {
        if (busy || error.isNotEmpty())
            return;
        if (studio.isRecording() || ! stillThere())
        {
            showInfo (u (" · la toma ha cambiado en el Estudio: vuelve a abrir la ventana"));
            return;
        }
        busy = true;
        refresh();
        const auto rendered = std::make_shared<std::vector<juce::AudioBuffer<float>>>();
        std::weak_ptr<bool> weak = alive;
        runJob (u ("Estirando la toma..."),
            [rendered, parts = members, marks = markers, rate = sampleRate, count = length, attacks = keepAttacks.getToggleState()] (const std::function<bool (double)>& keepGoing) -> juce::String
            {
                for (size_t i = 0; i < parts.size(); ++i)
                {
                    if (! keepGoing (static_cast<double> (i) / static_cast<double> (parts.size())))
                        return u ("Cancelado.");
                    juce::AudioBuffer<float> audio;
                    if (! parts[i].source->read (audio, parts[i].offset, static_cast<int> (count)))
                        return u ("Error al leer el audio: ") + parts[i].sourceFile.getFileName();
                    rendered->push_back (studio::renderWarp (audio, rate, marks, attacks));
                }
                return {};
            },
            [this, weak, rendered, thenPlay] (const juce::String& problem)
            {
                if (weak.lock() == nullptr)
                    return;
                busy = false;
                refresh();
                if (problem.isNotEmpty() || ! stillThere())
                {
                    showInfo (juce::String::fromUTF8 (" · ") + (problem.isNotEmpty() ? problem : u ("la toma ha cambiado en el Estudio: vuelve a abrir la ventana")));
                    return;
                }
                juce::String failure;
                studio.asOneUndo ([&]
                {
                    for (size_t i = 0; i < members.size() && failure.isEmpty(); ++i)
                    {
                        auto& m = members[i];
                        const auto at = studio.findClip (m.uid);
                        auto placement = m.placed;
                        placement.offset = 0;
                        failure = studio.setClipAudio (at.track, at.clip, std::move ((*rendered)[i]), placement, u ("-elastica"), u ("Audio elástico"));
                        if (failure.isNotEmpty())
                            break;
                        m.placed = studio.getTrack (at.track).clips[static_cast<size_t> (at.clip)];
                        // De qué audio sale y las marcas, para volver a abrirla
                        juce::XmlElement xml ("AUDIOWARP");
                        xml.setAttribute ("source", m.sourceFile.getRelativePathFrom (studio.getProjectFolder()).replaceCharacter ('\\', '/'));
                        xml.setAttribute ("offset", static_cast<double> (m.offset));
                        xml.setAttribute ("length", static_cast<double> (length));
                        xml.setAttribute ("sampleRate", sampleRate);
                        for (const auto& mark : markers)
                        {
                            auto* x = xml.createNewChildElement ("MARKER");
                            x->setAttribute ("source", static_cast<double> (mark.source));
                            x->setAttribute ("target", static_cast<double> (mark.target));
                        }
                        if (const auto clip = studio.getClip (m.placed.clipId); clip != nullptr)
                            xml.writeTo (sidecarFor (clip->file));
                    }
                });
                showInfo (juce::String::fromUTF8 (" · ") + (failure.isNotEmpty() ? failure : u ("aplicado")));
                if (failure.isEmpty() && thenPlay)
                {
                    studio.stop();
                    studio.locate (start);
                    studio.play();
                }
            });
    }

    bool ElasticEditor::keyPressed (const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::escapeKey)
        {
            if (onClose)
                onClose();
            return true;
        }
        const auto command = keys::find ("elastic", key);
        if (command == "undo")     { undoEdit(); return true; }
        if (command == "remove")   { view->removeSelected(); return true; }
        if (command == "quantize") { quantize(); return true; }
        if (command == "play")
        {
            if (studio.isPlaying())
                studio.stop();
            else
            {
                studio.locate (start);
                studio.play();
            }
            return true;
        }
        return false;
    }

    void ElasticEditor::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
        ui::drawPlate (g, getLocalBounds().reduced (4).toFloat(), true, 10.0f);
    }

    void ElasticEditor::resized()
    {
        auto area = getLocalBounds().reduced (20, 16);
        auto top = area.removeFromTop (28);
        closeButton.setBounds (top.removeFromRight (90));
        top.removeFromRight (16);
        zoom.setBounds (top.removeFromRight (150));
        zoomLabel.setBounds (top.removeFromRight (46));
        title.setBounds (top);
        area.removeFromTop (4);
        info.setBounds (area.removeFromTop (20));
        area.removeFromTop (6);

        auto bar = area.removeFromBottom (32);
        playButton.setBounds (bar.removeFromRight (160));
        bar.removeFromRight (8);
        applyButton.setBounds (bar.removeFromRight (100));
        bar.removeFromRight (12);
        quantizeButton.setBounds (bar.removeFromLeft (110));
        bar.removeFromLeft (8);
        resetButton.setBounds (bar.removeFromLeft (120));
        bar.removeFromLeft (8);
        splitButton.setBounds (bar.removeFromLeft (170));
        bar.removeFromLeft (12);
        keepAttacks.setBounds (bar.removeFromLeft (std::min (200, bar.getWidth())));
        area.removeFromBottom (8);

        auto row = area.removeFromBottom (28);
        const int quarter = row.getWidth() / 4;
        const auto pair = [&row, quarter] (juce::Label& l, juce::Component& c, int labelWidth)
        {
            auto r = row.removeFromLeft (quarter).withTrimmedRight (14);
            l.setBounds (r.removeFromLeft (labelWidth));
            c.setBounds (r);
        };
        pair (sensitivityLabel, sensitivity, 88);
        pair (gridLabel, gridBox, 56);
        pair (strengthLabel, strength, 56);
        pair (swingLabel, swing, 50);
        area.removeFromBottom (8);
        viewport.setBounds (area);
        if (view != nullptr)
            view->updateLayout();
    }
}
