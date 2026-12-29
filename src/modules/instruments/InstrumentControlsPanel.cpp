#include "modules/instruments/InstrumentControlsPanel.h"

#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <algorithm>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
    }

    struct InstrumentControlsPanel::Control final : public juce::Component
    {
        Control (InstrumentControlsPanel& p, int i, const dsp::fx::ParamInfo& info) : panel (p), index (i), initial (info.defaultValue)
        {
            const auto name = juce::String::fromUTF8 (info.name);       // del archivo: no se traduce
            label.setText (name, juce::dontSendNotification);
            label.setFont (ui::makeFont (13.0f));
            label.setJustificationType (juce::Justification::centred);
            label.setMinimumHorizontalScale (0.65f);
            label.setTooltip (name + "  (" + juce::String (info.id).toUpperCase() + ")");
            addAndMakeVisible (label);
            slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 20);
            slider.setRange (0.0, 100.0, 0.0);
            slider.setNumDecimalPlacesToDisplay (0);
            slider.setTextValueSuffix (" %");
            slider.setDoubleClickReturnValue (true, static_cast<double> (initial) * 100.0);
            slider.setTitle (name);
            slider.setTooltip (name + "  (" + juce::String (info.id).toUpperCase() + ")" + u (". Doble clic: valor del instrumento"));
            slider.onDragStart = [this] { if (panel.access.begin) panel.access.begin (index); };
            slider.onDragEnd = [this] { if (panel.access.end) panel.access.end (index); };
            slider.onValueChange = [this] { panel.access.set (index, static_cast<float> (slider.getValue() / 100.0)); };
            addAndMakeVisible (slider);
            sync();
        }

        void sync()
        {
            if (! slider.isMouseButtonDown())
                slider.setValue (static_cast<double> (panel.access.get (index)) * 100.0, juce::dontSendNotification);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (3);
            label.setBounds (r.removeFromTop (20));
            slider.setBounds (r);
        }

        InstrumentControlsPanel& panel;
        const int index;
        const float initial;
        juce::Label label;
        juce::Slider slider;
    };

    InstrumentControlsPanel::InstrumentControlsPanel (const std::vector<dsp::fx::ParamInfo>& infos, Access a) : access (std::move (a))
    {
        note.setText (u ("Los mandos que trae este instrumento. Si no suena, sube los que estén a cero."), juce::dontSendNotification);
        note.setFont (ui::makeFont (14.0f));
        note.setColour (juce::Label::textColourId, ui::Colours::textDim);
        note.setMinimumHorizontalScale (0.75f);
        addAndMakeVisible (note);
        resetButton.setButtonText (u ("Restablecer"));
        resetButton.setTooltip (u ("Todos los mandos, a los valores que trae el instrumento"));
        resetButton.onClick = [this]
        {
            std::vector<float> values;
            for (auto& c : controls)
                values.push_back (c->initial);
            if (access.setAll)
                access.setAll (values);
            else
                for (size_t i = 0; i < values.size(); ++i)
                    access.set (static_cast<int> (i), values[i]);
            timerCallback();
        };
        addAndMakeVisible (resetButton);
        for (int i = 0; i < static_cast<int> (infos.size()); ++i)
        {
            controls.push_back (std::make_unique<Control> (*this, i, infos[static_cast<size_t> (i)]));
            holder.addAndMakeVisible (*controls.back());
        }
        viewport.setViewedComponent (&holder, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
        const int columns = juce::jlimit (4, 8, static_cast<int> (infos.size()));
        const int rows = juce::jlimit (1, 4, (static_cast<int> (infos.size()) + columns - 1) / columns);
        setSize (columns * cellWidth + 44, rows * cellHeight + 74);
        startTimerHz (10);
    }

    InstrumentControlsPanel::~InstrumentControlsPanel() = default;

    void InstrumentControlsPanel::timerCallback()
    {
        // También los mueven la automatización y deshacer
        for (auto& c : controls)
            c->sync();
    }

    void InstrumentControlsPanel::paint (juce::Graphics& g) { ui::drawPageBackground (g, getLocalBounds().toFloat()); }

    void InstrumentControlsPanel::resized()
    {
        auto area = getLocalBounds().reduced (14, 12);
        auto top = area.removeFromTop (32);
        resetButton.setBounds (top.removeFromRight (120));
        top.removeFromRight (10);
        note.setBounds (top);
        area.removeFromTop (8);
        viewport.setBounds (area);

        const int columns = std::max (1, (area.getWidth() - viewport.getScrollBarThickness()) / cellWidth);
        const int rows = (static_cast<int> (controls.size()) + columns - 1) / columns;
        holder.setSize (area.getWidth() - viewport.getScrollBarThickness(), std::max (1, rows * cellHeight));
        for (int i = 0; i < static_cast<int> (controls.size()); ++i)
            controls[static_cast<size_t> (i)]->setBounds (i % columns * cellWidth, i / columns * cellHeight, cellWidth, cellHeight);
    }
}
