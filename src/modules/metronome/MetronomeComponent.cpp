#include "modules/metronome/MetronomeComponent.h"
#include "ui/AmtLookAndFeel.h"

namespace amt::modules
{
    namespace
    {
        namespace Keys
        {
            constexpr const char* bpm         = "metronome.bpm";
            constexpr const char* beats       = "metronome.beatsPerBar";
            constexpr const char* unit        = "metronome.beatUnit";
            constexpr const char* subdivision = "metronome.subdivision";
            constexpr const char* sound       = "metronome.sound";
            constexpr const char* volume      = "metronome.volume";
            constexpr const char* accents     = "metronome.accents";
        }

        constexpr int settingsPanelHeight = 100;

        void styleCaption (juce::Label& label, const juce::String& text)
        {
            label.setText (text, juce::dontSendNotification);
            label.setFont (ui::makeFont (13.0f));
            label.setColour (juce::Label::textColourId, ui::Colours::textDim);
            label.setJustificationType (juce::Justification::centredLeft);
        }

        char accentToChar (dsp::BeatAccent a)
        {
            return a == dsp::BeatAccent::Accent ? 'A' : a == dsp::BeatAccent::Mute ? 'M' : 'N';
        }

        dsp::BeatAccent charToAccent (juce::juce_wchar c)
        {
            return c == 'A' ? dsp::BeatAccent::Accent : c == 'M' ? dsp::BeatAccent::Mute : dsp::BeatAccent::Normal;
        }
    }

    MetronomeComponent::MetronomeComponent (AudioEngine& engine, juce::PropertiesFile& settingsFile)
        : metronome (engine.getMetronome()),
          settings (settingsFile)
    {
        setWantsKeyboardFocus (true);

        // --- Tempo ----------------------------------------------------------
        bpmLabel.setFont (ui::makeFont (96.0f, true));
        bpmLabel.setJustificationType (juce::Justification::centred);
        bpmLabel.setColour (juce::Label::textColourId, ui::Colours::text);
        addAndMakeVisible (bpmLabel);

        bpmCaption.setText ("BPM", juce::dontSendNotification);
        bpmCaption.setFont (ui::makeFont (18.0f));
        bpmCaption.setColour (juce::Label::textColourId, ui::Colours::textDim);
        bpmCaption.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (bpmCaption);

        tempoNameLabel.setFont (ui::makeFont (18.0f));
        tempoNameLabel.setColour (juce::Label::textColourId, ui::Colours::accent);
        tempoNameLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (tempoNameLabel);

        tempoSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        tempoSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        tempoSlider.setRange (dsp::MetronomeEngine::minBpm, dsp::MetronomeEngine::maxBpm, 1.0);
        tempoSlider.onValueChange = [this] { setTempo (tempoSlider.getValue()); };
        addAndMakeVisible (tempoSlider);

        minus5.onClick = [this] { setTempo (metronome.getTempo() - 5.0); };
        minus1.onClick = [this] { setTempo (metronome.getTempo() - 1.0); };
        plus1.onClick  = [this] { setTempo (metronome.getTempo() + 1.0); };
        plus5.onClick  = [this] { setTempo (metronome.getTempo() + 5.0); };
        for (auto* b : { &minus5, &minus1, &plus1, &plus5 })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        tapButton.setTooltip ("Pulsa al ritmo para fijar el tempo (tecla T)");
        tapButton.onClick = [this] { tap(); };
        tapButton.setWantsKeyboardFocus (false);
        addAndMakeVisible (tapButton);

        transportButton.setClickingTogglesState (false);
        transportButton.setTooltip ("Iniciar o parar (barra espaciadora)");
        transportButton.onClick = [this] { toggleRunning(); };
        transportButton.setWantsKeyboardFocus (false);
        addAndMakeVisible (transportButton);

        // --- Compás y sonido -----------------------------------------------
        styleCaption (beatsCaption, ui::utf8 ("Tiempos por compás"));
        styleCaption (unitCaption, "Figura del pulso");
        styleCaption (subdivisionCaption, ui::utf8 ("Subdivisión"));
        styleCaption (soundCaption, "Sonido");
        styleCaption (volumeCaption, "Volumen");
        for (auto* l : { &beatsCaption, &unitCaption, &subdivisionCaption, &soundCaption, &volumeCaption })
            addAndMakeVisible (l);

        for (int i = 1; i <= dsp::MetronomeEngine::maxBeatsPerBar; ++i)
            beatsBox.addItem (juce::String (i), i);
        beatsBox.onChange = [this] { applyBeatsPerBar (beatsBox.getSelectedId()); };

        unitBox.addItem ("Blanca (/2)", 2);
        unitBox.addItem ("Negra (/4)", 4);
        unitBox.addItem ("Corchea (/8)", 8);
        unitBox.addItem ("Semicorchea (/16)", 16);
        unitBox.setTooltip ("Figura que vale un pulso. El BPM se refiere a esta figura.");
        unitBox.onChange = [this] { settings.setValue (Keys::unit, unitBox.getSelectedId()); };

        subdivisionBox.addItem (ui::utf8 ("Sin subdivisión"), 1);
        subdivisionBox.addItem ("2 por pulso (corcheas)", 2);
        subdivisionBox.addItem ("3 por pulso (tresillos)", 3);
        subdivisionBox.addItem ("4 por pulso (semicorcheas)", 4);
        subdivisionBox.onChange = [this]
        {
            metronome.setSubdivision (subdivisionBox.getSelectedId());
            settings.setValue (Keys::subdivision, subdivisionBox.getSelectedId());
        };

        soundBox.addItem (ui::utf8 ("Electrónico"), static_cast<int> (dsp::ClickSound::Electronic) + 1);
        soundBox.addItem ("Madera", static_cast<int> (dsp::ClickSound::Woodblock) + 1);
        soundBox.addItem ("Charles", static_cast<int> (dsp::ClickSound::HiHat) + 1);
        soundBox.onChange = [this]
        {
            metronome.setSound (static_cast<dsp::ClickSound> (soundBox.getSelectedId() - 1));
            settings.setValue (Keys::sound, soundBox.getSelectedId() - 1);
        };

        for (auto* box : { &beatsBox, &unitBox, &subdivisionBox, &soundBox })
        {
            box->setWantsKeyboardFocus (false);
            addAndMakeVisible (box);
        }

        volumeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        volumeSlider.setRange (0.0, 100.0, 1.0);
        volumeSlider.setTextValueSuffix (" %");
        volumeSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 24);
        volumeSlider.setWantsKeyboardFocus (false);
        volumeSlider.onValueChange = [this]
        {
            metronome.setVolume (static_cast<float> (volumeSlider.getValue() / 100.0));
            settings.setValue (Keys::volume, volumeSlider.getValue());
        };
        addAndMakeVisible (volumeSlider);

        // --- Tiempos --------------------------------------------------------
        beatStrip.onAccentChanged = [this] (int beat, dsp::BeatAccent accent)
        {
            metronome.setAccent (beat, accent);
            saveAccents();
        };
        addAndMakeVisible (beatStrip);

        hintLabel.setText (ui::utf8 ("Espacio: iniciar/parar  ·  ↑/↓: ±1 BPM  ·  Re Pág/Av Pág: ±5 BPM  ·  T: tap  ·  Clic en un tiempo: acento / normal / silencio"),
                           juce::dontSendNotification);
        hintLabel.setFont (ui::makeFont (13.0f));
        hintLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        hintLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (hintLabel);

        loadSettings();
        updateTransportButton();
        startTimerHz (60);
    }

    MetronomeComponent::~MetronomeComponent()
    {
        stopTimer();
    }

    // -------------------------------------------------------------------------
    void MetronomeComponent::loadSettings()
    {
        const double bpm = settings.getDoubleValue (Keys::bpm, 120.0);
        const int beats  = juce::jlimit (1, dsp::MetronomeEngine::maxBeatsPerBar, settings.getIntValue (Keys::beats, 4));
        const int unit   = settings.getIntValue (Keys::unit, 4);
        const int subs   = juce::jlimit (1, dsp::MetronomeEngine::maxSubdivision, settings.getIntValue (Keys::subdivision, 1));
        const int sound  = juce::jlimit (0, static_cast<int> (dsp::ClickSound::count) - 1, settings.getIntValue (Keys::sound, 0));
        const double vol = juce::jlimit (0.0, 100.0, settings.getDoubleValue (Keys::volume, 80.0));
        const auto accentString = settings.getValue (Keys::accents, "ANNNNNNNNNNNNNNN");

        for (int i = 0; i < dsp::MetronomeEngine::maxBeatsPerBar; ++i)
        {
            const auto accent = i < accentString.length() ? charToAccent (accentString[i])
                                                          : (i == 0 ? dsp::BeatAccent::Accent : dsp::BeatAccent::Normal);
            metronome.setAccent (i, accent);
            beatStrip.setAccent (i, accent);
        }

        setTempo (bpm);
        beatsBox.setSelectedId (beats, juce::sendNotificationSync);
        unitBox.setSelectedId (unit == 2 || unit == 8 || unit == 16 ? unit : 4, juce::dontSendNotification);
        subdivisionBox.setSelectedId (subs, juce::sendNotificationSync);
        soundBox.setSelectedId (sound + 1, juce::sendNotificationSync);
        volumeSlider.setValue (vol, juce::sendNotificationSync);
    }

    void MetronomeComponent::saveAccents()
    {
        juce::String s;
        for (int i = 0; i < dsp::MetronomeEngine::maxBeatsPerBar; ++i)
            s << accentToChar (beatStrip.getAccent (i));
        settings.setValue (Keys::accents, s);
    }

    void MetronomeComponent::setTempo (double bpm)
    {
        bpm = juce::jlimit (dsp::MetronomeEngine::minBpm, dsp::MetronomeEngine::maxBpm, std::round (bpm));
        metronome.setTempo (bpm);
        settings.setValue (Keys::bpm, bpm);

        bpmLabel.setText (juce::String (static_cast<int> (bpm)), juce::dontSendNotification);
        tempoNameLabel.setText (tempoMarking (bpm), juce::dontSendNotification);
        tempoSlider.setValue (bpm, juce::dontSendNotification);
    }

    void MetronomeComponent::tap()
    {
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        if (const auto bpm = tapTempo.tap (now))
            setTempo (*bpm);
    }

    void MetronomeComponent::applyBeatsPerBar (int beats)
    {
        if (beats < 1)
            return;
        metronome.setBeatsPerBar (beats);
        beatStrip.setNumBeats (beats);
        settings.setValue (Keys::beats, beats);
    }

    void MetronomeComponent::toggleRunning()
    {
        if (metronome.isRunning())
            metronome.stop();
        else
            metronome.start();

        updateTransportButton();
    }

    void MetronomeComponent::updateTransportButton()
    {
        const bool running = metronome.isRunning();
        transportButton.setButtonText (running ? "Parar" : "Iniciar");
        transportButton.setToggleState (running, juce::dontSendNotification);
    }

    juce::String MetronomeComponent::tempoMarking (double bpm)
    {
        // Rangos orientativos; varían según la tradición y el metrónomo.
        if (bpm < 40)  return "Grave";
        if (bpm < 60)  return "Largo";
        if (bpm < 66)  return "Larghetto";
        if (bpm < 76)  return "Adagio";
        if (bpm < 108) return "Andante";
        if (bpm < 120) return "Moderato";
        if (bpm < 156) return "Allegro";
        if (bpm < 176) return "Vivace";
        if (bpm < 200) return "Presto";
        return "Prestissimo";
    }

    // -------------------------------------------------------------------------
    void MetronomeComponent::timerCallback()
    {
        const auto counter = metronome.getBeatCounter();
        const bool newBeat = counter != lastBeatCounter;
        lastBeatCounter = counter;

        beatStrip.setCurrentBeat (metronome.getCurrentBeat(), newBeat);

        if (transportButton.getToggleState() != metronome.isRunning())
            updateTransportButton();
    }

    bool MetronomeComponent::keyPressed (const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::spaceKey)          { toggleRunning(); return true; }
        if (key == juce::KeyPress::upKey)             { setTempo (metronome.getTempo() + 1.0); return true; }
        if (key == juce::KeyPress::downKey)           { setTempo (metronome.getTempo() - 1.0); return true; }
        if (key == juce::KeyPress::pageUpKey)         { setTempo (metronome.getTempo() + 5.0); return true; }
        if (key == juce::KeyPress::pageDownKey)       { setTempo (metronome.getTempo() - 5.0); return true; }
        if (key.getTextCharacter() == 't' || key.getTextCharacter() == 'T') { tap(); return true; }
        return false;
    }

    void MetronomeComponent::visibilityChanged()
    {
        if (isShowing())
            grabKeyboardFocus();
    }

    // -------------------------------------------------------------------------
    void MetronomeComponent::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);

        auto area = getLocalBounds().reduced (24);
        g.setColour (ui::Colours::panel);
        g.fillRoundedRectangle (area.removeFromBottom (settingsPanelHeight).toFloat(), 10.0f);
    }

    void MetronomeComponent::resized()
    {
        auto area = getLocalBounds().reduced (24);

        auto settingsArea = area.removeFromBottom (settingsPanelHeight).reduced (20, 16);
        area.removeFromBottom (8);

        // --- Parte superior: tempo y transporte ----------------------------
        hintLabel.setBounds (area.removeFromBottom (22));
        area.removeFromBottom (6);

        auto stripArea = area.removeFromBottom (juce::jmin (110, area.getHeight() / 4));
        beatStrip.setBounds (stripArea.reduced (stripArea.getWidth() / 10, 4));
        area.removeFromBottom (8);

        auto transportRow = area.removeFromBottom (54);
        const int transportWidth = juce::jmin (420, transportRow.getWidth());
        auto transport = transportRow.withSizeKeepingCentre (transportWidth, 54);
        tapButton.setBounds (transport.removeFromLeft (transportWidth / 3).reduced (4));
        transportButton.setBounds (transport.reduced (4));
        area.removeFromBottom (10);

        auto sliderRow = area.removeFromBottom (40);
        const int rowWidth = juce::jmin (720, sliderRow.getWidth());
        auto row = sliderRow.withSizeKeepingCentre (rowWidth, 40);
        minus5.setBounds (row.removeFromLeft (56).reduced (3));
        minus1.setBounds (row.removeFromLeft (56).reduced (3));
        plus5.setBounds (row.removeFromRight (56).reduced (3));
        plus1.setBounds (row.removeFromRight (56).reduced (3));
        tempoSlider.setBounds (row.reduced (10, 0));

        tempoNameLabel.setBounds (area.removeFromBottom (26));
        bpmCaption.setBounds (area.removeFromBottom (24));
        const int bpmHeight = juce::jmin (130, area.getHeight());
        bpmLabel.setFont (ui::makeFont (static_cast<float> (bpmHeight) * 0.8f, true));
        bpmLabel.setBounds (area.removeFromBottom (bpmHeight));

        // --- Parte inferior: ajustes en rejilla -----------------------------
        const int columns = 5;
        const int columnWidth = settingsArea.getWidth() / columns;
        auto captionRow = settingsArea.removeFromTop (22);
        settingsArea.removeFromTop (4);
        auto controlRow = settingsArea.removeFromTop (34);

        juce::Label* captions[] = { &beatsCaption, &unitCaption, &subdivisionCaption, &soundCaption, &volumeCaption };
        juce::Component* controls[] = { &beatsBox, &unitBox, &subdivisionBox, &soundBox, &volumeSlider };

        for (int i = 0; i < columns; ++i)
        {
            captions[i]->setBounds (captionRow.removeFromLeft (columnWidth).reduced (6, 0));
            controls[i]->setBounds (controlRow.removeFromLeft (columnWidth).reduced (6, 0));
        }
    }
}
