#include "modules/studio/SynthPanel.h"

#include "dsp/SubSynth.h"
#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Widgets.h"

#include <cmath>

namespace amt::modules
{
    using dsp::SubSynth;

    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
    }

    /** Un mando giratorio o una lista, con su nombre encima. */
    struct SynthPanel::Control final : public juce::Component
    {
        Control (SynthPanel& p, int index) : panel (p), info (SubSynth::parameters()[static_cast<std::size_t> (index)])
        {
            id = { studio::AutomationTarget::instrument, 0, info.id };
            label.setText (u (info.name), juce::dontSendNotification);
            label.setFont (ui::makeFont (12.0f));
            label.setJustificationType (juce::Justification::centred);
            label.setMinimumHorizontalScale (0.7f);
            label.setColour (juce::Label::textColourId, ui::Colours::textDim);
            addAndMakeVisible (label);
            const auto name = u (info.name);
            if (! info.choices.empty())
            {
                for (std::size_t i = 0; i < info.choices.size(); ++i)
                    list.addItem (u (info.choices[i]), static_cast<int> (i) + 1);
                list.setTitle (name);
                list.onChange = [this] { panel.studio.moveControl (panel.track(), id, static_cast<float> (list.getSelectedItemIndex())); };
                addAndMakeVisible (list);
                return;
            }
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
            const bool whole = info.max - info.min >= 6.0f && info.unit[0] == '\0' && info.max <= 16.0f;
            slider.setRange (static_cast<double> (info.min), static_cast<double> (info.max), whole ? 1.0 : 0.0);
            if (info.min > 0.0f && info.max / info.min >= 50.0f)
                slider.setSkewFactorFromMidPoint (std::sqrt (static_cast<double> (info.min) * static_cast<double> (info.max)));
            else if (info.min >= 0.0f && info.max >= 1000.0f)
                slider.setSkewFactorFromMidPoint (static_cast<double> (info.max) * 0.1);
            slider.setDoubleClickReturnValue (true, static_cast<double> (info.defaultValue));
            slider.setTitle (name);
            described = panel.studio.describeAutomation (panel.track(), id);
            slider.textFromValueFunction = [this, whole] (double v)
            { return whole ? juce::String (juce::roundToInt (v)) : described ? studio::StudioEngine::formatAutomation (*described, static_cast<float> (v)) : juce::String (v, 2); };
            slider.valueFromTextFunction = [this] (const juce::String& text)
            {
                const double v = text.replaceCharacter (',', '.').retainCharacters ("0123456789.-").getDoubleValue();
                return text.containsIgnoreCase ("k") ? v * 1000.0 : text.containsChar ('%') || described.value_or (studio::StudioEngine::AutomationInfo {}).unit == "%" ? v / 100.0 : v;
            };
            slider.updateText();
            slider.onDragStart = [this] { panel.studio.beginControlGesture (panel.track(), id); };
            slider.onDragEnd = [this] { panel.studio.endControlGesture (panel.track(), id); };
            slider.onValueChange = [this] { panel.studio.moveControl (panel.track(), id, static_cast<float> (slider.getValue())); };
            addAndMakeVisible (slider);
        }

        /** Las listas necesitan más sitio para leer lo elegido. */
        int width() const { return info.choices.empty() ? cellWidth : cellWidth * 3 / 2; }

        void resized() override
        {
            auto r = getLocalBounds().reduced (2);
            label.setBounds (r.removeFromTop (16));
            if (info.choices.empty())
                slider.setBounds (r);
            else
                list.setBounds (r.withSizeKeepingCentre (r.getWidth(), 26));
        }

        /** El valor de ahora (lo pueden mover la automatización, deshacer o un preset). */
        void sync()
        {
            const float value = panel.studio.getControlValue (panel.track(), id);
            if (! info.choices.empty())
                list.setSelectedItemIndex (juce::roundToInt (value), juce::dontSendNotification);
            else if (! slider.isMouseButtonDown())
                slider.setValue (static_cast<double> (value), juce::dontSendNotification);
        }

        SynthPanel& panel;
        const dsp::fx::ParamInfo& info;
        studio::AutomationId id;
        std::optional<studio::StudioEngine::AutomationInfo> described;
        juce::Label label;
        juce::Slider slider;
        juce::ComboBox list;
    };

    SynthPanel::SynthPanel (studio::StudioEngine& engine, int trackIndex) : studio (engine), trackId (engine.getTrack (trackIndex).id)
    {
        presetLabel.setText (u ("Sonido"), juce::dontSendNotification);
        presetLabel.setFont (ui::makeFont (15.0f, true));
        addAndMakeVisible (presetLabel);
        juce::String section;
        for (std::size_t i = 0; i < SubSynth::presets().size(); ++i)
        {
            const auto& item = SubSynth::presets()[i];
            if (u (item.group) != section)
                preset.addSectionHeading (section = u (item.group));
            preset.addItem (u (item.name), static_cast<int> (i) + 1);
        }
        preset.setTitle (u ("Sonido"));
        preset.setTooltip (u ("Sonidos de partida: al elegir uno se cambian todos los mandos"));
        preset.onChange = [this]
        {
            if (const int t = track(); t >= 0 && preset.getSelectedId() > 0)
                studio.setTrackInstrumentProgram (t, preset.getSelectedId() - 1);
        };
        addAndMakeVisible (preset);

        for (int i = 0; i < SubSynth::numParameters; ++i)
        {
            controls.push_back (std::make_unique<Control> (*this, i));
            addAndMakeVisible (*controls.back());
        }
        // Por filas: cada grupo, detrás del anterior
        int x = margin, y = topHeight, right = 0;
        const auto add = [&] (const char* title, int first, int last)
        {
            int width = 0;
            for (int i = first; i <= last; ++i)
                width += controls[static_cast<std::size_t> (i)]->width();
            groups.push_back ({ u (title), first, last - first + 1, { x, y, width, titleHeight + cellHeight } });
            x += width;
            right = std::max (right, x);
        };
        const auto newRow = [&] { x = margin; y += titleHeight + cellHeight; };
        add ("Oscilador 1", SubSynth::osc1Wave, SubSynth::osc1Fine);
        add ("Oscilador 2", SubSynth::osc2Wave, SubSynth::osc2Fine);
        add ("Oscilador 3", SubSynth::osc3Wave, SubSynth::osc3Fine);
        newRow();
        add ("Mezcla y unísono", SubSynth::pulseWidth, SubSynth::noise);
        add ("Volumen", SubSynth::attack, SubSynth::velocity);
        add ("Tono", SubSynth::pitchEnv, SubSynth::pitchDecay);
        newRow();
        add ("Filtro", SubSynth::drive, SubSynth::filterRelease);
        newRow();
        add ("LFO", SubSynth::lfoWave, SubSynth::lfoVolume);
        add ("Notas y salida", SubSynth::mode, SubSynth::level);
        setSize (right + margin, y + titleHeight + cellHeight + margin);
        timerCallback();
        startTimerHz (15);
    }

    SynthPanel::~SynthPanel() = default;

    void SynthPanel::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
        g.setFont (ui::makeFont (13.0f, true));
        for (const auto& group : groups)
        {
            auto area = group.area.reduced (2);
            g.setColour (ui::Colours::outline);
            g.drawRoundedRectangle (area.toFloat(), 4.0f, 1.0f);
            g.setColour (ui::Colours::text);
            g.drawText (group.title, area.removeFromTop (titleHeight).withTrimmedLeft (8), juce::Justification::centredLeft);
        }
    }

    void SynthPanel::resized()
    {
        presetLabel.setBounds (margin, 8, 70, 28);
        preset.setBounds (margin + 74, 8, 240, 28);
        for (const auto& group : groups)
        {
            auto area = group.area.withTrimmedTop (titleHeight);
            for (int i = 0; i < group.count; ++i)
                {
                auto& c = *controls[static_cast<std::size_t> (group.first + i)];
                c.setBounds (area.removeFromLeft (c.width()).reduced (2, 0));
            }
        }
    }

    void SynthPanel::timerCallback()
    {
        const int t = track();
        if (t < 0 || studio.getTrackInstrumentRef (t).kind != "synth")
            return;
        preset.setSelectedId (std::max (0, studio.getTrackInstrumentRef (t).program) + 1, juce::dontSendNotification);
        for (auto& c : controls)
            c->sync();
    }
}
