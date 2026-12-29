#include "modules/studio/StripPanel.h"

#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <array>
#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
    }

    StripPanel::StripPanel (std::shared_ptr<const studio::ClipData> d, const studio::TrackClip& c, const studio::StripSettings& initial)
        : data (std::move (d)), clip (c)
    {
        const auto set = [this] (Row& row, const char* caption, double low, double high, double step, double value, const char* suffix, const char* tip)
        {
            ui::styleCaption (row.caption, u (caption));
            row.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 92, 24);
            row.slider.setRange (low, high, step);
            row.slider.setTextValueSuffix (suffix);
            row.slider.setValue (value, juce::dontSendNotification);
            row.slider.setTitle (u (caption));
            row.slider.setTooltip (u (tip));
            row.slider.onValueChange = [this] { update(); };
            addAndMakeVisible (row.caption);
            addAndMakeVisible (row.slider);
        };
        set (threshold, "SILENCIO POR DEBAJO DE", -80.0, -10.0, 1.0, initial.thresholdDb, " dB", "Súbelo si quedan trozos con solo ruido de fondo; bájalo si se come notas suaves");
        set (minSilence, "PAUSA MÍNIMA", 20.0, 2000.0, 10.0, initial.minSilence * 1000.0, " ms", "Las pausas más cortas que esto no se cortan");
        set (minSound, "SONIDO MÍNIMO", 0.0, 500.0, 5.0, initial.minSound * 1000.0, " ms", "Los ruidos más cortos que esto se quitan también");
        set (before, "MARGEN ANTES", 0.0, 500.0, 5.0, initial.before * 1000.0, " ms", "Lo que se deja antes de cada sonido, para no perder el ataque");
        set (after, "MARGEN DESPUÉS", 0.0, 2000.0, 5.0, initial.after * 1000.0, " ms", "Lo que se deja después de cada sonido, para que la cola no se corte");
        minSilence.slider.setSkewFactorFromMidPoint (300.0);
        after.slider.setSkewFactorFromMidPoint (200.0);

        result.setFont (ui::makeFont (16.0f, true));
        result.setColour (juce::Label::textColourId, ui::Colours::amber);
        result.setMinimumHorizontalScale (0.7f);
        note.setText (u ("Los trozos se quedan en su sitio de la canción. El audio grabado no se borra: puedes deshacerlo o alargar cada trozo por los bordes."),
                      juce::dontSendNotification);
        note.setFont (ui::makeFont (13.0f));
        note.setColour (juce::Label::textColourId, ui::Colours::textDim);
        apply.setButtonText (u ("Quitar silencios"));
        ui::setPrimary (apply);
        apply.onClick = [this] { if (onApply) onApply (getSettings()); };
        cancel.setButtonText (u ("Cancelar"));
        cancel.onClick = [this] { if (onClose) onClose(); };
        for (auto* component : std::initializer_list<juce::Component*> { &result, &note, &apply, &cancel })
            addAndMakeVisible (*component);
        setSize (760, 470);
        update();
    }

    studio::StripSettings StripPanel::getSettings() const
    {
        studio::StripSettings s;
        s.thresholdDb = threshold.slider.getValue();
        s.minSilence = minSilence.slider.getValue() / 1000.0;
        s.minSound = minSound.slider.getValue() / 1000.0;
        s.before = before.slider.getValue() / 1000.0;
        s.after = after.slider.getValue() / 1000.0;
        return s;
    }

    void StripPanel::update()
    {
        sounds = studio::StudioEngine::findSounds (*data, clip, getSettings());
        std::int64_t kept = 0;
        for (const auto& [from, to] : sounds)
            kept += to - from;
        const auto removed = juce::String (static_cast<double> (clip.length - kept) / data->sampleRate, 1).replaceCharacter ('.', ',');
        const bool changes = ! sounds.empty() && kept < clip.length;
        result.setText (sounds.empty() ? u ("Con este nivel, todo es silencio: bájalo.")
                        : ! changes    ? u ("No hay ningún silencio que quitar.")
                                       : juce::String (static_cast<int> (sounds.size())) + (sounds.size() == 1 ? u (" trozo") : u (" trozos"))
                                             + u (" · se quitan ") + removed + " s",
                        juce::dontSendNotification);
        apply.setEnabled (changes);
        repaint (waveArea);
    }

    void StripPanel::drawWave (juce::Graphics& g) const
    {
        const auto area = waveArea.toFloat().reduced (6.0f);
        const float width = area.getWidth(), middle = area.getCentreY(), half = area.getHeight() * 0.5f;
        const auto xOf = [&] (std::int64_t sample) { return area.getX() + width * static_cast<float> (static_cast<double> (sample) / static_cast<double> (clip.length)); };

        g.setColour (ui::Colours::brass.withAlpha (0.16f));
        for (const auto& [from, to] : sounds)
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (from), area.getY(), std::max (xOf (to), xOf (from) + 1.0f), area.getBottom()));

        const float gain = juce::Decibels::decibelsToGain (clip.gainDb);
        size_t next = 0;
        for (int px = 0; px < static_cast<int> (width); ++px)
        {
            const auto sample = static_cast<std::int64_t> (static_cast<double> (px) / static_cast<double> (width) * static_cast<double> (clip.length));
            const auto last = static_cast<std::int64_t> (static_cast<double> (px + 1) / static_cast<double> (width) * static_cast<double> (clip.length));
            const auto a = static_cast<size_t> ((clip.offset + sample) / studio::ClipData::samplesPerPeak);
            const auto b = std::max (a + 1, static_cast<size_t> ((clip.offset + last) / studio::ClipData::samplesPerPeak));
            float low = 0.0f, high = 0.0f;
            for (size_t i = a; i < b && i < data->peakMin.size(); ++i)
            {
                low = std::min (low, data->peakMin[i]);
                high = std::max (high, data->peakMax[i]);
            }
            while (next < sounds.size() && sounds[next].second <= sample)
                ++next;
            const bool kept = next < sounds.size() && last > sounds[next].first;
            g.setColour (kept ? ui::Colours::amber : ui::Colours::textDim.withAlpha (0.6f));
            const float top = middle - half * std::min (1.0f, high * gain), bottom = middle - half * std::max (-1.0f, low * gain);
            g.fillRect (area.getX() + static_cast<float> (px), top, 1.0f, std::max (1.0f, bottom - top));
        }

        // El nivel elegido, a los dos lados
        const float level = half * juce::Decibels::decibelsToGain (static_cast<float> (threshold.slider.getValue()));
        g.setColour (ui::Colours::verdigris.withAlpha (0.8f));
        g.fillRect (area.getX(), middle - level, width, 1.0f);
        g.fillRect (area.getX(), middle + level, width, 1.0f);
    }

    void StripPanel::paint (juce::Graphics& g)
    {
        ui::drawPageBackground (g, getLocalBounds().toFloat());
        ui::drawRecess (g, waveArea.toFloat(), 8.0f);
        drawWave (g);
    }

    void StripPanel::resized()
    {
        auto area = getLocalBounds().reduced (20, 14);
        waveArea = area.removeFromTop (130);
        area.removeFromTop (8);
        result.setBounds (area.removeFromTop (28));
        area.removeFromTop (6);
        const auto place = [] (juce::Rectangle<int> cell, Row& row)
        {
            row.caption.setBounds (cell.removeFromTop (18));
            row.slider.setBounds (cell.removeFromTop (30));
        };
        place (area.removeFromTop (54), threshold);
        const auto pair = [&] (Row& left, Row& right)
        {
            auto line = area.removeFromTop (54);
            place (line.removeFromLeft (line.getWidth() / 2 - 10), left);
            line.removeFromLeft (20);
            place (line, right);
        };
        pair (minSilence, minSound);
        pair (before, after);
        auto buttons = area.removeFromBottom (34);
        apply.setBounds (buttons.removeFromRight (170));
        buttons.removeFromRight (8);
        cancel.setBounds (buttons.removeFromRight (110));
        area.removeFromBottom (8);
        note.setBounds (area);
    }
}
