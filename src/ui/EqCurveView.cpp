#include "ui/EqCurveView.h"

#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"

#include <cmath>

namespace amt::ui
{
    namespace
    {
        using Eq = dsp::fx::ParametricEq;
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
    }

    EqCurveView::EqCurveView (dsp::fx::ParametricEq& e) : eq (e)
    {
        handles = {
            { Eq::hpFreq,   -1,           -1,      "Paso altos",  juce::Colour (0xff9e917c) },
            { Eq::lowFreq,  Eq::lowGain,  -1,      "Graves",      juce::Colour (0xffc0703f) },
            { Eq::b1Freq,   Eq::b1Gain,   Eq::b1Q, "Banda 1",     juce::Colour (0xffffb54a) },
            { Eq::b2Freq,   Eq::b2Gain,   Eq::b2Q, "Banda 2",     juce::Colour (0xff62c98e) },
            { Eq::b3Freq,   Eq::b3Gain,   Eq::b3Q, "Banda 3",     juce::Colour (0xff4fb3a2) },
            { Eq::b4Freq,   Eq::b4Gain,   Eq::b4Q, "Banda 4",     juce::Colour (0xff6fa8dc) },
            { Eq::highFreq, Eq::highGain, -1,      "Agudos",      juce::Colour (0xffb98ee0) },
            { Eq::lpFreq,   -1,           -1,      "Paso bajos",  juce::Colour (0xff9e917c) },
        };
        magnitudes.resize (static_cast<size_t> (fftSize / 2 + 1));
        spectrumDb.assign (static_cast<size_t> (fftSize / 2 + 1), -120.0f);
        setWantsKeyboardFocus (false);
        startTimerHz (30);
    }

    EqCurveView::~EqCurveView()
    {
        stopTimer();
    }

    juce::Rectangle<float> EqCurveView::plotArea() const
    {
        return getLocalBounds().toFloat().reduced (40.0f, 14.0f).withTrimmedBottom (14.0f);
    }

    float EqCurveView::xForFreq (double hz) const
    {
        const auto a = plotArea();
        const double t = std::log (std::clamp (hz, minFreq, maxFreq) / minFreq) / std::log (maxFreq / minFreq);
        return a.getX() + static_cast<float> (t) * a.getWidth();
    }

    double EqCurveView::freqForX (float x) const
    {
        const auto a = plotArea();
        const double t = std::clamp ((x - a.getX()) / a.getWidth(), 0.0f, 1.0f);
        return minFreq * std::pow (maxFreq / minFreq, t);
    }

    float EqCurveView::yForDb (double db) const
    {
        const auto a = plotArea();
        return a.getCentreY() - static_cast<float> (db / rangeDb) * a.getHeight() * 0.5f;
    }

    double EqCurveView::dbForY (float y) const
    {
        const auto a = plotArea();
        return (a.getCentreY() - y) / (a.getHeight() * 0.5f) * rangeDb;
    }

    juce::Point<float> EqCurveView::handlePosition (const Handle& h) const
    {
        const double gain = h.gainParam >= 0 ? eq.getParam (h.gainParam) : 0.0;
        return { xForFreq (eq.getParam (h.freqParam)), yForDb (gain) };
    }

    int EqCurveView::handleAt (juce::Point<float> p) const
    {
        int best = -1;
        float bestDistance = 12.0f;
        for (size_t i = 0; i < handles.size(); ++i)
        {
            const auto& h = handles[i];
            // Los pasos altos y bajos solo cuentan si están encendidos
            if ((h.freqParam == Eq::hpFreq && eq.getParam (Eq::hpSlope) < 0.5f) || (h.freqParam == Eq::lpFreq && eq.getParam (Eq::lpSlope) < 0.5f))
                continue;
            const float d = handlePosition (h).getDistanceFrom (p);
            if (d < bestDistance)
            {
                bestDistance = d;
                best = static_cast<int> (i);
            }
        }
        return best;
    }

    void EqCurveView::setParam (int index, float value)
    {
        const auto& info = eq.descriptor().params[static_cast<size_t> (index)];
        value = std::clamp (value, info.min, info.max);
        if (setValue)
            setValue (index, value);
        else
            eq.setParam (index, value);
        if (onParamChanged)
            onParamChanged (index);
        repaint();
    }

    void EqCurveView::mouseDown (const juce::MouseEvent& e)
    {
        dragging = handleAt (e.position);
    }

    void EqCurveView::mouseDrag (const juce::MouseEvent& e)
    {
        if (dragging < 0)
            return;
        const auto& h = handles[static_cast<size_t> (dragging)];
        setParam (h.freqParam, static_cast<float> (freqForX (e.position.x)));
        if (h.gainParam >= 0)
            setParam (h.gainParam, static_cast<float> (std::round (dbForY (e.position.y) * 10.0) / 10.0));
    }

    void EqCurveView::mouseUp (const juce::MouseEvent&)
    {
        if (dragging >= 0 && onGestureEnd)
            onGestureEnd();
        dragging = -1;
    }

    void EqCurveView::mouseMove (const juce::MouseEvent& e)
    {
        const int h = handleAt (e.position);
        if (h != hovered)
        {
            hovered = h;
            setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void EqCurveView::mouseDoubleClick (const juce::MouseEvent& e)
    {
        const int i = handleAt (e.position);
        if (i >= 0 && handles[static_cast<size_t> (i)].gainParam >= 0)
            setParam (handles[static_cast<size_t> (i)].gainParam, 0.0f);
    }

    void EqCurveView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
    {
        const int i = handleAt (e.position);
        if (i < 0 || handles[static_cast<size_t> (i)].qParam < 0)
            return;
        const int q = handles[static_cast<size_t> (i)].qParam;
        setParam (q, eq.getParam (q) * std::pow (1.25f, wheel.deltaY > 0.0f ? 1.0f : -1.0f));
    }

    void EqCurveView::timerCallback()
    {
        computeSpectrum();
        repaint();
    }

    void EqCurveView::computeSpectrum()
    {
        eq.readAnalyser (samples.data(), fftSize);
        double energy = 0.0;
        for (int i = 0; i < fftSize; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (fftSize - 1));
            windowed[static_cast<size_t> (i)] = samples[static_cast<size_t> (i)] * w;
            energy += std::abs (samples[static_cast<size_t> (i)]);
        }
        hasSpectrum = energy > 1.0e-6;
        fft.magnitudes (windowed, magnitudes);
        // dBFS de un seno a fondo de escala ≈ 0 (ventana de Hann: ganancia 0,5)
        const double norm = 2.0 / (0.5 * fftSize);
        for (size_t b = 0; b < magnitudes.size(); ++b)
        {
            const auto db = static_cast<float> (20.0 * std::log10 (std::max (magnitudes[b] * norm, 1.0e-7)));
            auto& s = spectrumDb[b];
            s = db > s ? db : s + (db - s) * 0.25f;       // sube al momento, baja suave
        }
    }

    const juce::Path& EqCurveView::responseCurve (juce::Rectangle<float> area, double sr)
    {
        const auto values = eq.currentValues();
        if (! curvePath.isEmpty() && values == curveValues && area == curveArea && sr == curveRate)
            return curvePath;
        curveValues = values;
        curveArea = area;
        curveRate = sr;

        std::vector<double> xs, hz, db;
        for (float x = area.getX(); x <= area.getRight(); x += 1.5f)
        {
            xs.push_back (x);
            hz.push_back (freqForX (x));
        }
        db.resize (hz.size());
        dsp::fx::ParametricEq::responseDb (values, sr, hz.data(), db.data(), static_cast<int> (hz.size()));
        curvePath.clear();
        for (size_t i = 0; i < xs.size(); ++i)
        {
            const float y = std::clamp (yForDb (db[i]), area.getY() - 2.0f, area.getBottom() + 2.0f);
            if (i == 0)
                curvePath.startNewSubPath (static_cast<float> (xs[i]), y);
            else
                curvePath.lineTo (static_cast<float> (xs[i]), y);
        }
        return curvePath;
    }

    void EqCurveView::paint (juce::Graphics& g)
    {
        const auto area = plotArea();
        g.setColour (Colours::recess);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);

        // Rejilla
        g.setFont (makeFont (11.0f));
        for (const double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
        {
            const float x = xForFreq (f);
            g.setColour (Colours::outline.withAlpha (0.8f));
            g.drawVerticalLine (juce::roundToInt (x), area.getY(), area.getBottom());
            g.setColour (Colours::textDim);
            const auto label = f >= 1000.0 ? juce::String (f / 1000.0, 0) + "k" : juce::String (static_cast<int> (f));
            g.drawText (label, juce::Rectangle<float> (x - 20.0f, area.getBottom() + 1.0f, 40.0f, 14.0f), juce::Justification::centred);
        }
        for (int db = -24; db <= 24; db += 6)
        {
            const float y = yForDb (db);
            g.setColour (db == 0 ? Colours::brassDark : Colours::outline.withAlpha (0.6f));
            g.drawHorizontalLine (juce::roundToInt (y), area.getX(), area.getRight());
            g.setColour (Colours::textDim);
            g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (0.0f, y - 7.0f, area.getX() - 6.0f, 14.0f),
                        juce::Justification::centredRight);
        }

        // Espectro de lo que sale (de -90 a 0 dBFS en todo el alto)
        const double sr = eq.getSampleRate();
        if (hasSpectrum && sr > 0.0)
        {
            juce::Path spectrum;
            bool started = false;
            for (float x = area.getX(); x <= area.getRight(); x += 2.0f)
            {
                // Pico de todos los bins que caen en estos 2 px (en agudos son muchos)
                const auto lastBin = static_cast<double> (spectrumDb.size() - 1);
                const auto from = static_cast<size_t> (std::clamp (freqForX (x) / sr * fftSize, 1.0, lastBin));
                const auto to = static_cast<size_t> (std::clamp (freqForX (x + 2.0f) / sr * fftSize, 1.0, lastBin));
                float peak = spectrumDb[from];
                for (auto b = from + 1; b < to; ++b)
                    peak = std::max (peak, spectrumDb[b]);
                const float db = std::clamp (peak, -90.0f, 0.0f);
                const float y = area.getBottom() - (db + 90.0f) / 90.0f * area.getHeight();
                if (! started) { spectrum.startNewSubPath (x, area.getBottom()); started = true; }
                spectrum.lineTo (x, y);
            }
            spectrum.lineTo (area.getRight(), area.getBottom());
            spectrum.closeSubPath();
            g.setColour (Colours::verdigris.withAlpha (0.18f));
            g.fillPath (spectrum);
        }

        // Curva del ecualizador
        g.setColour (Colours::amber);
        g.strokePath (responseCurve (area, sr > 0.0 ? sr : 48000.0), juce::PathStrokeType (2.0f));

        // Puntos de las bandas
        for (size_t i = 0; i < handles.size(); ++i)
        {
            const auto& h = handles[i];
            const bool off = (h.freqParam == Eq::hpFreq && eq.getParam (Eq::hpSlope) < 0.5f)
                          || (h.freqParam == Eq::lpFreq && eq.getParam (Eq::lpSlope) < 0.5f);
            const auto p = handlePosition (h);
            const float radius = static_cast<int> (i) == hovered || static_cast<int> (i) == dragging ? 8.0f : 6.0f;
            g.setColour (h.colour.withAlpha (off ? 0.25f : 1.0f));
            g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (p));
            g.setColour (Colours::background);
            g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (p), 1.5f);
        }

        // Valores de la banda bajo el ratón
        const int shown = dragging >= 0 ? dragging : hovered;
        if (shown >= 0)
        {
            const auto& h = handles[static_cast<size_t> (shown)];
            const double hz = eq.getParam (h.freqParam);
            juce::String text = u (h.name) + "  " + (hz >= 1000.0 ? juce::String (hz / 1000.0, 2) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz");
            if (h.gainParam >= 0)
                text << "  " << juce::String (eq.getParam (h.gainParam), 1) << " dB";
            if (h.qParam >= 0)
                text << "  Q " << juce::String (eq.getParam (h.qParam), 2);
            g.setColour (Colours::text);
            g.setFont (makeFont (13.0f, true));
            g.drawText (text, area.reduced (8.0f).removeFromTop (18.0f), juce::Justification::topRight);
        }
        else
        {
            g.setColour (Colours::textDim);
            g.setFont (makeFont (12.0f));
            g.drawText (u ("Arrastra los puntos · rueda: Q · doble clic: a cero"), area.reduced (8.0f).removeFromTop (18.0f),
                        juce::Justification::topRight);
        }
    }
}
