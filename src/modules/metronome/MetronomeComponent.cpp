#include "modules/metronome/MetronomeComponent.h"
#include "keys/Shortcuts.h"
#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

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

        constexpr int settingsPanelHeight = 104;
        constexpr int displayHeight = 176;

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

        tapButton.setButtonText (ui::utf8 ("Tap tempo"));
        tapButton.onClick = [this] { tap(); };
        tapButton.setWantsKeyboardFocus (false);
        addAndMakeVisible (tapButton);

        transportButton.setClickingTogglesState (false);
        ui::setPrimary (transportButton);
        transportButton.setTooltip (ui::utf8 ("Iniciar o parar (barra espaciadora)"));
        transportButton.onClick = [this] { toggleRunning(); };
        transportButton.setWantsKeyboardFocus (false);
        addAndMakeVisible (transportButton);

        // --- Compás y sonido -----------------------------------------------
        ui::styleCaption (beatsCaption, ui::utf8 ("Tiempos por compás"));
        ui::styleCaption (unitCaption, "Figura del pulso");
        ui::styleCaption (subdivisionCaption, ui::utf8 ("Subdivisión"));
        ui::styleCaption (soundCaption, "Sonido");
        ui::styleCaption (volumeCaption, "Volumen");
        for (auto* l : { &beatsCaption, &unitCaption, &subdivisionCaption, &soundCaption, &volumeCaption })
            addAndMakeVisible (l);

        for (int i = 1; i <= dsp::MetronomeEngine::maxBeatsPerBar; ++i)
            beatsBox.addItem (juce::String (i), i);
        beatsBox.onChange = [this] { applyBeatsPerBar (beatsBox.getSelectedId()); };

        unitBox.addItem (ui::utf8 ("Blanca (/2)"), 2);
        unitBox.addItem (ui::utf8 ("Negra (/4)"), 4);
        unitBox.addItem (ui::utf8 ("Corchea (/8)"), 8);
        unitBox.addItem (ui::utf8 ("Semicorchea (/16)"), 16);
        unitBox.setTooltip (ui::utf8 ("Figura que vale un pulso. El BPM se refiere a esta figura."));
        unitBox.onChange = [this] { settings.setValue (Keys::unit, unitBox.getSelectedId()); };

        subdivisionBox.addItem (ui::utf8 ("Sin subdivisión"), 1);
        subdivisionBox.addItem (ui::utf8 ("2 por pulso (corcheas)"), 2);
        subdivisionBox.addItem (ui::utf8 ("3 por pulso (tresillos)"), 3);
        subdivisionBox.addItem (ui::utf8 ("4 por pulso (semicorcheas)"), 4);
        subdivisionBox.onChange = [this]
        {
            metronome.setSubdivision (subdivisionBox.getSelectedId());
            settings.setValue (Keys::subdivision, subdivisionBox.getSelectedId());
        };

        soundBox.addItem (ui::utf8 ("Electrónico"), static_cast<int> (dsp::ClickSound::Electronic) + 1);
        soundBox.addItem (juce::String::fromUTF8 (amt::i18n::tr ("Madera")), static_cast<int> (dsp::ClickSound::Woodblock) + 1);
        soundBox.addItem (juce::String::fromUTF8 (amt::i18n::tr ("Charles")), static_cast<int> (dsp::ClickSound::HiHat) + 1);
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
        volumeSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 26);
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

        keyTexts.watch ([this]
        {
            hintLabel.setText (keys::shortcuts().fill ("metronome", ui::utf8 ("{play}: iniciar/parar  ·  {up} {down}: ±1 BPM  ·  {up.more} {down.more}: ±5 BPM  ·  {tap}: tap  ·  Clic en un tiempo: acento / normal / silencio")),
                               juce::dontSendNotification);
            tapButton.setTooltip (keys::shortcuts().withKey (ui::utf8 ("Pulsa al ritmo para fijar el tempo (tecla T)"), "metronome", "tap"));
        });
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

        bpmText = juce::String (static_cast<int> (bpm));
        tempoName = tempoMarking (bpm);
        repaint (displayBounds);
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
        transportButton.setButtonText (running ? juce::String::fromUTF8 (amt::i18n::tr ("Parar")) : juce::String::fromUTF8 (amt::i18n::tr ("Iniciar")));
        transportButton.setIcon (running ? ui::Icon::stop : ui::Icon::play);
        transportButton.setToggleState (running, juce::dontSendNotification);
        repaint (displayBounds);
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
        const auto command = keys::find ("metronome", key);
        if (command == "play")      { toggleRunning(); return true; }
        if (command == "up")        { setTempo (metronome.getTempo() + 1.0); return true; }
        if (command == "down")      { setTempo (metronome.getTempo() - 1.0); return true; }
        if (command == "up.more")   { setTempo (metronome.getTempo() + 5.0); return true; }
        if (command == "down.more") { setTempo (metronome.getTempo() - 5.0); return true; }
        if (command == "tap")       { tap(); return true; }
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
        // --- Pantalla del tempo -------------------------------------------
        const auto display = displayBounds.toFloat();
        ui::drawDisplayWindow (g, display, 14.0f);

        auto inner = display.reduced (26.0f, 14.0f);
        auto right = inner.removeFromRight (juce::jmin (230.0f, inner.getWidth() * 0.38f));

        const bool running = metronome.isRunning();
        const auto glowColour = ui::Colours::amber;
        ui::drawGlowText (g, bpmText, inner, ui::displayFont (inner.getHeight() * 1.05f), glowColour,
                          juce::Justification::centredRight, running ? 18.0f : 12.0f, running ? 0.8f : 0.55f);

        right.removeFromLeft (18.0f);
        auto bpmRow = right.removeFromTop (right.getHeight() * 0.5f);
        ui::drawGlowText (g, "BPM", bpmRow.withTrimmedBottom (4.0f), ui::displayFont (34.0f),
                          ui::Colours::amber.withAlpha (0.8f), juce::Justification::bottomLeft, 8.0f, 0.4f);
        g.setColour (ui::Colours::brassLight.withAlpha (0.85f));
        g.setFont (ui::titleFont (22.0f));
        g.drawFittedText (tempoName, right.withTrimmedTop (6.0f).toNearestInt(), juce::Justification::topLeft, 1, 0.7f);

        // --- Pilotos de los tiempos ---------------------------------------
        ui::drawRecess (g, stripBounds.toFloat(), 12.0f);

        // --- Panel de ajustes ---------------------------------------------
        ui::drawPlate (g, settingsBounds.toFloat(), true, 12.0f);
    }

    void MetronomeComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 18);

        settingsBounds = area.removeFromBottom (settingsPanelHeight);
        auto settingsArea = settingsBounds.reduced (28, 18);
        area.removeFromBottom (6);

        hintLabel.setBounds (area.removeFromBottom (22));
        area.removeFromBottom (6);

        // Pantalla arriba, centrada
        const int displayWidth = juce::jmin (640, area.getWidth());
        const int dispH = juce::jmin (displayHeight, juce::jmax (110, area.getHeight() / 3));
        displayBounds = area.removeFromTop (dispH).withSizeKeepingCentre (displayWidth, dispH);
        area.removeFromTop (16);

        auto sliderRow = area.removeFromTop (42);
        const int rowWidth = juce::jmin (760, sliderRow.getWidth());
        auto row = sliderRow.withSizeKeepingCentre (rowWidth, 42);
        minus5.setBounds (row.removeFromLeft (58).reduced (3));
        minus1.setBounds (row.removeFromLeft (58).reduced (3));
        plus5.setBounds (row.removeFromRight (58).reduced (3));
        plus1.setBounds (row.removeFromRight (58).reduced (3));
        tempoSlider.setBounds (row.reduced (12, 0));
        area.removeFromTop (12);

        auto transportRow = area.removeFromTop (58);
        const int transportWidth = juce::jmin (460, transportRow.getWidth());
        auto transport = transportRow.withSizeKeepingCentre (transportWidth, 58);
        tapButton.setBounds (transport.removeFromLeft (transportWidth * 2 / 5).reduced (5));
        transportButton.setBounds (transport.reduced (5));
        area.removeFromTop (14);

        stripBounds = area.withSizeKeepingCentre (juce::jmin (area.getWidth(), 900), juce::jmin (area.getHeight(), 120));
        beatStrip.setBounds (stripBounds.reduced (16, 8));

        // --- Ajustes en rejilla ---------------------------------------------
        const int columns = 5;
        const int columnWidth = settingsArea.getWidth() / columns;
        auto captionRow = settingsArea.removeFromTop (22);
        settingsArea.removeFromTop (6);
        auto controlRow = settingsArea.removeFromTop (34);

        juce::Label* captions[] = { &beatsCaption, &unitCaption, &subdivisionCaption, &soundCaption, &volumeCaption };
        juce::Component* controls[] = { &beatsBox, &unitBox, &subdivisionBox, &soundBox, &volumeSlider };

        for (int i = 0; i < columns; ++i)
        {
            captions[i]->setBounds (captionRow.removeFromLeft (columnWidth).reduced (8, 0));
            controls[i]->setBounds (controlRow.removeFromLeft (columnWidth).reduced (8, 0));
        }
    }
}
