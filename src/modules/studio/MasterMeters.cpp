#include "modules/studio/MasterMeters.h"

#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        constexpr float floorDb = -96.0f, topDb = 6.0f;
        constexpr int refreshHz = 30;
        constexpr double balanceRange = 12.0;       // dB hacia cada lado
        constexpr const char* sourceKey = "studio.meters.source";
        constexpr const char* slopeKey = "studio.meters.slope";
        constexpr const char* holdKey = "studio.meters.hold";

        juce::String lufs (double v) { return v <= dsp::LoudnessMeter::silence ? juce::String ("--") : juce::String (v, 1).replaceCharacter ('.', ','); }

        /** Nota más cercana, con la notación del idioma: «La3 +12». */
        juce::String noteAt (double hz)
        {
            const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
            const int note = juce::roundToInt (midi);
            if (note < 0 || note > 127)
                return {};
            static const char* spanish[] = { "Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si" };
            static const char* english[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const int cents = juce::roundToInt ((midi - note) * 100.0);
            return juce::String ((i18n::isEnglish() ? english : spanish)[note % 12]) + juce::String (note / 12 - 1)
                   + (cents == 0 ? juce::String() : (cents > 0 ? " +" : " ") + juce::String (cents));
        }
    }

    MasterMeters::MasterMeters (const studio::StudioEngine& s, juce::PropertiesFile& p) : studio (s), settings (p)
    {
        const auto n = static_cast<size_t> (fftSize);
        left.resize (n);
        right.resize (n);
        windowed.resize (n);
        window.resize (n);
        for (size_t i = 0; i < n; ++i)
            window[i] = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * static_cast<double> (i) / static_cast<double> (n));
        const size_t bins = n / 2 + 1;
        magnitudes.resize (bins);
        fast.assign (bins, floorDb);
        average.assign (bins, floorDb);
        peaks.assign (bins, floorDb);

        source.addItem (u ("Los dos lados"), 1);
        source.addItem (u ("Solo el izquierdo"), 2);
        source.addItem (u ("Solo el derecho"), 3);
        source.addItem (u ("Solo el centro (M)"), 4);
        source.addItem (u ("Solo los lados (S)"), 5);
        source.setTooltip (u ("Qué parte de la señal enseña el espectro"));
        source.setSelectedId (juce::jlimit (1, 5, settings.getIntValue (sourceKey, 1)), juce::dontSendNotification);
        source.onChange = [this] { settings.setValue (sourceKey, source.getSelectedId()); clearPeaks(); };
        slope.addItem (u ("Inclinación: 0 dB/oct"), 1);
        slope.addItem (u ("Inclinación: 3 dB/oct"), 2);
        slope.addItem (u ("Inclinación: 4,5 dB/oct"), 3);
        slope.setTooltip (u ("Compensa que en la música los agudos llevan menos energía: con 4,5 dB por octava, una mezcla equilibrada se ve casi plana"));
        slope.setSelectedId (juce::jlimit (1, 3, settings.getIntValue (slopeKey, 3)), juce::dontSendNotification);
        slope.onChange = [this] { settings.setValue (slopeKey, slope.getSelectedId()); repaint(); };
        hold.setButtonText (u ("Picos"));
        hold.setTooltip (u ("Deja marcado lo más alto que ha llegado cada frecuencia"));
        hold.setToggleState (settings.getBoolValue (holdKey, true), juce::dontSendNotification);
        hold.onClick = [this] { settings.setValue (holdKey, hold.getToggleState()); clearPeaks(); };
        clear.setButtonText (u ("Borrar picos"));
        clear.onClick = [this] { clearPeaks(); };
        for (auto* c : std::initializer_list<juce::Component*> { &source, &slope, &hold, &clear })
        {
            c->setWantsKeyboardFocus (false);
            addAndMakeVisible (*c);
        }
        setWantsKeyboardFocus (true);
        setSize (980, 460);
        startTimerHz (refreshHz);
    }

    void MasterMeters::clearPeaks()
    {
        std::fill (peaks.begin(), peaks.end(), floorDb);
        std::fill (average.begin(), average.end(), floorDb);
        repaint();
    }

    void MasterMeters::timerCallback()
    {
        if (! isShowing())
            return;
        // Sin audio nuevo (dispositivo parado) se deja caer hasta el fondo y después no se redibuja más
        const auto position = studio.getMasterTap().position();
        idleTicks = position == lastPosition ? idleTicks + 1 : 0;
        lastPosition = position;
        if (idleTicks > refreshHz * 4)
            return;
        readAudio();
        renderScope();
        repaint();
    }

    void MasterMeters::readAudio()
    {
        if (idleTicks == 0)
            studio.getMasterTap().read (left.data(), right.data(), fftSize);
        else
        {
            std::fill (left.begin(), left.end(), 0.0f);
            std::fill (right.begin(), right.end(), 0.0f);
        }
        const auto analyse = [this] (float gainLeft, float gainRight, std::vector<double>& power, double share)
        {
            for (size_t i = 0; i < windowed.size(); ++i)
                windowed[i] = static_cast<double> (left[i] * gainLeft + right[i] * gainRight) * window[i];
            fft.magnitudes (windowed, magnitudes);
            // Un seno a fondo de escala marca 0 dB (la ventana de Hann quita la mitad)
            const double norm = 2.0 / (0.5 * fftSize);
            for (size_t b = 0; b < magnitudes.size(); ++b)
                power[b] += share * magnitudes[b] * magnitudes[b] * norm * norm;
        };
        std::vector<double> power (magnitudes.size(), 0.0);
        switch (source.getSelectedId())
        {
            case 2:  analyse (1.0f, 0.0f, power, 1.0); break;
            case 3:  analyse (0.0f, 1.0f, power, 1.0); break;
            case 4:  analyse (0.5f, 0.5f, power, 1.0); break;
            case 5:  analyse (0.5f, -0.5f, power, 1.0); break;
            default: analyse (1.0f, 0.0f, power, 0.5); analyse (0.0f, 1.0f, power, 0.5); break;      // media de potencia: nada se cancela
        }
        const bool sounding = std::any_of (power.begin(), power.end(), [] (double p) { return p > 1.0e-9; });
        for (size_t b = 0; b < power.size(); ++b)
        {
            const auto db = static_cast<float> (std::max (static_cast<double> (floorDb), 10.0 * std::log10 (power[b] + 1.0e-12)));
            fast[b] = db > fast[b] ? db : fast[b] + (db - fast[b]) * 0.22f;       // sube al momento, baja suave
            if (sounding)
                average[b] += (db - average[b]) * 0.03f;                          // unos dos segundos
            peaks[b] = std::max (peaks[b], fast[b]);
        }

        double energyLeft = 0.0, energyRight = 0.0;
        for (size_t i = left.size() / 2; i < left.size(); ++i)
        {
            energyLeft += static_cast<double> (left[i]) * left[i];
            energyRight += static_cast<double> (right[i]) * right[i];
        }
        const double l = std::sqrt (energyLeft), r = std::sqrt (energyRight);
        const double now = l > 1.0e-3 || r > 1.0e-3 ? std::clamp (20.0 * std::log10 ((r + 1.0e-6) / (l + 1.0e-6)), -balanceRange, balanceRange) : 0.0;
        balance += (now - balance) * 0.12;

        // Vectorscopio: girado 45°, para que el mono sea una línea vertical
        scope.clear();
        const float turn = juce::MathConstants<float>::sqrt2 * 0.5f;
        for (size_t i = left.size() - static_cast<size_t> (scopeSamples); i < left.size(); ++i)
            scope.push_back ({ (right[i] - left[i]) * turn, (left[i] + right[i]) * turn });
    }

    void MasterMeters::renderScope()
    {
        if (scopeArea.isEmpty())
            return;
        const int size = std::min (scopeArea.getWidth(), scopeArea.getHeight());
        if (scopeImage.getWidth() != size)
            scopeImage = juce::Image (juce::Image::ARGB, std::max (1, size), std::max (1, size), true);
        // Estela: lo anterior se apaga poco a poco
        scopeImage.multiplyAllAlphas (0.72f);
        juce::Graphics g (scopeImage);
        g.setColour (ui::Colours::amber.withAlpha (0.55f));
        const float half = static_cast<float> (size) * 0.5f, reach = half - 4.0f;
        for (const auto& p : scope)
        {
            const float distance = p.getDistanceFromOrigin();
            if (distance < 1.0e-5f)
                continue;
            // Raíz cuadrada: las partes flojas también se ven
            const float scale = std::min (1.0f, std::sqrt (distance)) / distance * reach;
            g.fillRect (half + p.x * scale - 0.6f, half - p.y * scale - 0.6f, 1.2f, 1.2f);
        }
    }

    // =====================================================================================
    float MasterMeters::xForFreq (double hz) const
    {
        const auto a = spectrumArea.toFloat();
        return a.getX() + static_cast<float> (std::log (hz / minFreq) / std::log (maxFreq / minFreq)) * a.getWidth();
    }

    double MasterMeters::freqForX (float x) const
    {
        const auto a = spectrumArea.toFloat();
        return minFreq * std::pow (maxFreq / minFreq, static_cast<double> ((x - a.getX()) / a.getWidth()));
    }

    float MasterMeters::yForDb (double db) const
    {
        const auto a = spectrumArea.toFloat();
        return juce::jmap (static_cast<float> (juce::jlimit (static_cast<double> (floorDb), static_cast<double> (topDb), db)), topDb, floorDb, a.getY(), a.getBottom());
    }

    float MasterMeters::levelBetween (const std::vector<float>& db, double from, double to, double sampleRate) const
    {
        const double binsPerHz = fftSize / sampleRate;
        const double a = from * binsPerHz, b = to * binsPerHz;
        const auto last = static_cast<double> (db.size() - 1);
        const auto first = static_cast<size_t> (std::clamp (std::ceil (a), 0.0, last)), end = static_cast<size_t> (std::clamp (std::floor (b), 0.0, last));
        if (first <= end && b - a >= 1.0)
        {
            float most = floorDb;
            for (size_t i = first; i <= end; ++i)
                most = std::max (most, db[i]);
            return most;
        }
        const double middle = std::clamp ((a + b) * 0.5, 0.0, last - 1.0);
        const auto i = static_cast<size_t> (middle);
        return db[i] + (db[i + 1] - db[i]) * static_cast<float> (middle - static_cast<double> (i));
    }

    void MasterMeters::paint (juce::Graphics& g)
    {
        ui::drawPageBackground (g, getLocalBounds().toFloat());
        paintSpectrum (g);
        paintScope (g);
        paintReadings (g);
    }

    void MasterMeters::paintSpectrum (juce::Graphics& g)
    {
        const auto area = spectrumArea.toFloat();
        ui::drawRecess (g, area.expanded (4.0f), 8.0f);
        g.setFont (ui::makeFont (11.0f));
        for (const int db : { 0, -12, -24, -36, -48, -60, -72, -84 })
        {
            const float y = yForDb (db);
            g.setColour (ui::Colours::outline.withAlpha (db == 0 ? 0.9f : 0.5f));
            g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
            g.setColour (ui::Colours::textDim);
            g.drawText (juce::String (db), juce::Rectangle<float> (area.getX() - 34.0f, y - 7.0f, 28.0f, 14.0f), juce::Justification::centredRight);
        }
        for (const auto& [hz, label] : { std::pair { 20.0, "20" }, { 50.0, "50" }, { 100.0, "100" }, { 200.0, "200" }, { 500.0, "500" }, { 1000.0, "1k" },
                                         { 2000.0, "2k" }, { 5000.0, "5k" }, { 10000.0, "10k" }, { 20000.0, "20k" } })
        {
            const float x = xForFreq (hz);
            g.setColour (ui::Colours::outline.withAlpha (0.5f));
            g.fillRect (x, area.getY(), 1.0f, area.getHeight());
            g.setColour (ui::Colours::textDim);
            g.drawText (label, juce::Rectangle<float> (x - 20.0f, area.getBottom() + 5.0f, 40.0f, 14.0f), juce::Justification::centred);
        }

        const double sr = studio.getSampleRate() > 0.0 ? studio.getSampleRate() : 48000.0;
        const double tilt = slope.getSelectedId() == 1 ? 0.0 : slope.getSelectedId() == 2 ? 3.0 : 4.5;
        const auto curve = [&] (const std::vector<float>& db)
        {
            juce::Path path;
            constexpr float step = 2.0f;
            for (float x = area.getX(); x <= area.getRight(); x += step)
            {
                const double hz = freqForX (x);
                const float raw = levelBetween (db, freqForX (x - step * 0.5f), freqForX (x + step * 0.5f), sr);
                // La inclinación gira alrededor de 1 kHz. En el fondo no se aplica: el silencio se ve plano
                const float y = yForDb (raw <= floorDb + 0.5f || hz > sr * 0.5 ? static_cast<double> (floorDb) : raw + tilt * std::log2 (hz / 1000.0));
                if (x <= area.getX())          // (Path::isEmpty() no cuenta un punto de partida solo)
                    path.startNewSubPath (x, y);
                else
                    path.lineTo (x, y);
            }
            return path;
        };
        g.saveState();
        g.reduceClipRegion (spectrumArea);
        auto now = curve (fast);
        auto filled = now;
        filled.lineTo (area.getRight(), area.getBottom());
        filled.lineTo (area.getX(), area.getBottom());
        filled.closeSubPath();
        g.setGradientFill ({ ui::Colours::amber.withAlpha (0.45f), 0.0f, area.getY(), ui::Colours::amber.withAlpha (0.08f), 0.0f, area.getBottom(), false });
        g.fillPath (filled);
        g.setColour (ui::Colours::amber.withAlpha (0.9f));
        g.strokePath (now, juce::PathStrokeType (1.2f));
        g.setColour (ui::Colours::verdigris);
        g.strokePath (curve (average), juce::PathStrokeType (1.8f));
        if (hold.getToggleState())
        {
            g.setColour (ui::Colours::text.withAlpha (0.45f));
            g.strokePath (curve (peaks), juce::PathStrokeType (1.0f));
        }
        g.restoreState();

        // Qué es cada línea
        auto legend = area.reduced (10.0f, 6.0f).removeFromTop (16.0f);
        g.setFont (ui::makeFont (12.0f));
        const auto entry = [&] (const juce::String& text, juce::Colour colour)
        {
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 28.0f;
            auto item = legend.removeFromLeft (w);
            g.setColour (colour);
            g.fillRect (item.removeFromLeft (12.0f).withSizeKeepingCentre (12.0f, 2.5f));
            g.setColour (ui::Colours::text);
            g.drawText (text, item.withTrimmedLeft (5.0f), juce::Justification::centredLeft);
        };
        entry (u ("Ahora"), ui::Colours::amber);
        entry (u ("Media"), ui::Colours::verdigris);
        if (hold.getToggleState())
            entry (u ("Picos"), ui::Colours::text.withAlpha (0.6f));

        if (area.contains (mouse))
        {
            const double hz = freqForX (mouse.x);
            g.setColour (ui::Colours::text.withAlpha (0.35f));
            g.fillRect (mouse.x, area.getY(), 1.0f, area.getHeight());
            const auto text = (hz < 1000.0 ? juce::String (hz, 0) + " Hz" : juce::String (hz / 1000.0, 2).replaceCharacter ('.', ',') + " kHz")
                              + juce::String::fromUTF8 (" · ") + noteAt (hz) + juce::String::fromUTF8 (" · ")
                              + juce::String (levelBetween (fast, hz * 0.99, hz * 1.01, sr), 1).replaceCharacter ('.', ',') + " dB";
            g.setFont (ui::makeFont (13.0f, true));
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 14.0f;
            const auto box = juce::Rectangle<float> (std::clamp (mouse.x + 8.0f, area.getX(), area.getRight() - w), area.getY() + 26.0f, w, 20.0f);
            g.setColour (ui::Colours::panelRaised);
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (ui::Colours::text);
            g.drawText (text, box, juce::Justification::centred);
        }
    }

    void MasterMeters::paintScope (juce::Graphics& g)
    {
        const auto area = scopeArea.toFloat();
        ui::drawRecess (g, area.expanded (4.0f), 8.0f);
        const auto c = area.getCentre();
        const float r = std::min (area.getWidth(), area.getHeight()) * 0.5f - 4.0f, d = r * juce::MathConstants<float>::sqrt2 * 0.5f;
        g.setColour (ui::Colours::outline.withAlpha (0.8f));
        g.drawEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c), 1.0f);
        g.drawLine (c.x, c.y - r, c.x, c.y + r);
        g.drawLine (c.x - r, c.y, c.x + r, c.y);
        g.drawLine (c.x - d, c.y - d, c.x + d, c.y + d);
        g.drawLine (c.x - d, c.y + d, c.x + d, c.y - d);
        if (scopeImage.isValid())
            g.drawImageAt (scopeImage, juce::roundToInt (c.x) - scopeImage.getWidth() / 2, juce::roundToInt (c.y) - scopeImage.getHeight() / 2);
        g.setFont (ui::makeFont (12.0f, true));
        g.setColour (ui::Colours::textDim);
        g.drawText (juce::String::fromUTF8 (i18n::trc ("canal", "I")), juce::Rectangle<float> (18.0f, 14.0f).withCentre ({ c.x - d - 9.0f, c.y - d - 7.0f }), juce::Justification::centred);
        g.drawText (juce::String::fromUTF8 (i18n::trc ("canal", "D")), juce::Rectangle<float> (18.0f, 14.0f).withCentre ({ c.x + d + 9.0f, c.y - d - 7.0f }), juce::Justification::centred);
    }

    void MasterMeters::paintReadings (juce::Graphics& g)
    {
        auto area = readingsArea.toFloat();
        const auto bar = [&] (const juce::String& name, const juce::String& leftText, const juce::String& rightText, double value, juce::Colour colour)
        {
            auto row = area.removeFromTop (34.0f);
            g.setFont (ui::makeFont (12.0f));
            g.setColour (ui::Colours::textDim);
            auto text = row.removeFromTop (15.0f);
            g.drawText (leftText, text, juce::Justification::centredLeft);
            g.drawText (rightText, text, juce::Justification::centredRight);
            g.setColour (ui::Colours::text);
            g.drawText (name, text, juce::Justification::centred);
            const auto track = row.removeFromTop (10.0f).withSizeKeepingCentre (row.getWidth(), 5.0f);
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (track, 2.5f);
            g.setColour (ui::Colours::outline);
            g.fillRect (track.getCentreX() - 0.5f, track.getY() - 2.0f, 1.0f, 9.0f);
            g.setColour (colour);
            g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ juce::jmap (static_cast<float> (std::clamp (value, -1.0, 1.0)), -1.0f, 1.0f, track.getX() + 5.0f, track.getRight() - 5.0f), track.getCentreY() }));
        };
        const double phase = idleTicks == 0 ? studio.getCorrelation() : 1.0;
        bar (u ("Fase") + " " + juce::String (phase, 2).replaceCharacter ('.', ','), "-1", "+1", phase, phase < 0.0 ? ui::Colours::bad : phase < 0.3 ? ui::Colours::warning : ui::Colours::good);
        const auto side = std::abs (balance) < 0.05 ? juce::String() : juce::String (" ") + juce::String::fromUTF8 (i18n::trc ("canal", balance < 0.0 ? "I" : "D"))
                                                                          + " +" + juce::String (std::abs (balance), 1).replaceCharacter ('.', ',') + " dB";
        bar (u ("Balance") + side, juce::String::fromUTF8 (i18n::trc ("canal", "I")), juce::String::fromUTF8 (i18n::trc ("canal", "D")), balance / balanceRange, ui::Colours::amber);
        const auto loud = studio.getLoudness();
        const std::pair<juce::String, juce::String> rows[] {
            { u ("Ahora mismo (0,4 s)"), lufs (loud.momentary) + " LUFS" },
            { u ("Últimos 3 segundos"), lufs (loud.shortTerm) + " LUFS" },
            { u ("Media de la canción"), lufs (loud.integrated) + " LUFS" },
            { u ("Pico real"), lufs (loud.truePeak) + " dB" },
        };
        for (const auto& [name, value] : rows)
        {
            auto row = area.removeFromTop (18.0f);
            g.setFont (ui::makeFont (12.5f));
            g.setColour (ui::Colours::textDim);
            g.drawText (name, row, juce::Justification::centredLeft);
            g.setFont (ui::displayFont (14.0f));
            g.setColour (&value == &rows[3].second && loud.truePeak > -0.1 ? ui::Colours::bad : ui::Colours::amber);
            g.drawText (value, row, juce::Justification::centredRight);
        }
    }

    void MasterMeters::resized()
    {
        auto area = getLocalBounds().reduced (14, 12);
        auto top = area.removeFromTop (28);
        source.setBounds (top.removeFromLeft (190).reduced (2, 0));
        slope.setBounds (top.removeFromLeft (210).reduced (2, 0));
        top.removeFromLeft (8);
        hold.setBounds (top.removeFromLeft (90));
        clear.setBounds (top.removeFromLeft (120).reduced (2, 0));
        area.removeFromTop (12);
        auto side = area.removeFromRight (std::clamp (area.getWidth() / 4, 220, 340));
        readingsArea = side.removeFromBottom (146).reduced (4, 0);
        side.removeFromBottom (12);
        const int size = std::min (side.getWidth(), side.getHeight()) - 8;
        scopeArea = side.withSizeKeepingCentre (size, size);
        area.removeFromRight (18);
        spectrumArea = area.withTrimmedLeft (38).withTrimmedBottom (24).reduced (0, 4);
        repaint();
    }

    void MasterMeters::mouseMove (const juce::MouseEvent& e)
    {
        mouse = e.position;
        repaint();
    }

    void MasterMeters::mouseExit (const juce::MouseEvent&)
    {
        mouse = { -1.0f, -1.0f };
        repaint();
    }
}
