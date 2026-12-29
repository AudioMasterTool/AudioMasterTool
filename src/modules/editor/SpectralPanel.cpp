#include "modules/editor/SpectralPanel.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Help.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        namespace sp = dsp::spectral;

        constexpr double lowestHz = 30.0;               // abajo del todo, con la escala musical
        constexpr int gutter = 46;

        /** De negro a blanco pasando por el bronce y el ámbar; 256 pasos. */
        const std::array<juce::PixelARGB, 256>& palette()
        {
            static const auto table = []
            {
                std::array<juce::PixelARGB, 256> t;
                juce::ColourGradient g (juce::Colour (0xff070605), 0.0f, 0.0f, juce::Colours::white, 1.0f, 0.0f, false);
                g.addColour (0.25, juce::Colour (0xff2b1a3a));
                g.addColour (0.50, juce::Colour (0xff8a3a2a));
                g.addColour (0.72, juce::Colour (0xffff8a1f));
                g.addColour (0.90, juce::Colour (0xffffe08a));
                for (std::size_t i = 0; i < t.size(); ++i)
                    t[i] = g.getColourAtPosition (static_cast<double> (i) / 255.0).getPixelARGB();
                return t;
            }();
            return table;
        }

        juce::String hzText (double hz)
        {
            return hz >= 1000.0 ? juce::String (hz / 1000.0, hz >= 10000.0 ? 1 : 2).replaceCharacter ('.', ',') + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
        }
    }

    // =====================================================================================
    /** Calcula el dibujo en su hilo; siempre acaba enseñando lo último que se pidió. */
    class SpectralPanel::Renderer final : private juce::Thread,
                                          private juce::AsyncUpdater
    {
    public:
        struct Request
        {
            std::shared_ptr<const juce::AudioBuffer<float>> audio;
            double sampleRate = 0.0, start = 0.0, perPixel = 1.0;
            int width = 0, height = 0, fftSize = 2048;
            bool musical = true;
            bool operator== (const Request&) const = default;
        };

        explicit Renderer (std::function<void()> d) : juce::Thread ("Espectro"), drawn (std::move (d)) { startThread (juce::Thread::Priority::low); }
        ~Renderer() override
        {
            signalThreadShouldExit();
            wake.signal();
            stopThread (4000);
            cancelPendingUpdate();
        }

        void request (const Request& r)
        {
            {
                const juce::ScopedLock sl (lock);
                if (r == wanted)
                    return;
                wanted = r;
            }
            ++serial;
            wake.signal();
        }

        /** El último dibujo y a qué corresponde. */
        std::pair<juce::Image, Request> latest() const
        {
            const juce::ScopedLock sl (lock);
            return { image, done };
        }

    private:
        void run() override
        {
            int finished = 0;
            while (! threadShouldExit())
            {
                const int mine = serial.load();
                if (mine == finished)
                {
                    wake.wait (500);
                    continue;
                }
                Request r;
                {
                    const juce::ScopedLock sl (lock);
                    r = wanted;
                }
                finished = mine;
                if (r.audio == nullptr || r.width <= 0 || r.height <= 0)
                    continue;
                // Primero basto (enseguida se ve algo) y luego fino
                for (const int step : { 6, 1 })
                {
                    auto made = draw (r, step, mine);
                    if (! made.isValid())
                        break;
                    {
                        const juce::ScopedLock sl (lock);
                        image = std::move (made);
                        done = r;
                    }
                    triggerAsyncUpdate();
                }
            }
        }

        juce::Image draw (const Request& r, int step, int mine)
        {
            std::vector<double> centres;
            for (int x = 0; x < r.width; x += step)
                centres.push_back (r.start + (x + 0.5 * step) * r.perPixel);
            std::vector<const float*> channels;
            for (int c = 0; c < r.audio->getNumChannels(); ++c)
                channels.push_back (r.audio->getReadPointer (c));
            const auto stop = [this, mine] { return threadShouldExit() || serial.load() != mine; };
            const auto columns = sp::levels (channels, static_cast<std::size_t> (r.audio->getNumSamples()), centres, r.fftSize, stop);
            if (stop() || columns.size() != centres.size())
                return {};

            juce::Image made (juce::Image::ARGB, r.width, r.height, true, juce::SoftwareImageType());
            const juce::Image::BitmapData pixels (made, juce::Image::BitmapData::writeOnly);
            const auto& colours = palette();
            const double nyquist = 0.5 * r.sampleRate;
            const auto bins = static_cast<double> (columns.front().size() - 1);
            const auto hzAt = [&] (double y) { const double p = 1.0 - y / r.height; return r.musical ? lowestHz * std::pow (nyquist / lowestHz, p) : nyquist * p; };
            for (int y = 0; y < r.height; ++y)
            {
                const double top = hzAt (y) / nyquist * bins, bottom = hzAt (y + 1.0) / nyquist * bins;
                const auto first = static_cast<std::size_t> (std::clamp (std::floor (bottom), 0.0, bins)), last = static_cast<std::size_t> (std::clamp (std::ceil (top), 0.0, bins));
                const double middle = std::clamp (0.5 * (top + bottom), 0.0, bins);
                for (int x = 0; x < r.width; ++x)
                {
                    const auto& column = columns[static_cast<std::size_t> (x / step)];
                    float db;
                    if (top - bottom >= 1.5)
                        db = *std::max_element (column.begin() + static_cast<std::ptrdiff_t> (first), column.begin() + static_cast<std::ptrdiff_t> (last) + 1);
                    else
                    {
                        const auto a = static_cast<std::size_t> (middle);
                        const auto b = std::min (a + 1, column.size() - 1);
                        db = column[a] + static_cast<float> (middle - static_cast<double> (a)) * (column[b] - column[a]);
                    }
                    const int index = juce::jlimit (0, 255, juce::roundToInt ((db + 105.0f) * (255.0f / 100.0f)));
                    reinterpret_cast<juce::PixelARGB*> (pixels.getPixelPointer (x, y))->set (colours[static_cast<std::size_t> (index)]);
                }
            }
            return made;
        }

        void handleAsyncUpdate() override { drawn(); }

        std::function<void()> drawn;
        juce::CriticalSection lock;
        juce::WaitableEvent wake;
        std::atomic<int> serial { 0 };
        Request wanted, done;
        juce::Image image;
    };

    // =====================================================================================
    class SpectralPanel::Canvas final : public juce::Component
    {
    public:
        explicit Canvas (SpectralPanel& o) : owner (o) { setOpaque (true); }

        bool musical() const { return owner.scaleBox.getSelectedId() == 1; }
        double sampleAt (float x) const { return owner.viewStart + static_cast<double> (x) * owner.samplesPerPixel; }
        float xOf (double sample) const { return static_cast<float> ((sample - owner.viewStart) / owner.samplesPerPixel); }
        double hzAt (float y) const
        {
            const double p = 1.0 - static_cast<double> (y) / std::max (1, getHeight());
            return std::clamp (musical() ? lowestHz * std::pow (owner.nyquist() / lowestHz, p) : owner.nyquist() * p, 0.0, owner.nyquist());
        }
        float yOf (double hz) const
        {
            const double p = musical() ? std::log (std::max (1.0, hz) / lowestHz) / std::log (owner.nyquist() / lowestHz) : hz / owner.nyquist();
            return static_cast<float> ((1.0 - p) * getHeight());
        }
        sp::Point pointAt (juce::Point<float> p) const
        {
            const double length = owner.audio != nullptr ? static_cast<double> (owner.audio->getNumSamples()) : 0.0;
            // Pegado al borde de abajo o de arriba es hasta el final
            const double hz = p.y >= static_cast<float> (getHeight()) - 2.0f ? 0.0 : p.y <= 1.0f ? owner.nyquist() : hzAt (p.y);
            return { std::clamp (sampleAt (p.x), 0.0, length) / owner.sampleRate, hz };
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (ui::Colours::recess);
            if (owner.audio == nullptr)
                return;
            if (const auto [image, request] = owner.renderer->latest(); image.isValid() && request.audio == owner.audio)
            {
                // Mientras llega el dibujo nuevo, el de antes en el sitio que le toca
                const float x0 = xOf (request.start), x1 = xOf (request.start + request.width * request.perPixel);
                g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
                g.drawImage (image, juce::Rectangle<float> (x0, 0.0f, x1 - x0, static_cast<float> (getHeight())));
            }

            // Frecuencias
            g.setFont (ui::makeFont (11.0f));
            const auto line = [&] (double hz)
            {
                const float y = yOf (hz);
                if (hz >= owner.nyquist() || y < 6.0f || y > static_cast<float> (getHeight()) - 6.0f)
                    return;
                g.setColour (juce::Colours::white.withAlpha (0.10f));
                g.fillRect (0.0f, y, static_cast<float> (getWidth()), 1.0f);
                g.setColour (juce::Colours::black.withAlpha (0.55f));
                g.fillRect (0.0f, y - 7.0f, static_cast<float> (gutter), 14.0f);
                g.setColour (ui::Colours::textDim);
                g.drawText (hz >= 1000.0 ? juce::String (juce::roundToInt (hz / 1000.0)) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz",
                            juce::Rectangle<float> (3.0f, y - 7.0f, static_cast<float> (gutter) - 4.0f, 14.0f), juce::Justification::centredLeft);
            };
            if (musical())
                for (const double hz : { 60.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 })
                    line (hz);
            else
                for (double hz = 2000.0; hz < owner.nyquist(); hz += owner.nyquist() > 30000.0 ? 4000.0 : 2000.0)
                    line (hz);

            for (const auto& s : owner.shapes)
                drawShape (g, s);
            if (drawing)
                drawShape (g, current);

            g.setColour (ui::Colours::brassLight);
            g.fillRect (xOf (owner.cursor) - 0.5f, 0.0f, 1.0f, static_cast<float> (getHeight()));
            if (owner.playing >= 0.0)
            {
                g.setColour (ui::Colours::text);
                g.fillRect (xOf (owner.playing) - 1.0f, 0.0f, 2.0f, static_cast<float> (getHeight()));
            }
            if (owner.tool == Tool::brush && isMouseOver() && ! owner.busy)
            {
                const auto r = brushRadius();
                g.setColour (juce::Colours::white.withAlpha (0.8f));
                g.drawEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (getMouseXYRelative().toFloat()), 1.2f);
            }
        }

        void drawShape (juce::Graphics& g, const sp::Shape& s) const
        {
            if (s.points.empty())
                return;
            const auto at = [this] (const sp::Point& p) { return juce::Point<float> (xOf (p.seconds * owner.sampleRate), std::clamp (yOf (p.hz), 0.0f, static_cast<float> (getHeight()))); };
            juce::Path path;
            if (s.kind == sp::Shape::Kind::rectangle && s.points.size() >= 2)
                path.addRectangle (juce::Rectangle<float> (at (s.points[0]), at (s.points[1])));
            else
            {
                path.startNewSubPath (at (s.points.front()));
                for (std::size_t i = 1; i < s.points.size(); ++i)
                    path.lineTo (at (s.points[i]));
                if (s.kind == sp::Shape::Kind::lasso)
                    path.closeSubPath();
                else
                {
                    const float r = static_cast<float> (s.radiusSeconds * owner.sampleRate / owner.samplesPerPixel);
                    path.lineTo (at (s.points.back()).translated (0.1f, 0.0f));
                    juce::Path stroke;
                    juce::PathStrokeType (2.0f * r, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (stroke, path);
                    path.swapWithPath (stroke);
                }
            }
            g.setColour (ui::Colours::verdigris.withAlpha (0.30f));
            g.fillPath (path);
            if (s.kind != sp::Shape::Kind::brush)
            {
                g.setColour (juce::Colours::white.withAlpha (0.9f));
                g.strokePath (path, juce::PathStrokeType (1.2f));
            }
        }

        float brushRadius() const { return static_cast<float> (owner.brushSlider.getValue()) * 0.5f; }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (auto* parent = getParentComponent(); parent != nullptr && parent->getParentComponent() != nullptr)
                parent->getParentComponent()->grabKeyboardFocus();
            if (owner.audio == nullptr || owner.busy)
                return;
            drawing = true;
            keep = e.mods.isShiftDown() || e.mods.isCommandDown();
            current = {};
            current.kind = owner.tool == Tool::rectangle ? sp::Shape::Kind::rectangle : owner.tool == Tool::lasso ? sp::Shape::Kind::lasso : sp::Shape::Kind::brush;
            current.points.push_back (pointAt (e.position));
            if (owner.tool == Tool::rectangle)
                current.points.push_back (current.points.front());
            if (owner.tool == Tool::brush)
            {
                const double r = static_cast<double> (brushRadius());
                current.radiusSeconds = r * owner.samplesPerPixel / owner.sampleRate;
                current.radiusOctaves = musical() ? r * std::log2 (owner.nyquist() / lowestHz) / std::max (1, getHeight()) : 0.0;
                current.radiusHz = r * owner.nyquist() / std::max (1, getHeight());
            }
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! drawing)
                return;
            const auto p = pointAt (e.position);
            if (current.kind == sp::Shape::Kind::rectangle)
                current.points[1] = p;
            else
                current.points.push_back (p);
            showReadout (e.position);
            repaint();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! std::exchange (drawing, false))
                return;
            const bool click = e.getDistanceFromDragStart() < 3;
            auto shapes = keep ? owner.shapes : std::vector<sp::Shape>();
            if (! (click && current.kind != sp::Shape::Kind::brush) && ! current.isEmpty())
                shapes.push_back (current);
            else if (click && owner.onCursor)
                owner.onCursor (sampleAt (e.position.x));
            owner.setShapes (std::move (shapes));
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            showReadout (e.position);
            if (owner.tool == Tool::brush)
                repaint();
        }
        void mouseExit (const juce::MouseEvent&) override { owner.readout.setText ({}, juce::dontSendNotification); repaint(); }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            const float delta = std::abs (wheel.deltaX) > std::abs (wheel.deltaY) ? wheel.deltaX : wheel.deltaY;
            if (e.mods.isCommandDown() || e.mods.isAltDown())
            {
                if (owner.onZoom)
                    owner.onZoom (delta > 0.0f ? 0.7 : 1.0 / 0.7, sampleAt (e.position.x));
            }
            else if (owner.onScroll)
                owner.onScroll (-static_cast<double> (delta) * getWidth() * owner.samplesPerPixel * 0.5);
        }

        void resized() override { owner.refresh(); }

    private:
        void showReadout (juce::Point<float> p)
        {
            if (owner.audio == nullptr)
                return;
            const double seconds = sampleAt (p.x) / owner.sampleRate;
            owner.readout.setText (juce::String (static_cast<int> (std::max (0.0, seconds) / 60.0)) + ":" + juce::String (std::fmod (std::max (0.0, seconds), 60.0), 2).paddedLeft ('0', 5).replaceCharacter ('.', ',')
                                       + juce::String::fromUTF8 (" · ") + hzText (hzAt (p.y)), juce::dontSendNotification);
        }

        SpectralPanel& owner;
        sp::Shape current;
        bool drawing = false, keep = false;
    };

    // =====================================================================================
    SpectralPanel::SpectralPanel (juce::PropertiesFile& s) : settings (s)
    {
        const auto button = [this] (juce::TextButton& b, const char* text, std::function<void()> click, const char* help)
        {
            b.setButtonText (u (text));
            b.onClick = std::move (click);
            b.setWantsKeyboardFocus (false);
            ui::setHelp (b, u (help));
            addAndMakeVisible (b);
        };
        const auto choose = [this] (Tool t) { return [this, t] { tool = t; refresh(); }; };
        button (rectangleButton, "Rectángulo", choose (Tool::rectangle), "Rectángulo\nArrastra para elegir un rato y unas frecuencias. Con Mayús se añade a lo que ya había.");
        button (lassoButton, "Lazo", choose (Tool::lasso), "Lazo\nRodea a mano lo que quieras elegir. Con Mayús se añade a lo que ya había.");
        button (brushButton, "Pincel", choose (Tool::brush), "Pincel\nPinta por encima de lo que quieras elegir. Con Mayús se añade a lo que ya había.");
        for (auto* b : { &rectangleButton, &lassoButton, &brushButton })
            b->setClickingTogglesState (false);

        const auto run = [this] (sp::Operation o) { return [this, o] { if (onApply && ! shapes.empty() && ! busy) onApply (getSettings (o)); }; };
        button (healButton, "Rellenar", run (sp::Operation::heal), "Rellenar\nDeja lo elegido como lo que suena justo antes y después en esas frecuencias: para un golpe, una tos o un clic encima de la música. Hasta 20 segundos.");
        button (eraseButton, "Borrar", [this] { if (onApply && ! shapes.empty() && ! busy) { auto o = getSettings (sp::Operation::gain); o.gainDb = -100.0; onApply (o); } },
                "Borrar\nQuita del todo lo elegido, sin cambiar la duración. Para un pitido o algo que esté solo en esas frecuencias.");
        button (gainButton, "Cambiar volumen", run (sp::Operation::gain), "Cambiar volumen\nSube o baja lo elegido los decibelios del mando de al lado.");
        button (isolateButton, "Dejar solo esto", run (sp::Operation::isolate), "Dejar solo esto\nQuita todo lo demás mientras dura lo elegido. Sirve para oír qué hay ahí: luego, Deshacer.");
        healButton.setButtonText (juce::String::fromUTF8 (amt::i18n::trc ("espectro", "Rellenar")));
        ui::setPrimary (healButton);

        brushSlider.setRange (6.0, 160.0, 1.0);
        brushSlider.setValue (settings.getDoubleValue ("editor.brush", 30.0), juce::dontSendNotification);
        brushSlider.onValueChange = [this] { settings.setValue ("editor.brush", brushSlider.getValue()); };
        brushSlider.setPopupDisplayEnabled (true, true, this);
        ui::setHelp (brushSlider, u ("Tamaño del pincel"));
        gainSlider.setRange (-48.0, 12.0, 0.5);
        gainSlider.setValue (settings.getDoubleValue ("editor.spectralGain", -12.0), juce::dontSendNotification);
        gainSlider.setTextValueSuffix (" dB");
        gainSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 22);
        gainSlider.onValueChange = [this] { settings.setValue ("editor.spectralGain", gainSlider.getValue()); };
        ui::setHelp (gainSlider, u ("Cuánto sube o baja «Cambiar volumen»."));
        for (auto* slider : { &brushSlider, &gainSlider })
        {
            slider->setWantsKeyboardFocus (false);
            addAndMakeVisible (*slider);
        }
        harmonicsToggle.setButtonText (u ("Y sus armónicos"));
        harmonicsToggle.setWantsKeyboardFocus (false);
        ui::setHelp (harmonicsToggle, u ("Y sus armónicos\nHace lo mismo en el doble, el triple, el cuádruple... de las frecuencias elegidas. Para un pitido o una nota: elige solo la raya de abajo."));
        addAndMakeVisible (harmonicsToggle);

        sizeBox.addItem (u ("Detalle: golpes"), 512);
        sizeBox.addItem (u ("Detalle: normal"), 2048);
        sizeBox.addItem (u ("Detalle: notas"), 8192);
        sizeBox.setSelectedId (settings.getIntValue ("editor.spectralSize", 2048), juce::dontSendNotification);
        if (sizeBox.getSelectedId() == 0)
            sizeBox.setSelectedId (2048, juce::dontSendNotification);
        sizeBox.onChange = [this] { settings.setValue ("editor.spectralSize", sizeBox.getSelectedId()); refresh(); };
        ui::setHelp (sizeBox, u ("Detalle\nCon «golpes» se ve mejor cuándo pasa cada cosa; con «notas», en qué frecuencia. También cambia cómo se aplica lo elegido."));
        scaleBox.addItem (u ("Escala musical"), 1);
        scaleBox.addItem (u ("Escala lineal"), 2);
        scaleBox.setSelectedId (settings.getIntValue ("editor.spectralScale", 1) == 2 ? 2 : 1, juce::dontSendNotification);
        scaleBox.onChange = [this] { settings.setValue ("editor.spectralScale", scaleBox.getSelectedId()); refresh(); };
        ui::setHelp (scaleBox, u ("Escala\nLa musical da más sitio a los graves y a la voz; la lineal, a los agudos."));
        for (auto* b : { &sizeBox, &scaleBox })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }
        readout.setFont (ui::makeFont (12.5f));
        readout.setColour (juce::Label::textColourId, ui::Colours::textDim);
        readout.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (readout);

        renderer = std::make_unique<Renderer> ([this] { canvas->repaint(); });
        canvas = std::make_unique<Canvas> (*this);
        ui::setHelp (*canvas, u ("Espectro\nDe izquierda a derecha, el tiempo; de abajo arriba, de grave a agudo; más claro, más fuerte. Elige con el rectángulo, el lazo o el pincel y usa los "
                                 "botones de abajo. Clic: mueve el cursor. Ctrl+rueda: zoom."));
        addAndMakeVisible (*canvas);
        refresh();
    }

    SpectralPanel::~SpectralPanel() { renderer.reset(); }

    void SpectralPanel::setAudio (std::shared_ptr<const juce::AudioBuffer<float>> a, double rate)
    {
        if (audio == a && std::abs (rate - sampleRate) < 0.01)
            return;
        audio = std::move (a);
        sampleRate = rate > 0.0 ? rate : 44100.0;
        shapes.clear();
        refresh();
    }

    void SpectralPanel::setView (double first, double perPixel)
    {
        if (std::abs (first - viewStart) < 1.0e-6 && std::abs (perPixel - samplesPerPixel) < 1.0e-9)
            return;
        viewStart = first;
        samplesPerPixel = perPixel;
        refresh();
    }

    void SpectralPanel::setPositions (double c, double p)
    {
        if (std::abs (c - cursor) < 0.5 && std::abs (p - playing) < 0.5)
            return;
        cursor = c;
        playing = p;
        canvas->repaint();
    }

    void SpectralPanel::setBusy (bool b)
    {
        if (std::exchange (busy, b) != b)
            refresh();
    }

    void SpectralPanel::setShapes (std::vector<sp::Shape> next)
    {
        shapes = std::move (next);
        double from = 0.0, to = 0.0;
        for (std::size_t i = 0; i < shapes.size(); ++i)
        {
            double t0, t1, f0, f1;
            shapes[i].bounds (t0, t1, f0, f1);
            from = i == 0 ? t0 : std::min (from, t0);
            to = i == 0 ? t1 : std::max (to, t1);
        }
        refresh();
        if (onSelection)
            onSelection (std::max (0.0, from) * sampleRate, std::max (0.0, to) * sampleRate);
    }

    sp::Settings SpectralPanel::getSettings (sp::Operation operation) const
    {
        sp::Settings s;
        s.operation = operation;
        s.gainDb = gainSlider.getValue();
        s.harmonics = harmonicsToggle.getToggleState();
        s.fftSize = sizeBox.getSelectedId();
        return s;
    }

    bool SpectralPanel::isDrawn() const
    {
        const auto [image, request] = renderer->latest();
        return image.isValid() && request.audio == audio;
    }

    void SpectralPanel::refresh()
    {
        const bool has = audio != nullptr && ! busy, chosen = has && ! shapes.empty();
        for (auto* b : { &eraseButton, &gainButton, &healButton, &isolateButton })
            b->setEnabled (chosen);
        rectangleButton.setToggleState (tool == Tool::rectangle, juce::dontSendNotification);
        lassoButton.setToggleState (tool == Tool::lasso, juce::dontSendNotification);
        brushButton.setToggleState (tool == Tool::brush, juce::dontSendNotification);
        brushSlider.setEnabled (tool == Tool::brush);
        if (canvas == nullptr || renderer == nullptr)
            return;
        if (isShowing() || audio == nullptr)
            renderer->request ({ audio, sampleRate, viewStart, samplesPerPixel, canvas->getWidth(), canvas->getHeight(), sizeBox.getSelectedId(), scaleBox.getSelectedId() == 1 });
        canvas->repaint();
    }

    void SpectralPanel::paint (juce::Graphics&) {}

    void SpectralPanel::resized()
    {
        auto r = getLocalBounds();
        const auto place = [] (juce::Rectangle<int>& row, juce::Component& c, int width)
        {
            c.setBounds (row.removeFromLeft (std::min (width, row.getWidth())));
            row.removeFromLeft (4);
        };
        auto bottom = r.removeFromBottom (30);
        r.removeFromBottom (4);
        auto top = r.removeFromTop (28);
        r.removeFromTop (4);
        place (top, rectangleButton, 96);
        place (top, lassoButton, 64);
        place (top, brushButton, 72);
        place (top, brushSlider, 90);
        top.removeFromLeft (8);
        place (top, sizeBox, 150);
        place (top, scaleBox, 140);
        readout.setBounds (top);
        place (bottom, healButton, 90);
        place (bottom, eraseButton, 74);
        place (bottom, gainButton, 140);
        place (bottom, gainSlider, 180);
        bottom.removeFromLeft (8);
        place (bottom, harmonicsToggle, 150);
        isolateButton.setBounds (bottom.removeFromRight (std::min (130, bottom.getWidth())));
        canvas->setBounds (r);
    }
}
