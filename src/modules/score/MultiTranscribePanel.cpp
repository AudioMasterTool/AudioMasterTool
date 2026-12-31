#include "modules/score/MultiTranscribePanel.h"
#include "modules/score/TranscribeRhythm.h"
#include "core/DataFolder.h"

#include "modules/score/TranscribePanel.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    using transcription::Instrument;

    namespace
    {
        juce::String u (const char* text) { return ui::utf8 (text); }

        constexpr int rowHeight = 32;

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

        void setupSlider (juce::Slider& s, double lo, double hi, double step, double value, const juce::String& suffix)
        {
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 24);
            s.setRange (lo, hi, step);
            s.setValue (value, juce::dontSendNotification);
            s.setTextValueSuffix (suffix);
        }
    }

    // =====================================================================================
    MultiTranscribePanel::MultiTranscribePanel (std::shared_ptr<const transcription::MultiAnalysis> a, double currentScoreTempo)
        : analysis (std::move (a)), scoreTempo (currentScoreTempo)
    {
        jassert (analysis != nullptr);
        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        titleLabel.setText (u ("Transcribir pistas: ") + analysis->name, juce::dontSendNotification);
        styleLabel (summaryLabel, {});
        summaryLabel.setJustificationType (juce::Justification::topLeft);
        styleLabel (tracksLabel, u ("Pistas"));
        styleLabel (sensitivityCaption, u ("Sensibilidad (más alto: más notas, también más falsas)"), true);
        styleLabel (tempoLabel, u ("Tempo (negras/min)"));
        styleLabel (tempoInfo, {}, true);
        styleLabel (firstBeatLabel, u ("Primer tiempo (s)"));
        styleLabel (meterLabel, u ("Compás"));
        styleLabel (keyLabel, u ("Armadura"));
        styleLabel (noteLabel, u ("Cada pista se convierte en una parte de la partitura (el piano en dos). La batería se "
                                  "transcribe con un detector propio de bombo, caja, charles y platos; no distingue toms ni ride. "
                                  "El tempo y el primer tiempo deciden dónde caen las notas en los compases; con el tempo "
                                  "detectado (o su doble o su mitad), siguen los pulsos reales aunque la grabación acelere o "
                                  "frene. Al añadir a la partitura actual se usa su tempo."), true);
        noteLabel.setFont (ui::makeFont (13.0f));
        noteLabel.setJustificationType (juce::Justification::topLeft);
        for (auto* l : { &titleLabel, &summaryLabel, &tracksLabel, &sensitivityCaption, &tempoLabel, &tempoInfo,
                         &firstBeatLabel, &meterLabel, &keyLabel, &noteLabel })
            addAndMakeVisible (*l);

        decoded.resize (analysis->sources.size());
        for (size_t i = 0; i < analysis->sources.size(); ++i)
        {
            const auto& source = analysis->sources[i];
            auto* row = rows.add (new Row());
            row->include.setButtonText (source.name);
            row->include.setToggleState (true, juce::dontSendNotification);
            row->include.onClick = [this] { updateSummary(); };
            addAndMakeVisible (row->include);
            if (source.drums)
            {
                styleLabel (row->drumsLabel, u ("Batería (bombo, caja, charles, platos)"), true);
                addAndMakeVisible (row->drumsLabel);
            }
            else
            {
                row->instrument.addItem (u ("Piano (mano derecha e izquierda)"), 1);
                row->instrument.addItem (u ("Guitarra"), 2);
                row->instrument.addItem (u ("Bajo"), 3);
                row->instrument.addItem (u ("Voz o melodía (una nota a la vez)"), 4);
                row->instrument.addItem (u ("Otro (un pentagrama)"), 5);
                row->instrument.setSelectedId (instrumentId (source.instrument), juce::dontSendNotification);
                row->instrument.onChange = [this] { scheduleDecode(); };
                addAndMakeVisible (row->instrument);
            }
            // Sensibilidad 0..100; 60 = valor por defecto de Basic Pitch, 50 = el del detector de batería
            setupSlider (row->sensitivity, 0.0, 100.0, 1.0, source.drums ? 50.0 : 60.0, {});
            row->sensitivity.onValueChange = [this] { scheduleDecode(); };
            addAndMakeVisible (row->sensitivity);
            styleLabel (row->count, {}, true);
            row->count.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (row->count);
        }

        setupSlider (tempoSlider, 20.0, 300.0, 0.1, 120.0, {});
        tempoSlider.onValueChange = [this] { setTempo (tempoSlider.getValue()); };
        setupSlider (firstBeatSlider, 0.0, 0.5, 0.001, 0.0, " s");
        addAndMakeVisible (tempoSlider);
        addAndMakeVisible (firstBeatSlider);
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
            keyBox.addItem (TranscribePanel::fifthsLabel (f), f + 8);
        keyBox.onChange = [this] { keyTouched = true; };
        addAndMakeVisible (keyBox);

        tripletToggle.setButtonText (u ("Permitir tresillos"));
        tripletToggle.setToggleState (true, juce::dontSendNotification);
        bendsToggle.setButtonText (u ("Inflexiones de tono en el MIDI"));
        bendsToggle.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (tripletToggle);
        addAndMakeVisible (bendsToggle);

        newButton.setButtonText (u ("Crear partitura nueva"));
        ui::setPrimary (newButton);
        newButton.onClick = [this]
        {
            if (! onNewScore)
                return;
            int skipped = 0;
            auto s = transcription::sourcesToScore (includedSources(), scoreOptions(), &skipped);
            if (skipped > 0)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, u ("Transcribir"),
                                                        u ("La partitura admite 16 partes: no han cabido ") + juce::String (skipped)
                                                            + (skipped == 1 ? u (" pista.") : u (" pistas.")));
            onNewScore (std::move (s));
        };
        addButton.setButtonText (u ("Añadir a la partitura actual"));
        addButton.onClick = [this]
        {
            if (! onAddParts)
                return;
            auto options = scoreOptions();
            options.bpm = scoreTempo;
            options.beatTimes = transcription::alignBeats (analysis->rhythm.beats, options.bpm, options.firstBeat);
            const auto sources = includedSources();
            const auto mapper = transcription::makeTickMapper (transcription::earliestSound (sources), options);
            auto built = transcription::partsForSources (sources, mapper, options.splitPitch);
            onAddParts (std::move (built.parts), std::move (built.notes));
        };
        midiButton.setButtonText (u ("Guardar MIDI sin cuantizar..."));
        midiButton.setTooltip (u ("Una pista MIDI por cada pista, con los tiempos reales, para llevarlo a otro programa"));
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

        redecode();
        setSize (760, 430 + static_cast<int> (rows.size()) * rowHeight);
    }

    MultiTranscribePanel::~MultiTranscribePanel()
    {
        *alive = false;
        stopTimer();
    }

    // =====================================================================================
    void MultiTranscribePanel::setIncluded (int source, bool included)
    {
        if (auto* row = rows[source])
        {
            row->include.setToggleState (included, juce::dontSendNotification);
            updateSummary();
        }
    }

    std::vector<transcription::SourceNotes> MultiTranscribePanel::includedSources() const
    {
        std::vector<transcription::SourceNotes> list;
        for (size_t i = 0; i < decoded.size(); ++i)
            if (rows[static_cast<int> (i)]->include.getToggleState())
                list.push_back (decoded[i]);
        return list;
    }

    transcription::ScoreOptions MultiTranscribePanel::scoreOptions() const
    {
        transcription::ScoreOptions o;
        o.title = analysis->name.toStdString();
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

    void MultiTranscribePanel::redecode()
    {
        stopTimer();
        for (size_t i = 0; i < analysis->sources.size(); ++i)
        {
            const auto& source = analysis->sources[i];
            const auto* row = rows[static_cast<int> (i)];
            auto& out = decoded[i];
            out.name = source.name.toStdString();
            out.drums = source.drums;
            if (source.drums)
            {
                transcription::DrumDecodeOptions options;
                options.sensitivity = row->sensitivity.getValue() / 100.0;
                out.hits = transcription::decodeDrums (source.drumActivations, options);
                out.notes.clear();
            }
            else
            {
                out.instrument = instrumentFromId (row->instrument.getSelectedId());
                const auto options = transcription::decodeOptionsFor (out.instrument, row->sensitivity.getValue(), 50.0, 127.7);
                out.notes = transcription::cleanNotes (transcription::decodeNotes (source.activations, options));
                if (out.instrument == Instrument::voice)
                    out.notes = transcription::keepHighestLine (std::move (out.notes), options.minNoteMs / 1000.0);
                out.hits.clear();
            }
        }
        detectedKey = transcription::estimateKey (decoded);
        if (! keyTouched)
            keyBox.setSelectedId (detectedKey.fifths + 8, juce::dontSendNotification);
        updateSummary();
    }

    void MultiTranscribePanel::scheduleDecode()
    {
        startTimer (150);   // los deslizadores generan muchos cambios seguidos
    }

    void MultiTranscribePanel::timerCallback()
    {
        redecode();
    }

    void MultiTranscribePanel::updateSummary()
    {
        int included = 0, total = 0;
        for (size_t i = 0; i < decoded.size(); ++i)
        {
            const auto& d = decoded[i];
            const int n = static_cast<int> (d.drums ? d.hits.size() : d.notes.size());
            auto* row = rows[static_cast<int> (i)];
            row->count.setText (juce::String (n) + (d.drums ? (n == 1 ? u (" golpe") : u (" golpes")) : (n == 1 ? u (" nota") : u (" notas"))),
                                juce::dontSendNotification);
            if (row->include.getToggleState())
            {
                ++included;
                total += n;
            }
        }
        juce::String text = juce::String (analysis->seconds, 1) + u (" s · ") + juce::String (included)
                            + (included == 1 ? u (" pista marcada · ") : u (" pistas marcadas · ")) + juce::String (total)
                            + u (" notas y golpes");
        bool melodic = false;
        for (const auto& d : decoded)
            melodic = melodic || (! d.drums && ! d.notes.empty());
        if (melodic)
            text << u (" · tonalidad probable: ") << juce::String::fromUTF8 (transcription::keyName (detectedKey).c_str());
        summaryLabel.setText (text, juce::dontSendNotification);
        const bool has = total > 0;
        newButton.setEnabled (has);
        addButton.setEnabled (has);
        midiButton.setEnabled (has);
    }

    void MultiTranscribePanel::setTempo (double bpm)
    {
        bpm = juce::jlimit (20.0, 300.0, bpm);
        if (std::abs (tempoSlider.getValue() - bpm) > 1.0e-9)
            tempoSlider.setValue (bpm, juce::dontSendNotification);
        updateFirstBeatRange();
    }

    void MultiTranscribePanel::updateFirstBeatRange()
    {
        // El primer tiempo se mueve dentro de un compás
        const double bar = barSeconds (tempoSlider.getValue(), meterBox.getSelectedId());
        const double limit = std::max (bar, analysis->rhythm.tempo.firstBeat);   // con tempo libre, el primer compás puede ser más largo
        const double current = firstBeatSlider.getValue();
        firstBeatSlider.setRange (0.0, limit, 0.001);
        firstBeatSlider.setValue (current <= limit ? current : std::fmod (current, bar), juce::dontSendNotification);
    }

    void MultiTranscribePanel::meterChanged()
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

    void MultiTranscribePanel::saveMidi()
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
                const auto bytes = transcription::writeSourcesMidi (includedSources(), tempoSlider.getValue(), bendsToggle.getToggleState());
                const bool ok = file.replaceWithData (bytes.data(), bytes.size());
                juce::AlertWindow::showMessageBoxAsync (ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon,
                                                        u ("Guardar MIDI"),
                                                        ok ? u ("Guardado en:\n") + file.getFullPathName() : u ("No se pudo escribir ") + file.getFullPathName());
            });
    }

    // =====================================================================================
    void MultiTranscribePanel::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
        ui::drawPlate (g, getLocalBounds().reduced (6).toFloat(), true, 10.0f);
    }

    void MultiTranscribePanel::resized()
    {
        auto area = getLocalBounds().reduced (24, 20);
        titleLabel.setBounds (area.removeFromTop (28));
        summaryLabel.setBounds (area.removeFromTop (40));
        area.removeFromTop (4);

        constexpr int labelWidth = 170;
        auto head = area.removeFromTop (22);
        tracksLabel.setBounds (head.removeFromLeft (labelWidth + 260));
        sensitivityCaption.setBounds (head);
        for (auto* row : rows)
        {
            auto r = area.removeFromTop (rowHeight);
            row->include.setBounds (r.removeFromLeft (labelWidth));
            auto kind = r.removeFromLeft (250);
            row->instrument.setBounds (kind.reduced (0, 2));
            row->drumsLabel.setBounds (kind);
            r.removeFromLeft (10);
            row->count.setBounds (r.removeFromRight (90));
            row->sensitivity.setBounds (r);
        }
        area.removeFromTop (10);

        auto row = [&area] (int h = 30) { auto r = area.removeFromTop (h); area.removeFromTop (6); return r; };
        auto r = row();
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
