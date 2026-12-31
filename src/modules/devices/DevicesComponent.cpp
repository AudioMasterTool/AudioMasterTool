#include "modules/devices/DevicesComponent.h"
#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    namespace
    {
        constexpr int midiRowHeight = 58;
        constexpr int inputRowHeight = 44;
        constexpr int outputRowHeight = 34;
    }

    // =========================================================================
    DevicesComponent::MidiRow::MidiRow (DeviceHub& h, const DeviceHub::MidiDevice& device)
        : identifier (device.info.identifier), hub (h), name (device.info.name)
    {
        enabledToggle.setToggleState (device.enabled, juce::dontSendNotification);
        enabledToggle.setTooltip (ui::utf8 ("Si está activo, lo que toques en este dispositivo suena en el instrumento."));
        enabledToggle.onClick = [this] { hub.setMidiInputEnabled (identifier, enabledToggle.getToggleState()); };
        addAndMakeVisible (enabledToggle);
        update();
    }

    void DevicesComponent::MidiRow::update()
    {
        const auto activity = hub.getActivity (identifier);
        if (activity.count != lastCount)
        {
            lastCount = activity.count;
            flash = 1.0f;
            lastMessage = activity.lastMessage;
        }
        else
        {
            flash *= 0.82f;
        }

        repaint();
    }

    void DevicesComponent::MidiRow::paint (juce::Graphics& g)
    {
        auto area = getLocalBounds().toFloat().reduced (4.0f, 3.0f);
        ui::drawRecess (g, area, 8.0f);

        auto content = area.reduced (12.0f, 6.0f);
        const auto lamp = content.removeFromLeft (20.0f).withSizeKeepingCentre (18.0f, 18.0f);
        const bool active = enabledToggle.getToggleState();
        ui::drawLamp (g, lamp, active ? ui::Colours::amber : ui::Colours::textDim, active ? 0.12f + 0.88f * flash : 0.0f);

        content.removeFromLeft (12.0f);
        content.removeFromRight (100.0f);

        g.setColour (active ? ui::Colours::text : ui::Colours::textDim);
        g.setFont (ui::makeFont (16.0f, true));
        g.drawFittedText (name, content.removeFromTop (content.getHeight() * 0.55f).toNearestInt(),
                          juce::Justification::bottomLeft, 1, 0.8f);

        g.setColour (lastMessage.isNotEmpty() ? ui::Colours::amber.withAlpha (0.9f) : ui::Colours::textDim);
        g.setFont (ui::displayFont (14.0f));
        g.drawFittedText (lastMessage.isNotEmpty() ? lastMessage
                                                   : (active ? ui::utf8 ("Esperando… toca una tecla") : ui::utf8 ("Desactivado")),
                          content.toNearestInt(), juce::Justification::topLeft, 1, 0.8f);
    }

    void DevicesComponent::MidiRow::resized()
    {
        enabledToggle.setBounds (getLocalBounds().removeFromRight (110).reduced (8, 14));
    }

    // =========================================================================
    DevicesComponent::OutputRow::OutputRow (DeviceHub& hub, const juce::MidiDeviceInfo& d, bool f) : device (d), failed (f)
    {
        clockToggle.setToggleState (hub.isClockOutput (device), juce::dontSendNotification);
        clockToggle.setTooltip (ui::utf8 ("El equipo conectado aquí sigue el tempo del Estudio y arranca y para con él. En el equipo, elige reloj externo (MIDI)."));
        clockToggle.onClick = [this, &hub] { hub.setClockOutput (device, clockToggle.getToggleState()); };
        addAndMakeVisible (clockToggle);
    }

    void DevicesComponent::OutputRow::paint (juce::Graphics& g)
    {
        auto area = getLocalBounds().toFloat().reduced (4.0f, 2.0f);
        ui::drawRecess (g, area, 6.0f);
        area = area.reduced (12.0f, 0.0f);
        area.removeFromRight (120.0f);
        g.setColour (failed ? ui::Colours::warning : ui::Colours::text);
        g.setFont (ui::makeFont (14.5f, true));
        g.drawFittedText (device.name + (failed ? ui::utf8 (": no se puede abrir (¿la usa otro programa?)") : juce::String()),
                          area.toNearestInt(), juce::Justification::centredLeft, 1, 0.7f);
    }

    void DevicesComponent::OutputRow::resized() { clockToggle.setBounds (getLocalBounds().removeFromRight (126).reduced (4, 4)); }

    // =========================================================================
    DevicesComponent::InputRow::InputRow (int i, const juce::String& n) : index (i), name (n) {}

    void DevicesComponent::InputRow::setLevel (float peak)
    {
        const float previousLevel = level;
        const float previousHold = hold;
        level = juce::jmax (peak, level * 0.86f);
        hold = peak > 0.0056f ? 1.0f : hold * 0.93f;   // ≈ -45 dBFS se considera señal

        if (std::abs (level - previousLevel) > 1.0e-4f || std::abs (hold - previousHold) > 1.0e-3f)
            repaint();
    }

    void DevicesComponent::InputRow::paint (juce::Graphics& g)
    {
        auto area = getLocalBounds().toFloat().reduced (4.0f, 3.0f);
        auto lampArea = area.removeFromLeft (26.0f).withSizeKeepingCentre (16.0f, 16.0f);
        ui::drawLamp (g, lampArea, ui::Colours::good, hold);

        area.removeFromLeft (8.0f);
        auto label = area.removeFromLeft (juce::jmin (220.0f, area.getWidth() * 0.42f));
        g.setColour (ui::Colours::text);
        g.setFont (ui::makeFont (15.0f, true));
        g.drawFittedText (name, label.toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);

        area.removeFromLeft (10.0f);
        const auto bar = area.withSizeKeepingCentre (area.getWidth(), 16.0f);
        ui::drawRecess (g, bar, 4.0f);

        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        const float proportion = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        constexpr int segments = 24;
        const auto inner = bar.reduced (3.0f);
        const float w = inner.getWidth() / static_cast<float> (segments);

        for (int i = 0; i < segments; ++i)
        {
            const float position = (static_cast<float> (i) + 0.5f) / static_cast<float> (segments);
            const float segDb = -60.0f + 60.0f * position;
            const auto colour = segDb > -3.0f ? ui::Colours::bad : segDb > -12.0f ? ui::Colours::warning : ui::Colours::good;
            const auto seg = juce::Rectangle<float> (inner.getX() + w * static_cast<float> (i), inner.getY(), w, inner.getHeight())
                                 .reduced (1.0f, 0.0f);
            g.setColour (position <= proportion ? colour : colour.withAlpha (0.1f));
            g.fillRoundedRectangle (seg, 1.5f);
        }
    }

    // =========================================================================
    DevicesComponent::DevicesComponent (AudioEngine& audioEngine, DeviceHub& deviceHub, std::function<void()> openAudioSettings)
        : engine (audioEngine), hub (deviceHub)
    {
        ui::styleSectionHeader (midiHeader, "Teclados y controladores MIDI");
        ui::styleSectionHeader (audioHeader, "Entradas de audio");

        for (auto* l : { &midiHint, &audioHint, &interfaceDetail, &midiOutputsLabel, &detectedLabel })
        {
            l->setFont (ui::makeFont (13.5f));
            l->setColour (juce::Label::textColourId, ui::Colours::textDim);
            l->setJustificationType (juce::Justification::topLeft);
            l->setMinimumHorizontalScale (0.85f);
        }

        midiHint.setText (ui::utf8 ("Conecta un teclado o controlador por USB (o por Bluetooth, emparejándolo antes en "
                                    "Windows) y aparecerá aquí solo. Lo que toques suena en el instrumento elegido en "
                                    "«Instrumentos»."),
                          juce::dontSendNotification);
        audioHint.setText (ui::utf8 ("Guitarras, bajos y micrófonos se conectan a la interfaz de audio (jack, XLR…). "
                                     "Toca tu instrumento: la entrada cuyo medidor se mueva es donde está enchufado."),
                           juce::dontSendNotification);

        interfaceLabel.setFont (ui::makeFont (19.0f, true));
        interfaceLabel.setColour (juce::Label::textColourId, ui::Colours::text);
        interfaceLabel.setMinimumHorizontalScale (0.7f);

        autoEnableToggle.setButtonText (ui::utf8 ("Activar automáticamente los dispositivos nuevos"));
        autoEnableToggle.setToggleState (hub.getAutoEnableNewMidiDevices(), juce::dontSendNotification);
        autoEnableToggle.onClick = [this] { hub.setAutoEnableNewMidiDevices (autoEnableToggle.getToggleState()); };

        audioSettingsButton.setButtonText (ui::utf8 ("Elegir interfaz y entradas…"));
        audioSettingsButton.setIcon (ui::Icon::sliders);
        audioSettingsButton.onClick = [cb = std::move (openAudioSettings)] { if (cb) cb(); };

        for (auto* c : std::initializer_list<juce::Component*> { &midiHeader, &audioHeader, &midiHint, &audioHint,
                                                                  &interfaceLabel, &interfaceDetail, &midiOutputsLabel,
                                                                  &detectedLabel, &autoEnableToggle, &audioSettingsButton })
            addAndMakeVisible (c);

        midiViewport.setViewedComponent (&midiRowsHolder, false);
        midiViewport.setScrollBarsShown (true, false);
        inputViewport.setViewedComponent (&inputRowsHolder, false);
        inputViewport.setScrollBarsShown (true, false);
        addAndMakeVisible (midiViewport);
        addAndMakeVisible (inputViewport);

        outputViewport.setViewedComponent (&outputRowsHolder, false);
        outputViewport.setScrollBarsShown (true, false);
        addAndMakeVisible (outputViewport);
        offsetLabel.setText (ui::utf8 ("Adelantar o retrasar lo que sale"), juce::dontSendNotification);
        offsetLabel.setFont (ui::makeFont (13.5f));
        offsetLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        offsetLabel.setMinimumHorizontalScale (0.7f);
        offsetSlider.setRange (-200.0, 200.0, 1.0);
        offsetSlider.setTextValueSuffix (" ms");
        offsetSlider.setDoubleClickReturnValue (true, 0.0);
        offsetSlider.setValue (engine.getMidiOutputs().getOffset(), juce::dontSendNotification);
        offsetSlider.setTooltip (ui::utf8 ("Las notas y el reloj salen a la vez que se oye la canción. Si un equipo suena tarde, ponlo en negativo."));
        offsetSlider.onValueChange = [this] { hub.setMidiOutputOffset (offsetSlider.getValue()); };
        addAndMakeVisible (offsetLabel);
        addAndMakeVisible (offsetSlider);

        hub.addChangeListener (this);
        engine.getDeviceManager().addChangeListener (this);
        rebuild();
    }

    DevicesComponent::~DevicesComponent()
    {
        stopTimer();
        engine.getDeviceManager().removeChangeListener (this);
        hub.removeChangeListener (this);
    }

    void DevicesComponent::visibilityChanged()
    {
        if (isShowing())
        {
            rebuild();
            startTimerHz (30);
        }
        else
        {
            stopTimer();
        }
    }

    void DevicesComponent::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        rebuild();
    }

    void DevicesComponent::rebuild()
    {
        // --- MIDI -------------------------------------------------------------
        midiRows.clear();
        for (const auto& device : hub.getMidiInputs())
        {
            auto row = std::make_unique<MidiRow> (hub, device);
            midiRowsHolder.addAndMakeVisible (*row);
            midiRows.push_back (std::move (row));
        }

        outputRows.clear();
        shownProblems = engine.getMidiOutputs().getProblems();
        for (const auto& info : hub.getMidiOutputs())
        {
            auto row = std::make_unique<OutputRow> (hub, info, shownProblems.contains (info.name));
            outputRowsHolder.addAndMakeVisible (*row);
            outputRows.push_back (std::move (row));
        }
        midiOutputsLabel.setText (outputRows.empty() ? ui::utf8 ("Salidas MIDI: ninguna")
                                                     : ui::utf8 ("Salidas MIDI (qué pista va a cada una se elige en el menú de la pista, en el Estudio)"),
                                  juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &offsetLabel, &offsetSlider, &outputViewport })
            c->setVisible (! outputRows.empty());

        // --- Audio ------------------------------------------------------------
        inputRows.clear();
        auto& dm = engine.getDeviceManager();

        if (auto* device = dm.getCurrentAudioDevice())
        {
            const auto setup = dm.getAudioDeviceSetup();
            interfaceLabel.setText (setup.inputDeviceName.isNotEmpty() ? setup.inputDeviceName : device->getName(),
                                    juce::dontSendNotification);
            interfaceDetail.setText (device->getTypeName() + ui::utf8 ("  ·  ")
                                         + juce::String (device->getCurrentSampleRate() / 1000.0, 1).replaceCharacter ('.', ',')
                                         + " kHz",
                                     juce::dontSendNotification);

            const auto names = device->getInputChannelNames();
            const auto active = device->getActiveInputChannels();
            int index = 0;
            for (int ch = 0; ch < names.size(); ++ch)
            {
                if (! active[ch])
                    continue;
                const auto label = juce::String::fromUTF8 (amt::i18n::tr ("Entrada ")) + juce::String (ch + 1)
                                 + (names[ch].isNotEmpty() && ! names[ch].containsOnly ("0123456789 ")
                                        ? " (" + names[ch] + ")" : juce::String());
                auto row = std::make_unique<InputRow> (index++, label);
                inputRowsHolder.addAndMakeVisible (*row);
                inputRows.push_back (std::move (row));
            }
        }
        else
        {
            interfaceLabel.setText (ui::utf8 ("Sin interfaz de audio"), juce::dontSendNotification);
            interfaceDetail.setText (ui::utf8 ("Elige una con el botón de la derecha."), juce::dontSendNotification);
        }

        if (inputRows.empty())
            audioHint.setText (ui::utf8 ("No hay ninguna entrada activa. Pulsa «Elegir interfaz y entradas…» y marca "
                                         "las entradas donde conectas tus instrumentos."),
                               juce::dontSendNotification);
        else
            audioHint.setText (ui::utf8 ("Guitarras, bajos y micrófonos se conectan a la interfaz de audio (jack, XLR…). "
                                         "Toca tu instrumento: la entrada cuyo medidor se mueva es donde está enchufado."),
                               juce::dontSendNotification);

        // Interfaces detectadas (sin repetir nombres entre controladores)
        juce::StringArray detected;
        for (const auto& [type, names] : hub.getAudioDevicesByType())
            for (const auto& n : names)
                detected.addIfNotAlreadyThere (n);
        detectedLabel.setText (ui::utf8 ("Detectado: ") + (detected.isEmpty() ? juce::String::fromUTF8 (amt::i18n::tr ("nada")) : detected.joinIntoString (", ")),
                               juce::dontSendNotification);
        detectedLabel.setTooltip (detected.joinIntoString ("\n"));

        resized();
        repaint();
    }

    void DevicesComponent::timerCallback()
    {
        if (engine.getMidiOutputs().getProblems() != shownProblems)
        {
            rebuild();
            return;
        }
        for (auto& row : midiRows)
            row->update();

        for (auto& row : inputRows)
            row->setLevel (engine.consumeChannelPeak (row->index));
    }

    void DevicesComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, midiPlate.toFloat(), true, 12.0f);
        ui::drawPlate (g, audioPlate.toFloat(), true, 12.0f);

        if (midiRows.empty())
        {
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (15.0f));
            g.drawFittedText (ui::utf8 ("No hay ningún dispositivo MIDI conectado."),
                              midiViewport.getBounds().reduced (10), juce::Justification::centred, 2);
        }
    }

    void DevicesComponent::layoutRows()
    {
        const int midiWidth = midiViewport.getWidth() - midiViewport.getScrollBarThickness();
        midiRowsHolder.setSize (juce::jmax (0, midiWidth), static_cast<int> (midiRows.size()) * midiRowHeight);
        for (size_t i = 0; i < midiRows.size(); ++i)
            midiRows[i]->setBounds (0, static_cast<int> (i) * midiRowHeight, midiWidth, midiRowHeight);

        const int outputWidth = outputViewport.getWidth() - outputViewport.getScrollBarThickness();
        outputRowsHolder.setSize (juce::jmax (0, outputWidth), static_cast<int> (outputRows.size()) * outputRowHeight);
        for (size_t i = 0; i < outputRows.size(); ++i)
            outputRows[i]->setBounds (0, static_cast<int> (i) * outputRowHeight, outputWidth, outputRowHeight);

        const int inputWidth = inputViewport.getWidth() - inputViewport.getScrollBarThickness();
        inputRowsHolder.setSize (juce::jmax (0, inputWidth), static_cast<int> (inputRows.size()) * inputRowHeight);
        for (size_t i = 0; i < inputRows.size(); ++i)
            inputRows[i]->setBounds (0, static_cast<int> (i) * inputRowHeight, inputWidth, inputRowHeight);
    }

    void DevicesComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 18);
        const int gap = 18;
        midiPlate = area.removeFromLeft ((area.getWidth() - gap) / 2);
        area.removeFromLeft (gap);
        audioPlate = area;

        // --- MIDI -------------------------------------------------------------
        {
            auto inner = midiPlate.reduced (26, 18);
            midiHeader.setBounds (inner.removeFromTop (26));
            inner.removeFromTop (4);
            midiHint.setBounds (inner.removeFromTop (54));
            inner.removeFromTop (6);
            if (! outputRows.empty())
            {
                auto line = inner.removeFromBottom (28);
                offsetLabel.setBounds (line.removeFromLeft (juce::jmin (230, line.getWidth() / 2)));
                offsetSlider.setBounds (line);
                outputViewport.setBounds (inner.removeFromBottom (juce::jmin (static_cast<int> (outputRows.size()), 3) * outputRowHeight));
            }
            midiOutputsLabel.setBounds (inner.removeFromBottom (22));
            autoEnableToggle.setBounds (inner.removeFromBottom (30));
            inner.removeFromBottom (6);
            midiViewport.setBounds (inner);
        }

        // --- Audio ------------------------------------------------------------
        {
            auto inner = audioPlate.reduced (26, 18);
            audioHeader.setBounds (inner.removeFromTop (26));
            inner.removeFromTop (6);

            auto top = inner.removeFromTop (48);
            audioSettingsButton.setBounds (top.removeFromRight (juce::jmin (250, top.getWidth() / 2)).reduced (0, 6));
            top.removeFromRight (10);
            interfaceLabel.setBounds (top.removeFromTop (26));
            interfaceDetail.setBounds (top);

            inner.removeFromTop (6);
            audioHint.setBounds (inner.removeFromTop (54));
            inner.removeFromTop (4);
            detectedLabel.setBounds (inner.removeFromBottom (40));
            inner.removeFromBottom (6);
            inputViewport.setBounds (inner);
        }

        layoutRows();
    }
}
