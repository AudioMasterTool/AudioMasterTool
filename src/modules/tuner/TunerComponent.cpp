#include "modules/tuner/TunerComponent.h"
#include "dsp/TunerPresets.h"
#include "ui/AmtLookAndFeel.h"

#include <cmath>

namespace amt::modules
{
    namespace
    {
        namespace Keys
        {
            constexpr const char* preset    = "tuner.preset";
            constexpr const char* reference = "tuner.a4";
            constexpr const char* naming    = "tuner.naming";
        }

        void styleCaption (juce::Label& label, const juce::String& text)
        {
            label.setText (text, juce::dontSendNotification);
            label.setFont (ui::makeFont (13.0f));
            label.setColour (juce::Label::textColourId, ui::Colours::textDim);
        }

        juce::String toJuce (const std::string& s)
        {
            return juce::String (juce::CharPointer_UTF8 (s.c_str()));
        }
    }

    // =========================================================================
    void TunerComponent::StringsRow::setStrings (juce::StringArray newNames)
    {
        names = std::move (newNames);
        active = -1;
        repaint();
    }

    void TunerComponent::StringsRow::setActive (int index, juce::Colour colour)
    {
        if (index != active || colour != activeColour)
        {
            active = index;
            activeColour = colour;
            repaint();
        }
    }

    void TunerComponent::StringsRow::paint (juce::Graphics& g)
    {
        if (names.isEmpty())
            return;

        const auto area = getLocalBounds().toFloat();
        const float slot = juce::jmin (90.0f, area.getWidth() / static_cast<float> (names.size()));
        const float totalWidth = slot * static_cast<float> (names.size());
        float x = area.getCentreX() - totalWidth / 2.0f;

        for (int i = 0; i < names.size(); ++i, x += slot)
        {
            const auto chip = juce::Rectangle<float> (x, area.getY(), slot, area.getHeight()).reduced (5.0f, 4.0f);
            const bool isActive = i == active;

            g.setColour (isActive ? activeColour : ui::Colours::panelRaised);
            g.fillRoundedRectangle (chip, 8.0f);
            g.setColour (isActive ? juce::Colours::black : ui::Colours::text);
            g.setFont (ui::makeFont (chip.getHeight() * 0.42f, isActive));
            g.drawText (names[i], chip, juce::Justification::centred);
        }
    }

    // =========================================================================
    TunerComponent::TunerComponent (AudioEngine& audioEngine, juce::PropertiesFile& settingsFile)
        : engine (audioEngine),
          settings (settingsFile),
          analyzer (audioEngine.getInputTap())
    {
        addAndMakeVisible (meter);
        addAndMakeVisible (stringsRow);

        styleCaption (presetCaption, ui::utf8 ("Instrumento / afinación"));
        styleCaption (referenceCaption, "Referencia La4 (Hz)");
        styleCaption (namingCaption, ui::utf8 ("Notación"));
        styleCaption (levelCaption, "Entrada");
        for (auto* l : { &presetCaption, &referenceCaption, &namingCaption, &levelCaption })
            addAndMakeVisible (l);

        const auto& presets = dsp::getTunerPresets();
        for (size_t i = 0; i < presets.size(); ++i)
            presetBox.addItem (toJuce (presets[i].displayName), static_cast<int> (i) + 1);
        presetBox.onChange = [this]
        {
            presetIndex = presetBox.getSelectedId() - 1;
            settings.setValue (Keys::preset, toJuce (dsp::getTunerPresets()[static_cast<size_t> (presetIndex)].id));
            refreshStrings();
        };
        addAndMakeVisible (presetBox);

        namingBox.addItem ("C D E F G A B", 1);
        namingBox.addItem ("Do Re Mi Fa Sol La Si", 2);
        namingBox.onChange = [this]
        {
            settings.setValue (Keys::naming, namingBox.getSelectedId());
            refreshStrings();
        };
        addAndMakeVisible (namingBox);

        referenceSlider.setSliderStyle (juce::Slider::IncDecButtons);
        referenceSlider.setRange (415.0, 466.0, 1.0);
        referenceSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 70, 28);
        referenceSlider.setTooltip (ui::utf8 ("440 Hz es el estándar. 432, 442 o 415 (barroco) también son habituales."));
        referenceSlider.onValueChange = [this]
        {
            settings.setValue (Keys::reference, referenceSlider.getValue());
            refreshStrings();
        };
        addAndMakeVisible (referenceSlider);

        statusLabel.setFont (ui::makeFont (14.0f));
        statusLabel.setColour (juce::Label::textColourId, ui::Colours::warning);
        statusLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (statusLabel);

        // Cargar ajustes
        presetIndex = dsp::findTunerPresetIndex (settings.getValue (Keys::preset, "chromatic").toStdString());
        presetBox.setSelectedId (presetIndex + 1, juce::dontSendNotification);
        namingBox.setSelectedId (settings.getIntValue (Keys::naming, 1) == 2 ? 2 : 1, juce::dontSendNotification);
        referenceSlider.setValue (juce::jlimit (415.0, 466.0, settings.getDoubleValue (Keys::reference, 440.0)),
                                  juce::dontSendNotification);
        refreshStrings();
    }

    TunerComponent::~TunerComponent()
    {
        stopTimer();
        analyzer.stopAnalysis();
    }

    dsp::NoteNaming TunerComponent::naming() const
    {
        return namingBox.getSelectedId() == 2 ? dsp::NoteNaming::Solfege : dsp::NoteNaming::English;
    }

    void TunerComponent::refreshStrings()
    {
        const auto& preset = dsp::getTunerPresets()[static_cast<size_t> (presetIndex)];
        juce::StringArray names;
        for (int midi : preset.strings)
            names.add (toJuce (dsp::noteNameWithOctave (midi, naming())));
        stringsRow.setStrings (names);
        stringsRow.setVisible (! names.isEmpty());
    }

    void TunerComponent::visibilityChanged()
    {
        if (isShowing())
        {
            analyzer.startAnalysis();
            startTimerHz (30);
        }
        else
        {
            stopTimer();
            analyzer.stopAnalysis();
        }
    }

    void TunerComponent::timerCallback()
    {
        const double a4 = referenceSlider.getValue();
        const auto reading = analyzer.getLatest();
        const auto& preset = dsp::getTunerPresets()[static_cast<size_t> (presetIndex)];

        // --- Nivel de entrada ----------------------------------------------
        const float peak = engine.consumeInputPeak();
        displayedLevel = juce::jmax (peak, displayedLevel * 0.85f);

        const bool deviceOpen = engine.getInputTap().getSampleRate() > 0.0;
        auto* device = engine.getDeviceManager().getCurrentAudioDevice();
        const bool hasInputs = device != nullptr && device->getActiveInputChannels().countNumberOfSetBits() > 0;

        if (! deviceOpen || ! hasInputs)
            statusLabel.setText ("No hay ninguna entrada de audio activa. Elige una en Ajustes de audio.", juce::dontSendNotification);
        else if (displayedLevel < 0.0018f) // ≈ -55 dBFS
            statusLabel.setText (ui::utf8 ("No llega señal. Comprueba el micrófono o la entrada elegida y los permisos de micrófono de Windows."),
                                 juce::dontSendNotification);
        else
            statusLabel.setText ({}, juce::dontSendNotification);

        // --- Nota y desviación ---------------------------------------------
        TunerMeter::State state;

        if (reading.hasPitch)
        {
            const int stringIndex = dsp::nearestString (preset, reading.frequency, a4);
            int targetMidi;
            double cents;

            if (stringIndex >= 0)
            {
                targetMidi = preset.strings[static_cast<size_t> (stringIndex)];
                cents = dsp::centsBetween (reading.frequency, dsp::midiToFrequency (targetMidi, a4));
            }
            else
            {
                const auto info = dsp::analyseFrequency (reading.frequency, a4);
                targetMidi = info.midiNote;
                cents = info.cents;
            }

            displayedCents += (juce::jlimit (-60.0, 60.0, cents) - displayedCents) * 0.35;

            state.hasPitch = true;
            state.cents    = displayedCents;
            state.note     = toJuce (dsp::noteName (targetMidi, naming()));
            state.octave   = juce::String (dsp::octaveOf (targetMidi));

            juce::String detail;
            detail << juce::String (reading.frequency, 2) << " Hz   ";
            if (std::abs (cents) > 50.0)
                detail << (cents > 0 ? "muy alta" : "muy baja");
            else
                detail << (cents >= 0 ? "+" : "") << juce::String (cents, 1) << " cents";
            state.detail = detail;

            stringsRow.setActive (stringIndex, TunerMeter::colourForCents (cents));
        }
        else
        {
            displayedCents *= 0.8;
            stringsRow.setActive (-1, {});
        }

        meter.setState (state);
        repaint (levelBarBounds());
    }

    juce::Rectangle<int> TunerComponent::levelBarBounds() const
    {
        return levelCaption.getBounds().withX (levelCaption.getRight() + 6)
                                        .withRight (getWidth() - 34)
                                        .reduced (0, 5);
    }

    void TunerComponent::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);

        // Medidor de nivel de entrada (escala logarítmica de -60 a 0 dBFS)
        const auto bar = levelBarBounds().toFloat();
        g.setColour (ui::Colours::panelRaised);
        g.fillRoundedRectangle (bar, 4.0f);

        const float db = juce::Decibels::gainToDecibels (displayedLevel, -60.0f);
        const float proportion = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (db > -3.0f ? ui::Colours::bad : db > -12.0f ? ui::Colours::warning : ui::Colours::good);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * proportion), 4.0f);
    }

    void TunerComponent::resized()
    {
        auto area = getLocalBounds().reduced (24);

        // Controles superiores
        auto captions = area.removeFromTop (20);
        area.removeFromTop (4);
        auto controls = area.removeFromTop (32);
        const int col = area.getWidth() / 3;

        presetCaption.setBounds (captions.removeFromLeft (col).reduced (6, 0));
        referenceCaption.setBounds (captions.removeFromLeft (col).reduced (6, 0));
        namingCaption.setBounds (captions.reduced (6, 0));

        presetBox.setBounds (controls.removeFromLeft (col).reduced (6, 0));
        referenceSlider.setBounds (controls.removeFromLeft (col).reduced (6, 0).withWidth (juce::jmin (220, col - 12)));
        namingBox.setBounds (controls.reduced (6, 0));

        area.removeFromTop (12);

        // Pie: nivel de entrada y estado
        auto levelRow = area.removeFromBottom (26);
        levelCaption.setBounds (levelRow.removeFromLeft (70).withTrimmedLeft (6));
        statusLabel.setBounds (area.removeFromBottom (26));
        area.removeFromBottom (4);

        // Cuerdas
        stringsRow.setBounds (area.removeFromBottom (56));
        area.removeFromBottom (8);

        meter.setBounds (area);
    }
}
