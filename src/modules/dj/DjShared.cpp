#include "modules/dj/DjModule.h"

#include "dsp/Loudness.h"
#include "dsp/fx/Effect.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    namespace djui
    {
        const char* const fxBeatNames[numFxBeats] = { "1/8", "1/4", "1/2", "3/4", "1", "2", "4", "8", "16" };

        const std::array<juce::Colour, 4> deckColours { juce::Colour (0xffffb54a), juce::Colour (0xff4fb3a2), juce::Colour (0xffe8795a), juce::Colour (0xff7fa7e6) };
        const std::array<juce::Colour, dj::numHotCues> cueColours { juce::Colour (0xff62c98e), juce::Colour (0xffe25a42), juce::Colour (0xffffb54a), juce::Colour (0xff4f9fe0),
                                                                    juce::Colour (0xffb78be0), juce::Colour (0xff4fb3a2), juce::Colour (0xffe08fb8), juce::Colour (0xffd9d05a) };

        juce::Colour hotCueColour (const dj::HotCue& h, int index)
        {
            return h.colour != 0 ? juce::Colour (h.colour) : cueColours[static_cast<size_t> (index % dj::numHotCues)];
        }
        juce::String deckLetter (int deck) { return juce::String::charToString (static_cast<juce::juce_wchar> ('A' + deck)); }

        /** Segundo del pulso con índice fraccionario (la rejilla se extiende más allá de sus extremos). */
        double beatTime (const std::vector<double>& beats, double index)
        {
            const auto n = static_cast<int> (beats.size());
            if (n == 0)
                return 0.0;
            if (n == 1)
                return beats.front();
            const int i = std::clamp (static_cast<int> (std::floor (index)), 0, n - 2);
            const double period = beats[static_cast<size_t> (i) + 1] - beats[static_cast<size_t> (i)];
            return beats[static_cast<size_t> (i)] + (index - i) * period;
        }

        /** Imán a la rejilla: si hay un pulso a menos de 60 ms, se va a él. */
        double snapToBeat (const std::vector<double>& beats, double pos)
        {
            if (beats.empty())
                return pos;
            const auto it = std::upper_bound (beats.begin(), beats.end(), pos);
            const int i = static_cast<int> (it - beats.begin()) - 1;
            double best = pos, bestDist = 0.06;
            for (int k : { i, i + 1 })
                if (k >= 0 && k < static_cast<int> (beats.size()) && std::abs (beats[static_cast<size_t> (k)] - pos) < bestDist)
                {
                    bestDist = std::abs (beats[static_cast<size_t> (k)] - pos);
                    best = beats[static_cast<size_t> (k)];
                }
            return best;
        }


        juce::String beatsLabel (double beats)
        {
            if (beats >= 1.0)
                return std::abs (beats - std::round (beats)) < 1e-6 ? juce::String (juce::roundToInt (beats)) : number (beats, 2);
            return "1/" + juce::String (juce::roundToInt (1.0 / beats));
        }

        juce::String clock (double seconds)
        {
            const bool negative = seconds < 0.0;
            seconds = std::abs (seconds);
            const int m = static_cast<int> (seconds / 60.0);
            const double s = seconds - m * 60.0;
            return (negative ? "-" : "") + juce::String (m) + ":" + number (std::min (59.9, s), 1).paddedLeft ('0', 4);
        }

        juce::String shortClock (double seconds)
        {
            const auto s = static_cast<int> (std::max (0.0, seconds) + 0.5);
            return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
        }

        juce::String number (double v, int decimals)
        {
            const juce::String text (v, decimals);
            return amt::i18n::isEnglish() ? text : text.replaceCharacter ('.', ',');
        }

        int beatIndexAt (const std::vector<double>& beats, double t)
        {
            const auto it = std::upper_bound (beats.begin(), beats.end(), t);
            return static_cast<int> (it - beats.begin()) - 1;
        }

        double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }
        double smoothstep (double x) { x = juce::jlimit (0.0, 1.0, x); return x * x * (3.0 - 2.0 * x); }
        double lerp (double a, double b, double t) { return a + (b - a) * juce::jlimit (0.0, 1.0, t); }

        void styleKnob (juce::Slider& s, double min, double max, double centre, double value, const juce::String& suffix)
        {
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            s.setRange (min, max, 0.0);
            if (suffix.isNotEmpty() && centre > min && centre < max)
                s.setSkewFactorFromMidPoint (centre);        // arriba del todo, 0 dB: como en cualquier mezclador
            s.setDoubleClickReturnValue (true, centre);
            s.setValue (value, juce::dontSendNotification);
            s.setTextValueSuffix (suffix);
            s.setPopupDisplayEnabled (true, false, nullptr);
            s.setWantsKeyboardFocus (false);
        }

        void styleCaption (juce::Label& l, const juce::String& text)
        {
            l.setText (text, juce::dontSendNotification);
            l.setFont (ui::makeFont (11.0f, true));
            l.setColour (juce::Label::textColourId, ui::Colours::textDim);
            l.setJustificationType (juce::Justification::centred);
            l.setMinimumHorizontalScale (0.6f);
        }
        /** Primer y último momento con sonido de verdad (sin el silencio ni la cola del principio y del final). */
        double audioStart (const DjComponent::TrackInfo& t)
        {
            float top = 0.0f;
            for (float p : t.peaks) top = std::max (top, p);
            for (size_t b = 0; b < t.peaks.size(); ++b)
                if (t.peaks[b] >= top * 0.1f)
                    return static_cast<double> (b) * t.peakBin / t.sampleRate;
            return 0.0;
        }

        double audioEnd (const DjComponent::TrackInfo& t)
        {
            float top = 0.0f;
            for (float p : t.peaks) top = std::max (top, p);
            for (size_t b = t.peaks.size(); b-- > 0;)
                if (t.peaks[b] >= top * 0.15f)
                    return std::min (t.duration, static_cast<double> (b + 1) * t.peakBin / t.sampleRate);
            return t.duration;
        }


        // --- Botón ------------------------------------------------------------------------------
        DjButton::DjButton (const juce::String& label) : juce::Button (label)
        {
            setButtonText (label);
            setWantsKeyboardFocus (false);
        }

        void DjButton::setLit (bool on, juce::Colour c)
        {
            if (on != lit || c != colour)
            {
                lit = on;
                colour = c;
                repaint();
            }
        }
        void DjButton::setDetail (const juce::String& newDetail)
        {
            if (newDetail != detail)
            {
                detail = newDetail;
                repaint();
            }
        }
        void DjButton::setTint (juce::Colour c)
        {
            if (c != tint)
            {
                tint = c;
                repaint();
            }
        }
        void DjButton::setIcon (ui::Icon i)
        {
            if (i != icon)
            {
                icon = i;
                repaint();
            }
        }

        void DjButton::mouseDown (const juce::MouseEvent& e)
        {
            if (! isEnabled())
                return;
            if (onPress)
            {
                pressed = true;
                onPress (e.mods);
            }
            if (! e.mods.isPopupMenu())
                juce::Button::mouseDown (e);
        }

        void DjButton::mouseUp (const juce::MouseEvent& e)
        {
            // Al soltar siempre se avisa, aunque mientras tanto se haya apagado el botón
            if (std::exchange (pressed, false) && onRelease)
                onRelease();
            juce::Button::mouseUp (e);
        }

        void DjButton::paintButton (juce::Graphics& g, bool over, bool down)
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const bool on = isEnabled();
            auto fill = lit ? colour.withMultipliedSaturation (0.92f) : ui::Colours::panelRaised;
            if (down)      fill = fill.brighter (0.25f);
            else if (over) fill = fill.brighter (0.1f);
            g.setColour (fill.withMultipliedAlpha (on ? 1.0f : 0.45f));
            g.fillRoundedRectangle (r, 3.0f);
            g.setColour ((lit ? colour.darker (0.5f) : ui::Colours::outline).withMultipliedAlpha (on ? 1.0f : 0.5f));
            g.drawRoundedRectangle (r, 3.0f, 1.0f);
            if (! tint.isTransparent() && ! lit)
            {
                g.setColour (tint.withMultipliedAlpha (on ? 1.0f : 0.4f));
                g.fillRoundedRectangle (r.removeFromLeft (4.0f), 2.0f);
            }
            const auto ink = (lit ? ui::Colours::textOnBrass : ui::Colours::text).withMultipliedAlpha (on ? 1.0f : 0.4f);
            auto area = getLocalBounds().reduced (3, 1);
            if (icon != ui::Icon::none)
            {
                const auto size = static_cast<float> (std::min (area.getHeight() - 4, 22));
                const bool alone = getButtonText().isEmpty();
                auto box = alone ? area : area.removeFromLeft (static_cast<int> (size) + 4);
                ui::drawIcon (g, icon, box.toFloat().withSizeKeepingCentre (size, size), ink);
                if (alone)
                    return;
            }
            const bool two = detail.isNotEmpty() && area.getHeight() >= 26;
            g.setColour (ink);
            g.setFont (ui::makeFont (fontHeight, true));
            auto top = two ? area.removeFromTop (area.getHeight() * 55 / 100) : area;
            g.drawFittedText (getButtonText(), top, two ? juce::Justification::centredBottom : juce::Justification::centred, 1, 0.7f);
            if (two)
            {
                g.setColour (ink.withMultipliedAlpha (0.75f));
                g.setFont (ui::makeFont (std::max (9.5f, fontHeight - 2.0f)));
                g.drawFittedText (detail, area, juce::Justification::centredTop, 1, 0.7f);
            }
        }

        namespace
        {
        /**
            Deja una grabación de sesión a volumen de publicación sin cargarla entera en memoria
            (una sesión puede durar horas): mide su sonoridad integrada (BS.1770) en una pasada y,
            en la segunda, aplica la ganancia y un limitador con el techo a -1 dB.
        */
        class PolishJob final : public juce::ThreadWithProgressWindow
        {
        public:
            PolishJob (juce::File in, juce::File out, double lufs, std::function<void (juce::String)> f)
                : juce::ThreadWithProgressWindow (juce::String::fromUTF8 (amt::i18n::tr ("Puliendo la grabación...")), true, true),
                  source (std::move (in)), target (std::move (out)), targetLufs (lufs), done (std::move (f)) {}

            void run() override { error = polish(); }

            void threadComplete (bool cancelled) override
            {
                if (cancelled && error.isEmpty())
                    error = juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
                if (error.isNotEmpty())
                    target.deleteFile();
                if (done)
                    done (error.isNotEmpty() ? error : summary);
                delete this;
            }

        private:
            juce::String polish()
            {
                juce::AudioFormatManager formats;
                formats.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (source));
                if (reader == nullptr)
                    return juce::String::fromUTF8 (amt::i18n::tr ("No se puede leer ")) + source.getFileName();
                const auto total = reader->lengthInSamples;
                const double sr = reader->sampleRate;
                if (total <= 0 || sr <= 0.0)
                    return juce::String::fromUTF8 (amt::i18n::tr ("La grabación está vacía."));
                constexpr int block = 8192;
                juce::AudioBuffer<float> buffer (2, block);

                // 1) Medir
                setStatusMessage (juce::String::fromUTF8 (amt::i18n::tr ("Midiendo la sonoridad...")));
                dsp::LoudnessMeter meter;
                meter.prepare (sr);
                for (juce::int64 pos = 0; pos < total; pos += block)
                {
                    const int n = static_cast<int> (std::min<juce::int64> (block, total - pos));
                    reader->read (&buffer, 0, n, pos, true, true);
                    meter.process (buffer.getReadPointer (0), buffer.getReadPointer (1), n);
                    setProgress (0.4 * static_cast<double> (pos + n) / static_cast<double> (total));
                    if (threadShouldExit())
                        return juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
                }
                const double before = meter.integratedLufs();
                if (before <= dsp::LoudnessMeter::silence + 1.0)
                    return juce::String::fromUTF8 (amt::i18n::tr ("La grabación está en silencio."));
                double gainDb = juce::jlimit (-30.0, 24.0, targetLufs - before);

                // 2) Ganancia + limitador. El limitador mira las muestras; entre muestras la señal puede
                // subir algo más (pico real). Si el pico real pasa de -1 dB, se repite con el techo más bajo.
                auto limiter = dsp::fx::createEffect ("limiter");
                if (limiter == nullptr)
                    return juce::String::fromUTF8 (amt::i18n::tr ("Falta el limitador."));
                // -1 dBTP con un pequeño margen (cada plataforma mide el pico real con su propio filtro)
                constexpr double truePeakCeiling = -1.2;
                double ceiling = truePeakCeiling;
                std::unique_ptr<juce::AudioFormatWriter> writer;
                dsp::LoudnessMeter after;
                for (int attempt = 0; attempt < 4; ++attempt)
                {
                    const auto gain = static_cast<float> (std::pow (10.0, gainDb / 20.0));
                    setStatusMessage (attempt == 0 ? juce::String::fromUTF8 (amt::i18n::tr ("Aplicando volumen y limitador..."))
                                                   : juce::String::fromUTF8 (amt::i18n::tr ("Ajustando el pico real...")));
                    limiter->setParam (limiter->paramIndex ("gain"), 0.0f);
                    limiter->setParam (limiter->paramIndex ("ceiling"), static_cast<float> (ceiling));
                    limiter->prepare (sr, block);
                    limiter->reset();
                    const int latency = limiter->latencySamples();

                    target.deleteFile();
                    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (target);
                    if (auto* fos = dynamic_cast<juce::FileOutputStream*> (stream.get()); fos == nullptr || fos->failedToOpen())
                        return juce::String::fromUTF8 (amt::i18n::tr ("No se puede escribir en ")) + target.getFullPathName();
                    juce::WavAudioFormat wav;
                    writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24));
                    if (writer == nullptr)
                        return juce::String::fromUTF8 (amt::i18n::tr ("No se puede crear el WAV."));

                    after.prepare (sr);
                    after.setTruePeakEnabled (true);
                    int skip = latency;
                    const double base = 0.4 + 0.15 * attempt;
                    for (juce::int64 pos = 0; pos < total + latency; pos += block)
                    {
                        const int n = static_cast<int> (std::min<juce::int64> (block, total + latency - pos));
                        if (pos < total)
                            reader->read (&buffer, 0, n, pos, true, true);    // pasado el final, read() rellena con ceros
                        else
                            buffer.clear();
                        buffer.applyGain (0, n, gain);
                        limiter->process (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
                        const int drop = std::min (skip, n);
                        skip -= drop;
                        if (n > drop)
                        {
                            after.process (buffer.getReadPointer (0, drop), buffer.getReadPointer (1, drop), n - drop);
                            const float* data[2] = { buffer.getReadPointer (0, drop), buffer.getReadPointer (1, drop) };
                            if (! writer->writeFromFloatArrays (data, 2, n - drop))
                                return juce::String::fromUTF8 (amt::i18n::tr ("Error al escribir (¿disco lleno?)."));
                        }
                        setProgress (std::min (0.99, base + (attempt == 0 ? 0.6 : 0.15) * static_cast<double> (pos + n) / static_cast<double> (total + latency)));
                        if (threadShouldExit())
                            return juce::String::fromUTF8 (amt::i18n::tr ("Cancelado."));
                    }
                    // Se repite si el pico real pasa del techo o si el limitador ha bajado la sonoridad
                    const double peak = after.truePeakDb(), loud = after.integratedLufs();
                    const bool peakOk = peak <= truePeakCeiling + 0.05, loudOk = std::abs (loud - targetLufs) <= 0.3;
                    if ((peakOk && loudOk) || attempt == 3)
                        break;
                    if (! peakOk)
                        ceiling -= (peak - truePeakCeiling) + 0.1;
                    if (! loudOk)
                        gainDb = juce::jlimit (-30.0, 30.0, gainDb + (targetLufs - loud));
                    writer.reset();
                }
                writer.reset();
                auto num = [] (double v) { return juce::String (v, 1).replaceCharacter ('.', ','); };
                summary = juce::String::fromUTF8 (amt::i18n::tr ("Guardada: ")) + target.getFileName() + juce::String::fromUTF8 (amt::i18n::tr (" · sonoridad "))
                          + num (before) + " → " + num (after.integratedLufs()) + juce::String::fromUTF8 (amt::i18n::tr (" LUFS · pico real "))
                          + num (after.truePeakDb()) + " dB";
                return {};
            }

            juce::File source, target;
            double targetLufs;
            std::function<void (juce::String)> done;
            juce::String error, summary;
        };

        }

        void launchPolish (const juce::File& source, double lufs, std::function<void (juce::String)> done)
        {
            if (! source.existsAsFile())
                return;
            const auto out = source.getSiblingFile (source.getFileNameWithoutExtension() + (lufs > -10.0 ? " (pulida -9).wav" : " (pulida -14).wav"));
            (new PolishJob (source, out, lufs, std::move (done)))->launchThread();
        }
    }

    double DjComponent::DeckState::visualPosition (const practice::PracticePlayer& p, double rate)
    {
        // Avanza con el reloj y se corrige poco a poco con lo que dice el motor: sin tirones entre bloques de audio
        const double real = p.getPosition(), now = djui::nowMs();
        const double dt = juce::jlimit (0.0, 0.1, (now - drawnAt) / 1000.0);
        drawnAt = now;
        if (! p.isPlaying() || p.isVinyl())
            return drawnPosition = real;
        drawnPosition += dt * rate;
        const double error = real - drawnPosition;
        if (std::abs (error) > 0.08)
            drawnPosition = real;
        else
            drawnPosition += error * 0.12;
        return drawnPosition;
    }

    // =====================================================================================
    void drawBandWave (juce::Image& image, const dj::BandWave& wave, double from, double to, int style, double playedUntil)
    {
        const int w = image.getWidth(), h = image.getHeight();
        if (w <= 0 || h <= 0)
            return;
        // Colores de costumbre en el sector: graves azules al fondo, medios naranjas y agudos claros
        const juce::PixelARGB back = ui::Colours::recess.getPixelARGB();
        const juce::Colour bands[3] = { juce::Colour (0xff2f6fd6), juce::Colour (0xffe0913a), juce::Colour (0xfff3ece0) };
        juce::Image::BitmapData pixels (image, juce::Image::BitmapData::writeOnly);
        const double step = (to - from) / w;
        const float mid = static_cast<float> (h) * 0.5f, half = mid - 1.0f;
        std::vector<juce::PixelARGB> column (static_cast<size_t> (h));
        for (int x = 0; x < w; ++x)
        {
            const double t = from + step * x;
            const auto v = t + step >= 0.0 && t <= wave.seconds ? wave.between (t, t + step) : std::array<std::uint8_t, 3> { 0, 0, 0 };
            const float dim = t < playedUntil ? 0.45f : 1.0f;
            std::array<int, 3> size {};
            std::array<juce::PixelARGB, 3> colour;
            if (style == 1)
            {
                // Un color por columna: la mezcla de las tres según lo que pesa cada una
                const float a = v[0], b = v[1], c = v[2];
                const float total = std::max (1.0f, a + b + c);
                const auto blend = juce::Colour::fromFloatRGBA (
                    (a * bands[0].getFloatRed() + b * bands[1].getFloatRed() + c * bands[2].getFloatRed()) / total,
                    (a * bands[0].getFloatGreen() + b * bands[1].getFloatGreen() + c * bands[2].getFloatGreen()) / total,
                    (a * bands[0].getFloatBlue() + b * bands[1].getFloatBlue() + c * bands[2].getFloatBlue()) / total, 1.0f);
                size[0] = juce::roundToInt (half * static_cast<float> (std::max ({ v[0], v[1], v[2] })) / 255.0f);
                colour.fill (blend.withMultipliedBrightness (1.25f * dim).getPixelARGB());
            }
            else
                for (size_t k = 0; k < 3; ++k)
                {
                    // Los agudos y los medios, algo más bajos: si no taparían los graves
                    size[k] = juce::roundToInt (half * static_cast<float> (v[k]) / 255.0f * (k == 0 ? 1.0f : k == 1 ? 0.8f : 0.6f));
                    colour[k] = bands[k].withMultipliedBrightness (dim).getPixelARGB();
                }
            std::fill (column.begin(), column.end(), back);
            for (size_t k = 0; k < 3; ++k)
            {
                const int a = std::max (0, static_cast<int> (mid) - size[k]), b = std::min (h, static_cast<int> (mid) + size[k]);
                std::fill (column.begin() + a, column.begin() + std::max (a, b), colour[k]);
            }
            for (int y = 0; y < h; ++y)
                reinterpret_cast<juce::PixelARGB*> (pixels.getPixelPointer (x, y))->set (column[static_cast<size_t> (y)]);
        }
    }
}
