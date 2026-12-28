#include "modules/dj/DjComponent.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "dsp/Loudness.h"
#include "dsp/BeatTracker.h"
#include "dsp/SongAnalysis.h"
#include "dsp/fx/Effect.h"
#include "practice/TrackLoader.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        namespace Keys
        {
            constexpr const char* folder = "dj.folder";
            constexpr const char* cueMode = "dj.cueMode";
            constexpr const char* sharp = "dj.sharpCrossfader";
            constexpr const char* range = "dj.pitchRange";
            constexpr const char* limiter = "dj.limiter";
            constexpr const char* controllers = "dj.midiControllers";
            constexpr const char* autoGain = "dj.autoGain";
            constexpr const char* sort = "dj.sort";
            constexpr const char* mixStyle = "dj.mixStyle";
        }

        /** Nivel de referencia de la ganancia automática (LUFS integrados). */
        constexpr double autoGainTargetLufs = -14.0;

        /** Rueda Camelot («8A», «8B»): para mezclar en tonalidades compatibles. */
        juce::String camelot (int tonic, bool minor)
        {
            if (tonic < 0 || tonic > 11)
                return {};
            const int majorTonic = minor ? (tonic + 3) % 12 : tonic;
            const int number = (7 * majorTonic % 12 + 7) % 12 + 1;
            return juce::String (number) + (minor ? "A" : "B");
        }

        /** ¿Se pueden mezclar? Mismo código, ±1 en la rueda con la misma letra o relativa (mismo número). */
        bool camelotCompatible (const juce::String& a, const juce::String& b)
        {
            if (a.length() < 2 || b.length() < 2)
                return false;
            const int na = a.dropLastCharacters (1).getIntValue(), nb = b.dropLastCharacters (1).getIntValue();
            const auto la = a.getLastCharacter(), lb = b.getLastCharacter();
            if (na == nb)
                return true;
            const int diff = ((na - nb) % 12 + 12) % 12;
            return la == lb && (diff == 1 || diff == 11);
        }

        /** Código Camelot con el tono subido o bajado: cada semitono son 7 pasos de la rueda. */
        juce::String shiftCamelot (const juce::String& code, int semitones)
        {
            if (code.length() < 2 || semitones == 0)
                return code;
            const int n = code.dropLastCharacters (1).getIntValue();
            if (n < 1 || n > 12)
                return code;
            const int shifted = (((n - 1 + 7 * semitones) % 12) + 12) % 12 + 1;
            return juce::String (shifted) + juce::String::charToString (code.getLastCharacter());
        }

        /** ¿Tempos mezclables? A menos de un 6 % (también al doble o a la mitad). */
        bool bpmCompatible (double a, double b)
        {
            if (a <= 0.0 || b <= 0.0)
                return false;
            for (double f : { 0.5, 1.0, 2.0 })
                if (std::abs (a * f / b - 1.0) < 0.06)
                    return true;
            return false;
        }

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

        /** Tamaños de bucle (pulsos) que se pueden alcanzar con ½ y ×2. */
        constexpr double minLoopBeats = 1.0 / 16.0, maxLoopBeats = 64.0;

        juce::String beatsLabel (double beats)
        {
            if (beats >= 1.0)
                return juce::String (juce::roundToInt (beats));
            return "1/" + juce::String (juce::roundToInt (1.0 / beats));
        }

        /** Tiempos del eco en pulsos. */
        constexpr double fxBeatChoices[] = { 0.25, 0.5, 0.75, 1.0, 2.0 };
        const char* fxBeatNames[] = { "1/4", "1/2", "3/4", "1", "2" };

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

        juce::String clock (double seconds)
        {
            const bool negative = seconds < 0.0;
            seconds = std::abs (seconds);
            const int m = static_cast<int> (seconds / 60.0);
            const double s = seconds - m * 60.0;
            return (negative ? "-" : "") + juce::String (m) + ":" + juce::String (s, 1).paddedLeft ('0', 4).replaceCharacter ('.', ',');
        }

        juce::String number (double v, int decimals)
        {
            return juce::String (v, decimals).replaceCharacter ('.', ',');
        }

        const juce::Colour deckColours[2] = { juce::Colour (0xffffb54a), juce::Colour (0xff4fb3a2) };

        /** Índice del último pulso <= t (-1 si es antes del primero). */
        int beatIndexAt (const std::vector<double>& beats, double t)
        {
            const auto it = std::upper_bound (beats.begin(), beats.end(), t);
            return static_cast<int> (it - beats.begin()) - 1;
        }

        /**
            Rejilla para mezclar: recta ajustada por mínimos cuadrados a los pulsos detectados (el tempo
            sale con centésimas, no con la resolución de 10 ms del análisis). Si los pulsos se apartan de
            la recta más de 35 ms (tempo que cambia, grabación en directo), se dejan los detectados.
        */
        void fitBeatGrid (std::vector<double>& beats, double& bpm)
        {
            const auto n = beats.size();
            if (n < 8)
                return;
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            for (size_t k = 0; k < n; ++k)
            {
                const double x = static_cast<double> (k), y = beats[k];
                sx += x; sy += y; sxx += x * x; sxy += x * y;
            }
            const double dn = static_cast<double> (n);
            const double period = (dn * sxy - sx * sy) / (dn * sxx - sx * sx);
            const double intercept = (sy - period * sx) / dn;
            if (! (period > 0.2 && period < 2.0))
                return;
            double worst = 0.0;
            for (size_t k = 0; k < n; ++k)
                worst = std::max (worst, std::abs (beats[k] - (intercept + period * static_cast<double> (k))));
            if (worst > 0.035)
                return;
            for (size_t k = 0; k < n; ++k)
                beats[k] = intercept + period * static_cast<double> (k);
            bpm = 60.0 / period;
        }

        void styleKnob (juce::Slider& s, double min, double max, double centre, double value, const juce::String& suffix)
        {
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            s.setRange (min, max, 0.0);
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
    }

    // =====================================================================================
    struct DjComponent::DeckState
    {
        std::shared_ptr<TrackInfo> info;
        bool loading = false;
        double pitch = 1.0;                       // tempo relativo (1 = original)
        bool keyLock = true;
        double cuePoint = 0.0;
        std::array<double, numHotCues> hot { -1.0, -1.0, -1.0, -1.0 };
        double loopBeats = 0.0;                   // 0 = sin bucle
        double loopIndex = 0.0;                   // pulso donde empieza el bucle
        double loopA = 0.0, loopB = 0.0;
        bool previewing = false;                  // CUE mantenido: suena mientras se pulsa
        int keyShift = 0;                         // semitonos (bloqueo de tono)
        int fxBeatIndex = 2;                      // 3/4 de pulso
        bool loggedInRecording = false;           // ya está en la lista de temas de la grabación

        // Plato giratorio
        bool scratching = false;                  // mano en el disco
        double scratchTarget = 0.0;               // segundo de la canción bajo la mano
        double bendUntil = 0.0;                   // ms: el empujón del borde dura hasta aquí si no llega otro

        // Floritura en marcha
        Move move = Move::none;
        double moveT0 = 0.0;                      // ms al empezar
        double moveBeat0 = 0.0;                   // pulso (fraccionario) al empezar
        double moveBpm = 120.0;                   // BPM efectivos al empezar
        double moveEnd = 0.0;                     // pulsos desde el inicio hasta el final (barrido, subida)
        int moveStep = 0;
        double moveStepT = 0.0;                   // ms del último cambio de paso
        bool moveGrid = false;                    // con rejilla de pulsos
        int savedFx = 0, savedFxBeat = 2;
        double savedFxAmount = 0.0, savedFilter = 0.0;
        double moveCutAt = 0.0;                   // eco de salida: ms del corte
        double fxRestoreAt = 0.0;                 // ms en que se vuelve al efecto de antes (tras la cola del eco)
    };

    namespace
    {
        double nowMs() { return juce::Time::getMillisecondCounterHiRes(); }
        double smoothstep (double x) { x = juce::jlimit (0.0, 1.0, x); return x * x * (3.0 - 2.0 * x); }
        double lerp (double a, double b, double t) { return a + (b - a) * juce::jlimit (0.0, 1.0, t); }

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

        /** Etiquetas de los botones de florituras (cortas: caben en un plato estrecho). */
        const char* moveLabels[] = { "", "Freno", "Rebobinar", "Eco salida", "Redoble", "Barrido", "Subida" };
    }

    // =====================================================================================
    /**
        Plato giratorio, como el de los programas de DJ: el disco gira con la canción (33 1/3 rpm a
        tempo original) y el aro de fuera marca lo que lleva sonado. Tocar el disco y moverlo hace
        scratch (también parado: sirve para buscar); girar el borde acelera o frena un poco.
    */
    class DjComponent::Platter final : public juce::Component
    {
    public:
        Platter (DjComponent& o, int d) : owner (o), deck (d)
        {
            ui::setHelp (*this, u ("Plato\nArrastra en círculo sobre el disco para hacer scratch (la canción sigue a la mano; parado, sirve para buscar). "
                                   "Gira el borde para acelerar o frenar un poco y cuadrar los golpes. "
                                   "El aro marca lo que lleva sonado y parpadea en rojo en los últimos 30 segundos."));
        }

        /** Se llama en cada fotograma de la pantalla: solo repinta si el disco se ha movido. */
        void frame()
        {
            const auto& st = *owner.state[static_cast<size_t> (deck)];
            const double pos = owner.dj.player (deck).getPosition();
            const bool blink = st.info != nullptr && st.info->duration - pos < 30.0 && owner.dj.player (deck).isPlaying()
                               && static_cast<int> (nowMs() / 500.0) % 2 == 0;
            if (std::abs (pos - lastPos) > 1e-4 || st.scratching != lastTouch || blink != lastBlink || st.info.get() != lastInfo)
            {
                lastPos = pos;
                lastTouch = st.scratching;
                lastBlink = blink;
                lastInfo = st.info.get();
                repaint();
            }
        }

        void paint (juce::Graphics& g) override
        {
            const auto& st = *owner.state[static_cast<size_t> (deck)];
            const auto* t = st.info.get();
            const auto colour = deckColours[deck];
            const auto c = getLocalBounds().toFloat().getCentre();
            const float radius = static_cast<float> (std::min (getWidth(), getHeight())) * 0.5f - 2.0f;
            if (radius < 20.0f)
                return;
            auto circle = [c] (float r) { return juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); };

            // Aro de progreso
            const float ringW = std::max (4.0f, radius * 0.075f);
            g.setColour (ui::Colours::recess);
            g.fillEllipse (circle (radius));
            const double pos = owner.dj.player (deck).getPosition();
            if (t != nullptr && t->duration > 0.0)
            {
                const float frac = static_cast<float> (juce::jlimit (0.0, 1.0, pos / t->duration));
                juce::Path arc;
                arc.addCentredArc (c.x, c.y, radius - ringW * 0.5f, radius - ringW * 0.5f, 0.0f, 0.0f, frac * juce::MathConstants<float>::twoPi, true);
                g.setColour (lastBlink ? ui::Colours::bad : colour.withAlpha (0.85f));
                g.strokePath (arc, juce::PathStrokeType (ringW * 0.7f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
                // Marcas del CUE y de las memorias en el aro
                auto tick = [&] (double seconds, juce::Colour col)
                {
                    const float a = static_cast<float> (seconds / t->duration) * juce::MathConstants<float>::twoPi;
                    const juce::Point<float> dir (std::sin (a), -std::cos (a));
                    g.setColour (col);
                    g.drawLine (juce::Line<float> (c + dir * (radius - ringW), c + dir * radius), 2.0f);
                };
                tick (st.cuePoint, ui::Colours::brassLight);
                for (double h : st.hot)
                    if (h >= 0.0)
                        tick (h, ui::Colours::text);
            }

            // Disco con surcos y un brillo fijo
            const float disc = radius - ringW - 2.0f;
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2622), c.x - disc, c.y - disc, juce::Colour (0xff0c0b0a), c.x + disc, c.y + disc, false));
            g.fillEllipse (circle (disc));
            g.setColour (juce::Colours::white.withAlpha (0.045f));
            for (float k = 0.42f; k < 0.97f; k += 0.045f)
                g.drawEllipse (circle (disc * k), 1.0f);
            juce::Path sheen;
            sheen.addPieSegment (circle (disc * 0.96f), -2.4f, -0.9f, 0.4f);
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.fillPath (sheen);
            g.setColour (st.scratching ? colour : ui::Colours::outline);
            g.drawEllipse (circle (disc), st.scratching ? 3.0f : 1.5f);

            // Etiqueta central y marca que gira con la canción
            const float label = disc * 0.38f;
            g.setColour (t != nullptr ? colour.darker (0.55f) : ui::Colours::panelRaised);
            g.fillEllipse (circle (label));
            g.setColour (colour.withAlpha (0.6f));
            g.drawEllipse (circle (label), 1.0f);
            const float angle = static_cast<float> (std::fmod (pos / secondsPerTurn, 1.0)) * juce::MathConstants<float>::twoPi;
            const juce::Point<float> dir (std::sin (angle), -std::cos (angle));
            g.setColour (t != nullptr ? juce::Colours::white.withAlpha (0.9f) : ui::Colours::textDim);
            g.drawLine (juce::Line<float> (c + dir * (label + 3.0f), c + dir * (disc * 0.93f)), std::max (2.0f, disc * 0.03f));
            g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (c + dir * (label - 6.0f)));

            g.setColour (ui::Colours::text);
            g.setFont (ui::makeFont (std::max (11.0f, label * 0.55f), true));
            const auto letter = juce::String::charToString (static_cast<juce::juce_wchar> ('A' + deck));
            const bool showBpm = label > 22.0f;
            g.drawText (letter, (showBpm ? circle (label).withTrimmedBottom (label * 0.98f) : circle (label)).toNearestInt(),
                        showBpm ? juce::Justification::centredBottom : juce::Justification::centred);
            if (showBpm)
            {
                const double bpm = owner.currentBpm (deck);
                g.setFont (ui::makeFont (std::max (9.0f, label * 0.26f)));
                g.setColour (ui::Colours::text.withAlpha (0.8f));
                g.drawText (bpm > 0.0 ? number (bpm, 1) : juce::String ("---"), circle (label).withTrimmedTop (label * 1.1f).toNearestInt(),
                            juce::Justification::centredTop);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            mode = Mode::none;
            const auto& st = *owner.state[static_cast<size_t> (deck)];
            if (st.info == nullptr || st.loading || e.mods.isPopupMenu())
                return;
            const auto c = getLocalBounds().toFloat().getCentre();
            const float radius = static_cast<float> (std::min (getWidth(), getHeight())) * 0.5f - 2.0f;
            const float dist = e.position.getDistanceFrom (c);
            if (dist > radius)
                return;
            lastAngle = std::atan2 (e.position.y - c.y, e.position.x - c.x);
            lastMs = nowMs();
            if (dist < radius * 0.84f)
            {
                mode = Mode::scratch;
                owner.platterTouch (deck, true);
            }
            else
                mode = Mode::bend;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (mode == Mode::none)
                return;
            const auto c = getLocalBounds().toFloat().getCentre();
            const float radius = static_cast<float> (std::min (getWidth(), getHeight())) * 0.5f;
            const double angle = std::atan2 (e.position.y - c.y, e.position.x - c.x);
            double delta = angle - lastAngle;
            if (delta > juce::MathConstants<double>::pi) delta -= juce::MathConstants<double>::twoPi;
            if (delta < -juce::MathConstants<double>::pi) delta += juce::MathConstants<double>::twoPi;
            lastAngle = angle;
            const double now = nowMs();
            const double dt = std::max (0.004, (now - lastMs) / 1000.0);
            lastMs = now;
            // Muy cerca del centro el ángulo salta con nada: no cuenta
            if (e.position.getDistanceFrom (c) < radius * 0.12f)
                return;
            const double turns = delta / juce::MathConstants<double>::twoPi;    // en pantalla, sentido horario = adelante
            if (mode == Mode::scratch)
                owner.platterScratch (deck, turns);
            else
                owner.platterBend (deck, turns / dt);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (mode == Mode::scratch)
                owner.platterTouch (deck, false);
            else if (mode == Mode::bend)
                owner.platterBend (deck, 0.0);
            mode = Mode::none;
        }

    private:
        enum class Mode { none, scratch, bend };
        DjComponent& owner;
        const int deck;
        Mode mode = Mode::none;
        double lastAngle = 0.0, lastMs = 0.0, lastPos = -1.0;
        bool lastTouch = false, lastBlink = false;
        const TrackInfo* lastInfo = nullptr;
    };

    // =====================================================================================
    /**
        Botón que dice con qué se ha pulsado. onClick no sirve para distinguir el botón derecho: se llama
        al soltar, cuando ModifierKeys::currentModifiers ya no lo lleva.
    */
    class PadButton final : public juce::TextButton
    {
    public:
        std::function<void (const juce::ModifierKeys&)> onPress;

    private:
        using juce::TextButton::clicked;
        void clicked (const juce::ModifierKeys& mods) override
        {
            if (onPress)
                onPress (mods);
        }
    };

    /** Un plato: formas de onda, transporte, tempo, puntos de memoria y bucles. */
    class DjComponent::DeckView final : public juce::Component, public juce::DragAndDropTarget
    {
    public:
        DeckView (DjComponent& o, int d) : owner (o), deck (d)
        {
            title.setFont (ui::makeFont (15.0f, true));
            title.setColour (juce::Label::textColourId, ui::Colours::text);
            title.setMinimumHorizontalScale (0.7f);
            info.setFont (ui::displayFont (17.0f));
            info.setColour (juce::Label::textColourId, deckColours[deck]);
            info.setJustificationType (juce::Justification::centredRight);
            info.setMinimumHorizontalScale (0.6f);
            timeLabel.setFont (ui::displayFont (17.0f));
            timeLabel.setColour (juce::Label::textColourId, ui::Colours::amber);
            for (auto* l : { &title, &info, &timeLabel })
                addAndMakeVisible (*l);

            struct Tool { juce::Button* b; const char* text; const char* tip; std::function<void()> action; };
            const std::vector<Tool> tools = {
                { &loadButton, "Cargar...", "Cargar una canción en este plato (o arrástrala aquí desde el explorador)", [this] { chooseFile(); } },
                { &playButton, nullptr, deck == 0 ? "Reproducir / pausa (Z)" : "Reproducir / pausa (M)", [this] { owner.togglePlay (deck); } },
                { &cueButton, "CUE", deck == 0 ? "Parado: marca aquí el punto CUE (o, si ya está en él, suena mientras lo mantienes). Sonando: vuelve al CUE y para (X)"
                                               : "Parado: marca aquí el punto CUE (o, si ya está en él, suena mientras lo mantienes). Sonando: vuelve al CUE y para (N)", nullptr },
                { &syncButton, "SYNC", "Iguala el tempo al del otro plato y alinea los pulsos", [this] { owner.sync (deck); } },
                { &keyButton, "KEY", "Bloqueo de tono: al cambiar el tempo, el tono no cambia", [this]
                  {
                      owner.state[static_cast<size_t> (deck)]->keyLock = keyButton.getToggleState();
                      owner.applyTempo (deck);
                  } },
                { &loopOffButton, "Sin bucle", "Quitar el bucle", [this] { owner.setBeatLoop (deck, 0); } },
            };
            for (const auto& t : tools)
            {
                if (t.text != nullptr)
                    t.b->setButtonText (u (t.text));
                t.b->setTooltip (u (t.tip));
                if (t.action)
                    t.b->onClick = t.action;
                t.b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*t.b);
            }
            keyTexts.watch ([this]
            {
                const auto side = juce::String (deck == 0 ? "a." : "b.");
                const auto tip = [&] (juce::Button& b, const char* text, const char* command)
                {
                    b.setTooltip (keys::shortcuts().withKey (u (text), "dj", (side + command).toStdString()));
                };
                tip (playButton, deck == 0 ? "Reproducir / pausa (Z)" : "Reproducir / pausa (M)", "play");
                tip (cueButton, deck == 0 ? "Parado: marca aquí el punto CUE (o, si ya está en él, suena mientras lo mantienes). Sonando: vuelve al CUE y para (X)"
                                          : "Parado: marca aquí el punto CUE (o, si ya está en él, suena mientras lo mantienes). Sonando: vuelve al CUE y para (N)", "cue");
            });
            cueButton.onStateChange = [this]
            {
                const bool down = cueButton.isDown();
                if (down == cueHeld)
                    return;
                cueHeld = down;
                if (down) owner.cueDown (deck);
                else      owner.cueUp (deck);
            };
            keyButton.setClickingTogglesState (true);
            keyButton.setToggleState (true, juce::dontSendNotification);
            ui::setPrimary (playButton);

            for (int i = 0; i < numHotCues; ++i)
            {
                auto& b = hotButtons[static_cast<size_t> (i)];
                b.setButtonText (juce::String (i + 1));
                b.setTooltip (u ("Punto de memoria ") + juce::String (i + 1) + u (": vacío lo guarda, lleno salta a él. Clic derecho: borrarlo."));
                b.setWantsKeyboardFocus (false);
                b.onPress = [this, i] (const juce::ModifierKeys& mods) { owner.hotCue (deck, i, mods.isPopupMenu() || mods.isShiftDown()); };
                addAndMakeVisible (b);
            }
            const int loopSizes[4] = { 1, 2, 4, 8 };
            for (int i = 0; i < 4; ++i)
            {
                auto& b = loopButtons[static_cast<size_t> (i)];
                b.setButtonText (juce::String (loopSizes[i]));
                b.setTooltip (u ("Bucle de ") + juce::String (loopSizes[i]) + u (" pulso(s) desde el pulso actual"));
                b.setWantsKeyboardFocus (false);
                const int size = loopSizes[i];
                b.onClick = [this, size] { owner.setBeatLoop (deck, std::abs (owner.state[static_cast<size_t> (deck)]->loopBeats - size) < 1e-9 ? 0.0 : size); };
                addAndMakeVisible (b);
            }
            halveButton.setButtonText (u ("½"));
            halveButton.setTooltip (u ("Bucle a la mitad (desde el mismo inicio)"));
            halveButton.onClick = [this] { owner.scaleLoop (deck, 0.5); };
            doubleButton.setButtonText (u ("×2"));
            doubleButton.setTooltip (u ("Bucle al doble (desde el mismo inicio)"));
            doubleButton.onClick = [this] { owner.scaleLoop (deck, 2.0); };
            for (auto* b : { &halveButton, &doubleButton })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (*b);
            }

            // Efecto del plato
            fxLabel.setText ("FX", juce::dontSendNotification);
            fxLabel.setFont (ui::makeFont (12.0f, true));
            fxLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
            addAndMakeVisible (fxLabel);
            for (int t = 0; t < dj::DjEngine::numFxTypes; ++t)
                fxBox.addItem (u (dj::DjEngine::fxName (static_cast<dj::DjEngine::FxType> (t))), t + 1);
            fxBox.setSelectedId (1, juce::dontSendNotification);
            fxBox.onChange = [this] { owner.setDeckFx (deck, fxBox.getSelectedId() - 1); };
            fxBox.setWantsKeyboardFocus (false);
            ui::setHelp (fxBox, u ("Efecto del plato\nEco y reverb siguen sonando al bajar la cantidad o cerrar el canal: sirven para salir de un tema. "
                                   "El eco va al tempo de la canción (elige cuántos pulsos)."));
            addAndMakeVisible (fxBox);
            for (int i = 0; i < 5; ++i)
                fxBeatsBox.addItem (fxBeatNames[i], i + 1);
            fxBeatsBox.setSelectedId (owner.state[static_cast<size_t> (deck)]->fxBeatIndex + 1, juce::dontSendNotification);
            fxBeatsBox.onChange = [this]
            {
                owner.state[static_cast<size_t> (deck)]->fxBeatIndex = juce::jlimit (0, 4, fxBeatsBox.getSelectedId() - 1);
                owner.updateFxTime (deck);
            };
            fxBeatsBox.setTooltip (u ("Tiempo del eco, en pulsos"));
            fxBeatsBox.setWantsKeyboardFocus (false);
            addAndMakeVisible (fxBeatsBox);
            fxAmount.setSliderStyle (juce::Slider::LinearHorizontal);
            fxAmount.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            fxAmount.setRange (0.0, 1.0, 0.0);
            fxAmount.setDoubleClickReturnValue (true, 0.0);
            fxAmount.setWantsKeyboardFocus (false);
            fxAmount.onValueChange = [this] { owner.setDeckFxAmount (deck, fxAmount.getValue()); };
            ui::setHelp (fxAmount, u ("Cantidad de efecto\nDoble clic: a cero."));
            addAndMakeVisible (fxAmount);

            pitch.setSliderStyle (juce::Slider::LinearVertical);
            pitch.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            pitch.setWantsKeyboardFocus (false);
            pitch.onValueChange = [this] { owner.setPitch (deck, 1.0 - pitch.getValue() * rangeValue()); };   // arriba = más lento
            pitch.setDoubleClickReturnValue (true, 0.0);
            ui::setHelp (pitch, u ("Tempo\nArriba, más lento; abajo, más rápido (como en los platos). Doble clic: tempo original."));
            ui::setHelp (*this, u ("Plato\nClic en la canción entera: ir a ese punto. Clic derecho en las formas de onda: corregir el tempo o la rejilla "
                                   "(pulso 1 aquí, doble, mitad...) si el análisis se ha equivocado."));
            addAndMakeVisible (pitch);
            rangeBox.addItem (u ("±8 %"), 1);
            rangeBox.addItem (u ("±16 %"), 2);
            rangeBox.addItem (u ("±50 %"), 3);
            rangeBox.setSelectedId (juce::jlimit (1, 3, owner.settings.getIntValue (Keys::range, 1)), juce::dontSendNotification);
            rangeBox.onChange = [this]
            {
                owner.settings.setValue (Keys::range, rangeBox.getSelectedId());
                setPitchSlider (owner.getPitch (deck));
            };
            rangeBox.setTooltip (u ("Alcance del fader de tempo"));
            addAndMakeVisible (rangeBox);
            pitch.setRange (-1.0, 1.0, 0.0);
            for (auto* b : { &nudgeDown, &nudgeUp })
            {
                b->setWantsKeyboardFocus (false);
                b->setTooltip (u ("Empujón: mantén pulsado para frenar o acelerar un poco y cuadrar los golpes a oído"));
                addAndMakeVisible (*b);
            }
            nudgeDown.setButtonText ("-");
            nudgeUp.setButtonText ("+");
            nudgeDown.onStateChange = [this] { owner.dj.setNudge (deck, nudgeDown.isDown() ? 0.96 : nudgeUp.isDown() ? 1.04 : 1.0); };
            nudgeUp.onStateChange = [this] { owner.dj.setNudge (deck, nudgeUp.isDown() ? 1.04 : nudgeDown.isDown() ? 0.96 : 1.0); };

            addAndMakeVisible (platter);

            // Florituras
            const char* moveTips[] = {
                "",
                "Freno: el disco se para como un tocadiscos al que le cortan la corriente (en 2 pulsos) y el plato queda en pausa.",
                "Rebobinar: el disco gira hacia atrás y se para (el clásico «rewind» antes de soltar la siguiente).",
                "Eco de salida: en el siguiente pulso corta el plato y deja sonar el eco a tempo hasta que se apaga; el plato queda en pausa.",
                "Redoble: repite trocitos cada vez más cortos durante un compás (1/2, 1/4, 1/8 de pulso) y la canción sigue donde iba.",
                "Barrido: abre el filtro de graves poco a poco hasta el final del compás y vuelve de golpe (para preparar la entrada).",
                "Subida: filtro que se abre, eco que crece y redoble final durante 3-4 compases; todo vuelve a su sitio en el golpe.",
            };
            for (int m = 1; m < static_cast<int> (Move::count); ++m)
            {
                auto& b = moveButtons[static_cast<size_t> (m - 1)];
                b.setButtonText (u (moveLabels[m]));
                b.setTooltip (u (moveTips[m]) + u (" Pulsa otra vez para cancelarla."));
                b.setWantsKeyboardFocus (false);
                b.onClick = [this, m] { owner.startMove (deck, static_cast<Move> (m)); };
                addAndMakeVisible (b);
            }
            vblank = std::make_unique<juce::VBlankAttachment> (this, [this] { platter.frame(); });
        }

        double rangeValue() const
        {
            switch (rangeBox.getSelectedId())
            {
                case 2: return 0.16;
                case 3: return 0.5;
                default: return 0.08;
            }
        }

        /** El fader va al revés que el número (arriba = más lento), como en los platos. */
        void setPitchSlider (double ratio)
        {
            double r = rangeValue();
            if (std::abs (ratio - 1.0) > r + 1e-9)
            {
                rangeBox.setSelectedId (std::abs (ratio - 1.0) <= 0.16 ? 2 : 3, juce::dontSendNotification);
                r = rangeValue();
            }
            pitch.setValue (-(ratio - 1.0) / r, juce::dontSendNotification);
        }

        void refresh()
        {
            const auto& st = *owner.state[static_cast<size_t> (deck)];
            const auto* t = st.info.get();
            auto& p = owner.dj.player (deck);
            title.setText (juce::String::charToString (static_cast<juce::juce_wchar> ('A' + deck)) + "  "
                               + (st.loading ? u ("Cargando...") : t != nullptr ? t->name : u ("Arrastra una canción aquí")),
                           juce::dontSendNotification);
            const double bpm = owner.currentBpm (deck);
            info.setText ((t != nullptr && t->analysing ? u ("analizando  ") : juce::String())
                              + (bpm > 0.0 ? number (bpm, 1) + " BPM" : juce::String ("--- BPM"))
                              + (t != nullptr && t->key.isNotEmpty() ? "  " + t->key : juce::String())
                              + (t != nullptr && t->camelot.isNotEmpty() ? " " + owner.currentCamelot (deck) : juce::String())
                              + (st.keyShift != 0 ? (st.keyShift > 0 ? " (+" : " (") + juce::String (st.keyShift) + ")" : juce::String())
                              + "  " + (st.pitch >= 1.0 ? "+" : "") + number ((st.pitch - 1.0) * 100.0, 1) + " %",
                          juce::dontSendNotification);
            const double pos = p.getPosition();
            timeLabel.setText (t != nullptr ? clock (pos) + "  " + clock (pos - t->duration) : juce::String(), juce::dontSendNotification);
            playButton.setIcon (p.isPlaying() ? ui::Icon::stop : ui::Icon::play);
            keyButton.setToggleState (st.keyLock, juce::dontSendNotification);
            // Encendido = con el color del plato (sin color propio, el botón normal)
            auto light = [this] (juce::Button& b, bool on)
            {
                if (on) b.setColour (juce::TextButton::buttonColourId, deckColours[deck].darker (0.25f));
                else    b.removeColour (juce::TextButton::buttonColourId);
            };
            for (int i = 0; i < numHotCues; ++i)
                light (hotButtons[static_cast<size_t> (i)], st.hot[static_cast<size_t> (i)] >= 0.0);
            const int loopSizes[4] = { 1, 2, 4, 8 };
            for (int i = 0; i < 4; ++i)
                light (loopButtons[static_cast<size_t> (i)], std::abs (st.loopBeats - loopSizes[i]) < 1e-9);
            // Tamaño sin botón a la vista (1/4, 16... o, en un plato estrecho, todo lo que no sea 4): se ve en «×»
            const bool otherSize = st.loopBeats > 0.0 && ! [&]
            {
                for (int i = 0; i < 4; ++i)
                    if (loopButtons[static_cast<size_t> (i)].isVisible() && std::abs (st.loopBeats - loopSizes[i]) < 1e-9)
                        return true;
                return false;
            }();
            loopOffButton.setButtonText (otherSize ? beatsLabel (st.loopBeats) + u (" ×") : (narrowLoop ? u ("×") : u ("Sin bucle")));
            light (loopOffButton, otherSize);
            const bool ready = t != nullptr && ! st.loading;
            for (auto* b : std::initializer_list<juce::Component*> { &playButton, &cueButton, &syncButton, &loopOffButton, &nudgeDown, &nudgeUp })
                b->setEnabled (ready);
            for (auto& b : hotButtons) b.setEnabled (ready);
            for (auto& b : loopButtons) b.setEnabled (ready && t->bpm > 0.0);
            halveButton.setEnabled (ready && st.loopBeats > 0.0);
            doubleButton.setEnabled (ready && st.loopBeats > 0.0);
            syncButton.setEnabled (ready && t->bpm > 0.0);
            const bool playing = ready && p.isPlaying();
            const bool grid = ready && t->bpm > 0.0 && t->beats.size() > 1;
            for (int m = 1; m < static_cast<int> (Move::count); ++m)
            {
                auto& b = moveButtons[static_cast<size_t> (m - 1)];
                const auto mv = static_cast<Move> (m);
                const bool active = st.move == mv;
                light (b, active);
                const bool needsGrid = mv == Move::roll || mv == Move::buildUp;
                b.setEnabled (active || (playing && ! st.scratching && (grid || ! needsGrid)));
            }
            repaint (overview);
            repaint (zoomArea);
        }

        void paint (juce::Graphics& g) override
        {
            ui::drawPlate (g, getLocalBounds().toFloat(), true, 10.0f);
            g.setColour (deckColours[deck]);
            g.fillRoundedRectangle (getLocalBounds().toFloat().removeFromTop (4.0f).reduced (12.0f, 0.0f), 2.0f);
            const auto& st = *owner.state[static_cast<size_t> (deck)];
            paintZoom (g, st);
            paintOverview (g, st);
        }

        void paintOverview (juce::Graphics& g, const DeckState& st)
        {
            auto r = overview.toFloat();
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (r, 4.0f);
            const auto* t = st.info.get();
            if (t == nullptr || t->peaks.empty() || t->duration <= 0.0)
                return;
            const double pos = owner.dj.player (deck).getPosition();
            const auto w = static_cast<int> (r.getWidth());
            const float mid = r.getCentreY(), half = r.getHeight() * 0.45f;
            for (int x = 0; x < w; ++x)
            {
                const auto b0 = static_cast<size_t> (static_cast<double> (x) / w * static_cast<double> (t->peaks.size()));
                const auto b1 = std::max (b0 + 1, static_cast<size_t> (static_cast<double> (x + 1) / w * static_cast<double> (t->peaks.size())));
                float peak = 0.0f;
                for (size_t b = b0; b < b1 && b < t->peaks.size(); ++b)
                    peak = std::max (peak, t->peaks[b]);
                const bool played = static_cast<double> (x) / w * t->duration < pos;
                g.setColour (played ? deckColours[deck].withAlpha (0.4f) : deckColours[deck].withAlpha (0.9f));
                g.fillRect (r.getX() + static_cast<float> (x), mid - peak * half, 1.0f, std::max (1.0f, 2.0f * peak * half));
            }
            auto xOf = [&] (double seconds) { return r.getX() + static_cast<float> (seconds / t->duration) * r.getWidth(); };
            if (st.loopBeats > 0)
            {
                g.setColour (ui::Colours::verdigris.withAlpha (0.35f));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (st.loopA), r.getY(), std::max (xOf (st.loopA) + 2.0f, xOf (st.loopB)), r.getBottom()));
            }
            g.setColour (ui::Colours::brassLight);
            g.fillRect (xOf (st.cuePoint) - 0.5f, r.getY(), 1.0f, r.getHeight());
            for (int i = 0; i < numHotCues; ++i)
                if (st.hot[static_cast<size_t> (i)] >= 0.0)
                {
                    const float x = xOf (st.hot[static_cast<size_t> (i)]);
                    g.setColour (ui::Colours::text);
                    g.fillRect (x - 0.5f, r.getY(), 1.0f, r.getHeight());
                    g.setFont (ui::makeFont (10.0f, true));
                    g.drawText (juce::String (i + 1), juce::Rectangle<float> (x + 2.0f, r.getY(), 12.0f, 12.0f), juce::Justification::centredLeft);
                }
            g.setColour (juce::Colours::white);
            g.fillRect (xOf (pos) - 1.0f, r.getY(), 2.0f, r.getHeight());
        }

        /** Vista ampliada (±4 s) con la rejilla de pulsos: para cuadrar los golpes con el otro plato. */
        void paintZoom (juce::Graphics& g, const DeckState& st)
        {
            auto r = zoomArea.toFloat();
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (r, 4.0f);
            const auto* t = st.info.get();
            if (t == nullptr || t->peaks.empty())
            {
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (13.0f));
                g.drawText (st.loading ? u ("Cargando...") : u ("Sin canción"), zoomArea, juce::Justification::centred);
                return;
            }
            const double pos = owner.dj.player (deck).getPosition();
            constexpr double span = 4.0;
            const double secondsPerBin = t->peakBin / t->sampleRate;
            const auto w = static_cast<int> (r.getWidth());
            const float mid = r.getCentreY(), half = r.getHeight() * 0.46f;
            for (int x = 0; x < w; ++x)
            {
                const double time = pos - span + 2.0 * span * x / w;
                if (time < 0.0 || time > t->duration)
                    continue;
                const auto bin = static_cast<size_t> (time / secondsPerBin);
                const float peak = bin < t->peaks.size() ? t->peaks[bin] : 0.0f;
                g.setColour (deckColours[deck].withAlpha (time < pos ? 0.55f : 0.95f));
                g.fillRect (r.getX() + static_cast<float> (x), mid - peak * half, 1.0f, std::max (1.0f, 2.0f * peak * half));
            }
            // Rejilla: el primer pulso de cada compás de 4, más marcado
            if (! t->beats.empty())
            {
                const int first = std::max (0, beatIndexAt (t->beats, pos - span));
                for (int i = first; i < static_cast<int> (t->beats.size()) && t->beats[static_cast<size_t> (i)] <= pos + span; ++i)
                {
                    const float x = r.getX() + static_cast<float> ((t->beats[static_cast<size_t> (i)] - (pos - span)) / (2.0 * span)) * r.getWidth();
                    g.setColour (i % 4 == 0 ? ui::Colours::text.withAlpha (0.8f) : ui::Colours::text.withAlpha (0.25f));
                    g.fillRect (x, r.getY(), i % 4 == 0 ? 2.0f : 1.0f, r.getHeight());
                }
            }
            g.setColour (juce::Colours::white);
            g.fillRect (r.getCentreX() - 1.0f, r.getY(), 2.0f, r.getHeight());
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                showGridMenu();
                return;
            }
            seekFrom (e);
        }

        /** Menú para corregir el tempo y la rejilla (el análisis automático puede equivocarse). */
        void showGridMenu()
        {
            const auto* t = owner.state[static_cast<size_t> (deck)]->info.get();
            if (t == nullptr || t->analysing)
                return;
            const bool hasGrid = t->bpm > 0.0 && t->beats.size() > 1;
            juce::PopupMenu m;
            m.addSectionHeader (u ("Tempo y rejilla: ") + (t->bpm > 0.0 ? number (t->bpm, 2) + " BPM" : u ("sin tempo")));
            m.addItem (1, u ("Pulso 1 aquí (alinea la rejilla con lo que suena ahora)"), hasGrid);
            m.addSeparator();
            m.addItem (2, u ("Tempo al doble (×2)"), hasGrid);
            m.addItem (3, u ("Tempo a la mitad (÷2)"), hasGrid);
            m.addItem (4, u ("Tempo ×3/2 (el análisis contó 2 de cada 3)"), hasGrid);
            m.addItem (5, u ("Tempo ×2/3 (el análisis contó 3 de cada 2)"), hasGrid);
            m.addSeparator();
            const int shift = owner.state[static_cast<size_t> (deck)]->keyShift;
            m.addItem (7, u ("Subir un semitono (sin cambiar el tempo)"), shift < 6);
            m.addItem (8, u ("Bajar un semitono (sin cambiar el tempo)"), shift > -6);
            m.addItem (9, u ("Tono original"), shift != 0);
            m.addItem (10, u ("Igualar la tonalidad con el otro plato (Camelot)"), t->camelot.isNotEmpty());
            m.addSeparator();
            m.addItem (6, u ("Volver a analizar"));
            juce::Component::SafePointer<DeckView> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe] (int r)
            {
                if (safe == nullptr || r == 0)
                    return;
                auto& o = safe->owner;
                switch (r)
                {
                    case 1: o.setDownbeatHere (safe->deck); break;
                    case 2: o.scaleTempo (safe->deck, 2.0); break;
                    case 3: o.scaleTempo (safe->deck, 0.5); break;
                    case 4: o.scaleTempo (safe->deck, 1.5); break;
                    case 5: o.scaleTempo (safe->deck, 2.0 / 3.0); break;
                    case 6: o.reanalyse (safe->deck); break;
                    case 7: o.setKeyShift (safe->deck, o.state[static_cast<size_t> (safe->deck)]->keyShift + 1); break;
                    case 8: o.setKeyShift (safe->deck, o.state[static_cast<size_t> (safe->deck)]->keyShift - 1); break;
                    case 9: o.setKeyShift (safe->deck, 0); break;
                    case 10: o.keySync (safe->deck); break;
                    default: break;
                }
            });
        }
        void mouseDrag (const juce::MouseEvent& e) override { if (! e.mods.isPopupMenu()) seekFrom (e); }

        void seekFrom (const juce::MouseEvent& e)
        {
            const auto* t = owner.state[static_cast<size_t> (deck)]->info.get();
            if (t == nullptr || ! overview.contains (e.getMouseDownPosition()))
                return;
            const double f = juce::jlimit (0.0, 1.0, static_cast<double> (e.position.x - static_cast<float> (overview.getX())) / overview.getWidth());
            owner.dj.player (deck).seek (f * t->duration);
            repaint();
        }

        bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.isString(); }
        void itemDropped (const SourceDetails& d) override
        {
            const juce::File f (d.description.toString());
            if (f.existsAsFile())
                owner.loadDeck (deck, f);
        }

        void chooseFile()
        {
            owner.chooser = std::make_unique<juce::FileChooser> (u ("Cargar en el plato ") + juce::String::charToString (static_cast<juce::juce_wchar> ('A' + deck)),
                                                                 owner.browserFolder, practice::trackPatterns());
            juce::Component::SafePointer<DeckView> safe (this);
            owner.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [safe] (const juce::FileChooser& fc)
                {
                    if (safe != nullptr && fc.getResult() != juce::File())
                        safe->owner.loadDeck (safe->deck, fc.getResult());
                });
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12, 10);
            r.removeFromTop (4);
            auto header = r.removeFromTop (26);
            loadButton.setBounds (header.removeFromRight (100));
            header.removeFromRight (8);
            info.setBounds (header.removeFromRight (std::min (300, header.getWidth() / 2)));
            title.setBounds (header);
            r.removeFromTop (6);

            // A la derecha, el fader de tempo a toda la altura
            auto tempoColumn = r.removeFromRight (r.getWidth() < 400 ? 54 : 70);
            rangeBox.setBounds (tempoColumn.removeFromTop (26));
            tempoColumn.removeFromTop (4);
            auto nudges = tempoColumn.removeFromBottom (28);
            nudgeDown.setBounds (nudges.removeFromLeft (nudges.getWidth() / 2).reduced (1, 0));
            nudgeUp.setBounds (nudges.reduced (1, 0));
            tempoColumn.removeFromBottom (4);
            pitch.setBounds (tempoColumn);
            r.removeFromRight (8);

            // Abajo, el plato giratorio a la izquierda y los mandos a la derecha (si no cabe, solo los mandos).
            // Lo de abajo tiene alto fijo; la vista ampliada se queda el resto.
            constexpr int minControls = 226;
            int platterSize = std::min (250, r.getWidth() - minControls - 10);
            const bool showPlatter = platterSize >= 96;
            const int controlsWidth = showPlatter ? r.getWidth() - platterSize - 10 : r.getWidth();
            const bool narrow = controlsWidth < 214;
            const bool padsInOneRow = controlsWidth >= 440;
            const int stack = 24 + 4 + (narrow ? 32 * 2 + 4 : 40) + 8 + 30 + 6 + 30 + 6 + 28 + 6 + (padsInOneRow ? 28 : 28 * 2 + 4);
            zoomArea = r.removeFromTop (std::max (56, r.getHeight() - 6 - 44 - 8 - stack));
            r.removeFromTop (6);
            overview = r.removeFromTop (44);
            r.removeFromTop (8);
            platter.setVisible (showPlatter);
            if (showPlatter)
            {
                auto left = r.removeFromLeft (platterSize);
                platterSize = std::min (platterSize, left.getHeight());
                platter.setBounds (left.withSizeKeepingCentre (platterSize, platterSize));
                r.removeFromLeft (10);
            }
            timeLabel.setBounds (r.removeFromTop (24));
            r.removeFromTop (4);

            // Botones: en una fila si caben; si el plato es estrecho, en dos
            const std::array<juce::Component*, 4> transportButtons { &cueButton, &playButton, &syncButton, &keyButton };
            for (int row = 0; row < (narrow ? 2 : 1); ++row)
            {
                auto transport = r.removeFromTop (narrow ? 32 : 40);
                const int count = narrow ? 2 : 4;
                const int tw = std::min (70, (transport.getWidth() - (count - 1) * 6) / count);
                for (int k = 0; k < count; ++k)
                {
                    transportButtons[static_cast<size_t> (row * 2 + k)]->setBounds (transport.removeFromLeft (tw));
                    transport.removeFromLeft (6);
                }
                if (narrow && row == 0)
                    r.removeFromTop (4);
            }
            r.removeFromTop (8);
            auto hot = r.removeFromTop (30);
            const int hw = (hot.getWidth() - 3 * 4) / 4;
            for (auto& b : hotButtons)
            {
                b.setBounds (hot.removeFromLeft (hw));
                hot.removeFromLeft (4);
            }
            r.removeFromTop (6);
            auto loops = r.removeFromTop (30);
            narrowLoop = loops.getWidth() < 250;
            if (narrowLoop)
            {
                // Estrecho: bucle de 4 pulsos, ½, ×2 y quitar (los otros tamaños se alcanzan con ½ y ×2)
                for (size_t i : { 0u, 1u, 3u })
                    loopButtons[i].setVisible (false);
                loopButtons[2].setVisible (true);
                loopButtons[2].setButtonText (u ("Bucle 4"));
                const int w = (loops.getWidth() - 3 * 4) / 5;
                loopButtons[2].setBounds (loops.removeFromLeft (w * 2));
                loops.removeFromLeft (4);
                halveButton.setBounds (loops.removeFromLeft (w));
                loops.removeFromLeft (4);
                doubleButton.setBounds (loops.removeFromLeft (w));
                loops.removeFromLeft (4);
                loopOffButton.setBounds (loops);
            }
            else
            {
                for (auto& b : loopButtons)
                    b.setVisible (true);
                loopButtons[2].setButtonText ("4");
                loopOffButton.setBounds (loops.removeFromRight (std::min (80, loops.getWidth() / 4)));
                loops.removeFromRight (4);
                const int lw = (loops.getWidth() - 5 * 4) / 6;
                for (auto& b : loopButtons)
                {
                    b.setBounds (loops.removeFromLeft (lw));
                    loops.removeFromLeft (4);
                }
                halveButton.setBounds (loops.removeFromLeft (lw));
                loops.removeFromLeft (4);
                doubleButton.setBounds (loops.removeFromLeft (lw));
            }

            r.removeFromTop (6);
            auto fxRow = r.removeFromTop (28);
            // Estrecho: sin la etiqueta «FX» (el desplegable ya dice qué efecto es)
            fxLabel.setVisible (fxRow.getWidth() >= 300);
            if (fxLabel.isVisible())
                fxLabel.setBounds (fxRow.removeFromLeft (24));
            fxBox.setBounds (fxRow.removeFromLeft (std::clamp (fxRow.getWidth() * 2 / 5, 92, 130)));
            fxRow.removeFromLeft (4);
            fxBeatsBox.setBounds (fxRow.removeFromLeft (std::clamp (fxRow.getWidth() / 3, 62, 66)));
            fxRow.removeFromLeft (6);
            fxAmount.setBounds (fxRow);

            // Florituras: en una fila si caben; si no, en dos de tres
            r.removeFromTop (6);
            const int perRow = padsInOneRow ? 6 : 3;
            for (int row = 0; row < 6 / perRow; ++row)
            {
                auto pads = r.removeFromTop (28);
                const int pw = (pads.getWidth() - (perRow - 1) * 4) / perRow;
                for (int k = 0; k < perRow; ++k)
                {
                    moveButtons[static_cast<size_t> (row * perRow + k)].setBounds (k == perRow - 1 ? pads : pads.removeFromLeft (pw));
                    pads.removeFromLeft (4);
                }
                r.removeFromTop (4);
            }
        }

        DjComponent& owner;
        const int deck;
        juce::Label title, info, timeLabel;
        keys::Watcher keyTexts;
        juce::TextButton loadButton, cueButton, syncButton, keyButton, loopOffButton, nudgeDown, nudgeUp, halveButton, doubleButton;
        juce::Label fxLabel;
        juce::ComboBox fxBox, fxBeatsBox;
        juce::Slider fxAmount;
        bool cueHeld = false, narrowLoop = false;
        ui::IconTextButton playButton { {}, ui::Icon::play };
        std::array<PadButton, numHotCues> hotButtons;
        std::array<juce::TextButton, 4> loopButtons;
        juce::Slider pitch;
        juce::ComboBox rangeBox;
        juce::Rectangle<int> overview, zoomArea;
        Platter platter { owner, deck };
        std::array<juce::TextButton, static_cast<size_t> (Move::count) - 1> moveButtons;
        std::unique_ptr<juce::VBlankAttachment> vblank;
    };

    // =====================================================================================
    /** Mezclador: dos canales, crossfader, máster, auriculares y grabación. */
    class DjComponent::MixerView final : public juce::Component
    {
    public:
        struct Channel
        {
            juce::Slider trim, high, mid, low, filter, fader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
            juce::Label trimL, highL, midL, lowL, filterL;
            juce::TextButton cue;
            float meter = 0.0f;
        };

        explicit MixerView (DjComponent& o) : owner (o)
        {
            for (int d = 0; d < 2; ++d)
            {
                auto& c = channels[static_cast<size_t> (d)];
                styleKnob (c.trim, -24.0, 12.0, 0.0, 0.0, " dB");
                styleKnob (c.high, -60.0, 6.0, 0.0, 0.0, " dB");
                styleKnob (c.mid, -60.0, 6.0, 0.0, 0.0, " dB");
                styleKnob (c.low, -60.0, 6.0, 0.0, 0.0, " dB");
                styleKnob (c.filter, -1.0, 1.0, 0.0, 0.0, {});
                for (auto* k : { &c.high, &c.mid, &c.low })
                    k->setSkewFactorFromMidPoint (-12.0);
                styleCaption (c.trimL, u ("GANANCIA"));
                styleCaption (c.highL, u ("AGUDOS"));
                styleCaption (c.midL, u ("MEDIOS"));
                styleCaption (c.lowL, u ("GRAVES"));
                styleCaption (c.filterL, u ("FILTRO"));
                c.fader.setRange (0.0, 1.0, 0.0);
                c.fader.setValue (1.0, juce::dontSendNotification);
                c.fader.setWantsKeyboardFocus (false);
                c.cue.setButtonText (u ("CUE"));
                c.cue.setClickingTogglesState (true);
                c.cue.setWantsKeyboardFocus (false);
                c.cue.setTooltip (u ("Escuchar este plato por los auriculares"));
                auto updateEq = [this, d] { applyChannel (d); };
                for (auto* s : { &c.trim, &c.high, &c.mid, &c.low, &c.filter, &c.fader })
                    s->onValueChange = updateEq;
                c.cue.onClick = updateEq;
                ui::setHelp (c.filter, u ("Filtro\nA la izquierda quita agudos (suena apagado); a la derecha quita graves (suena fino). En el centro no hace nada."));
                ui::setHelp (c.low, u ("Graves\nDel todo a la izquierda se quitan por completo (para cambiar el bombo de un tema por el del otro)."));
                for (auto* comp : std::initializer_list<juce::Component*> { &c.trim, &c.high, &c.mid, &c.low, &c.filter, &c.fader, &c.cue,
                                                                             &c.trimL, &c.highL, &c.midL, &c.lowL, &c.filterL })
                    addAndMakeVisible (comp);
            }
            crossfader.setSliderStyle (juce::Slider::LinearHorizontal);
            crossfader.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            crossfader.setRange (-1.0, 1.0, 0.0);
            crossfader.setDoubleClickReturnValue (true, 0.0);
            crossfader.setWantsKeyboardFocus (false);
            crossfader.onValueChange = [this] { owner.dj.setCrossfader (crossfader.getValue()); };
            ui::setHelp (crossfader, u ("Crossfader\nA la izquierda suena el plato A; a la derecha, el B. Doble clic: al centro."));
            sharp.setButtonText (u ("Corte rápido"));
            sharp.setToggleState (owner.settings.getBoolValue (Keys::sharp, false), juce::dontSendNotification);
            sharp.setTooltip (u ("Crossfader de corte rápido (para scratch); si no, mezcla suave a volumen constante"));
            sharp.onClick = [this]
            {
                owner.settings.setValue (Keys::sharp, sharp.getToggleState());
                owner.dj.setCrossfaderSharp (sharp.getToggleState());
            };
            owner.dj.setCrossfaderSharp (sharp.getToggleState());

            styleKnob (masterKnob, -40.0, 6.0, 0.0, 0.0, " dB");
            masterKnob.onValueChange = [this] { owner.dj.setMasterDb (masterKnob.getValue()); };
            styleCaption (masterL, u ("MÁSTER"));
            styleKnob (cueMix, 0.0, 1.0, 0.5, 0.3, {});
            cueMix.onValueChange = [this] { owner.dj.setCueMix (cueMix.getValue()); };
            styleCaption (cueMixL, u ("CUE / MÁSTER"));
            ui::setHelp (cueMix, u ("Auriculares: a la izquierda solo lo que tiene CUE; a la derecha, lo mismo que suena en la sala."));
            styleKnob (cueVol, -40.0, 6.0, 0.0, 0.0, " dB");
            cueVol.onValueChange = [this] { owner.dj.setCueDb (cueVol.getValue()); };
            styleCaption (cueVolL, u ("AURICULARES"));
            cueModeBox.addItem (u ("Auriculares por las salidas 3-4"), 1);
            cueModeBox.addItem (u ("Dividido: sala izq. / auriculares der."), 2);
            cueModeBox.setSelectedId (juce::jlimit (1, 2, owner.settings.getIntValue (Keys::cueMode, 1)), juce::dontSendNotification);
            cueModeBox.onChange = [this]
            {
                owner.settings.setValue (Keys::cueMode, cueModeBox.getSelectedId());
                owner.dj.setCueMode (cueModeBox.getSelectedId() == 2 ? dj::DjEngine::CueMode::split : dj::DjEngine::CueMode::outputs34);
            };
            ui::setHelp (cueModeBox, u ("Auriculares\nCon una interfaz de 4 salidas, los auriculares van por la 3-4 (actívalas en «Ajustes»). "
                                        "Con una sola salida estéreo, «Dividido» manda la sala en mono por la izquierda y los auriculares por la derecha (con un cable divisor)."));
            cueModeBox.onChange();
            limiter.setButtonText (u ("Limitador"));
            limiter.setToggleState (owner.settings.getBoolValue (Keys::limiter, true), juce::dontSendNotification);
            limiter.setTooltip (u ("Evita que el máster pase de -0,3 dB (no se rompe el sonido ni la grabación)"));
            limiter.onClick = [this]
            {
                owner.settings.setValue (Keys::limiter, limiter.getToggleState());
                owner.dj.setLimiter (limiter.getToggleState());
            };
            owner.dj.setLimiter (limiter.getToggleState());
            autoGain.setButtonText (u ("Ganancia automática"));
            autoGain.setToggleState (owner.settings.getBoolValue (Keys::autoGain, true), juce::dontSendNotification);
            autoGain.setTooltip (u ("Al cargar una canción, ajusta su GANANCIA para que suene igual de fuerte que las demás "
                                    "(según su sonoridad medida, a -14 LUFS)"));
            autoGain.onClick = [this] { owner.settings.setValue (Keys::autoGain, autoGain.getToggleState()); };
            owner.dj.setCueMix (cueMix.getValue());
            recButton.setButtonText (u ("● GRABAR"));
            recButton.setTooltip (u ("Grabar la sesión (lo que sale por el máster) en Documentos/AudioMasterTool/Sesiones DJ"));
            recButton.setWantsKeyboardFocus (false);
            recButton.onClick = [this]
            {
                if (owner.dj.isRecording())
                    owner.stopRecording();
                else if (const auto e = owner.startRecording(); e.isNotEmpty())
                    owner.showMessage (e);
            };
            recLabel.setFont (ui::displayFont (15.0f));
            recLabel.setColour (juce::Label::textColourId, ui::Colours::amber);
            recLabel.setJustificationType (juce::Justification::centred);
            showRecButton.setButtonText (u ("Grabaciones"));
            showRecButton.setWantsKeyboardFocus (false);
            showRecButton.onClick = [this]
            {
                const auto f = owner.dj.recordingFile();
                juce::PopupMenu menu;
                menu.addItem (1, u ("Abrir la carpeta de grabaciones"));
                menu.addSeparator();
                const bool canPolish = ! owner.dj.isRecording();
                const auto which = f.existsAsFile() ? u ("la última grabación") : u ("una grabación...");
                menu.addItem (2, u ("Pulir ") + which + u (" para publicarla (-14 LUFS, plataformas)"), canPolish);
                menu.addItem (3, u ("Pulir ") + which + u (", más fuerte (-9 LUFS, estilo club)"), canPolish);
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&showRecButton), [this, f] (int r)
                {
                    if (r == 1)
                    {
                        if (f.existsAsFile()) f.revealToUser();
                        else
                        {
                            owner.recordingsFolder().createDirectory();
                            owner.recordingsFolder().startAsProcess();
                        }
                    }
                    else if (r == 2 || r == 3)
                    {
                        juce::Component::SafePointer<MixerView> safe (this);
                        const double lufs = r == 2 ? -14.0 : -9.0;
                        auto polish = [safe, lufs] (const juce::File& source)
                        {
                            if (safe == nullptr || ! source.existsAsFile())
                                return;
                            const auto out = source.getSiblingFile (source.getFileNameWithoutExtension()
                                                                    + (lufs > -10.0 ? " (pulida -9).wav" : " (pulida -14).wav"));
                            auto* job = new PolishJob (source, out, lufs, [safe] (juce::String message)
                            {
                                if (safe != nullptr)
                                    safe->owner.showMessage (message);
                            });
                            job->launchThread();
                        };
                        if (f.existsAsFile())
                            polish (f);
                        else
                        {
                            owner.chooser = std::make_unique<juce::FileChooser> (u ("Grabación que quieres pulir"), owner.recordingsFolder(), "*.wav;*.flac;*.aif;*.aiff");
                            owner.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                                        [polish] (const juce::FileChooser& fc) { polish (fc.getResult()); });
                        }
                    }
                });
            };
            // Mezcla automática y Auto DJ
            mixButton.setButtonText (u ("MEZCLAR"));
            mixButton.setWantsKeyboardFocus (false);
            mixButton.onClick = [this] { owner.startAutoMix(); };
            ui::setPrimary (mixButton);
            mixKeyText.watch ([this]
            {
                ui::setHelp (mixButton, keys::shortcuts().withKey (u ("Mezcla automática (T)\nPasa del plato que suena al otro: iguala el tempo, arranca el otro plato en fase y "
                                           "en el siguiente compás, y hace la transición con el estilo elegido. Pulsa otra vez para terminarla en el acto."), "dj", "autoMix"));
            });
            for (int s = 0; s < static_cast<int> (MixStyle::count); ++s)
                mixStyleBox.addItem (mixStyleName (static_cast<MixStyle> (s)), s + 1);
            mixStyleBox.setSelectedId (static_cast<int> (owner.getAutoMixStyle()) + 1, juce::dontSendNotification);
            mixStyleBox.onChange = [this] { owner.setAutoMixStyle (static_cast<MixStyle> (mixStyleBox.getSelectedId() - 1)); };
            mixStyleBox.setWantsKeyboardFocus (false);
            ui::setHelp (mixStyleBox, u ("Estilo de la mezcla (en pulsos)\n"
                                         "Graves: entra el otro plato sin graves, a mitad se cambian los graves de uno a otro y el que sale se va.\n"
                                         "Filtro: el que entra se abre desde apagado y el que sale se queda sin graves.\n"
                                         "Eco de salida: en el compás entra el otro de golpe y el que sale se va con eco.\n"
                                         "Corte seco: cambio de golpe en el compás."));
            autoDjButton.setButtonText (u ("Auto DJ"));
            autoDjButton.setTooltip (u ("Auto DJ: mezcla sola las canciones de la lista, en orden, con el estilo elegido "
                                        "(carga la siguiente en el plato libre y mezcla al llegar al final de la que suena)"));
            autoDjButton.onClick = [this] { owner.setAutoDj (autoDjButton.getToggleState()); };

            // Ajustes que se ponen una vez (crossfader, limitador, ganancia automática, auriculares): en un menú,
            // para que a los faders de canal les quede recorrido
            optionsButton.setButtonText (u ("Opciones"));
            optionsButton.setWantsKeyboardFocus (false);
            optionsButton.setTooltip (u ("Crossfader de corte rápido, limitador, ganancia automática y salida de los auriculares"));
            optionsButton.onClick = [this] { showOptions(); };
            for (auto* comp : std::initializer_list<juce::Component*> { &crossfader, &masterKnob, &masterL, &cueMix, &cueMixL, &cueVol, &cueVolL,
                                                                         &recButton, &recLabel, &showRecButton,
                                                                         &mixButton, &mixStyleBox, &autoDjButton, &optionsButton })
                addAndMakeVisible (comp);
        }

        void showOptions()
        {
            juce::PopupMenu m;
            m.addSectionHeader (u ("Mezclador"));
            m.addItem (1, u ("Crossfader de corte rápido (para scratch)"), true, sharp.getToggleState());
            m.addItem (2, u ("Limitador en el máster (no pasa de -0,3 dB)"), true, limiter.getToggleState());
            m.addItem (3, u ("Ganancia automática al cargar (todas a -14 LUFS)"), true, autoGain.getToggleState());
            m.addSectionHeader (u ("Auriculares"));
            m.addItem (4, u ("Por las salidas 3-4 (interfaz de 4 salidas)"), true, cueModeBox.getSelectedId() == 1);
            m.addItem (5, u ("Dividido: sala en mono por la izquierda, auriculares por la derecha"), true, cueModeBox.getSelectedId() == 2);
            juce::Component::SafePointer<MixerView> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&optionsButton), [safe] (int r)
            {
                if (safe == nullptr)
                    return;
                auto flip = [] (juce::ToggleButton& b) { b.setToggleState (! b.getToggleState(), juce::sendNotificationSync); };
                switch (r)
                {
                    case 1: flip (safe->sharp); break;
                    case 2: flip (safe->limiter); break;
                    case 3: flip (safe->autoGain); break;
                    case 4: safe->cueModeBox.setSelectedId (1, juce::sendNotificationSync); break;
                    case 5: safe->cueModeBox.setSelectedId (2, juce::sendNotificationSync); break;
                    default: break;
                }
            });
        }

        void paint (juce::Graphics& g) override
        {
            ui::drawPlate (g, getLocalBounds().toFloat(), true, 10.0f);
            // Medidores de cada canal y del máster
            for (int d = 0; d < 2; ++d)
                drawMeter (g, meterArea[static_cast<size_t> (d)], channels[static_cast<size_t> (d)].meter, deckColours[d]);
            drawMeter (g, masterMeterArea[0], masterLevel[0], ui::Colours::brassLight);
            drawMeter (g, masterMeterArea[1], masterLevel[1], ui::Colours::brassLight);
            g.setFont (ui::makeFont (14.0f, true));
            g.setColour (deckColours[0]);
            g.drawText ("A", crossfader.getBounds().translated (-24, 0).withWidth (20), juce::Justification::centred);
            g.setColour (deckColours[1]);
            g.drawText ("B", crossfader.getBounds().withX (crossfader.getRight() + 4).withWidth (20), juce::Justification::centred);
        }

        void applyChannel (int d)
        {
            auto& ch = channels[static_cast<size_t> (d)];
            owner.dj.setTrim (d, ch.trim.getValue());
            owner.dj.setEq (d, ch.low.getValue(), ch.mid.getValue(), ch.high.getValue());
            owner.dj.setFilter (d, ch.filter.getValue());
            owner.dj.setFader (d, std::pow (ch.fader.getValue(), 1.5));     // curva suave al subir
            owner.dj.setCue (d, ch.cue.getToggleState());
        }

        static void drawMeter (juce::Graphics& g, juce::Rectangle<int> r, float level, juce::Colour colour)
        {
            g.setColour (ui::Colours::recess);
            g.fillRect (r);
            const float db = juce::Decibels::gainToDecibels (level, -60.0f);
            const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 63.0f);
            auto bar = r.toFloat().removeFromBottom (r.getHeight() * frac);
            g.setColour (db > -0.5f ? ui::Colours::bad : db > -6.0f ? ui::Colours::warning : colour);
            g.fillRect (bar);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10, 12);
            // Con poca altura (portátiles), la parte de abajo se aprieta y los mandos van de dos en
            // dos y más pequeños, para que a los faders de canal les quede recorrido
            const bool tight = r.getHeight() < 194 + 5 * 57 + 32 + 110;
            const int g = tight ? 2 : 4;                     // separación de la parte de abajo
            auto bottom = r.removeFromBottom (tight ? 166 : 194);
            const bool compact = r.getHeight() < 5 * 57 + 32 + 110;
            const int knob = compact ? (r.getHeight() < 3 * 47 + 32 + 120 ? 28 : 32) : 42;
            const int colW = r.getWidth() / 2;
            for (int d = 0; d < 2; ++d)
            {
                auto& c = channels[static_cast<size_t> (d)];
                auto col = (d == 0 ? r.withWidth (colW) : r.withTrimmedLeft (colW)).reduced (4, 0);
                auto place = [knob] (juce::Rectangle<int> area, juce::Slider& k, juce::Label& l)
                {
                    l.setBounds (area.removeFromTop (13));
                    k.setBounds (area.withSizeKeepingCentre (knob, knob));
                };
                if (compact)
                {
                    const int rowH = 13 + knob + 2;
                    const std::array<std::pair<juce::Slider*, juce::Label*>, 6> order {
                        std::pair { &c.trim, &c.trimL }, std::pair { &c.filter, &c.filterL }, std::pair { &c.high, &c.highL },
                        std::pair { &c.mid, &c.midL }, std::pair { &c.low, &c.lowL }, std::pair<juce::Slider*, juce::Label*> { nullptr, nullptr } };
                    for (size_t i = 0; i + 1 < order.size(); i += 2)
                    {
                        auto row = col.removeFromTop (rowH);
                        auto left = row.removeFromLeft (row.getWidth() / 2);
                        place (left, *order[i].first, *order[i].second);
                        if (order[i + 1].first != nullptr)
                            place (row, *order[i + 1].first, *order[i + 1].second);
                    }
                }
                else
                {
                    for (auto [k, l] : { std::pair { &c.trim, &c.trimL }, std::pair { &c.high, &c.highL }, std::pair { &c.mid, &c.midL },
                                         std::pair { &c.low, &c.lowL }, std::pair { &c.filter, &c.filterL } })
                        place (col.removeFromTop (13 + knob + 2), *k, *l);
                }
                c.cue.setBounds (col.removeFromTop (26).reduced (4, 0));
                col.removeFromTop (6);
                auto faderArea = col;
                meterArea[static_cast<size_t> (d)] = (d == 0 ? faderArea.removeFromRight (6) : faderArea.removeFromLeft (6)).withTrimmedTop (4).withTrimmedBottom (4);
                c.fader.setBounds (faderArea.withSizeKeepingCentre (std::min (40, faderArea.getWidth()), faderArea.getHeight()));
            }
            bottom.removeFromTop (g + 2);
            crossfader.setBounds (bottom.removeFromTop (tight ? 26 : 30).reduced (26, 0));
            bottom.removeFromTop (g);
            auto mixRow = bottom.removeFromTop (tight ? 28 : 30);
            mixButton.setBounds (mixRow.removeFromLeft (mixRow.getWidth() * 11 / 20));
            mixRow.removeFromLeft (4);
            mixStyleBox.setBounds (mixRow);
            bottom.removeFromTop (2);
            auto toggles = bottom.removeFromTop (tight ? 22 : 24);
            autoDjButton.setBounds (toggles.removeFromLeft (toggles.getWidth() / 2));
            optionsButton.setBounds (toggles.reduced (0, 1));
            bottom.removeFromTop (g);
            auto knobs = bottom.removeFromTop (tight ? 46 : 55);
            const int kw = knobs.getWidth() / 3;
            const int masterKnobSize = tight ? 32 : 40;
            auto placeKnob = [&knobs, kw, masterKnobSize] (juce::Slider& k, juce::Label& l)
            {
                auto cell = knobs.removeFromLeft (kw);
                l.setBounds (cell.removeFromTop (13));
                k.setBounds (cell.withSizeKeepingCentre (masterKnobSize, masterKnobSize));
            };
            placeKnob (masterKnob, masterL);
            placeKnob (cueMix, cueMixL);
            placeKnob (cueVol, cueVolL);
            masterMeterArea[0] = masterKnob.getBounds().translated (-12, 0).withWidth (4);
            masterMeterArea[1] = masterKnob.getBounds().translated (-7, 0).withWidth (4);
            bottom.removeFromTop (g + 2);
            auto rec = bottom.removeFromTop (tight ? 28 : 30);
            recButton.setBounds (rec.removeFromLeft (rec.getWidth() * 2 / 5));
            showRecButton.setBounds (rec.removeFromRight (rec.getWidth() * 3 / 5));
            recLabel.setBounds (rec);
        }

        void update()
        {
            for (int d = 0; d < 2; ++d)
            {
                auto& c = channels[static_cast<size_t> (d)];
                c.meter = std::max (owner.dj.consumeDeckPeak (d), c.meter * 0.85f);
            }
            for (int ch = 0; ch < 2; ++ch)
                masterLevel[static_cast<size_t> (ch)] = std::max (owner.dj.consumeMasterPeak (ch), masterLevel[static_cast<size_t> (ch)] * 0.85f);
            const bool recording = owner.dj.isRecording();
            recButton.setButtonText (recording ? u ("■ PARAR") : u ("● GRABAR"));
            if (recording) recButton.setColour (juce::TextButton::buttonColourId, ui::Colours::bad);
            else           recButton.removeColour (juce::TextButton::buttonColourId);
            recLabel.setText (recording ? clock (owner.dj.recordedSeconds()).upToLastOccurrenceOf (",", false, false) : juce::String(), juce::dontSendNotification);

            // Botón de mezcla: dirección o progreso
            juce::String mixText = u ("MEZCLAR");
            if (owner.isAutoMixing())
            {
                const double p = owner.getAutoMixProgress();
                mixText = p < 0.0 ? u ("Al compás...") : u ("Mezclando ") + juce::String (juce::roundToInt (p * 100.0)) + " %";
            }
            else
            {
                const bool a = owner.dj.player (0).isPlaying(), b = owner.dj.player (1).isPlaying();
                if (a != b || (a && b))
                {
                    const int from = (a && b) ? (owner.audibility (0) >= owner.audibility (1) ? 0 : 1) : (a ? 0 : 1);
                    mixText = from == 0 ? u ("MEZCLAR A → B") : u ("MEZCLAR B → A");
                }
            }
            if (mixButton.getButtonText() != mixText)
                mixButton.setButtonText (mixText);
            autoDjButton.setToggleState (owner.isAutoDj(), juce::dontSendNotification);
            repaint();
        }

        DjComponent& owner;
        std::array<Channel, 2> channels;
        juce::Slider crossfader, masterKnob, cueMix, cueVol;
        juce::Label masterL, cueMixL, cueVolL, recLabel;
        juce::ToggleButton sharp, limiter, autoGain;
        juce::ComboBox cueModeBox;
        juce::TextButton recButton, showRecButton, mixButton, optionsButton;
        keys::Watcher mixKeyText;
        juce::ComboBox mixStyleBox;
        juce::ToggleButton autoDjButton;
        std::array<juce::Rectangle<int>, 2> meterArea, masterMeterArea;
        std::array<float, 2> masterLevel { 0.0f, 0.0f };
    };

    // =====================================================================================
    /** Lee los mensajes de los controladores cada 5 ms (más deprisa que el refresco de la pantalla). */
    struct DjComponent::MidiPoll final : public juce::Timer
    {
        explicit MidiPoll (DjComponent& o) : owner (o) { startTimer (5); }
        void timerCallback() override
        {
            owner.devices.getControlQueue().popAll ([this] (const midi::MidiEvent& ev)
            {
                owner.handleMidi (ev.data, ev.size, owner.devices.nameForSource (ev.source));
            });
        }
        DjComponent& owner;
    };

    // =====================================================================================
    /** Panel de los controladores MIDI: qué dispositivo es un controlador, aprender e importar de Mixxx. */
    class DjComponent::MidiPanel final : public juce::Component, private juce::ListBoxModel, private juce::Timer
    {
    public:
        explicit MidiPanel (DjComponent& o) : owner (o)
        {
            deviceLabel.setText (u ("Controlador:"), juce::dontSendNotification);
            addAndMakeVisible (deviceLabel);
            deviceBox.onChange = [this] { refresh(); };
            addAndMakeVisible (deviceBox);
            isController.setButtonText (u ("Es un controlador de DJ (sus botones no suenan como notas en el instrumento)"));
            isController.onClick = [this]
            {
                owner.setControllerDevice (deviceBox.getText(), isController.getToggleState());
            };
            addAndMakeVisible (isController);
            importButton.setButtonText (u ("Importar de Mixxx..."));
            importButton.setTooltip (u ("Mixxx tiene mapeos de cientos de controladores (archivos .midi.xml). Se usan las asignaciones directas; "
                                        "los platos de jog y las funciones con SHIFT de Mixxx dependen de sus guiones y no se importan."));
            importButton.onClick = [this] { importMixxx(); };
            learnButton.setButtonText (u ("Aprender"));
            learnButton.onClick = [this] { learnSelected(); };
            clearButton.setButtonText (u ("Quitar asignación"));
            clearButton.onClick = [this]
            {
                const int row = list.getSelectedRow();
                if (juce::isPositiveAndBelow (row, static_cast<int> (rows.size())))
                {
                    owner.mapFor (deviceBox.getText()).remove (rows[static_cast<size_t> (row)].first, rows[static_cast<size_t> (row)].second);
                    owner.saveMidiMaps();
                    list.repaint();
                }
            };
            invertButton.setButtonText (u ("Invertir"));
            invertButton.setTooltip (u ("Da la vuelta al mando elegido (si el fader o la rueda van al revés de lo que esperas)"));
            invertButton.onClick = [this]
            {
                const int row = list.getSelectedRow();
                if (! juce::isPositiveAndBelow (row, getNumRows()))
                    return;
                auto& map = owner.mapFor (deviceBox.getText());
                const auto [control, deck] = rows[static_cast<size_t> (row)];
                if (const auto* b = map.find (control, deck))
                {
                    auto changed = *b;
                    changed.invert = ! changed.invert;
                    map.remove (control, deck);
                    map.add (changed);
                    owner.saveMidiMaps();
                    list.repaint();
                }
            };
            clearAllButton.setButtonText (u ("Borrar todo"));
            clearAllButton.onClick = [this]
            {
                owner.mapFor (deviceBox.getText()).clear();
                owner.saveMidiMaps();
                list.repaint();
            };
            for (auto* b : std::initializer_list<juce::Component*> { &importButton, &learnButton, &clearButton, &invertButton, &clearAllButton })
                addAndMakeVisible (b);
            hint.setFont (ui::makeFont (13.0f));
            hint.setColour (juce::Label::textColourId, ui::Colours::verdigris);
            addAndMakeVisible (hint);
            for (int c = 0; c < dj::numControls; ++c)
            {
                const auto control = static_cast<dj::Control> (c);
                if (dj::isDeckControl (control))
                {
                    rows.emplace_back (control, 0);
                    rows.emplace_back (control, 1);
                }
                else
                {
                    rows.emplace_back (control, 0);
                }
            }
            list.setModel (this);
            list.setRowHeight (24);
            list.setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
            addAndMakeVisible (list);
            fillDevices();
            owner.onMidiChanged = [this] { fillDevices(); list.repaint(); };
            setSize (720, 560);
            startTimerHz (10);
        }

        ~MidiPanel() override
        {
            owner.cancelLearning();
            owner.onMidiChanged = nullptr;
        }

        void fillDevices()
        {
            const auto current = deviceBox.getText();
            deviceBox.clear (juce::dontSendNotification);
            juce::StringArray names;
            for (const auto& d : owner.devices.getMidiInputs())
                names.addIfNotAlreadyThere (d.info.name);
            for (const auto& [name, map] : owner.midiMaps)
                names.addIfNotAlreadyThere (name);
            for (int i = 0; i < names.size(); ++i)
                deviceBox.addItem (names[i], i + 1);
            if (names.contains (owner.lastLearned))
                deviceBox.setText (owner.lastLearned, juce::dontSendNotification);
            else if (names.contains (current))
                deviceBox.setText (current, juce::dontSendNotification);
            else if (! names.isEmpty())
                deviceBox.setSelectedItemIndex (0, juce::dontSendNotification);
            refresh();
        }

        void refresh()
        {
            const bool has = deviceBox.getText().isNotEmpty();
            isController.setToggleState (has && owner.isControllerDevice (deviceBox.getText()), juce::dontSendNotification);
            for (auto* b : std::initializer_list<juce::Component*> { &isController, &importButton, &clearAllButton })
                b->setEnabled (has);
            if (! owner.isLearning())
                hint.setText (has ? u ("Elige un mando de la lista y pulsa «Aprender»; luego muévelo o púlsalo en el controlador.")
                                  : u ("Conecta el controlador (y actívalo en «Dispositivos») o pulsa «Aprender» y mueve cualquier mando."),
                              juce::dontSendNotification);
            list.repaint();
        }

        int getNumRows() override { return static_cast<int> (rows.size()); }
        void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
        {
            if (! juce::isPositiveAndBelow (row, getNumRows()))
                return;
            const auto [control, deck] = rows[static_cast<size_t> (row)];
            if (selected)
            {
                g.setColour (ui::Colours::brass.withAlpha (0.28f));
                g.fillRect (0, 0, width, height);
            }
            g.setFont (ui::makeFont (13.0f));
            g.setColour (ui::Colours::text);
            const auto name = u (dj::controlName (control)) + (dj::isDeckControl (control) ? (deck == 0 ? u ("  ·  A") : u ("  ·  B")) : juce::String());
            g.drawText (name, 8, 0, width / 2, height, juce::Justification::centredLeft, true);
            const auto* b = owner.mapFor (deviceBox.getText()).find (control, deck);
            const bool waiting = owner.isLearning() && owner.learnControl == control && owner.learnDeck == deck;
            g.setColour (waiting ? ui::Colours::amber : b != nullptr ? ui::Colours::verdigris : ui::Colours::textDim);
            g.drawText (waiting ? u ("Muévelo en el controlador...")
                        : b != nullptr ? b->describe() + (b->invert ? u ("  (invertido)") : juce::String()) : u ("sin asignar"),
                        width / 2, 0, width / 2 - 8, height, juce::Justification::centredLeft, true);
        }
        void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { learnSelected(); }

        void learnSelected()
        {
            const int row = list.getSelectedRow();
            if (! juce::isPositiveAndBelow (row, getNumRows()))
                return;
            owner.startLearning (rows[static_cast<size_t> (row)].first, rows[static_cast<size_t> (row)].second);
            hint.setText (u ("Esperando: mueve el mando o pulsa el botón en el controlador..."), juce::dontSendNotification);
            list.repaint();
        }

        void importMixxx()
        {
            owner.chooser = std::make_unique<juce::FileChooser> (u ("Mapeo de Mixxx"), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                                 "*.midi.xml;*.xml");
            juce::Component::SafePointer<MidiPanel> safe (this);
            owner.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [safe] (const juce::FileChooser& fc)
                {
                    if (safe == nullptr || fc.getResult() == juce::File())
                        return;
                    const auto summary = safe->owner.importMixxx (fc.getResult(), safe->deviceBox.getText());
                    safe->hint.setText (summary, juce::dontSendNotification);
                    safe->list.repaint();
                });
        }

        void timerCallback() override
        {
            if (! owner.isLearning() && waitingRepaint)
            {
                waitingRepaint = false;
                fillDevices();
                hint.setText (u ("Asignado. Elige otro mando o cierra esta ventana."), juce::dontSendNotification);
            }
            waitingRepaint = owner.isLearning();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            auto top = r.removeFromTop (28);
            deviceLabel.setBounds (top.removeFromLeft (100));
            deviceBox.setBounds (top);
            r.removeFromTop (6);
            isController.setBounds (r.removeFromTop (26));
            r.removeFromTop (6);
            auto buttons = r.removeFromTop (30);
            const int w = (buttons.getWidth() - 4 * 6) / 5;
            for (auto* b : std::initializer_list<juce::Component*> { &importButton, &learnButton, &clearButton, &invertButton, &clearAllButton })
            {
                b->setBounds (buttons.removeFromLeft (w));
                buttons.removeFromLeft (6);
            }
            r.removeFromTop (6);
            hint.setBounds (r.removeFromBottom (40));
            list.setBounds (r);
        }

        DjComponent& owner;
        juce::Label deviceLabel, hint;
        juce::ComboBox deviceBox;
        juce::ToggleButton isController;
        juce::TextButton importButton, learnButton, clearButton, invertButton, clearAllButton;
        juce::ListBox list;
        std::vector<std::pair<dj::Control, int>> rows;
        bool waitingRepaint = false;
    };

    // =====================================================================================
    /** Reloj de las florituras y de la mezcla automática (cada 10 ms, solo mientras haya alguna en marcha). */
    struct DjComponent::MoveClock final : public juce::Timer
    {
        explicit MoveClock (DjComponent& o) : owner (o) {}
        void timerCallback() override { owner.tickMoves(); }
        DjComponent& owner;
    };

    /** Estado de la mezcla automática. */
    struct DjComponent::AutoMix
    {
        bool active = false;
        int from = 0, to = 1;
        MixStyle style = MixStyle::bass16;
        bool synced = true;                 // con tempo y rejilla: por pulsos; si no, fundido por segundos
        double t0 = 0.0;                    // ms en que empieza (en un compás del que sale)
        double beats = 16.0, bpm = 120.0;   // largo y tempo del que sale
        double seconds = 8.0;               // largo del fundido sin tempo
        double progress = -1.0;
        // Mandos al empezar (se dejan como estaban en el plato que sale, ya parado)
        double crossStart = 0.0, crossEnd = 1.0;
        double fromFader = 1.0, toFader = 1.0;
        double fromLow = 0.0, fromMid = 0.0, fromHigh = 0.0, fromFilter = 0.0;
        double toLow = 0.0, toFilter = 0.0;
        double toFaderStart = 0.0, toLowStart = 0.0, toFilterStart = 0.0;
        bool echoStarted = false;
        // Auto DJ: después de la mezcla, el tempo vuelve poco a poco al original de la canción
        bool gliding = false;
        int glideDeck = 0;
        double glideFrom = 1.0, glideT0 = 0.0, glideSeconds = 15.0;
    };

    // =====================================================================================
    DjComponent::DjComponent (AudioEngine& e, DeviceHub& dh, juce::PropertiesFile& s)
        : engine (e), devices (dh), dj (e.getDj()), settings (s)
    {
        setWantsKeyboardFocus (true);
        moveClock = std::make_unique<MoveClock> (*this);
        autoMix = std::make_unique<AutoMix>();
        mixStyle = static_cast<MixStyle> (juce::jlimit (0, static_cast<int> (MixStyle::count) - 1, settings.getIntValue (Keys::mixStyle, 0)));
        for (int d = 0; d < dj::DjEngine::numDecks; ++d)
        {
            state[static_cast<size_t> (d)] = std::make_unique<DeckState>();
            deckViews[static_cast<size_t> (d)] = std::make_unique<DeckView> (*this, d);
            addAndMakeVisible (*deckViews[static_cast<size_t> (d)]);
            applyTempo (d);
        }
        mixer = std::make_unique<MixerView> (*this);
        addAndMakeVisible (*mixer);

        ui::styleSectionHeader (browserTitle, u ("CANCIONES"));
        addAndMakeVisible (browserTitle);
        statusLabel.setFont (ui::makeFont (13.0f));
        statusLabel.setColour (juce::Label::textColourId, ui::Colours::verdigris);
        addAndMakeVisible (statusLabel);
        search.setTextToShowWhenEmpty (u ("Buscar..."), ui::Colours::textDim);
        search.onTextChange = [this] { refreshBrowser(); };
        addAndMakeVisible (search);
        folderButton.setButtonText (u ("Carpeta..."));
        folderButton.onClick = [this] { chooseFolder(); };
        loadAButton.setButtonText (u ("→ A"));
        loadAButton.setTooltip (u ("Cargar la canción elegida en el plato A"));
        loadAButton.onClick = [this] { loadSelectedTo (0); };
        loadBButton.setButtonText (u ("→ B"));
        loadBButton.setTooltip (u ("Cargar la canción elegida en el plato B"));
        loadBButton.onClick = [this] { loadSelectedTo (1); };
        midiButton.setButtonText (u ("MIDI..."));
        midiButton.setTooltip (u ("Controladores de DJ y teclados MIDI: aprender mandos o importar un mapeo de Mixxx"));
        midiButton.onClick = [this] { openMidiPanel(); };
        analyseButton.setButtonText (u ("Analizar todo"));
        analyseButton.setTooltip (u ("Analiza el tempo, la tonalidad y la sonoridad de todas las canciones de la lista (en segundo plano). "
                                     "Se guarda: no hace falta repetirlo."));
        analyseButton.onClick = [this] { analyseAll(); };
        sortBox.addItem (u ("Orden: nombre"), 1);
        sortBox.addItem (u ("Orden: BPM"), 2);
        sortBox.addItem (u ("Orden: tonalidad (Camelot)"), 3);
        sortBox.setSelectedId (juce::jlimit (1, 3, settings.getIntValue (Keys::sort, 1)), juce::dontSendNotification);
        sortBox.onChange = [this]
        {
            settings.setValue (Keys::sort, sortBox.getSelectedId());
            sortFiles();
            refreshBrowser();
        };
        sortBox.setWantsKeyboardFocus (false);
        addAndMakeVisible (sortBox);
        for (auto* b : { &folderButton, &loadAButton, &loadBButton, &midiButton, &analyseButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }
        browser.setRowHeight (24);
        browser.setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
        addAndMakeVisible (browser);
        ui::setHelp (browser, u ("Canciones\nDoble clic: carga en el plato que no está sonando. También se pueden arrastrar a un plato. "
                                 "En verde, las que encajan en tempo y tonalidad (rueda Camelot) con la que suena."));

        loadCache();
        auto folder = fileFromPath (settings.getValue (Keys::folder));
        setBrowserFolder (folder.isDirectory() ? folder : juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        loadMidiMaps();
        controllerNames = juce::StringArray::fromLines (settings.getValue (Keys::controllers));
        controllerNames.removeEmptyStrings();
        devices.setControllerDevices (controllerNames);
        midiPoll = std::make_unique<MidiPoll> (*this);
        startTimerHz (30);

        // Sesiones que se cortaron (el programa se cerró grabando): se reparan para que se puedan abrir
        const auto recovered = dj::DjEngine::recoverInterruptedRecordings (recordingsFolder());
        if (! recovered.isEmpty())
            showMessage (u ("Se ha recuperado una sesión que se cortó al cerrarse el programa: ") + recovered.joinIntoString (", "));
    }

    DjComponent::~DjComponent()
    {
        *alive = false;
        stopTimer();
        moveClock->stopTimer();
        midiPoll = nullptr;
        if (dj.isRecording())
            stopRecording();
        for (int d = 0; d < dj::DjEngine::numDecks; ++d)
            storeCues (d);
        saveCache();
        if (midiWindow != nullptr)
            delete midiWindow.getComponent();
        analysisPool.removeAllJobs (true, 10000);
        pool.removeAllJobs (true, 10000);
        browser.setModel (nullptr);
        for (int d = 0; d < dj::DjEngine::numDecks; ++d)
        {
            dj.player (d).pause();
            dj.player (d).vinylEnd();
            dj.setPerformanceGain (d, 1.0);
            dj.setNudge (d, 1.0);
            dj.player (d).setTrack (nullptr).reset();
        }
    }

    void DjComponent::showMessage (const juce::String& text)
    {
        statusLabel.setText (text, juce::dontSendNotification);
    }

    juce::File DjComponent::recordingsFolder() const
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Sesiones DJ");
    }

    const DjComponent::TrackInfo* DjComponent::getTrackInfo (int deck) const
    {
        return state[static_cast<size_t> (deck)]->info.get();
    }

    bool DjComponent::isDeckBusy (int deck) const
    {
        const auto& st = *state[static_cast<size_t> (deck)];
        return st.loading || (st.info != nullptr && st.info->analysing);
    }

    // =====================================================================================
    juce::String DjComponent::loadDeck (int deck, const juce::File& file, bool background)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (st.loading)
            return u ("Ya se está cargando una canción en este plato.");
        if (dj.player (deck).isPlaying())
        {
            const auto e = u ("El plato ") + juce::String::charToString (static_cast<juce::juce_wchar> ('A' + deck))
                           + u (" está sonando: páralo antes de cargar otra canción.");
            showMessage (e);
            return e;
        }
        st.loading = true;
        deckViews[static_cast<size_t> (deck)]->refresh();
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        std::weak_ptr<bool> weak = alive;
        auto load = [this, weak, deck, file, ffmpeg, background] () -> juce::String
        {
            juce::String error;
            auto track = practice::loadTrack (file, ffmpeg, error, nullptr);
            if (track == nullptr)
                return error.isNotEmpty() ? error : u ("No se ha podido abrir.");
            track->computePeaks();
            auto info = std::make_shared<TrackInfo>();
            info->file = file;
            info->name = file.getFileNameWithoutExtension();
            info->duration = track->lengthSeconds();
            info->sampleRate = track->sampleRate;
            info->peaks = track->peaks;
            info->peakBin = practice::Track::peakBin;
            info->analysing = true;
            // Para el análisis: una copia compartida del audio (el reproductor se queda con la pista)
            auto audio = std::make_shared<const juce::AudioBuffer<float>> (track->audio);
            auto shared = std::make_shared<std::unique_ptr<practice::Track>> (std::move (track));
            auto finish = [this, weak, deck, info, shared, audio, background]
            {
                if (weak.lock() == nullptr)
                    return;
                auto& s = *state[static_cast<size_t> (deck)];
                s.loading = false;
                s.info = info;
                s.move = Move::none;
                s.scratching = false;
                dj.player (deck).vinylEnd();
                dj.setPerformanceGain (deck, 1.0);
                s.cuePoint = 0.0;
                s.hot = { -1.0, -1.0, -1.0, -1.0 };
                s.loopBeats = 0.0;
                s.previewing = false;
                s.loggedInRecording = false;
                s.keyShift = 0;
                dj.setKeyShift (deck, 0);
                dj.player (deck).setTrack (std::move (*shared)).reset();
                applyTempo (deck);
                if (const auto* c = cachedFor (info->file))
                {
                    // Ya analizada: tempo, tonalidad, sonoridad, CUE y memorias guardados
                    info->analysing = false;
                    info->bpm = c->bpm;
                    info->beats = c->beats;
                    info->key = c->key;
                    info->camelot = c->camelot;
                    info->lufs = c->lufs;
                    s.cuePoint = juce::jlimit (0.0, info->duration, c->cue);
                    s.hot = c->hot;
                    if (s.cuePoint > 0.0)
                        dj.player (deck).seek (s.cuePoint);
                    applyAutoGain (deck);
                    updateFxTime (deck);
                    deckViews[static_cast<size_t> (deck)]->refresh();
                    return;
                }
                deckViews[static_cast<size_t> (deck)]->refresh();
                analyse (deck, info, audio, background);
            };
            if (juce::MessageManager::getInstance()->isThisTheMessageThread())
                finish();
            else
                juce::MessageManager::callAsync (finish);
            return {};
        };
        if (! background)
        {
            const auto e = load();
            if (e.isNotEmpty())
            {
                st.loading = false;
                showMessage (file.getFileName() + ": " + e);
            }
            return e;
        }
        pool.addJob ([this, weak, deck, file, load]
        {
            const auto e = load();
            if (e.isEmpty())
                return;
            juce::MessageManager::callAsync ([this, weak, deck, file, e]
            {
                if (weak.lock() == nullptr)
                    return;
                state[static_cast<size_t> (deck)]->loading = false;
                showMessage (file.getFileName() + ": " + e);
                deckViews[static_cast<size_t> (deck)]->refresh();
            });
        });
        return {};
    }

    void DjComponent::analyse (int deck, std::shared_ptr<TrackInfo> info, std::shared_ptr<const juce::AudioBuffer<float>> audio, bool background)
    {
        std::weak_ptr<bool> weak = alive;
        auto job = [this, weak, deck, info, audio]
        {
            const float* channels[2] = { audio->getReadPointer (0), audio->getReadPointer (std::min (1, audio->getNumChannels() - 1)) };
            dsp::SongAnalysisOptions options;
            options.detail = dsp::ChordDetail::basic;
            const auto result = dsp::analyseSong (channels, audio->getNumChannels(), static_cast<std::size_t> (audio->getNumSamples()),
                                                  info->sampleRate, options, [weak] (double) { return weak.lock() != nullptr; });
            auto done = [this, weak, deck, info, result]
            {
                if (weak.lock() == nullptr)
                    return;
                info->analysing = false;
                if (result.valid)
                {
                    info->bpm = result.bpm;
                    info->beats = result.beats;
                    // La mesa cuenta los compases de 4 en 4 desde el primer pulso de la rejilla: que sea un "1"
                    if (result.meter.beatsPerBar == 4 && result.meter.downbeat > 0
                        && info->beats.size() > static_cast<size_t> (result.meter.downbeat) + 8)
                        info->beats.erase (info->beats.begin(), info->beats.begin() + result.meter.downbeat);
                    fitBeatGrid (info->beats, info->bpm);
                    info->key = juce::String::fromUTF8 (dsp::keyName (result.key.key).c_str());
                    info->camelot = camelot (result.key.key.tonic, result.key.key.minor);
                    info->lufs = result.integratedLufs;
                    storeAnalysis (*info);
                    browser.repaint();
                }
                if (state[static_cast<size_t> (deck)]->info == info)
                {
                    applyAutoGain (deck);
                    updateFxTime (deck);
                    deckViews[static_cast<size_t> (deck)]->refresh();
                }
            };
            if (juce::MessageManager::getInstance()->isThisTheMessageThread())
                done();
            else
                juce::MessageManager::callAsync (done);
        };
        if (background)
            pool.addJob (job);
        else
            job();
    }

    // =====================================================================================
    void DjComponent::togglePlay (int deck)
    {
        auto& p = dj.player (deck);
        if (state[static_cast<size_t> (deck)]->info == nullptr)
            return;
        auto& st = *state[static_cast<size_t> (deck)];
        if (st.previewing)
        {
            // PLAY durante el CUE mantenido: sigue sonando al soltar el CUE
            st.previewing = false;
            logTrack (deck);
        }
        else if (p.isPlaying())
            p.pause();
        else
        {
            if (engine.getDeviceSampleRate() <= 0.0)
                showMessage (u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
            p.play();
            logTrack (deck);
        }
        deckViews[static_cast<size_t> (deck)]->refresh();
    }

    void DjComponent::cueDown (int deck)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        auto& p = dj.player (deck);
        if (st.info == nullptr || st.loading)
            return;
        if (! p.isPlaying() && std::abs (p.getPosition() - st.cuePoint) < 0.02)
        {
            // Parado en el punto CUE: suena mientras se mantiene
            st.previewing = true;
            p.play();
            deckViews[static_cast<size_t> (deck)]->refresh();
            return;
        }
        cuePressed (deck);
    }

    void DjComponent::cueUp (int deck)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (! st.previewing)
            return;
        st.previewing = false;
        auto& p = dj.player (deck);
        p.pause();
        p.seek (st.cuePoint);
        deckViews[static_cast<size_t> (deck)]->refresh();
    }

    void DjComponent::cuePressed (int deck)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        auto& p = dj.player (deck);
        if (st.info == nullptr)
            return;
        if (p.isPlaying())
        {
            p.pause();
            p.seek (st.cuePoint);
        }
        else
        {
            // Parado: el CUE va al pulso más cercano si está a menos de 60 ms
            const double pos = snapToBeat (st.info->beats, p.getPosition());
            st.cuePoint = pos;
            p.seek (pos);
            storeCues (deck);
        }
        deckViews[static_cast<size_t> (deck)]->refresh();
    }

    void DjComponent::applyTempo (int deck)
    {
        const auto& st = *state[static_cast<size_t> (deck)];
        dj.setTempo (deck, st.pitch, st.keyLock);
    }

    void DjComponent::setPitch (int deck, double ratio)
    {
        state[static_cast<size_t> (deck)]->pitch = juce::jlimit (0.5, 2.0, std::isfinite (ratio) ? ratio : 1.0);
        applyTempo (deck);
        updateFxTime (deck);
        deckViews[static_cast<size_t> (deck)]->refresh();
    }

    double DjComponent::getPitch (int deck) const
    {
        return state[static_cast<size_t> (deck)]->pitch;
    }

    double DjComponent::currentBpm (int deck) const
    {
        const auto& st = *state[static_cast<size_t> (deck)];
        return st.info != nullptr && st.info->bpm > 0.0 ? st.info->bpm * st.pitch : 0.0;
    }

    bool DjComponent::sync (int deck)
    {
        const int other = 1 - deck;
        const auto& me = *state[static_cast<size_t> (deck)];
        const auto& them = *state[static_cast<size_t> (other)];
        if (! matchTempo (deck, false))
            return false;

        // Fase: este plato se coloca en el mismo punto del pulso que el otro (también si uno va al
        // doble o a la mitad: entonces un pulso de uno son dos del otro)
        const auto& ob = them.info->beats;
        const auto& mb = me.info->beats;
        if (ob.size() > 1 && mb.size() > 1 && currentBpm (other) > 0.0)
        {
            const double aligned = dsp::phaseAlignedPosition (ob, dj.player (other).getPosition(), mb, dj.player (deck).getPosition(),
                                                              currentBpm (deck) / currentBpm (other));
            dj.player (deck).seek (juce::jlimit (0.0, me.info->duration, aligned));
        }
        showMessage (u ("Plato ") + juce::String::charToString (static_cast<juce::juce_wchar> ('A' + deck)) + u (" a ") + number (currentBpm (deck), 1)
                     + u (" BPM, con los pulsos alineados."));
        return true;
    }

    bool DjComponent::setBeatLoop (int deck, double beats)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        auto& p = dj.player (deck);
        if (st.info == nullptr)
            return false;
        if (! (beats > 0.0))
        {
            p.setLoop (0.0, 0.0, false);
            st.loopBeats = 0.0;
            deckViews[static_cast<size_t> (deck)]->refresh();
            return true;
        }
        const auto& b = st.info->beats;
        if (b.size() < 2)
            return false;
        beats = juce::jlimit (minLoopBeats, maxLoopBeats, beats);
        // Empieza en el pulso actual (o en la fracción de pulso actual, si el bucle es menor de un pulso)
        const double pos = p.getPosition() + 0.01;
        const int i = std::clamp (beatIndexAt (b, pos), 0, static_cast<int> (b.size()) - 1);
        double index = static_cast<double> (i);
        if (beats < 1.0)
        {
            const double period = beatTime (b, index + 1.0) - beatTime (b, index);
            if (period > 0.0)
                index += std::floor ((pos - b[static_cast<size_t> (i)]) / (period * beats)) * beats;
        }
        return [&]
        {
            const double a = beatTime (b, index);
            const double end = std::min (beatTime (b, index + beats), st.info->duration);
            if (end - a < 0.05)          // el reproductor no hace bucles de menos de 50 ms
                return false;
            p.setLoop (a, end, true);
            st.loopBeats = beats;
            st.loopIndex = index;
            st.loopA = a;
            st.loopB = end;
            deckViews[static_cast<size_t> (deck)]->refresh();
            return true;
        }();
    }

    namespace
    {
        /** Rejilla recta que cubre la canción, con un pulso en 'anchor' que es primero de compás. */
        std::vector<double> straightGrid (double anchor, double period, double duration)
        {
            std::vector<double> beats;
            if (! (period > 0.05) || duration <= 0.0)
                return beats;
            const auto before = static_cast<long long> (std::floor (anchor / period));
            // El pulso de 'anchor' tiene que caer en un índice múltiplo de 4 (primero de compás)
            const long long skip = ((before % 4) + 4) % 4;
            for (long long k = skip; ; ++k)
            {
                const double t = anchor - static_cast<double> (before - k) * period;
                if (t > duration)
                    break;
                if (t >= 0.0)
                    beats.push_back (t);
                if (beats.size() > 200000)
                    break;
            }
            return beats;
        }
    }

    void DjComponent::scaleTempo (int deck, double factor)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (st.info == nullptr || st.info->bpm <= 0.0 || st.info->beats.size() < 2)
            return;
        auto& info = *st.info;
        const double period = (info.beats.back() - info.beats.front()) / static_cast<double> (info.beats.size() - 1);
        // Se conserva el primer pulso de compás más cercano a lo que suena
        const double pos = dj.player (deck).getPosition();
        int i = std::clamp (beatIndexAt (info.beats, pos), 0, static_cast<int> (info.beats.size()) - 1);
        i -= i % 4;
        info.beats = straightGrid (info.beats[static_cast<size_t> (i)], period / factor, info.duration);
        info.bpm = 60.0 * factor / period;
        setBeatLoop (deck, 0.0);
        storeAnalysis (info);
        updateFxTime (deck);
        deckViews[static_cast<size_t> (deck)]->refresh();
        browser.repaint();
        showMessage (u ("Tempo corregido: ") + number (info.bpm, 2) + " BPM.");
    }

    juce::String DjComponent::currentCamelot (int deck) const
    {
        const auto& st = *state[static_cast<size_t> (deck)];
        return st.info != nullptr ? shiftCamelot (st.info->camelot, st.keyShift) : juce::String();
    }

    void DjComponent::setKeyShift (int deck, int semitones)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        st.keyShift = juce::jlimit (-6, 6, semitones);
        dj.setKeyShift (deck, st.keyShift);
        if (st.keyShift != 0 && ! st.keyLock)
        {
            // El cambio de tono va con el estirador: con KEY apagado el tempo también movería el tono
            st.keyLock = true;
            applyTempo (deck);
        }
        deckViews[static_cast<size_t> (deck)]->refresh();
        browser.repaint();
    }

    void DjComponent::keySync (int deck)
    {
        const int other = 1 - deck;
        const auto& me = *state[static_cast<size_t> (deck)];
        const auto target = currentCamelot (other);
        if (me.info == nullptr || me.info->camelot.isEmpty() || target.isEmpty())
        {
            showMessage (u ("Para igualar la tonalidad hacen falta las dos canciones con la tonalidad analizada."));
            return;
        }
        // El cambio más pequeño que deja las dos en la misma zona de la rueda. Más de 3 semitonos
        // se nota demasiado (voces «de ardilla» o graves): entonces es mejor elegir otra canción.
        for (int step : { 0, 1, -1, 2, -2, 3, -3 })
            if (camelotCompatible (shiftCamelot (me.info->camelot, step), target))
            {
                setKeyShift (deck, step);
                showMessage (step == 0 ? u ("Las tonalidades ya encajan (") + target + ")."
                                       : u ("Tono ") + (step > 0 ? "+" : "") + juce::String (step) + u (": ahora encaja con ") + target + ".");
                return;
            }
        showMessage (u ("Para que encaje con ") + target + u (" haría falta cambiar más de 3 semitonos: mejor otra canción (en verde en la lista)."));
    }

    void DjComponent::setDownbeatHere (int deck)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (st.info == nullptr || st.info->bpm <= 0.0 || st.info->beats.size() < 2)
            return;
        auto& info = *st.info;
        const double period = 60.0 / info.bpm;
        info.beats = straightGrid (dj.player (deck).getPosition(), period, info.duration);
        setBeatLoop (deck, 0.0);
        storeAnalysis (info);
        deckViews[static_cast<size_t> (deck)]->refresh();
        showMessage (u ("Rejilla alineada: el pulso 1 está donde sonaba."));
    }

    void DjComponent::reanalyse (int deck)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (st.info == nullptr || st.info->analysing)
            return;
        const auto file = st.info->file;
        cache.erase (file.getFullPathName());
        if (dj.player (deck).isPlaying())
        {
            showMessage (u ("Se analizará de nuevo la próxima vez que cargues la canción (el plato está sonando)."));
            return;
        }
        loadDeck (deck, file);
    }

    bool DjComponent::scaleLoop (int deck, double factor)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (st.info == nullptr || st.loopBeats <= 0.0 || st.info->beats.size() < 2)
            return false;
        const double beats = juce::jlimit (minLoopBeats, maxLoopBeats, st.loopBeats * factor);
        const double a = beatTime (st.info->beats, st.loopIndex);
        const double end = std::min (beatTime (st.info->beats, st.loopIndex + beats), st.info->duration);
        if (end - a < 0.02)
            return false;
        auto& p = dj.player (deck);
        p.setLoop (a, end, true);
        // Si el bucle se acorta y la reproducción ya había pasado el final nuevo, vuelve dentro
        if (p.getPosition() > end)
            p.seek (a + std::fmod (p.getPosition() - a, end - a));
        st.loopBeats = beats;
        st.loopA = a;
        st.loopB = end;
        deckViews[static_cast<size_t> (deck)]->refresh();
        return true;
    }

    double DjComponent::getLoopBeats (int deck) const
    {
        return state[static_cast<size_t> (deck)]->loopBeats;
    }

    void DjComponent::setDeckFx (int deck, int type)
    {
        type = juce::jlimit (0, dj::DjEngine::numFxTypes - 1, type);
        dj.setFx (deck, static_cast<dj::DjEngine::FxType> (type));
        auto& view = *deckViews[static_cast<size_t> (deck)];
        view.fxBox.setSelectedId (type + 1, juce::dontSendNotification);
        updateFxTime (deck);
    }

    void DjComponent::setDeckFxAmount (int deck, double amount)
    {
        amount = juce::jlimit (0.0, 1.0, amount);
        dj.setFxAmount (deck, amount);
        auto& view = *deckViews[static_cast<size_t> (deck)];
        if (std::abs (view.fxAmount.getValue() - amount) > 1e-6)
            view.fxAmount.setValue (amount, juce::dontSendNotification);
    }

    void DjComponent::updateFxTime (int deck)
    {
        const auto& st = *state[static_cast<size_t> (deck)];
        const double bpm = currentBpm (deck);
        const double beats = fxBeatChoices[juce::jlimit (0, 4, st.fxBeatIndex)];
        // Sin tempo analizado: 120 BPM
        dj.setFxTime (deck, 60000.0 / (bpm > 0.0 ? bpm : 120.0) * beats);
    }

    void DjComponent::applyAutoGain (int deck)
    {
        const auto* t = state[static_cast<size_t> (deck)]->info.get();
        if (t == nullptr || t->lufs < -70.0 || ! mixer->autoGain.getToggleState())
            return;
        const double trim = juce::jlimit (-24.0, 12.0, autoGainTargetLufs - t->lufs);
        mixer->channels[static_cast<size_t> (deck)].trim.setValue (trim, juce::sendNotificationSync);
    }

    void DjComponent::hotCue (int deck, int index, bool clear)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (st.info == nullptr || ! juce::isPositiveAndBelow (index, numHotCues))
            return;
        auto& h = st.hot[static_cast<size_t> (index)];
        if (clear)
            h = -1.0;
        else if (h < 0.0)
            h = snapToBeat (st.info->beats, dj.player (deck).getPosition());
        else
        {
            dj.player (deck).seek (h);
            if (! dj.player (deck).isPlaying())
                st.cuePoint = h;           // parado: el CUE pasa a la memoria (como en los reproductores de club)
        }
        if (clear || h >= 0.0)
            storeCues (deck);
        deckViews[static_cast<size_t> (deck)]->refresh();
    }

    juce::String DjComponent::startRecording()
    {
        const auto file = recordingsFolder().getChildFile (u ("Sesión ") + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".wav");
        const auto e = dj.startRecording (file);
        showMessage (e.isEmpty() ? u ("Grabando en ") + file.getFullPathName() : e);
        if (e.isEmpty())
        {
            tracklist.clear();
            tracklistFor = file;
            for (int d = 0; d < dj::DjEngine::numDecks; ++d)
            {
                state[static_cast<size_t> (d)]->loggedInRecording = false;
                if (dj.player (d).isPlaying())
                    logTrack (d);
            }
        }
        return e;
    }

    void DjComponent::logTrack (int deck)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (! dj.isRecording() || st.info == nullptr || st.loggedInRecording)
            return;
        st.loggedInRecording = true;
        tracklist.emplace_back (dj.recordedSeconds(), st.info->name);
    }

    /** Lista de temas junto a la grabación: .txt legible y .cue (para reproductores y editores). */
    void DjComponent::writeTracklist()
    {
        if (tracklist.empty() || tracklistFor == juce::File())
            return;
        juce::String txt, cue;
        cue << "TITLE \"" << tracklistFor.getFileNameWithoutExtension() << "\"\r\n"
            << "FILE \"" << tracklistFor.getFileName() << "\" WAVE\r\n";
        int n = 0;
        for (const auto& [seconds, name] : tracklist)
        {
            ++n;
            const auto total = static_cast<int> (seconds);
            txt << juce::String (n).paddedLeft ('0', 2) << ". " << juce::String (total / 3600) << ":"
                << juce::String ((total / 60) % 60).paddedLeft ('0', 2) << ":" << juce::String (total % 60).paddedLeft ('0', 2)
                << "  " << name << "\r\n";
            // En el .cue el primer tema empieza en 0 (los reproductores lo esperan así)
            const auto frames = n == 1 ? 0 : static_cast<int> (std::floor (seconds * 75.0));
            cue << "  TRACK " << juce::String (n).paddedLeft ('0', 2) << " AUDIO\r\n"
                << "    TITLE \"" << name.replaceCharacter ('"', '\'') << "\"\r\n"
                << "    INDEX 01 " << juce::String (frames / 75 / 60).paddedLeft ('0', 2) << ":"
                << juce::String ((frames / 75) % 60).paddedLeft ('0', 2) << ":" << juce::String (frames % 75).paddedLeft ('0', 2) << "\r\n";
        }
        tracklistFor.withFileExtension ("txt").replaceWithText (txt, false, false, "\r\n");
        tracklistFor.withFileExtension ("cue").replaceWithText (cue, false, false, "\r\n");
    }

    void DjComponent::stopRecording()
    {
        const bool was = dj.isRecording();
        dj.stopRecording();
        if (was)
            writeTracklist();
        if (was)
            showMessage (u ("Sesión guardada: ") + dj.recordingFile().getFullPathName() + u (" (") + clock (dj.recordedSeconds()) + ")"
                         + (dj.droppedBlocks() > 0 ? u (" · aviso: el disco no dio abasto y faltan trozos") : juce::String()));
    }

    // =====================================================================================
    void DjComponent::setBrowserFolder (const juce::File& folder)
    {
        browserFolder = folder;
        settings.setValue (Keys::folder, folder.getFullPathName());
        allFiles.clear();
        if (folder.isDirectory())
        {
            const auto patterns = juce::StringArray::fromTokens (practice::trackPatterns(), ";", {});
            for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*", juce::File::findFiles))
            {
                if (allFiles.size() >= 20000)
                    break;
                const auto name = entry.getFile().getFileName().toLowerCase();
                for (const auto& p : patterns)
                    if (name.matchesWildcard (p.trim().toLowerCase(), true))
                    {
                        allFiles.add (entry.getFile());
                        break;
                    }
            }
        }
        sortFiles();
        browserTitle.setText (u ("CANCIONES · ") + folder.getFileName().toUpperCase(), juce::dontSendNotification);
        refreshBrowser();
    }

    void DjComponent::sortFiles()
    {
        const int mode = sortBox.getSelectedId();
        auto byName = [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; };
        std::stable_sort (allFiles.begin(), allFiles.end(), byName);
        if (mode != 2 && mode != 3)
            return;

        // Clave de cada archivo calculada una sola vez (comprobar el caché mira el disco);
        // las que no están analizadas van al final
        struct Entry { juce::File file; bool analysed; double key; };
        std::vector<Entry> entries;
        entries.reserve (static_cast<size_t> (allFiles.size()));
        for (const auto& f : allFiles)
        {
            const auto* c = cachedFor (f);
            double key = 0.0;
            if (c != nullptr)
                key = mode == 2 ? c->bpm
                                : c->camelot.dropLastCharacters (1).getIntValue() * 2.0 + (c->camelot.getLastCharacter() == 'B' ? 1.0 : 0.0);
            entries.push_back ({ f, c != nullptr, key });
        }
        std::stable_sort (entries.begin(), entries.end(), [] (const Entry& a, const Entry& b)
        {
            if (a.analysed != b.analysed)
                return a.analysed;
            return a.analysed && a.key < b.key;
        });
        allFiles.clearQuick();
        for (const auto& e : entries)
            allFiles.add (e.file);
    }

    void DjComponent::refreshBrowser()
    {
        shown.clear();
        const auto words = juce::StringArray::fromTokens (search.getText().toLowerCase(), " ", {});
        for (const auto& f : allFiles)
        {
            const auto name = f.getFileName().toLowerCase();
            bool ok = true;
            for (const auto& w : words)
                ok = ok && (w.isEmpty() || name.contains (w));
            if (ok)
                shown.add (f);
        }
        browser.updateContent();
        browser.repaint();
    }

    void DjComponent::chooseFolder()
    {
        chooser = std::make_unique<juce::FileChooser> (u ("Carpeta de canciones"), browserFolder);
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this, weak] (const juce::FileChooser& fc)
        {
            if (weak.lock() != nullptr && fc.getResult().isDirectory())
                setBrowserFolder (fc.getResult());
        });
    }

    void DjComponent::loadSelectedTo (int deck)
    {
        const int row = browser.getSelectedRow();
        if (juce::isPositiveAndBelow (row, shown.size()))
            loadDeck (deck, shown[row]);
    }

    void DjComponent::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
    {
        if (! juce::isPositiveAndBelow (row, shown.size()))
            return;
        if (selected)
        {
            g.setColour (ui::Colours::brass.withAlpha (0.28f));
            g.fillRect (0, 0, width, height);
        }
        const auto& f = shown.getReference (row);
        g.setFont (ui::makeFont (13.0f));
        // Marca de los platos que tienen esta canción
        juce::String loadedOn;
        for (int d = 0; d < dj::DjEngine::numDecks; ++d)
            if (const auto& info = state[static_cast<size_t> (d)]->info; info != nullptr && info->file == f)
                loadedOn << juce::String::charToString (static_cast<juce::juce_wchar> ('A' + d));
        g.setColour (loadedOn.isNotEmpty() ? ui::Colours::amber : ui::Colours::text);
        g.drawText ((loadedOn.isNotEmpty() ? "[" + loadedOn + "] " : juce::String()) + f.getFileNameWithoutExtension(),
                    8, 0, width - 230, height, juce::Justification::centredLeft, true);
        const auto* c = cachedFor (f);
        if (c == nullptr)
        {
            g.setColour (ui::Colours::textDim);
            g.drawText (f.getFileExtension().substring (1).toUpperCase(), width - 220, 0, 212, height, juce::Justification::centredRight, true);
            return;
        }
        // En verde lo que encaja con el plato que suena (o con el A si no suena ninguno)
        const int ref = dj.player (1).isPlaying() && ! dj.player (0).isPlaying() ? 1 : 0;
        const auto& refInfo = state[static_cast<size_t> (ref)]->info;
        const bool tempoOk = refInfo != nullptr && bpmCompatible (c->bpm, currentBpm (ref));
        const bool keyOk = refInfo != nullptr && camelotCompatible (c->camelot, currentCamelot (ref));
        auto cell = juce::Rectangle<int> (width - 220, 0, 212, height);
        g.setColour (keyOk ? ui::Colours::verdigris : ui::Colours::textDim);
        g.drawText (c->camelot.isNotEmpty() ? c->camelot : juce::String ("--"), cell.removeFromRight (34), juce::Justification::centredRight, true);
        g.setColour (tempoOk ? ui::Colours::verdigris : ui::Colours::textDim);
        g.drawText (c->bpm > 0.0 ? number (c->bpm, 1) + " BPM" : juce::String ("--- BPM"), cell.removeFromRight (82), juce::Justification::centredRight, true);
        g.setColour (ui::Colours::textDim);
        g.drawText (c->key, cell, juce::Justification::centredRight, true);
    }

    void DjComponent::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
    {
        if (! juce::isPositiveAndBelow (row, shown.size()))
            return;
        // Al plato que no suena (el A si los dos están parados)
        const int deck = dj.player (0).isPlaying() && ! dj.player (1).isPlaying() ? 1 : 0;
        loadDeck (deck, shown[row]);
    }

    juce::var DjComponent::getDragSourceDescription (const juce::SparseSet<int>& rows)
    {
        return rows.size() > 0 && juce::isPositiveAndBelow (rows[0], shown.size()) ? juce::var (shown[rows[0]].getFullPathName()) : juce::var();
    }

    bool DjComponent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return files.size() == 1;
    }

    void DjComponent::filesDropped (const juce::StringArray& files, int x, int)
    {
        const juce::File f (files[0]);
        if (f.isDirectory())
            setBrowserFolder (f);
        else if (f.existsAsFile())
            loadDeck (x < getWidth() / 2 ? 0 : 1, f);
    }

    bool DjComponent::keyPressed (const juce::KeyPress& key)
    {
        if (search.hasKeyboardFocus (true))
            return false;
        const auto command = keys::find ("dj", key);
        if (command.empty())
            return false;
        if (command == "search")
        {
            search.grabKeyboardFocus();
            return true;
        }
        dj::Control control {};
        int deck = 0;
        if (! dj::controlFromCommand (command, control, deck))
            return false;
        // Con la tecla mantenida, el sistema la repite: solo cuenta la primera vez
        if (std::none_of (held.begin(), held.end(), [&] (const auto& h) { return h.control == control && h.deck == deck; }))
        {
            held.push_back ({ key, control, deck });
            handleAction ({ control, deck, 1.0f, true, false });
        }
        return true;
    }

    bool DjComponent::keyStateChanged (bool)
    {
        releaseKeys (false);
        return false;
    }

    void DjComponent::focusLost (FocusChangeType) { releaseKeys (true); }

    void DjComponent::releaseKeys (bool all)
    {
        for (size_t i = held.size(); i-- > 0;)
            if (all || ! juce::KeyPress::isKeyCurrentlyDown (held[i].key.getKeyCode()))
            {
                const auto h = held[i];
                held.erase (held.begin() + static_cast<std::ptrdiff_t> (i));
                handleAction ({ h.control, h.deck, 0.0f, false, false });
            }
    }

    void DjComponent::timerCallback()
    {
        // El dispositivo se paró grabando (interfaz desconectada o cambio de ajustes): se cierra la sesión
        if (dj.takeRecordingInterrupted())
        {
            const auto file = dj.recordingFile();
            stopRecording();
            showMessage (u ("La grabación de la sesión se ha parado porque el dispositivo de audio dejó de funcionar. Se ha guardado hasta ese momento: ")
                         + file.getFullPathName());
        }

        for (auto& v : deckViews)
            v->refresh();
        // La lista marca las canciones cargadas y las compatibles con la que suena: se repinta entera si cambian
        juce::String signature;
        for (int d = 0; d < dj::DjEngine::numDecks; ++d)
        {
            const auto& info = state[static_cast<size_t> (d)]->info;
            signature << (info != nullptr ? info->file.getFullPathName() + juce::String (info->bpm, 2) : juce::String()) << "|"
                      << (dj.player (d).isPlaying() ? "1" : "0") << juce::String (state[static_cast<size_t> (d)]->pitch, 4) << "|";
        }
        if (signature != browserSignature)
        {
            browserSignature = signature;
            browser.repaint();
        }
        mixer->update();
        tickAutoDj();
        if (dj.consumeLimiterHits() > 0 && ! statusLabel.getText().startsWith (u ("Aviso")))
            showMessage (u ("Aviso: el máster pasa de 0 dB (el limitador lo frena). Baja la ganancia o el máster."));
        // Con auriculares por la 3-4 hacen falta 4 salidas activas
        const bool anyCue = mixer->channels[0].cue.getToggleState() || mixer->channels[1].cue.getToggleState();
        if (anyCue && mixer->cueModeBox.getSelectedId() == 1)
        {
            int outputs = 0;
            if (auto* device = engine.getDeviceManager().getCurrentAudioDevice())
                outputs = device->getActiveOutputChannels().countNumberOfSetBits();
            if (outputs < 4 && ! cueWarned)
            {
                cueWarned = true;
                showMessage (u ("Aviso: los auriculares van por las salidas 3-4, pero solo hay ") + juce::String (outputs)
                             + u (" salidas activas. Actívalas en «Ajustes» o elige «Dividido» en «Opciones» del mezclador."));
            }
        }
        else
            cueWarned = false;
        // Lo analizado y las memorias se guardan cada pocos segundos si han cambiado
        if (cacheDirty && --cacheSaveCountdown <= 0)
            saveCache();
    }

    // =====================================================================================
    // Plato giratorio
    // =====================================================================================
    bool DjComponent::isScratching (int deck) const
    {
        return state[static_cast<size_t> (deck)]->scratching;
    }

    void DjComponent::platterTouch (int deck, bool down)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        auto& p = dj.player (deck);
        if (down)
        {
            if (st.info == nullptr || st.loading || st.scratching)
                return;
            if (st.move != Move::none)
                cancelMove (deck);                     // la mano manda
            st.scratching = true;
            st.scratchTarget = p.getPosition();
            p.vinylFollow (st.scratchTarget);
        }
        else if (st.scratching)
        {
            // Al soltar sigue como estaba: sonando o parado (parado, el disco sirve para buscar)
            st.scratching = false;
            p.vinylEnd();
        }
        deckViews[static_cast<size_t> (deck)]->refresh();
    }

    void DjComponent::platterScratch (int deck, double turns)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (! st.scratching || st.info == nullptr || ! std::isfinite (turns))
            return;
        st.scratchTarget = juce::jlimit (0.0, st.info->duration, st.scratchTarget + turns * secondsPerTurn);
        dj.player (deck).vinylFollow (st.scratchTarget);
    }

    void DjComponent::platterBend (int deck, double turnsPerSecond)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (st.info == nullptr || st.scratching)
            return;
        if (! std::isfinite (turnsPerSecond) || std::abs (turnsPerSecond) < 1e-6)
        {
            if (st.bendUntil > 0.0)
            {
                st.bendUntil = 0.0;
                dj.setNudge (deck, 1.0);
            }
            return;
        }
        // Una vuelta por segundo en el borde: un 12 % más rápido (hasta ±30 %)
        dj.setNudge (deck, 1.0 + juce::jlimit (-0.3, 0.3, turnsPerSecond * 0.12));
        st.bendUntil = nowMs() + 90.0;
        ensureMoveClock();
    }

    // =====================================================================================
    // Florituras
    // =====================================================================================
    juce::String DjComponent::moveName (Move m)
    {
        switch (m)
        {
            case Move::brake:    return u ("Freno");
            case Move::spinback: return u ("Rebobinar");
            case Move::echoOut:  return u ("Eco de salida");
            case Move::roll:     return u ("Redoble");
            case Move::sweep:    return u ("Barrido");
            case Move::buildUp:  return u ("Subida");
            case Move::none: case Move::count: break;
        }
        return {};
    }

    DjComponent::Move DjComponent::currentMove (int deck) const
    {
        return state[static_cast<size_t> (deck)]->move;
    }

    double DjComponent::beatPosition (int deck) const
    {
        const auto& st = *state[static_cast<size_t> (deck)];
        if (st.info == nullptr || st.info->beats.size() < 2)
            return -1.0e9;
        const auto& b = st.info->beats;
        const double pos = dj.player (deck).getPosition();
        const int i = std::clamp (beatIndexAt (b, pos), 0, static_cast<int> (b.size()) - 2);
        const double period = b[static_cast<size_t> (i) + 1] - b[static_cast<size_t> (i)];
        return i + (period > 0.0 ? (pos - b[static_cast<size_t> (i)]) / period : 0.0);
    }

    void DjComponent::setLoopAtBeat (int deck, double index, double beats, double offset)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (st.info == nullptr || st.info->beats.size() < 2 || ! (beats > 0.0))
            return;
        const auto& b = st.info->beats;
        // El reproductor no hace bucles de menos de 50 ms (a tempos muy rápidos, 1/8 de pulso se queda en 1/4)
        while (beatTime (b, index + beats) - beatTime (b, index) < 0.05 && beats < 1.0)
        {
            const double grown = beats * 2.0;
            index = std::floor (index / grown) * grown;
            beats = grown;
        }
        const double a = beatTime (b, index), end = std::min (beatTime (b, index + beats), st.info->duration);
        if (end - a < 0.05)
            return;
        auto& p = dj.player (deck);
        p.setLoop (a, end, true);
        st.loopBeats = beats;
        st.loopIndex = index;
        st.loopA = a;
        st.loopB = end;
        p.seek (beatTime (b, index + std::fmod (std::max (0.0, offset), beats)));
    }

    bool DjComponent::startMove (int deck, Move m)
    {
        if (m == Move::none || m == Move::count)
            return false;
        auto& st = *state[static_cast<size_t> (deck)];
        auto& p = dj.player (deck);
        if (st.move == m)
        {
            cancelMove (deck);
            return true;
        }
        if (st.info == nullptr || st.loading)
            return false;
        if (st.move != Move::none)
            cancelMove (deck);
        if (! p.isPlaying() || st.scratching)
        {
            showMessage (u ("Las florituras se hacen con el plato sonando."));
            return false;
        }
        const double bpm = currentBpm (deck);
        const bool grid = bpm > 0.0 && st.info->beats.size() > 1;
        if ((m == Move::roll || m == Move::buildUp) && ! grid)
        {
            showMessage (u ("El redoble y la subida necesitan el tempo analizado de la canción."));
            return false;
        }
        st.previewing = false;                          // si se estaba oyendo con el CUE, sigue sonando
        st.move = m;
        st.moveT0 = nowMs();
        st.moveStepT = st.moveT0;
        st.moveGrid = grid;
        st.moveBpm = grid ? bpm : 120.0;
        st.moveBeat0 = grid ? beatPosition (deck) : 0.0;
        st.moveStep = 0;
        st.moveEnd = 0.0;
        if (st.fxRestoreAt <= 0.0)
        {
            st.savedFx = static_cast<int> (dj.getFx (deck));
            st.savedFxBeat = st.fxBeatIndex;
            st.savedFxAmount = deckViews[static_cast<size_t> (deck)]->fxAmount.getValue();
        }
        st.fxRestoreAt = 0.0;
        st.savedFilter = mixer->channels[static_cast<size_t> (deck)].filter.getValue();
        auto useEcho = [this, deck, &st] (int beatIndex, double amount)
        {
            st.fxBeatIndex = beatIndex;
            deckViews[static_cast<size_t> (deck)]->fxBeatsBox.setSelectedId (beatIndex + 1, juce::dontSendNotification);
            setDeckFx (deck, static_cast<int> (dj::DjEngine::FxType::echo));
            setDeckFxAmount (deck, amount);
        };
        switch (m)
        {
            case Move::brake:
                // Como un tocadiscos al que le cortan la corriente: se para en 2 pulsos (entre 0,5 y 2 s)
                p.vinylRamp (st.pitch, 0.0, juce::jlimit (0.5, 2.0, 2.0 * 60.0 / st.moveBpm));
                break;
            case Move::spinback:
                p.vinylRamp (-4.0, 0.0, 1.6);
                break;
            case Move::echoOut:
            {
                // Corta en el siguiente pulso; si acaba de pasar uno (menos de 1/16), ya
                useEcho (2, 0.85);
                const double frac = grid ? st.moveBeat0 - std::floor (st.moveBeat0) : 0.0;
                const double wait = (! grid || frac < 0.0625) ? 0.0 : 1.0 - frac;
                st.moveCutAt = st.moveT0 + wait * 60000.0 / st.moveBpm;
                break;
            }
            case Move::roll:
                break;
            case Move::sweep:
                // Hasta el final del compás que acaba al menos 8 pulsos después
                st.moveEnd = grid ? std::ceil ((st.moveBeat0 + 8.0) / 4.0) * 4.0 - st.moveBeat0 : 8.0;
                break;
            case Move::buildUp:
                // El golpe cae en el primer pulso de compás que esté al menos 12 pulsos después
                st.moveEnd = std::ceil ((st.moveBeat0 + 12.0) / 4.0) * 4.0 - st.moveBeat0;
                useEcho (1, 0.0);
                break;
            case Move::none: case Move::count: break;
        }
        ensureMoveClock();
        deckViews[static_cast<size_t> (deck)]->refresh();
        return true;
    }

    void DjComponent::cancelMove (int deck)
    {
        if (state[static_cast<size_t> (deck)]->move != Move::none)
            endMove (deck);
    }

    void DjComponent::restoreDeckFx (int deck)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        st.fxRestoreAt = 0.0;
        st.fxBeatIndex = juce::jlimit (0, 4, st.savedFxBeat);
        deckViews[static_cast<size_t> (deck)]->fxBeatsBox.setSelectedId (st.fxBeatIndex + 1, juce::dontSendNotification);
        setDeckFx (deck, st.savedFx);
        setDeckFxAmount (deck, st.savedFxAmount);
    }

    void DjComponent::endMove (int deck)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        auto& p = dj.player (deck);
        const Move m = st.move;
        st.move = Move::none;
        const double now = nowMs();
        const double elapsed = (now - st.moveT0) / 1000.0 * st.moveBpm / 60.0;
        auto& filter = mixer->channels[static_cast<size_t> (deck)].filter;
        switch (m)
        {
            case Move::brake:
            case Move::spinback:
                p.vinylEnd();          // cancelada a medias: sigue desde donde está
                break;
            case Move::echoOut:
                dj.setPerformanceGain (deck, 1.0);
                if (st.moveStep == 0)
                    restoreDeckFx (deck);
                else
                {
                    // La cola del eco sigue sonando; el efecto de antes vuelve cuando se apague
                    setDeckFxAmount (deck, 0.0);
                    st.fxRestoreAt = now + std::max (5000.0, 12.0 * 60000.0 / st.moveBpm);
                }
                break;
            case Move::roll:
            case Move::buildUp:
                if (st.moveStep > 0 && st.info != nullptr)
                {
                    // Fuera el bucle y la canción sigue donde habría ido sin el redoble
                    p.setLoop (0.0, 0.0, false);
                    st.loopBeats = 0.0;
                    p.seek (juce::jlimit (0.0, st.info->duration, beatTime (st.info->beats, st.moveBeat0 + elapsed)));
                }
                if (m == Move::buildUp)
                {
                    filter.setValue (st.savedFilter, juce::sendNotificationSync);
                    setDeckFxAmount (deck, 0.0);
                    st.fxRestoreAt = now + 3000.0;
                }
                break;
            case Move::sweep:
                filter.setValue (st.savedFilter, juce::sendNotificationSync);
                break;
            case Move::none: case Move::count: break;
        }
        st.moveStep = 0;
        if (st.fxRestoreAt > 0.0)
            ensureMoveClock();
        deckViews[static_cast<size_t> (deck)]->refresh();
    }

    void DjComponent::tickMove (int deck, double now)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        auto& p = dj.player (deck);
        if (st.info == nullptr)
        {
            st.move = Move::none;
            return;
        }
        const double elapsed = (now - st.moveT0) / 1000.0 * st.moveBpm / 60.0;    // pulsos desde el inicio
        auto& filter = mixer->channels[static_cast<size_t> (deck)].filter;

        // Redoble desde el pulso 'anchor': 2 pulsos a 1/2, 1 a 1/4 y 1 a 1/8. Devuelve true al terminar.
        auto roll = [&] (double anchor, double s)
        {
            const int step = s < 0.0 ? 0 : s < 2.0 ? 1 : s < 3.0 ? 2 : s < 4.0 ? 3 : 4;
            if (step == 4)
                return true;
            if (step != st.moveStep && step > 0)
            {
                const double size = step == 1 ? 0.5 : step == 2 ? 0.25 : 0.125;
                const double index = anchor + std::floor (s / size) * size;
                setLoopAtBeat (deck, index, size, anchor + s - index);
                st.moveStep = step;
                deckViews[static_cast<size_t> (deck)]->refresh();
            }
            return false;
        };

        switch (st.move)
        {
            case Move::brake:
            case Move::spinback:
                if (p.isVinylRampDone())
                {
                    st.move = Move::none;
                    p.pause();
                    p.vinylEnd();
                    deckViews[static_cast<size_t> (deck)]->refresh();
                }
                break;
            case Move::echoOut:
                if (st.moveStep == 0 && now >= st.moveCutAt)
                {
                    // Corte: el plato se calla y el eco deja de recibir; su cola sigue sonando
                    dj.setPerformanceGain (deck, 0.0);
                    setDeckFxAmount (deck, 0.0);
                    st.moveStep = 1;
                    st.moveStepT = now;
                }
                else if (st.moveStep == 1 && now - st.moveStepT > 40.0)
                {
                    p.pause();
                    endMove (deck);
                }
                break;
            case Move::roll:
            {
                // Desde el pulso más cercano: si se pulsa justo antes de un pulso, empieza en él
                const double anchor = std::floor (st.moveBeat0 + 0.5);
                if (roll (anchor, st.moveBeat0 + elapsed - anchor))
                    endMove (deck);
                break;
            }
            case Move::sweep:
            {
                const double x = elapsed / st.moveEnd;
                if (x >= 1.0)
                    endMove (deck);
                else
                    filter.setValue (lerp (st.savedFilter, 0.78, x * x), juce::sendNotificationSync);
                break;
            }
            case Move::buildUp:
            {
                const double length = st.moveEnd;
                if (elapsed >= length)
                {
                    endMove (deck);
                    break;
                }
                filter.setValue (lerp (st.savedFilter, 0.6, std::pow (elapsed / length, 1.5)), juce::sendNotificationSync);
                setDeckFxAmount (deck, lerp (0.0, 0.5, (elapsed - length * 0.4) / std::max (1.0, length * 0.6 - 4.0)));
                const double anchor = st.moveBeat0 + length - 4.0;       // pulso entero: 4 antes del golpe
                roll (anchor, st.moveBeat0 + elapsed - anchor);
                break;
            }
            case Move::none: case Move::count: break;
        }
    }

    void DjComponent::ensureMoveClock()
    {
        if (moveClock != nullptr && ! moveClock->isTimerRunning())
            moveClock->startTimer (10);
    }

    void DjComponent::tickMoves()
    {
        const double now = nowMs();
        bool busy = false;
        for (int d = 0; d < dj::DjEngine::numDecks; ++d)
        {
            auto& st = *state[static_cast<size_t> (d)];
            if (st.move != Move::none)
            {
                tickMove (d, now);
                busy = true;
            }
            if (st.bendUntil > 0.0)
            {
                if (now > st.bendUntil)
                {
                    st.bendUntil = 0.0;
                    dj.setNudge (d, 1.0);
                }
                else
                    busy = true;
            }
            if (st.fxRestoreAt > 0.0)
            {
                if (now >= st.fxRestoreAt)
                {
                    // Solo si nadie ha tocado el efecto mientras sonaba la cola
                    if (dj.getFx (d) == dj::DjEngine::FxType::echo && deckViews[static_cast<size_t> (d)]->fxAmount.getValue() < 1e-6)
                        restoreDeckFx (d);
                    st.fxRestoreAt = 0.0;
                }
                else
                    busy = true;
            }
        }
        tickAutoMix (now);
        if (autoMix->active || autoMix->gliding)
            busy = true;
        if (! busy)
            moveClock->stopTimer();
    }

    // =====================================================================================
    // Mezcla automática y Auto DJ
    // =====================================================================================
    juce::String DjComponent::mixStyleName (MixStyle s)
    {
        switch (s)
        {
            case MixStyle::bass16:   return u ("Graves (16)");
            case MixStyle::long32:   return u ("Larga (32)");
            case MixStyle::short8:   return u ("Corta (8)");
            case MixStyle::filter16: return u ("Filtro (16)");
            case MixStyle::echo:     return u ("Eco de salida");
            case MixStyle::cut:      return u ("Corte seco");
            case MixStyle::count:    break;
        }
        return {};
    }

    void DjComponent::setAutoMixStyle (MixStyle s)
    {
        mixStyle = static_cast<MixStyle> (juce::jlimit (0, static_cast<int> (MixStyle::count) - 1, static_cast<int> (s)));
        settings.setValue (Keys::mixStyle, static_cast<int> (mixStyle));
        if (mixer != nullptr)
            mixer->mixStyleBox.setSelectedId (static_cast<int> (mixStyle) + 1, juce::dontSendNotification);
    }

    bool DjComponent::isAutoMixing() const noexcept
    {
        return autoMix != nullptr && autoMix->active;
    }

    double DjComponent::getAutoMixProgress() const noexcept
    {
        return autoMix != nullptr ? autoMix->progress : -1.0;
    }

    double DjComponent::audibility (int deck) const
    {
        if (! dj.player (deck).isPlaying())
            return 0.0;
        const auto cross = dj::DjEngine::crossfaderGains (mixer->crossfader.getValue(), mixer->sharp.getToggleState());
        return mixer->channels[static_cast<size_t> (deck)].fader.getValue() * cross[static_cast<size_t> (deck)];
    }

    bool DjComponent::matchTempo (int deck, bool quiet)
    {
        const int other = 1 - deck;
        const auto& me = *state[static_cast<size_t> (deck)];
        const auto& them = *state[static_cast<size_t> (other)];
        if (me.info == nullptr || them.info == nullptr || me.info->bpm <= 0.0 || them.info->bpm <= 0.0)
        {
            if (! quiet)
                showMessage (u ("Para SYNC hacen falta las dos canciones cargadas y con el tempo analizado."));
            return false;
        }
        // El tempo del otro plato (también al doble o a la mitad si queda más cerca del original)
        const double target = currentBpm (other);
        double best = target / me.info->bpm;
        for (double factor : { 0.5, 2.0 })
        {
            const double candidate = target * factor / me.info->bpm;
            if (std::abs (std::log (candidate)) < std::abs (std::log (best)))
                best = candidate;
        }
        if (best < 0.5 || best > 2.0)
        {
            if (! quiet)
                showMessage (u ("Los tempos están demasiado lejos para igualarlos."));
            return false;
        }
        setPitch (deck, best);
        deckViews[static_cast<size_t> (deck)]->setPitchSlider (best);
        return true;
    }

    bool DjComponent::startAutoMix()
    {
        auto& am = *autoMix;
        if (am.active)
        {
            finishAutoMix();
            return true;
        }
        const bool a = dj.player (0).isPlaying(), b = dj.player (1).isPlaying();
        if (! a && ! b)
        {
            showMessage (u ("Para mezclar tiene que estar sonando un plato."));
            return false;
        }
        const int from = (a && b) ? (audibility (0) >= audibility (1) ? 0 : 1) : (a ? 0 : 1);
        const int to = 1 - from;
        const auto letterTo = juce::String::charToString (static_cast<juce::juce_wchar> ('A' + to));
        auto& fs = *state[static_cast<size_t> (from)];
        auto& ts = *state[static_cast<size_t> (to)];
        if (ts.info == nullptr || ts.loading)
        {
            showMessage (u ("Carga una canción en el plato ") + letterTo + u (" para mezclar."));
            return false;
        }
        if (ts.info->analysing)
        {
            showMessage (u ("Espera a que termine el análisis del plato ") + letterTo + ".");
            return false;
        }
        for (int d = 0; d < dj::DjEngine::numDecks; ++d)
        {
            if (state[static_cast<size_t> (d)]->scratching)
                platterTouch (d, false);
            cancelMove (d);
        }
        am.gliding = false;
        auto& fp = dj.player (from);
        auto& tp = dj.player (to);
        const bool toPlaying = tp.isPlaying();

        // Por pulsos si hay tempo y rejilla en los dos y los tempos están a menos de un 12 % (si no, suena forzado)
        bool synced = fs.info != nullptr && fs.info->bpm > 0.0 && ts.info->bpm > 0.0 && fs.info->beats.size() > 1 && ts.info->beats.size() > 1;
        if (synced)
        {
            const double target = currentBpm (from);
            double best = target / ts.info->bpm;
            for (double factor : { 0.5, 2.0 })
                if (std::abs (std::log (target * factor / ts.info->bpm)) < std::abs (std::log (best)))
                    best = target * factor / ts.info->bpm;
            synced = std::abs (std::log (best)) < std::log (1.12);
            if (synced)
                matchTempo (to, true);
        }

        auto& ch = mixer->channels;
        const auto& fc = ch[static_cast<size_t> (from)];
        const auto& tc = ch[static_cast<size_t> (to)];
        const double kill = tc.low.getMinimum();
        am.from = from;
        am.to = to;
        am.style = mixStyle;
        am.synced = synced;
        am.progress = -1.0;
        am.crossStart = mixer->crossfader.getValue();
        am.crossEnd = to == 1 ? 1.0 : -1.0;
        am.fromFader = fc.fader.getValue();
        am.fromLow = fc.low.getValue();
        am.fromMid = fc.mid.getValue();
        am.fromHigh = fc.high.getValue();
        am.fromFilter = fc.filter.getValue();
        am.toFader = tc.fader.getValue() > 0.05 ? tc.fader.getValue() : 1.0;
        am.toLow = tc.low.getValue() < -20.0 ? 0.0 : tc.low.getValue();
        am.toFilter = std::abs (tc.filter.getValue()) > 0.5 ? 0.0 : tc.filter.getValue();
        am.toFaderStart = toPlaying ? tc.fader.getValue() : 0.0;
        am.toLowStart = toPlaying ? tc.low.getValue() : kill;
        am.toFilterStart = toPlaying ? tc.filter.getValue() : -0.75;
        am.echoStarted = false;

        const double now = nowMs();
        const double remainingSeconds = audioEnd (*fs.info) - fp.getPosition();
        if (synced)
        {
            // Empieza en el siguiente compás del que suena
            am.bpm = currentBpm (from);
            const double bOut = beatPosition (from);
            const double nextBar = std::ceil ((bOut + 0.05) / 4.0) * 4.0;
            const double wait = nextBar - bOut;
            am.t0 = now + wait * 60000.0 / am.bpm;
            const double style = am.style == MixStyle::long32 ? 32.0 : am.style == MixStyle::short8 ? 8.0
                               : (am.style == MixStyle::bass16 || am.style == MixStyle::filter16) ? 16.0 : 0.0;
            am.beats = style;
            // Si no queda tanta canción, la mezcla se acorta a los compases que queden (o se hace un corte)
            const double available = remainingSeconds * fs.info->bpm / 60.0 - wait;
            if (am.beats > 0.0 && available < am.beats + 1.0)
            {
                am.beats = std::floor ((available - 1.0) / 4.0) * 4.0;
                if (am.beats < 4.0)
                {
                    am.beats = 0.0;
                    am.style = MixStyle::cut;
                }
            }
            if (available < 0.5)
                am.t0 = now;
            if (! toPlaying)
            {
                // El que entra arranca ya, en silencio, para que su primer pulso de compás caiga en ese compás
                const auto& tb = ts.info->beats;
                double startIndex = 0.0;
                if (ts.cuePoint > 0.05)
                {
                    const int i = std::clamp (beatIndexAt (tb, ts.cuePoint), 0, static_cast<int> (tb.size()) - 2);
                    startIndex = i + (ts.cuePoint - tb[static_cast<size_t> (i)]) / (tb[static_cast<size_t> (i) + 1] - tb[static_cast<size_t> (i)]);
                }
                else
                {
                    const double first = audioStart (*ts.info) - 0.05;
                    int i = 0;
                    while (i < static_cast<int> (tb.size()) && (tb[static_cast<size_t> (i)] < first || i % 4 != 0))
                        ++i;
                    startIndex = i < static_cast<int> (tb.size()) ? i : 0.0;
                }
                // La espera va en pulsos del que suena; el que entra puede ir al doble o a la mitad
                const double toWait = currentBpm (from) > 0.0 ? wait * currentBpm (to) / currentBpm (from) : wait;
                double startAt = beatTime (tb, startIndex - toWait);
                for (int guard = 0; startAt < 0.0 && guard < 64; ++guard)
                {
                    startIndex += 4.0;
                    startAt = beatTime (tb, startIndex - toWait);
                }
                ch[static_cast<size_t> (to)].fader.setValue (0.0, juce::sendNotificationSync);
                tp.setLoop (0.0, 0.0, false);
                ts.loopBeats = 0.0;
                tp.seek (juce::jlimit (0.0, ts.info->duration, startAt));
                tp.play();
                logTrack (to);
            }
        }
        else
        {
            am.bpm = 120.0;
            am.t0 = now;
            am.seconds = juce::jlimit (1.0, 8.0, remainingSeconds - 0.5);
            if (! toPlaying)
            {
                ch[static_cast<size_t> (to)].fader.setValue (0.0, juce::sendNotificationSync);
                tp.setLoop (0.0, 0.0, false);
                ts.loopBeats = 0.0;
                tp.seek (ts.cuePoint > 0.05 ? ts.cuePoint : audioStart (*ts.info));
                tp.play();
                logTrack (to);
            }
        }
        if (am.style != MixStyle::echo && am.style != MixStyle::cut && ! toPlaying)
        {
            // Los estilos de graves y de filtro empiezan con el que entra sin graves o apagado
            if (am.style == MixStyle::filter16 && synced)
                ch[static_cast<size_t> (to)].filter.setValue (am.toFilterStart, juce::sendNotificationSync);
            else if (synced)
                ch[static_cast<size_t> (to)].low.setValue (am.toLowStart, juce::sendNotificationSync);
        }
        am.active = true;
        ensureMoveClock();
        showMessage (u ("Mezcla ") + (from == 0 ? u ("A → B") : u ("B → A")) + u (": ")
                     + (synced ? mixStyleName (am.style) + u (" a ") + number (am.bpm, 1) + u (" BPM, en el siguiente compás")
                               : u ("fundido de ") + number (am.seconds, 0) + u (" s (sin tempo común)")));
        return true;
    }

    void DjComponent::tickAutoMix (double now)
    {
        auto& am = *autoMix;
        if (am.gliding)
        {
            if (! autoDj || am.active || state[static_cast<size_t> (am.glideDeck)]->info == nullptr)
                am.gliding = false;
            else
            {
                const double f = (now - am.glideT0) / 1000.0 / am.glideSeconds;
                const double pitch = lerp (am.glideFrom, 1.0, f);
                if (std::abs (pitch - state[static_cast<size_t> (am.glideDeck)]->pitch) > 0.0002 || f >= 1.0)
                {
                    setPitch (am.glideDeck, pitch);
                    deckViews[static_cast<size_t> (am.glideDeck)]->setPitchSlider (pitch);
                }
                if (f >= 1.0)
                    am.gliding = false;
            }
        }
        if (! am.active)
            return;
        auto& ch = mixer->channels;
        auto& fc = ch[static_cast<size_t> (am.from)];
        auto& tc = ch[static_cast<size_t> (am.to)];
        const auto send = juce::sendNotificationSync;
        const double beatMs = 60000.0 / am.bpm;

        // Eco de salida: el eco se sube un pulso antes del compás y corta justo en él
        if (am.style == MixStyle::echo && ! am.echoStarted && now >= am.t0 - beatMs)
        {
            am.echoStarted = true;
            if (startMove (am.from, Move::echoOut))
                state[static_cast<size_t> (am.from)]->moveCutAt = am.t0;
        }
        if (now < am.t0)
        {
            am.progress = -1.0;
            return;
        }
        // Si alguien ha parado el plato que entra, la mezcla se abandona donde está
        if (! dj.player (am.to).isPlaying())
        {
            am.active = false;
            am.progress = -1.0;
            return;
        }
        if (am.style == MixStyle::echo || am.style == MixStyle::cut)
        {
            finishAutoMix();
            return;
        }
        const double x = am.synced ? (now - am.t0) / beatMs / am.beats
                                   : (now - am.t0) / 1000.0 / am.seconds;
        am.progress = juce::jlimit (0.0, 1.0, x);

        if (! am.synced)
        {
            // Fundido por segundos: entra el otro, el crossfader cruza y el que sale baja al final
            tc.fader.setValue (lerp (am.toFaderStart, am.toFader, smoothstep (x / 0.3)), send);
            mixer->crossfader.setValue (lerp (am.crossStart, am.crossEnd, smoothstep (x)), send);
            fc.fader.setValue (lerp (am.fromFader, 0.0, smoothstep ((x - 0.7) / 0.3)), send);
        }
        else
        {
            // Crossfader: al centro durante el primer cuarto (si no lo estaba) y al lado del que entra en el último
            if (x < 0.5)
                mixer->crossfader.setValue (lerp (am.crossStart, 0.0, smoothstep (x / 0.25)), send);
            else
                mixer->crossfader.setValue (lerp (0.0, am.crossEnd, smoothstep ((x - 0.75) / 0.25)), send);
            tc.fader.setValue (lerp (am.toFaderStart, am.toFader, smoothstep (x / 0.25)), send);
            fc.fader.setValue (lerp (am.fromFader, 0.0, smoothstep ((x - 0.75) / 0.25)), send);
            if (am.style == MixStyle::filter16)
            {
                tc.filter.setValue (lerp (am.toFilterStart, am.toFilter, smoothstep (x / 0.6)), send);
                fc.filter.setValue (lerp (am.fromFilter, 0.8, smoothstep ((x - 0.3) / 0.6)), send);
            }
            else
            {
                // Cambio de graves a mitad de la mezcla (en un compás), en un pulso
                const double k = ((now - am.t0) / beatMs - am.beats * 0.5);
                fc.low.setValue (lerp (am.fromLow, fc.low.getMinimum(), k), send);
                tc.low.setValue (lerp (am.toLowStart, am.toLow, k), send);
                fc.high.setValue (lerp (am.fromHigh, am.fromHigh - 8.0, (x - 0.5) / 0.5), send);
            }
        }
        if (x >= 1.0)
            finishAutoMix();
    }

    void DjComponent::finishAutoMix()
    {
        auto& am = *autoMix;
        if (! am.active)
            return;
        am.active = false;
        am.progress = -1.0;
        auto& ch = mixer->channels;
        auto& fc = ch[static_cast<size_t> (am.from)];
        auto& tc = ch[static_cast<size_t> (am.to)];
        const auto send = juce::sendNotificationSync;
        auto& fs = *state[static_cast<size_t> (am.from)];

        // Suena el que entra, con sus mandos en su sitio
        mixer->crossfader.setValue (am.crossEnd, send);
        tc.fader.setValue (am.toFader, send);
        if (am.style != MixStyle::echo && am.style != MixStyle::cut)
        {
            tc.low.setValue (am.toLow, send);
            tc.filter.setValue (am.toFilter, send);
        }
        // El que sale se para (o lo para el eco) y sus mandos vuelven a como estaban
        if (fs.move == Move::echoOut)
            fs.moveCutAt = std::min (fs.moveCutAt, nowMs());
        else
        {
            cancelMove (am.from);
            dj.player (am.from).pause();
        }
        fc.fader.setValue (am.fromFader, send);
        fc.low.setValue (am.fromLow, send);
        fc.mid.setValue (am.fromMid, send);
        fc.high.setValue (am.fromHigh, send);
        fc.filter.setValue (am.fromFilter, send);

        // Auto DJ: el tempo vuelve poco a poco (32 pulsos) al original de la canción que suena
        if (autoDj && am.synced && std::abs (state[static_cast<size_t> (am.to)]->pitch - 1.0) > 0.002 && currentBpm (am.to) > 0.0)
        {
            am.gliding = true;
            am.glideDeck = am.to;
            am.glideFrom = state[static_cast<size_t> (am.to)]->pitch;
            am.glideT0 = nowMs();
            am.glideSeconds = 32.0 * 60.0 / currentBpm (am.to);
            ensureMoveClock();
        }
        for (int d = 0; d < dj::DjEngine::numDecks; ++d)
            deckViews[static_cast<size_t> (d)]->refresh();
        showMessage (u ("Mezcla terminada: suena el plato ") + juce::String::charToString (static_cast<juce::juce_wchar> ('A' + am.to)) + ".");
    }

    void DjComponent::setAutoDj (bool on)
    {
        if (on == autoDj)
            return;
        autoDj = on;
        autoDjPlayed.clear();
        autoDjTried.clear();
        autoDjStart = false;
        if (! on)
        {
            autoMix->gliding = false;
            showMessage (u ("Auto DJ apagado."));
            return;
        }
        for (int d = 0; d < dj::DjEngine::numDecks; ++d)
            if (const auto& info = state[static_cast<size_t> (d)]->info; info != nullptr && dj.player (d).isPlaying())
                autoDjPlayed.addIfNotAlreadyThere (info->file.getFullPathName());
        if (! dj.player (0).isPlaying() && ! dj.player (1).isPlaying())
        {
            // No suena nada: arranca con lo que haya cargado o con la canción elegida de la lista
            int ready = -1;
            for (int d = 0; d < dj::DjEngine::numDecks && ready < 0; ++d)
                if (state[static_cast<size_t> (d)]->info != nullptr && ! state[static_cast<size_t> (d)]->loading)
                    ready = d;
            if (ready >= 0)
                startDeckForAutoDj (ready);
            else if (loadNextForAutoDj (0))
                autoDjStart = true;
            else
            {
                autoDj = false;
                showMessage (u ("Auto DJ: no hay canciones en la lista."));
                return;
            }
        }
        showMessage (u ("Auto DJ en marcha: mezcla las canciones de la lista en orden con el estilo «") + mixStyleName (mixStyle) + u ("»."));
    }

    void DjComponent::startDeckForAutoDj (int deck)
    {
        auto& st = *state[static_cast<size_t> (deck)];
        if (st.info == nullptr || st.loading)
            return;
        mixer->crossfader.setValue (deck == 0 ? -1.0 : 1.0, juce::sendNotificationSync);
        auto& fader = mixer->channels[static_cast<size_t> (deck)].fader;
        if (fader.getValue() < 0.05)
            fader.setValue (1.0, juce::sendNotificationSync);
        auto& p = dj.player (deck);
        if (p.getPosition() < 0.05 && st.cuePoint <= 0.05)
            p.seek (audioStart (*st.info));
        if (engine.getDeviceSampleRate() <= 0.0)
            showMessage (u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
        p.play();
        logTrack (deck);
        autoDjPlayed.addIfNotAlreadyThere (st.info->file.getFullPathName());
        deckViews[static_cast<size_t> (deck)]->refresh();
    }

    bool DjComponent::loadNextForAutoDj (int deck)
    {
        if (shown.isEmpty())
            return false;
        // La siguiente de la lista a la que suena (o a la elegida), sin repetir ni volver al principio
        int start = browser.getSelectedRow();
        for (int d = 0; d < dj::DjEngine::numDecks; ++d)
            if (const auto& info = state[static_cast<size_t> (d)]->info; info != nullptr && dj.player (d).isPlaying())
                if (const int i = shown.indexOf (info->file); i >= 0)
                    start = i;
        for (int row = std::max (-1, start) + 1; row < shown.size(); ++row)
        {
            const auto path = shown[row].getFullPathName();
            if (autoDjPlayed.contains (path) || autoDjTried.contains (path))
                continue;
            autoDjTried.add (path);
            browser.selectRow (row);
            browser.scrollToEnsureRowIsOnscreen (row);
            return loadDeck (deck, shown[row]).isEmpty();
        }
        return false;
    }

    void DjComponent::tickAutoDj()
    {
        if (! autoDj)
            return;
        auto ready = [this] (int d)
        {
            const auto& s = *state[static_cast<size_t> (d)];
            return s.info != nullptr && ! s.loading && ! s.info->analysing;
        };
        if (autoDjStart)
        {
            for (int d = 0; d < dj::DjEngine::numDecks; ++d)
                if (state[static_cast<size_t> (d)]->info != nullptr && ! state[static_cast<size_t> (d)]->loading)
                {
                    autoDjStart = false;
                    startDeckForAutoDj (d);
                    return;
                }
            if (! state[0]->loading && ! state[1]->loading)
            {
                autoDjStart = false;              // no se pudo cargar
                autoDj = false;
            }
            return;
        }
        if (isAutoMixing())
            return;
        const bool a = dj.player (0).isPlaying(), b = dj.player (1).isPlaying();
        if (! a && ! b)
            return;                                   // parado a mano: espera
        const int current = (a && b) ? (audibility (0) >= audibility (1) ? 0 : 1) : (a ? 0 : 1);
        const int other = 1 - current;
        const auto& cs = *state[static_cast<size_t> (current)];
        if (cs.info == nullptr)
            return;
        autoDjPlayed.addIfNotAlreadyThere (cs.info->file.getFullPathName());
        const auto& os = *state[static_cast<size_t> (other)];
        // El plato libre, con la siguiente canción
        if (! os.loading && ! dj.player (other).isPlaying()
            && (os.info == nullptr || autoDjPlayed.contains (os.info->file.getFullPathName())))
        {
            if (! loadNextForAutoDj (other) && ! os.loading)
            {
                // No quedan canciones: suena la última hasta el final
                const double left = cs.info->duration - dj.player (current).getPosition();
                if (left < 1.0)
                {
                    autoDj = false;
                    showMessage (u ("Auto DJ: se ha terminado la lista."));
                }
            }
            return;
        }
        if (! ready (other) || dj.player (other).isPlaying())
            return;
        // ¿Toca mezclar? Con tiempo para esperar al compás, la mezcla y un compás de margen antes del final
        const double pos = dj.player (current).getPosition();
        const double end = audioEnd (*cs.info);
        double lead = 10.0;
        if (cs.info->bpm > 0.0)
        {
            const double beats = mixStyle == MixStyle::long32 ? 32.0 : mixStyle == MixStyle::short8 ? 8.0
                               : (mixStyle == MixStyle::bass16 || mixStyle == MixStyle::filter16) ? 16.0 : 0.0;
            lead = (beats + 8.0) * 60.0 / cs.info->bpm;
        }
        if (end - pos <= lead)
            startAutoMix();
    }

    // =====================================================================================
    // Datos guardados de las canciones
    // =====================================================================================
    juce::File DjComponent::cacheFile() const
    {
        return settings.getFile().getSiblingFile ("dj-canciones.xml");
    }

    void DjComponent::loadCache()
    {
        cache.clear();
        auto xml = juce::XmlDocument::parse (cacheFile());
        if (xml == nullptr || ! xml->hasTagName ("DJTRACKS"))
            return;
        for (auto* e : xml->getChildWithTagNameIterator ("TRACK"))
        {
            CachedTrack c;
            c.size = e->getStringAttribute ("size").getLargeIntValue();
            c.modified = e->getStringAttribute ("modified").getLargeIntValue();
            c.bpm = e->getDoubleAttribute ("bpm");
            c.lufs = e->getDoubleAttribute ("lufs", -100.0);
            c.key = e->getStringAttribute ("key");
            c.camelot = e->getStringAttribute ("camelot");
            c.cue = e->getDoubleAttribute ("cue");
            const auto hot = juce::StringArray::fromTokens (e->getStringAttribute ("hot"), " ", {});
            for (int i = 0; i < 4 && i < hot.size(); ++i)
                c.hot[static_cast<size_t> (i)] = hot[i].getDoubleValue();
            // Rejilla: «first period count» (recta) o la lista de pulsos
            const auto grid = juce::StringArray::fromTokens (e->getStringAttribute ("grid"), " ", {});
            if (grid.size() == 3)
            {
                const double first = grid[0].getDoubleValue(), period = grid[1].getDoubleValue();
                const int count = juce::jlimit (0, 100000, grid[2].getIntValue());
                if (period > 0.0)
                    for (int k = 0; k < count; ++k)
                        c.beats.push_back (first + period * k);
            }
            else
                for (const auto& b : juce::StringArray::fromTokens (e->getStringAttribute ("beats"), " ", {}))
                    c.beats.push_back (b.getDoubleValue());
            const auto path = e->getStringAttribute ("path");
            if (path.isNotEmpty())
                cache[path] = std::move (c);
        }
    }

    void DjComponent::saveCache()
    {
        cacheDirty = false;
        juce::XmlElement root ("DJTRACKS");
        for (const auto& [path, c] : cache)
        {
            auto* e = root.createNewChildElement ("TRACK");
            e->setAttribute ("path", path);
            e->setAttribute ("size", juce::String (c.size));
            e->setAttribute ("modified", juce::String (c.modified));
            e->setAttribute ("bpm", c.bpm);
            e->setAttribute ("lufs", c.lufs);
            e->setAttribute ("key", c.key);
            e->setAttribute ("camelot", c.camelot);
            e->setAttribute ("cue", c.cue);
            juce::StringArray hot;
            for (double h : c.hot)
                hot.add (juce::String (h, 4));
            e->setAttribute ("hot", hot.joinIntoString (" "));
            // Rejilla recta (lo normal tras fitBeatGrid): se guarda en tres números
            bool straight = c.beats.size() >= 2;
            const double period = straight ? (c.beats.back() - c.beats.front()) / static_cast<double> (c.beats.size() - 1) : 0.0;
            for (size_t k = 0; straight && k < c.beats.size(); ++k)
                straight = std::abs (c.beats[k] - (c.beats.front() + period * static_cast<double> (k))) < 1e-4;
            if (straight)
                e->setAttribute ("grid", juce::String (c.beats.front(), 6) + " " + juce::String (period, 8) + " " + juce::String (static_cast<int> (c.beats.size())));
            else
            {
                juce::String list;
                for (double b : c.beats)
                    list << juce::String (b, 4) << " ";
                e->setAttribute ("beats", list.trimEnd());
            }
        }
        root.writeTo (cacheFile());     // XmlElement::writeTo escribe en un temporal y sustituye al final
    }

    const DjComponent::CachedTrack* DjComponent::cachedFor (const juce::File& f) const
    {
        const auto it = cache.find (f.getFullPathName());
        if (it == cache.end())
            return nullptr;
        // Si el archivo ha cambiado desde el análisis, no vale
        if (it->second.size != f.getSize() || it->second.modified != f.getLastModificationTime().toMilliseconds())
            return nullptr;
        return &it->second;
    }

    void DjComponent::storeAnalysis (const TrackInfo& info)
    {
        auto& c = cache[info.file.getFullPathName()];
        c.size = info.file.getSize();
        c.modified = info.file.getLastModificationTime().toMilliseconds();
        c.bpm = info.bpm;
        c.beats = info.beats;
        c.key = info.key;
        c.camelot = info.camelot;
        c.lufs = info.lufs;
        cacheDirty = true;
        cacheSaveCountdown = 90;      // unos 3 s
    }

    void DjComponent::storeCues (int deck)
    {
        const auto& st = *state[static_cast<size_t> (deck)];
        if (st.info == nullptr || st.info->analysing)
            return;
        const auto it = cache.find (st.info->file.getFullPathName());
        if (it == cache.end())
            return;
        it->second.cue = st.cuePoint;
        it->second.hot = st.hot;
        cacheDirty = true;
        cacheSaveCountdown = 90;
    }

    void DjComponent::analyseAll()
    {
        int queued = 0;
        for (const auto& f : shown)
        {
            if (cachedFor (f) != nullptr)
                continue;
            startBackgroundAnalysis (f);
            ++queued;
        }
        showMessage (queued == 0 ? u ("Todas las canciones de la lista están analizadas.")
                                 : u ("Analizando ") + juce::String (queued) + u (" canciones en segundo plano..."));
    }

    void DjComponent::startBackgroundAnalysis (const juce::File& f)
    {
        ++pendingAnalyses;
        std::weak_ptr<bool> weak = alive;
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        analysisPool.addJob ([this, weak, f, ffmpeg]
        {
            if (weak.lock() == nullptr)
                return;
            juce::String error;
            auto info = std::make_shared<TrackInfo>();
            info->file = f;
            info->name = f.getFileNameWithoutExtension();
            if (auto track = practice::loadTrack (f, ffmpeg, error, nullptr))
            {
                const auto& audio = track->audio;
                const float* channels[2] = { audio.getReadPointer (0), audio.getReadPointer (std::min (1, audio.getNumChannels() - 1)) };
                dsp::SongAnalysisOptions options;
                options.detail = dsp::ChordDetail::basic;
                const auto result = dsp::analyseSong (channels, audio.getNumChannels(), static_cast<std::size_t> (audio.getNumSamples()),
                                                      track->sampleRate, options, [weak] (double) { return weak.lock() != nullptr; });
                if (result.valid)
                {
                    info->bpm = result.bpm;
                    info->beats = result.beats;
                    fitBeatGrid (info->beats, info->bpm);
                    info->key = juce::String::fromUTF8 (dsp::keyName (result.key.key).c_str());
                    info->camelot = camelot (result.key.key.tonic, result.key.key.minor);
                    info->lufs = result.integratedLufs;
                }
                else
                    info = nullptr;
            }
            else
                info = nullptr;
            juce::MessageManager::callAsync ([this, weak, info]
            {
                if (weak.lock() == nullptr)
                    return;
                --pendingAnalyses;
                if (info != nullptr)
                    storeAnalysis (*info);
                if (pendingAnalyses == 0)
                {
                    showMessage (u ("Análisis terminado."));
                    if (sortBox.getSelectedId() != 1)
                    {
                        sortFiles();
                        refreshBrowser();
                    }
                }
                browser.repaint();
            });
        });
    }

    // =====================================================================================
    // Controladores MIDI
    // =====================================================================================
    juce::File DjComponent::midiMapFile() const
    {
        return settings.getFile().getSiblingFile ("dj-midi.xml");
    }

    void DjComponent::loadMidiMaps()
    {
        midiMaps.clear();
        if (auto xml = juce::XmlDocument::parse (midiMapFile()))
            for (auto* e : xml->getChildWithTagNameIterator ("DJMIDI"))
            {
                auto m = dj::MidiMap::fromXml (*e);
                if (m.deviceName.isNotEmpty())
                    midiMaps[m.deviceName] = std::move (m);
            }
    }

    void DjComponent::saveMidiMaps()
    {
        juce::XmlElement root ("DJMIDIMAPS");
        for (const auto& [name, map] : midiMaps)
            if (! map.bindings().empty())
                root.addChildElement (map.toXml().release());
        root.writeTo (midiMapFile());
        settings.setValue (Keys::controllers, controllerNames.joinIntoString ("\n"));
    }

    dj::MidiMap& DjComponent::mapFor (const juce::String& deviceName)
    {
        auto& m = midiMaps[deviceName];
        m.deviceName = deviceName;
        return m;
    }

    void DjComponent::setControllerDevice (const juce::String& deviceName, bool isController)
    {
        if (deviceName.isEmpty())
            return;
        if (isController)
            controllerNames.addIfNotAlreadyThere (deviceName);
        else
            controllerNames.removeString (deviceName);
        devices.setControllerDevices (controllerNames);
        saveMidiMaps();
    }

    bool DjComponent::isControllerDevice (const juce::String& deviceName) const
    {
        return controllerNames.contains (deviceName);
    }

    juce::String DjComponent::importMixxx (const juce::File& file, const juce::String& deviceName)
    {
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || (! xml->hasTagName ("MixxxControllerPreset") && ! xml->hasTagName ("MixxxMIDIPreset")))
            return u ("Ese archivo no es un mapeo MIDI de Mixxx.");
        int imported = 0, skipped = 0;
        juce::String name;
        auto map = dj::MidiMap::fromMixxx (*xml, &imported, &skipped, &name);
        if (imported == 0)
            return u ("El mapeo no tiene asignaciones directas que se puedan usar (todo va por guiones de Mixxx).");
        const auto target = deviceName.isNotEmpty() ? deviceName : (name.isNotEmpty() ? name : file.getFileNameWithoutExtension());
        map.deviceName = target;
        midiMaps[target] = std::move (map);
        setControllerDevice (target, true);
        if (onMidiChanged)
            onMidiChanged();
        return juce::String (imported) + u (" mandos asignados desde «") + (name.isNotEmpty() ? name : file.getFileName()) + u ("»")
               + (skipped > 0 ? u ("; ") + juce::String (skipped) + u (" no se pueden usar (jog, SHIFT, luces o guiones de Mixxx).") : u ("."));
    }

    void DjComponent::startLearning (dj::Control c, int deck)
    {
        learning = true;
        learnControl = c;
        learnDeck = deck;
    }

    void DjComponent::handleMidi (const juce::uint8* data, int size, const juce::String& deviceName)
    {
        if (data == nullptr || size < 2)
            return;
        const auto name = deviceName.isNotEmpty() ? deviceName : u ("Teclado en pantalla");
        if (learning)
        {
            if (auto b = dj::learnFrom (data, size, learnControl, learnDeck))
            {
                mapFor (name).add (*b);
                learning = false;
                lastLearned = name;
                saveMidiMaps();
                showMessage (u ("Asignado: ") + u (dj::controlName (learnControl)) + u (" → ") + b->describe() + u (" (") + name + ")");
                if (onMidiChanged)
                    onMidiChanged();
            }
            return;
        }
        const auto it = midiMaps.find (name);
        if (it == midiMaps.end())
            return;
        if (const auto action = it->second.translate (data, size))
            handleAction (*action);
    }

    void DjComponent::handleAction (const dj::Action& a)
    {
        using dj::Control;
        const int d = juce::jlimit (0, 1, a.deck);
        auto& deckView = *deckViews[static_cast<size_t> (d)];
        auto& ch = mixer->channels[static_cast<size_t> (d)];
        const bool press = a.pressed;
        // Mandos con el centro en 0 dB: la mitad izquierda baja hasta quitar la banda; la derecha sube hasta +6
        auto eqValue = [] (float v) { return v < 0.5f ? dsp::DjEq::killDb * (1.0 - v / 0.5) : 6.0 * (v - 0.5) / 0.5; };
        auto levelDb = [] (float v) { return v < 0.8f ? -40.0 + 40.0 * v / 0.8 : 6.0 * (v - 0.8) / 0.2; };
        switch (a.control)
        {
            case Control::play:      if (press) togglePlay (d); break;
            case Control::cue:       if (press) cueDown (d); else cueUp (d); break;
            case Control::sync:      if (press) sync (d); break;
            case Control::keyLock:
                if (press)
                {
                    state[static_cast<size_t> (d)]->keyLock = ! state[static_cast<size_t> (d)]->keyLock;
                    applyTempo (d);
                }
                break;
            case Control::pfl:
                if (press)
                {
                    ch.cue.setToggleState (! ch.cue.getToggleState(), juce::dontSendNotification);
                    mixer->applyChannel (d);
                }
                break;
            case Control::load:      if (press) loadSelectedTo (d); break;
            case Control::fader:     ch.fader.setValue (a.value, juce::sendNotificationSync); break;
            case Control::trim:      ch.trim.setValue (a.value < 0.5f ? -24.0 * (1.0 - a.value / 0.5) : 12.0 * (a.value - 0.5) / 0.5, juce::sendNotificationSync); break;
            case Control::eqHigh:    ch.high.setValue (eqValue (a.value), juce::sendNotificationSync); break;
            case Control::eqMid:     ch.mid.setValue (eqValue (a.value), juce::sendNotificationSync); break;
            case Control::eqLow:     ch.low.setValue (eqValue (a.value), juce::sendNotificationSync); break;
            case Control::filter:    ch.filter.setValue (a.value * 2.0 - 1.0, juce::sendNotificationSync); break;
            case Control::pitch:
            {
                // Fader de tempo físico: 0..127 → -alcance..+alcance (más rápido hacia el valor alto)
                const double ratio = 1.0 + (a.value * 2.0 - 1.0) * deckView.rangeValue();
                deckView.setPitchSlider (ratio);
                setPitch (d, ratio);
                break;
            }
            case Control::hotCue1: case Control::hotCue2: case Control::hotCue3: case Control::hotCue4:
                if (press)
                    hotCue (d, static_cast<int> (a.control) - static_cast<int> (Control::hotCue1));
                break;
            case Control::loop1: case Control::loop2: case Control::loop4: case Control::loop8:
                if (press)
                {
                    const double sizes[4] = { 1.0, 2.0, 4.0, 8.0 };
                    const double beats = sizes[static_cast<int> (a.control) - static_cast<int> (Control::loop1)];
                    setBeatLoop (d, std::abs (state[static_cast<size_t> (d)]->loopBeats - beats) < 1e-9 ? 0.0 : beats);
                }
                break;
            case Control::loopHalve:  if (press) scaleLoop (d, 0.5); break;
            case Control::loopDouble: if (press) scaleLoop (d, 2.0); break;
            case Control::fxAmount:   setDeckFxAmount (d, a.value); break;
            case Control::fxSelect:
                if (press)
                    setDeckFx (d, (static_cast<int> (dj.getFx (d)) + 1) % dj::DjEngine::numFxTypes);
                break;
            case Control::loopOff:   if (press) setBeatLoop (d, 0); break;
            case Control::nudgeDown: dj.setNudge (d, press ? 0.96 : 1.0); break;
            case Control::nudgeUp:   dj.setNudge (d, press ? 1.04 : 1.0); break;
            case Control::crossfader: mixer->crossfader.setValue (a.value * 2.0 - 1.0, juce::sendNotificationSync); break;
            case Control::master:    mixer->masterKnob.setValue (levelDb (a.value), juce::sendNotificationSync); break;
            case Control::cueMix:    mixer->cueMix.setValue (a.value, juce::sendNotificationSync); break;
            case Control::cueVolume: mixer->cueVol.setValue (levelDb (a.value), juce::sendNotificationSync); break;
            case Control::record:
                if (press)
                {
                    if (dj.isRecording())
                        stopRecording();
                    else
                        startRecording();
                }
                break;
            case Control::browse:
            {
                const int step = a.relative ? juce::roundToInt (a.value) : (press ? 1 : 0);
                if (step != 0 && ! shown.isEmpty())
                {
                    const int row = juce::jlimit (0, shown.size() - 1, std::max (0, browser.getSelectedRow()) + step);
                    browser.selectRow (row);
                    browser.scrollToEnsureRowIsOnscreen (row);
                }
                break;
            }
            case Control::jog:
            {
                if (! a.relative)
                    break;
                // Hay controladores que mandan 64 ± pasos y otros complemento a dos: se aceptan los dos
                const int raw = juce::roundToInt (a.value);
                const int byte = raw < 0 ? raw + 128 : raw;
                const int steps = (byte >= 32 && byte <= 96) ? byte - 64 : raw;
                constexpr double ticksPerTurn = 256.0;
                if (state[static_cast<size_t> (d)]->scratching)
                    platterScratch (d, steps / ticksPerTurn);
                else
                    platterBend (d, steps / ticksPerTurn * 30.0);     // ~30 mensajes por segundo al girar
                break;
            }
            case Control::jogTouch:  platterTouch (d, press); break;
            case Control::brake:     if (press) startMove (d, Move::brake); break;
            case Control::spinback:  if (press) startMove (d, Move::spinback); break;
            case Control::echoOut:   if (press) startMove (d, Move::echoOut); break;
            case Control::roll:      if (press) startMove (d, Move::roll); break;
            case Control::sweep:     if (press) startMove (d, Move::sweep); break;
            case Control::buildUp:   if (press) startMove (d, Move::buildUp); break;
            case Control::autoMix:   if (press) startAutoMix(); break;
            case Control::count: break;
        }
    }

    double DjComponent::getCrossfaderPosition() const { return mixer->crossfader.getValue(); }
    double DjComponent::getChannelFaderPosition (int deck) const
    {
        return mixer->channels[static_cast<size_t> (juce::jlimit (0, 1, deck))].fader.getValue();
    }

    void DjComponent::openMidiPanel()
    {
        if (midiWindow != nullptr)
        {
            midiWindow->toFront (true);
            return;
        }
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (new MidiPanel (*this));
        options.dialogTitle = u ("Controladores MIDI de la mesa de DJ");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.componentToCentreAround = this;
        if (auto* w = options.create())
        {
            midiWindow = w;
            w->setVisible (true);
            w->enterModalState (false, nullptr, true);
        }
    }

    // =====================================================================================
    void DjComponent::paint (juce::Graphics&) {}

    void DjComponent::resized()
    {
        auto r = getLocalBounds().reduced (16, 10);
        auto browserArea = r.removeFromBottom (r.getHeight() < 600 ? 96 : std::max (130, r.getHeight() * 26 / 100));
        r.removeFromBottom (8);
        const int mixerW = juce::jlimit (210, 300, r.getWidth() / 5);
        const int deckW = (r.getWidth() - mixerW - 16) / 2;
        deckViews[0]->setBounds (r.removeFromLeft (deckW));
        r.removeFromLeft (8);
        mixer->setBounds (r.removeFromLeft (mixerW));
        r.removeFromLeft (8);
        deckViews[1]->setBounds (r);

        auto top = browserArea.removeFromTop (28);
        // Con la ventana estrecha, los avisos van en una línea propia (no deben quedarse sin sitio)
        const bool narrow = top.getWidth() < 1250;
        if (narrow)
        {
            browserArea.removeFromTop (2);
            statusLabel.setBounds (browserArea.removeFromTop (18));
        }
        browserTitle.setBounds (top.removeFromLeft (narrow ? 120 : 220));
        folderButton.setBounds (top.removeFromLeft (narrow ? 80 : 100));
        top.removeFromLeft (6);
        midiButton.setBounds (top.removeFromLeft (narrow ? 60 : 80));
        top.removeFromLeft (6);
        analyseButton.setBounds (top.removeFromLeft (narrow ? 104 : 120));
        top.removeFromLeft (8);
        loadBButton.setBounds (top.removeFromRight (narrow ? 48 : 60));
        top.removeFromRight (4);
        loadAButton.setBounds (top.removeFromRight (narrow ? 48 : 60));
        top.removeFromRight (8);
        if (narrow)
        {
            sortBox.setBounds (top.removeFromRight (juce::jlimit (110, 200, top.getWidth() * 45 / 100)));
            top.removeFromRight (6);
            search.setBounds (top);
        }
        else
        {
            sortBox.setBounds (top.removeFromRight (std::min (210, top.getWidth() / 4)));
            top.removeFromRight (6);
            search.setBounds (top.removeFromRight (std::min (240, top.getWidth() / 2)));
            top.removeFromRight (8);
            statusLabel.setBounds (top);
        }
        browserArea.removeFromTop (4);
        browser.setBounds (browserArea);
    }
}
