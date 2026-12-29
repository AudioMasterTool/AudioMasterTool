#include "modules/studio/StretchPanel.h"

#include "i18n/I18n.h"
#include "studio/ClipStretch.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String number (double v, int decimals) { return juce::String (v, decimals).replaceCharacter ('.', ','); }

        double rateOf (const studio::StudioEngine& s) { return s.getSampleRate() > 0.0 ? s.getSampleRate() : 48000.0; }
    }

    StretchPanel::StretchPanel (const studio::StudioEngine& s, const studio::TrackClip& clip)
        : studio (s), start (static_cast<double> (clip.start) / rateOf (s)), seconds (static_cast<double> (clip.length) / rateOf (s)),
          songBpm (s.getTempoMap().bpmAtSeconds (start))
    {
        ui::styleCaption (modeCaption, u ("DURACIÓN"));
        ui::styleCaption (semitonesCaption, u ("TONO (SEMITONOS)"));
        ui::styleCaption (centsCaption, u ("AJUSTE FINO (CENTS)"));
        ui::styleCaption (valueCaption, juce::String());
        mode.addItem (u ("En porcentaje de la de ahora"), percent);
        mode.addItem (u ("Que ocupe unos compases"), bars);
        mode.addItem (u ("Del tempo de la grabación al de la canción"), tempo);
        mode.setSelectedId (percent, juce::dontSendNotification);
        mode.onChange = [this] { modeChanged(); };
        value.onValueChange = [this] { update(); };
        semitones.setRange (-12.0, 12.0, 1.0);
        semitones.setDoubleClickReturnValue (true, 0.0);
        semitones.onValueChange = [this] { update(); };
        cents.setRange (-50.0, 50.0, 1.0);
        cents.setDoubleClickReturnValue (true, 0.0);
        cents.onValueChange = [this] { update(); };
        for (auto* slider : { &value, &semitones, &cents })
        {
            slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 104, 26);
            slider->textFromValueFunction = [slider] (double v)
            {
                auto text = juce::String (v, slider->getNumDecimalPlacesToDisplay());
                if (text.containsChar ('.'))
                    text = text.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
                return text.replaceCharacter ('.', ',') + slider->getTextValueSuffix();
            };
            slider->valueFromTextFunction = [] (const juce::String& text) { return text.replaceCharacter (',', '.').retainCharacters ("0123456789.-").getDoubleValue(); };
        }
        result.setFont (ui::makeFont (16.0f, true));
        result.setColour (juce::Label::textColourId, ui::Colours::amber);
        result.setMinimumHorizontalScale (0.75f);
        note.setText (u ("El tono no cambia al estirar, ni la duración al transponer. Hasta un 10 % o 2-3 semitonos apenas se nota; más, depende del sonido. "
                         "Para volver atrás, usa Deshacer: estirar otra vez parte de lo ya estirado."), juce::dontSendNotification);
        note.setFont (ui::makeFont (13.0f));
        note.setColour (juce::Label::textColourId, ui::Colours::textDim);
        note.setJustificationType (juce::Justification::topLeft);
        apply.setButtonText (u ("Aplicar"));
        ui::setPrimary (apply);
        apply.onClick = [this] { if (onApply) onApply (getRatio(), getSemitones()); };
        cancel.setButtonText (u ("Cancelar"));
        cancel.onClick = [this] { if (onClose) onClose(); };
        for (auto* c : std::initializer_list<juce::Component*> { &modeCaption, &mode, &valueCaption, &value, &semitonesCaption, &semitones,
                                                                  &centsCaption, &cents, &result, &note, &apply, &cancel })
            addAndMakeVisible (*c);
        modeChanged();
        setSize (540, 372);
    }

    double StretchPanel::barsFor (double length) const
    {
        const auto& map = studio.getTempoMap();
        return map.fractionalBar (map.beatAtSeconds (start + length)) - map.fractionalBar (map.beatAtSeconds (start));
    }

    double StretchPanel::secondsForBars (double count) const
    {
        const auto& map = studio.getTempoMap();
        return map.secondsAtBeat (map.beatOfFractionalBar (map.fractionalBar (map.beatAtSeconds (start)) + count)) - start;
    }

    double StretchPanel::getRatio() const
    {
        const double v = value.getValue();
        switch (mode.getSelectedId())
        {
            case bars:  return secondsForBars (v) / seconds;
            case tempo: return v / songBpm;
            default:    return v / 100.0;
        }
    }

    void StretchPanel::modeChanged()
    {
        value.setTextValueSuffix ({});
        switch (mode.getSelectedId())
        {
            case bars:
            {
                valueCaption.setText (u ("COMPASES"), juce::dontSendNotification);
                const double least = std::ceil (barsFor (seconds * studio::minStretchRatio) * 4.0) / 4.0;
                const double most = std::floor (barsFor (seconds * studio::maxStretchRatio) * 4.0) / 4.0;
                value.setRange (std::max (0.25, least), std::max (std::max (0.25, least) + 0.25, most), 0.25);
                value.setSkewFactorFromMidPoint (std::clamp (barsFor (seconds), value.getMinimum() + 0.1, value.getMaximum() - 0.1));
                value.setValue (std::max (0.25, std::round (barsFor (seconds))), juce::dontSendNotification);
                break;
            }
            case tempo:
                valueCaption.setText (u ("TEMPO AL QUE SE GRABÓ"), juce::dontSendNotification);
                value.setRange (std::max (20.0, std::ceil (songBpm * studio::minStretchRatio)), std::min (400.0, songBpm * studio::maxStretchRatio), 0.01);
                value.setSkewFactorFromMidPoint (songBpm);
                value.setTextValueSuffix (" BPM");
                value.setValue (songBpm, juce::dontSendNotification);
                break;
            default:
                valueCaption.setText (u ("PORCENTAJE"), juce::dontSendNotification);
                value.setRange (100.0 * studio::minStretchRatio, 100.0 * studio::maxStretchRatio, 0.1);
                value.setSkewFactorFromMidPoint (100.0);
                value.setTextValueSuffix (" %");
                value.setValue (100.0, juce::dontSendNotification);
                break;
        }
        value.updateText();
        update();
    }

    void StretchPanel::update()
    {
        const double ratio = getRatio(), after = seconds * ratio;
        const bool changes = std::abs (ratio - 1.0) > 1.0e-6 || std::abs (getSemitones()) > 1.0e-6;
        const bool allowed = ratio >= studio::minStretchRatio - 1.0e-9 && ratio <= studio::maxStretchRatio + 1.0e-9;
        const bool fits = after <= studio::maxClipMinutes * 60.0;
        result.setText (! allowed ? u ("Solo se puede dejar entre la cuarta parte y el cuádruple.")
                        : ! fits ? u ("Una toma no puede pasar de ") + juce::String (studio::maxClipMinutes, 0) + u (" minutos.")
                        : number (seconds, 2) + " s  " + juce::String::fromUTF8 ("→") + "  " + number (after, 2) + " s  ("
                              + number (barsFor (after), 2) + u (" compases)"),
                        juce::dontSendNotification);
        apply.setEnabled (changes && allowed && fits);
    }

    void StretchPanel::paint (juce::Graphics& g) { ui::drawPageBackground (g, getLocalBounds().toFloat()); }

    void StretchPanel::resized()
    {
        auto area = getLocalBounds().reduced (20, 14);
        const auto place = [&area] (juce::Label& caption, juce::Component& control)
        {
            caption.setBounds (area.removeFromTop (16));
            control.setBounds (area.removeFromTop (30));
            area.removeFromTop (8);
        };
        place (modeCaption, mode);
        place (valueCaption, value);
        place (semitonesCaption, semitones);
        place (centsCaption, cents);
        auto buttons = area.removeFromBottom (34);
        apply.setBounds (buttons.removeFromRight (130));
        buttons.removeFromRight (8);
        cancel.setBounds (buttons.removeFromRight (110));
        area.removeFromBottom (6);
        result.setBounds (area.removeFromTop (26));
        note.setBounds (area);
    }
}
