#include "modules/score/TranscribePanel.h"
#include "modules/score/TranscribeRhythm.h"
#include "core/DataFolder.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    using transcription::Instrument;

    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        int instrumentId (Instrument i)
        {
            switch (i)
            {
                case Instrument::piano:  return 1;
                case Instrument::guitar: return 2;
                case Instrument::bass:   return 3;
                case Instrument::voice:  return 4;
                case Instrument::other:  return 5;
            }
            return 1;
        }

        Instrument instrumentFromId (int id)
        {
            switch (id)
            {
                case 2:  return Instrument::guitar;
                case 3:  return Instrument::bass;
                case 4:  return Instrument::voice;
                case 5:  return Instrument::other;
                default: return Instrument::piano;
            }
        }

        void styleLabel (juce::Label& l, const juce::String& text, bool dim = false)
        {
            l.setText (text, juce::dontSendNotification);
            l.setFont (ui::makeFont (14.0f));
            l.setColour (juce::Label::textColourId, dim ? ui::Colours::textDim : ui::Colours::text);
        }
    }

    // =====================================================================================
    TranscribePanel::TranscribePanel (std::shared_ptr<const transcription::Analysis> a, Instrument instrument, double currentScoreTempo)
        : analysis (std::move (a)), scoreTempo (currentScoreTempo)
    {
        jassert (analysis != nullptr);
        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        titleLabel.setText (u ("Transcribir: ") + analysis->name, juce::dontSendNotification);
        styleLabel (summaryLabel, {});
        summaryLabel.setJustificationType (juce::Justification::topLeft);
        styleLabel (instrumentLabel, u ("Instrumento"));
        styleLabel (sensitivityLabel, u ("Sensibilidad"));
        styleLabel (onsetLabel, u ("Ataques"));
        styleLabel (minLengthLabel, u ("Nota más corta"));
        styleLabel (tempoLabel, u ("Tempo (negras/min)"));
        styleLabel (tempoInfo, {}, true);
        styleLabel (firstBeatLabel, u ("Primer tiempo (s)"));
        styleLabel (meterLabel, u ("Compás"));
        styleLabel (keyLabel, u ("Armadura"));
        styleLabel (noteLabel, u ("El tempo y el primer tiempo deciden dónde caen las notas en los compases. Con el tempo "
                                  "detectado (o su doble o su mitad), las notas siguen los pulsos reales aunque la grabación "
                                  "acelere o frene. Al añadir partes a la partitura actual se usa su tempo. "
                                  "Basic Pitch (Spotify, Apache-2.0) funciona mejor con un solo instrumento: "
                                  "separa antes la pista si la canción tiene varios."), true);
        noteLabel.setFont (ui::makeFont (13.0f));
        noteLabel.setJustificationType (juce::Justification::topLeft);
        for (auto* l : { &titleLabel, &summaryLabel, &instrumentLabel, &sensitivityLabel, &onsetLabel, &minLengthLabel,
                         &tempoLabel, &tempoInfo, &firstBeatLabel, &meterLabel, &keyLabel, &noteLabel })
            addAndMakeVisible (*l);

        instrumentBox.addItem (u ("Piano (mano derecha e izquierda)"), 1);
        instrumentBox.addItem (u ("Guitarra"), 2);
        instrumentBox.addItem (u ("Bajo"), 3);
        instrumentBox.addItem (u ("Voz o melodía"), 4);
        instrumentBox.addItem (u ("Otro (un pentagrama)"), 5);
        instrumentBox.onChange = [this]
        {
            melodyToggle.setToggleState (instrumentFromId (instrumentBox.getSelectedId()) == Instrument::voice, juce::dontSendNotification);
            scheduleDecode();
        };
        addAndMakeVisible (instrumentBox);

        melodyToggle.setButtonText (u ("Solo la melodía (una nota a la vez)"));
        melodyToggle.onClick = [this] { scheduleDecode(); };
        tripletToggle.setButtonText (u ("Permitir tresillos"));
        tripletToggle.setToggleState (true, juce::dontSendNotification);
        bendsToggle.setButtonText (u ("Inflexiones de tono en el MIDI"));
        bendsToggle.setToggleState (true, juce::dontSendNotification);
        cleanToggle.setButtonText (u ("Quitar armónicos fantasma y unir notas partidas"));
        cleanToggle.setTooltip (u ("Quita las notas débiles que aparecen una octava (o una octava y quinta) por encima de otra y une la misma nota cortada en trozos. Desactívalo si de verdad se tocan esas octavas muy suaves."));
        cleanToggle.setToggleState (true, juce::dontSendNotification);
        cleanToggle.onClick = [this] { scheduleDecode(); };
        for (auto* b : { &melodyToggle, &tripletToggle, &bendsToggle, &cleanToggle })
            addAndMakeVisible (*b);

        auto setupSlider = [this] (juce::Slider& s, double lo, double hi, double step, double value, const juce::String& suffix)
        {
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 24);
            s.setRange (lo, hi, step);
            s.setValue (value, juce::dontSendNotification);
            s.setTextValueSuffix (suffix);
            addAndMakeVisible (s);
        };
        // Sensibilidad 0..100 → umbral de nota 0,6..0,1 (60 = 0,3, el valor por defecto de Basic Pitch)
        setupSlider (sensitivitySlider, 0.0, 100.0, 1.0, 60.0, {});
        sensitivitySlider.setTooltip (u ("Más alto: más notas (también más falsas)"));
        // Ataques 0..100 → umbral de inicio 0,8..0,2 (50 = 0,5)
        setupSlider (onsetSlider, 0.0, 100.0, 1.0, 50.0, {});
        onsetSlider.setTooltip (u ("Más alto: separa más notas repetidas"));
        setupSlider (minLengthSlider, 30.0, 300.0, 1.0, 128.0, " ms");
        for (auto* s : { &sensitivitySlider, &onsetSlider, &minLengthSlider })
            s->onValueChange = [this] { scheduleDecode(); };

        setupSlider (tempoSlider, 20.0, 300.0, 0.1, 120.0, {});
        tempoSlider.onValueChange = [this] { setTempo (tempoSlider.getValue()); };
        setupSlider (firstBeatSlider, 0.0, 0.5, 0.001, 0.0, " s");
        halfButton.setButtonText ("/2");
        halfButton.setTooltip (u ("Mitad de tempo"));
        halfButton.onClick = [this] { setTempo (tempoSlider.getValue() / 2.0); };
        doubleButton.setButtonText ("x2");
        doubleButton.setTooltip (u ("Doble de tempo"));
        doubleButton.onClick = [this] { setTempo (tempoSlider.getValue() * 2.0); };
        addAndMakeVisible (halfButton);
        addAndMakeVisible (doubleButton);

        for (int i = 0; i < static_cast<int> (std::size (transcribeMeters)); ++i)
            meterBox.addItem (transcribeMeters[i].label, i + 1);
        meterBox.setSelectedId (1, juce::dontSendNotification);
        meterBox.onChange = [this] { meterChanged(); };
        addAndMakeVisible (meterBox);

        for (int f = -7; f <= 7; ++f)
            keyBox.addItem (fifthsLabel (f), f + 8);
        keyBox.onChange = [this] { keyTouched = true; };
        addAndMakeVisible (keyBox);

        newButton.setButtonText (u ("Crear partitura nueva"));
        ui::setPrimary (newButton);
        newButton.onClick = [this]
        {
            if (onNewScore)
                onNewScore (transcription::notesToScore (notes, scoreOptions()));
        };
        addButton.setButtonText (u ("Añadir a la partitura actual"));
        addButton.onClick = [this]
        {
            if (! onAddParts)
                return;
            auto options = scoreOptions();
            options.bpm = scoreTempo;
            options.beatTimes = transcription::alignBeats (analysis->rhythm.beats, options.bpm, options.firstBeat);
            const auto mapper = transcription::makeTickMapper (notes, options);
            onAddParts (transcription::partsFor (options.instrument, notes, options.splitPitch),
                        transcription::rawNotesFor (options.instrument, notes, mapper, options.splitPitch));
        };
        midiButton.setButtonText (u ("Guardar MIDI sin cuantizar..."));
        midiButton.setTooltip (u ("Con los tiempos reales, para llevarlo a otro programa"));
        midiButton.onClick = [this] { saveMidi(); };
        closeButton.setButtonText (u ("Cerrar"));
        closeButton.onClick = [this] { if (onClose) onClose(); };
        for (auto* b : { &newButton, &addButton, &midiButton, &closeButton })
            addAndMakeVisible (*b);

        // Valores iniciales: lo detectado
        const auto& tempo = analysis->rhythm.tempo;
        const double bpm = tempo.bpm > 0.0 ? tempo.bpm : 120.0;
        meterBox.setSelectedId (meterIdFor (analysis->rhythm.beatsPerBar), juce::dontSendNotification);
        tempoSlider.setValue (std::round (bpm * 10.0) / 10.0, juce::dontSendNotification);
        setTempo (tempoSlider.getValue());
        firstBeatSlider.setValue (tempo.bpm > 0.0 ? tempo.firstBeat : 0.0, juce::dontSendNotification);
        if (tempo.bpm > 0.0)
            tempoInfo.setText (rhythmSummary (analysis->rhythm), juce::dontSendNotification);
        else
            tempoInfo.setText (u ("No se ha podido detectar el tempo"), juce::dontSendNotification);

        instrumentBox.setSelectedId (instrumentId (instrument), juce::dontSendNotification);
        melodyToggle.setToggleState (instrument == Instrument::voice, juce::dontSendNotification);
        redecode();
        setSize (720, 576);
    }

    TranscribePanel::~TranscribePanel()
    {
        *alive = false;
        stopTimer();
    }

    juce::String TranscribePanel::fifthsLabel (int fifths)
    {
        transcription::KeyEstimate major, minor;
        major.fifths = minor.fifths = fifths;
        minor.minor = true;
        juce::String text = juce::String::fromUTF8 (transcription::keyName (major).c_str()) + " / "
                            + juce::String::fromUTF8 (transcription::keyName (minor).c_str());
        if (fifths == 0)
            return text + u (" (sin alteraciones)");
        const int n = std::abs (fifths);
        return text + " (" + juce::String (n) + (fifths > 0 ? (n == 1 ? u (" sostenido)") : u (" sostenidos)"))
                                                             : (n == 1 ? u (" bemol)") : u (" bemoles)")));
    }

    // =====================================================================================
    void TranscribePanel::setInstrument (Instrument instrument)
    {
        instrumentBox.setSelectedId (instrumentId (instrument), juce::dontSendNotification);
        melodyToggle.setToggleState (instrument == Instrument::voice, juce::dontSendNotification);
        redecode();
    }

    transcription::DecodeOptions TranscribePanel::decodeOptions() const
    {
        return transcription::decodeOptionsFor (instrumentFromId (instrumentBox.getSelectedId()), sensitivitySlider.getValue(),
                                                onsetSlider.getValue(), minLengthSlider.getValue());
    }

    transcription::ScoreOptions TranscribePanel::scoreOptions() const
    {
        transcription::ScoreOptions o;
        o.title = analysis->name.toStdString();
        o.instrument = instrumentFromId (instrumentBox.getSelectedId());
        o.bpm = tempoSlider.getValue();
        o.firstBeat = firstBeatSlider.getValue();
        o.beatTimes = transcription::alignBeats (analysis->rhythm.beats, o.bpm, o.firstBeat);
        const auto& m = meterFor (meterBox.getSelectedId());
        o.beats = m.beats;
        o.beatType = m.beatType;
        o.keyFifths = keyBox.getSelectedId() > 0 ? keyBox.getSelectedId() - 8 : detectedKey.fifths;
        o.allowTriplets = tripletToggle.getToggleState();
        return o;
    }

    void TranscribePanel::redecode()
    {
        stopTimer();
        const auto options = decodeOptions();
        notes = transcription::decodeNotes (analysis->activations, options);
        if (cleanToggle.getToggleState())
            notes = transcription::cleanNotes (std::move (notes));
        if (melodyToggle.getToggleState())
            notes = transcription::keepHighestLine (std::move (notes), options.minNoteMs / 1000.0);
        detectedKey = transcription::estimateKey (notes);
        if (! keyTouched)
            keyBox.setSelectedId (detectedKey.fifths + 8, juce::dontSendNotification);
        updateSummary();
    }

    void TranscribePanel::scheduleDecode()
    {
        startTimer (150);   // las barras generan muchos cambios seguidos
    }

    void TranscribePanel::timerCallback()
    {
        redecode();
    }

    void TranscribePanel::updateSummary()
    {
        int low = 128, high = -1;
        for (const auto& n : notes)
        {
            low = std::min (low, n.pitch);
            high = std::max (high, n.pitch);
        }
        juce::String text = juce::String (analysis->seconds, 1) + u (" s · ") + juce::String (static_cast<int> (notes.size()))
                            + (notes.size() == 1 ? u (" nota") : u (" notas"));
        if (! notes.empty())
        {
            text << u (" · de ") << juce::MidiMessage::getMidiNoteName (low, true, true, 4) << u (" a ")
                 << juce::MidiMessage::getMidiNoteName (high, true, true, 4);
            text << u (" · tonalidad probable: ") << juce::String::fromUTF8 (transcription::keyName (detectedKey).c_str());
        }
        else
        {
            text << u (" · prueba a subir la sensibilidad");
        }
        summaryLabel.setText (text, juce::dontSendNotification);
        const bool has = ! notes.empty();
        newButton.setEnabled (has);
        addButton.setEnabled (has);
        midiButton.setEnabled (has);
    }

    void TranscribePanel::setTempo (double bpm)
    {
        bpm = juce::jlimit (20.0, 300.0, bpm);
        if (std::abs (tempoSlider.getValue() - bpm) > 1.0e-9)
            tempoSlider.setValue (bpm, juce::dontSendNotification);
        updateFirstBeatRange();
    }

    void TranscribePanel::updateFirstBeatRange()
    {
        // El primer tiempo se mueve dentro de un compás
        const double bar = barSeconds (tempoSlider.getValue(), meterBox.getSelectedId());
        const double limit = std::max (bar, analysis->rhythm.tempo.firstBeat);   // con tempo libre, el primer compás puede ser más largo
        const double current = firstBeatSlider.getValue();
        firstBeatSlider.setRange (0.0, limit, 0.001);
        firstBeatSlider.setValue (current <= limit ? current : std::fmod (current, bar), juce::dontSendNotification);
    }

    void TranscribePanel::meterChanged()
    {
        // El pulso de los compases compuestos es la negra con puntillo: el tempo en negras es 1,5 veces el del pulso
        const bool compound = isCompound (meterBox.getSelectedId());
        if (compound != compoundMeter)
        {
            compoundMeter = compound;
            setTempo (tempoSlider.getValue() * (compound ? 1.5 : 1.0 / 1.5));
        }
        else
            updateFirstBeatRange();
    }

    void TranscribePanel::saveMidi()
    {
        const auto folder = amt::folders::root().getChildFile ("Partituras");
        folder.createDirectory();
        chooser = std::make_unique<juce::FileChooser> (u ("Guardar MIDI"), folder.getChildFile (juce::File::createLegalFileName (analysis->name) + ".mid"), "*.mid");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak] (const juce::FileChooser& fc)
            {
                auto file = fc.getResult();
                if (weak.lock() == nullptr || file == juce::File())
                    return;
                file = file.withFileExtension (".mid");
                const auto bytes = transcription::writeNotesMidi (notes, tempoSlider.getValue(),
                                                                  transcription::generalMidiProgram (instrumentFromId (instrumentBox.getSelectedId())),
                                                                  bendsToggle.getToggleState());
                const bool ok = file.replaceWithData (bytes.data(), bytes.size());
                juce::AlertWindow::showMessageBoxAsync (ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                                        u ("Guardar MIDI"),
                                                        ok ? u ("Guardado en:\n") + file.getFullPathName() : u ("No se pudo escribir ") + file.getFullPathName());
            });
    }

    // =====================================================================================
    void TranscribePanel::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
        ui::drawPlate (g, getLocalBounds().reduced (6).toFloat(), true, 10.0f);
    }

    void TranscribePanel::resized()
    {
        auto area = getLocalBounds().reduced (24, 20);
        titleLabel.setBounds (area.removeFromTop (28));
        summaryLabel.setBounds (area.removeFromTop (40));
        area.removeFromTop (6);

        constexpr int labelWidth = 170;
        auto row = [&area] (int h = 30) { auto r = area.removeFromTop (h); area.removeFromTop (6); return r; };

        auto r = row();
        instrumentLabel.setBounds (r.removeFromLeft (labelWidth));
        instrumentBox.setBounds (r.removeFromLeft (280));
        r.removeFromLeft (10);
        melodyToggle.setBounds (r);

        r = row();
        sensitivityLabel.setBounds (r.removeFromLeft (labelWidth));
        sensitivitySlider.setBounds (r);
        r = row();
        onsetLabel.setBounds (r.removeFromLeft (labelWidth));
        onsetSlider.setBounds (r);
        r = row();
        minLengthLabel.setBounds (r.removeFromLeft (labelWidth));
        minLengthSlider.setBounds (r);
        r = row();
        r.removeFromLeft (labelWidth);
        cleanToggle.setBounds (r);

        area.removeFromTop (6);
        r = row();
        tempoLabel.setBounds (r.removeFromLeft (labelWidth));
        doubleButton.setBounds (r.removeFromRight (44));
        r.removeFromRight (4);
        halfButton.setBounds (r.removeFromRight (44));
        r.removeFromRight (8);
        tempoSlider.setBounds (r);
        r = row (22);
        r.removeFromLeft (labelWidth);
        tempoInfo.setBounds (r);
        r = row();
        firstBeatLabel.setBounds (r.removeFromLeft (labelWidth));
        firstBeatSlider.setBounds (r);
        r = row();
        meterLabel.setBounds (r.removeFromLeft (labelWidth));
        meterBox.setBounds (r.removeFromLeft (100));
        r.removeFromLeft (16);
        keyLabel.setBounds (r.removeFromLeft (80));
        keyBox.setBounds (r);
        r = row();
        r.removeFromLeft (labelWidth);
        tripletToggle.setBounds (r.removeFromLeft (200));
        bendsToggle.setBounds (r);

        auto buttons = area.removeFromBottom (34);
        closeButton.setBounds (buttons.removeFromRight (100));
        buttons.removeFromRight (8);
        const int w = (buttons.getWidth() - 16) / 3;
        newButton.setBounds (buttons.removeFromLeft (w));
        buttons.removeFromLeft (8);
        addButton.setBounds (buttons.removeFromLeft (w));
        buttons.removeFromLeft (8);
        midiButton.setBounds (buttons);
        area.removeFromBottom (8);
        noteLabel.setBounds (area);
    }
}
