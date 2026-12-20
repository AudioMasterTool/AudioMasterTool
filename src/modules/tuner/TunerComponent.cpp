#include "modules/tuner/TunerComponent.h"
#include "i18n/I18n.h"
#include "dsp/TunerPresets.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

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
            constexpr const char* input     = "tuner.input";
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
        const float slot = juce::jmin (96.0f, area.getWidth() / static_cast<float> (names.size()));
        const float totalWidth = slot * static_cast<float> (names.size());
        float x = area.getCentreX() - totalWidth / 2.0f;

        for (int i = 0; i < names.size(); ++i, x += slot)
        {
            const auto chip = juce::Rectangle<float> (x, area.getY(), slot, area.getHeight()).reduced (6.0f, 5.0f);
            const bool isActive = i == active;

            if (isActive)
            {
                juce::Path p;
                p.addRoundedRectangle (chip, 8.0f);
                juce::DropShadow (activeColour.withAlpha (0.7f), 14, {}).drawForPath (g, p);
                g.setGradientFill (juce::ColourGradient (activeColour.brighter (0.5f), chip.getX(), chip.getY(),
                                                         activeColour.darker (0.2f), chip.getX(), chip.getBottom(), false));
                g.fillPath (p);
                g.setColour (ui::Colours::brassDark);
                g.strokePath (p, juce::PathStrokeType (1.0f));
            }
            else
            {
                ui::drawRecess (g, chip, 8.0f);
                g.setColour (ui::Colours::brassDark.withAlpha (0.7f));
                g.drawRoundedRectangle (chip, 8.0f, 1.0f);
            }

            g.setColour (isActive ? ui::Colours::textOnBrass : ui::Colours::amber.withAlpha (0.85f));
            g.setFont (ui::displayFont (chip.getHeight() * 0.5f));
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

        ui::styleCaption (presetCaption, ui::utf8 ("Instrumento / afinación"));
        ui::styleCaption (referenceCaption, "Referencia La4 (Hz)");
        ui::styleCaption (namingCaption, ui::utf8 ("Notación"));
        ui::styleCaption (levelCaption, "Nivel");
        ui::styleCaption (inputCaption, "Entrada de audio");
        for (auto* l : { &presetCaption, &referenceCaption, &namingCaption, &inputCaption, &levelCaption })
            addAndMakeVisible (l);

        inputBox.setTooltip (ui::utf8 ("Entrada donde está conectado el instrumento. «Todas» mezcla las entradas activas."));
        inputBox.onChange = [this]
        {
            const int index = inputBox.getSelectedId() - 2;   // -1 = todas
            engine.setAnalysisInput (index);
            settings.setValue (Keys::input, index);
        };
        addAndMakeVisible (inputBox);
        refreshInputs();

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

    void TunerComponent::refreshInputs()
    {
        knownInputCount = engine.getNumActiveInputs();
        inputBox.clear (juce::dontSendNotification);
        inputBox.addItem (ui::utf8 ("Todas (mezcla)"), 1);

        if (auto* device = engine.getDeviceManager().getCurrentAudioDevice())
        {
            const auto names = device->getInputChannelNames();
            const auto active = device->getActiveInputChannels();
            int index = 0;
            for (int ch = 0; ch < names.size(); ++ch)
                if (active[ch])
                    inputBox.addItem (ui::utf8 ("Entrada ") + juce::String (ch + 1), (index++) + 2);
        }

        const int saved = settings.getIntValue (Keys::input, -1);
        const int id = saved + 2;
        inputBox.setSelectedId (inputBox.indexOfItemId (id) >= 0 ? id : 1, juce::dontSendNotification);
        engine.setAnalysisInput (inputBox.getSelectedId() - 2);
    }

    void TunerComponent::visibilityChanged()
    {
        if (isShowing())
        {
            refreshInputs();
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

        if (engine.getNumActiveInputs() != knownInputCount)
            refreshInputs();

        // --- Nivel de entrada ----------------------------------------------
        const float peak = engine.consumeInputPeak();
        displayedLevel = juce::jmax (peak, displayedLevel * 0.85f);

        const bool deviceOpen = engine.getInputTap().getSampleRate() > 0.0;
        auto* device = engine.getDeviceManager().getCurrentAudioDevice();
        const bool hasInputs = device != nullptr && device->getActiveInputChannels().countNumberOfSetBits() > 0;

        if (! deviceOpen || ! hasInputs)
            statusLabel.setText (ui::utf8 ("No hay ninguna entrada de audio activa. Elige una en Ajustes."), juce::dontSendNotification);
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
            int targetMidi = 0;
            double cents = 0.0;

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
                detail << (cents > 0 ? juce::String::fromUTF8 (amt::i18n::tr ("muy alta")) : juce::String::fromUTF8 (amt::i18n::tr ("muy baja")));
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
        return levelCaption.getBounds().withX (levelCaption.getRight() + 10)
                                        .withRight (getWidth() - 40)
                                        .reduced (0, 4);
    }

    void TunerComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, controlsBounds.toFloat(), true, 12.0f);

        // Medidor de nivel de entrada: barra de LEDs (escala de -60 a 0 dBFS)
        const auto bar = levelBarBounds().toFloat();
        ui::drawRecess (g, bar, 4.0f);

        const float db = juce::Decibels::gainToDecibels (displayedLevel, -60.0f);
        const float proportion = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);

        constexpr int segments = 30;
        const auto inner = bar.reduced (4.0f, 4.0f);
        const float segWidth = inner.getWidth() / static_cast<float> (segments);

        for (int i = 0; i < segments; ++i)
        {
            const float position = (static_cast<float> (i) + 0.5f) / static_cast<float> (segments);
            const float segDb = -60.0f + 60.0f * position;
            const auto colour = segDb > -3.0f ? ui::Colours::bad : segDb > -12.0f ? ui::Colours::warning : ui::Colours::good;
            const bool lit = position <= proportion;
            const auto seg = juce::Rectangle<float> (inner.getX() + segWidth * static_cast<float> (i), inner.getY(),
                                                     segWidth, inner.getHeight()).reduced (1.2f, 0.0f);
            g.setColour (lit ? colour : colour.withAlpha (0.10f));
            g.fillRoundedRectangle (seg, 1.5f);
        }
    }

    void TunerComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 18);

        // Controles superiores en una placa
        controlsBounds = area.removeFromTop (88);
        auto inner = controlsBounds.reduced (26, 14);
        auto captions = inner.removeFromTop (22);
        inner.removeFromTop (6);
        auto controls = inner.removeFromTop (34);
        const int col = inner.getWidth() / 4;

        presetCaption.setBounds (captions.removeFromLeft (col).reduced (8, 0));
        inputCaption.setBounds (captions.removeFromLeft (col).reduced (8, 0));
        referenceCaption.setBounds (captions.removeFromLeft (col).reduced (8, 0));
        namingCaption.setBounds (captions.reduced (8, 0));

        presetBox.setBounds (controls.removeFromLeft (col).reduced (8, 0));
        inputBox.setBounds (controls.removeFromLeft (col).reduced (8, 0));
        referenceSlider.setBounds (controls.removeFromLeft (col).reduced (8, 0).withWidth (juce::jmin (220, col - 16)));
        namingBox.setBounds (controls.reduced (8, 0));

        area.removeFromTop (14);

        // Pie: nivel de entrada y estado
        auto levelRow = area.removeFromBottom (28);
        levelCaption.setBounds (levelRow.removeFromLeft (80).withTrimmedLeft (8));
        statusLabel.setBounds (area.removeFromBottom (26));
        area.removeFromBottom (4);

        // Cuerdas
        stringsRow.setBounds (area.removeFromBottom (58));
        area.removeFromBottom (8);

        meter.setBounds (area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 820), area.getHeight()));
    }
}
