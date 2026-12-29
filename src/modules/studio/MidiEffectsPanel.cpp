#include "modules/studio/MidiEffectsPanel.h"

#include "dsp/PitchCorrector.h"
#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
    }

    MidiEffectsPanel::MidiEffectsPanel (studio::StudioEngine& s, int id) : studio (s), trackId (id)
    {
        juce::StringArray keys, scales, chords, patterns, rates;
        for (const auto* k : { "Do", "Do#", "Re", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" })
            keys.add (u (k));
        for (int i = 0; i < dsp::numScaleTypes; ++i)
            scales.add (u (dsp::scaleTypeName (static_cast<dsp::ScaleType> (i))));
        for (int i = 0; i < studio::numChordShapes; ++i)
            chords.add (u (studio::chordShapeName (static_cast<studio::ChordShape> (i))));
        for (int i = 0; i < studio::numArpPatterns; ++i)
            patterns.add (u (studio::arpPatternName (static_cast<studio::ArpPattern> (i))));
        for (int i = 0; i < studio::numArpRates; ++i)
            rates.add (studio::arpRateName (i));

        setup (scaleOn, "Escala", "Escala\nLleva cada nota que tocas a la más cercana de la escala: no hay notas falsas.");
        setup (key, "TONALIDAD", keys, "Tonalidad\nLa de la canción. La usan la escala y los acordes «de la escala».");
        setup (scale, "ESCALA", scales, "Escala\nQué notas valen. Los acordes «de la escala» salen de ella.");
        setup (chordOn, "Acordes", "Acordes\nCada tecla toca un acorde entero.");
        setup (chord, "TIPO", chords, "Tipo de acorde\nLos «de la escala» cambian solos según la tecla (mayores, menores...) para que siempre encajen; el resto es siempre el mismo.");
        setup (inversion, "INVERSIÓN", { u ("Ninguna"), u ("1ª"), u ("2ª"), u ("3ª") }, "Inversión\nSube una octava las notas de abajo: el mismo acorde, colocado de otra forma.");
        setup (bass, "Añadir el bajo", "Añadir el bajo\nLa nota del acorde, una octava por debajo.");
        setup (strum, "RASGUEO", 0.0, 120.0, 1.0, " ms", "Rasgueo\nLo que tarda cada nota después de la anterior, como en una guitarra. A 0, todas a la vez.");
        setup (arpOn, "Arpegiador", "Arpegiador\nToca una a una las notas que tienes pulsadas, al paso de la canción.");
        setup (pattern, "DIBUJO", patterns, "Dibujo\nEn qué orden suenan las notas.");
        setup (rate, "FIGURA", rates, "Figura\nCada cuánto suena una nota: 1/8 corchea, 1/16 semicorchea; T tresillo, punto puntillo.");
        setup (octaves, "OCTAVAS", { "1", "2", "3", "4" }, "Octavas\nCuántas octavas recorre antes de volver a empezar.");
        setup (gate, "DURACIÓN", 5.0, 100.0, 1.0, " %", "Duración\nCuánto de la figura suena cada nota: poco, picado; 100 %, ligado.");
        setup (swing, "SWING", 0.0, 100.0, 1.0, " %", "Swing\nRetrasa una de cada dos notas. 67 % es el tresillo.");
        setup (latch, "Mantener al soltar", "Mantener al soltar\nEl arpegio sigue al levantar las manos, hasta la siguiente tecla o hasta parar la canción.");

        note.setText (u ("Actúan entre las notas y el sonido, tanto en lo grabado como en lo que tocas: las notas de las tomas no cambian. "
                         "«Escribir en las notas» las deja tal como suenan, para retocarlas en el piano roll."), juce::dontSendNotification);
        note.setFont (ui::makeFont (13.0f));
        note.setColour (juce::Label::textColourId, ui::Colours::textDim);
        note.setJustificationType (juce::Justification::topLeft);
        note.setMinimumHorizontalScale (1.0f);
        addAndMakeVisible (note);
        write.setButtonText (u ("Escribir en las notas"));
        ui::setHelp (write, u ("Escribir en las notas\nCambia las notas de las tomas de esta pista por las que se oyen y apaga los efectos. Se puede deshacer."));
        write.onClick = [this]
        {
            const int track = studio.trackIndexForId (trackId);
            if (track < 0)
                return;
            if (const auto error = studio.writeMidiEffects (track); error.isNotEmpty() && onError)
                onError (error);
        };
        addAndMakeVisible (write);

        setSize (620, 470);
        if (const int track = studio.trackIndexForId (trackId); track >= 0)
            show (studio.getTrack (track).midiEffects);
        startTimerHz (8);
    }

    MidiEffectsPanel::~MidiEffectsPanel() { stopTimer(); }

    void MidiEffectsPanel::setup (Choice& c, const char* caption, const juce::StringArray& items, const char* help)
    {
        ui::styleCaption (c.caption, u (caption));
        c.box.addItemList (items, 1);
        c.box.setTitle (u (caption));
        ui::setHelp (c.box, u (help));
        c.box.onChange = [this] { apply(); };
        addAndMakeVisible (c.caption);
        addAndMakeVisible (c.box);
    }

    void MidiEffectsPanel::setup (Amount& a, const char* caption, double low, double high, double step, const char* suffix, const char* help)
    {
        ui::styleCaption (a.caption, u (caption));
        a.slider.setRange (low, high, step);
        a.slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
        a.slider.setTextValueSuffix (suffix);
        a.slider.setTitle (u (caption));
        ui::setHelp (a.slider, u (help));
        a.slider.onValueChange = [this] { apply(); };
        addAndMakeVisible (a.caption);
        addAndMakeVisible (a.slider);
    }

    void MidiEffectsPanel::setup (juce::ToggleButton& t, const char* text, const char* help)
    {
        t.setButtonText (u (text));
        ui::setHelp (t, u (help));
        t.onClick = [this] { apply(); };
        addAndMakeVisible (t);
    }

    void MidiEffectsPanel::show (const studio::MidiEffectSettings& s)
    {
        const juce::ScopedValueSetter<bool> guard (showing, true);
        shown = s;
        constexpr auto quiet = juce::dontSendNotification;
        scaleOn.setToggleState (s.scaleOn, quiet);
        chordOn.setToggleState (s.chordOn, quiet);
        arpOn.setToggleState (s.arpOn, quiet);
        bass.setToggleState (s.bass, quiet);
        latch.setToggleState (s.latch, quiet);
        key.box.setSelectedItemIndex (s.key, quiet);
        scale.box.setSelectedItemIndex (s.scale, quiet);
        chord.box.setSelectedItemIndex (static_cast<int> (s.chord), quiet);
        inversion.box.setSelectedItemIndex (s.inversion, quiet);
        pattern.box.setSelectedItemIndex (static_cast<int> (s.pattern), quiet);
        rate.box.setSelectedItemIndex (s.rate, quiet);
        octaves.box.setSelectedItemIndex (s.octaves - 1, quiet);
        strum.slider.setValue (s.strumMs, quiet);
        gate.slider.setValue (s.gate * 100.0, quiet);
        swing.slider.setValue (s.swing * 100.0, quiet);

        const bool diatonic = s.chord == studio::ChordShape::scaleTriad || s.chord == studio::ChordShape::scaleSeventh;
        const bool usesScale = s.scaleOn || (s.chordOn && diatonic);
        for (auto* c : { &key, &scale })
            c->box.setEnabled (usesScale);
        for (auto* c : std::initializer_list<juce::Component*> { &chord.box, &inversion.box, &bass })
            c->setEnabled (s.chordOn);
        strum.slider.setEnabled (s.chordOn && ! s.arpOn);           // arpegiadas, las notas ya van de una en una
        for (auto* c : std::initializer_list<juce::Component*> { &pattern.box, &rate.box, &octaves.box, &gate.slider, &swing.slider, &latch })
            c->setEnabled (s.arpOn);
        write.setEnabled (s.active());
    }

    studio::MidiEffectSettings MidiEffectsPanel::read() const
    {
        studio::MidiEffectSettings s;
        s.scaleOn = scaleOn.getToggleState();
        s.chordOn = chordOn.getToggleState();
        s.arpOn = arpOn.getToggleState();
        s.bass = bass.getToggleState();
        s.latch = latch.getToggleState();
        s.key = key.box.getSelectedItemIndex();
        s.scale = scale.box.getSelectedItemIndex();
        s.chord = static_cast<studio::ChordShape> (std::max (0, chord.box.getSelectedItemIndex()));
        s.inversion = inversion.box.getSelectedItemIndex();
        s.pattern = static_cast<studio::ArpPattern> (std::max (0, pattern.box.getSelectedItemIndex()));
        s.rate = rate.box.getSelectedItemIndex();
        s.octaves = octaves.box.getSelectedItemIndex() + 1;
        s.strumMs = strum.slider.getValue();
        s.gate = gate.slider.getValue() / 100.0;
        s.swing = swing.slider.getValue() / 100.0;
        s.clamp();
        return s;
    }

    void MidiEffectsPanel::apply()
    {
        const int track = studio.trackIndexForId (trackId);
        if (showing || track < 0)
            return;
        studio.setMidiEffects (track, read());
        show (studio.getTrack (track).midiEffects);         // congelada o exportando no cambia: se enseña lo que hay
    }

    void MidiEffectsPanel::timerCallback()
    {
        // Deshacer, abrir un preset...
        const int track = studio.trackIndexForId (trackId);
        setEnabled (track >= 0);
        if (track >= 0 && ! (studio.getTrack (track).midiEffects == shown))
            show (studio.getTrack (track).midiEffects);
    }

    void MidiEffectsPanel::paint (juce::Graphics& g)
    {
        ui::drawPageBackground (g, getLocalBounds().toFloat());
        for (const auto& area : { scaleArea, chordArea, arpArea })
            ui::drawRecess (g, area.toFloat(), 8.0f);
    }

    void MidiEffectsPanel::resized()
    {
        auto area = getLocalBounds().reduced (16, 12);
        const auto place = [] (juce::Rectangle<int> cell, juce::Label& caption, juce::Component& control)
        {
            cell = cell.reduced (6, 0);
            caption.setBounds (cell.removeFromTop (18));
            control.setBounds (cell.removeFromTop (28));
        };
        const auto third = [] (juce::Rectangle<int>& row, int count) { return row.removeFromLeft (row.getWidth() / count); };

        scaleArea = area.removeFromTop (66);
        auto row = scaleArea.reduced (8, 8);
        scaleOn.setBounds (third (row, 3).withSizeKeepingCentre (170, 28));
        place (third (row, 2), key.caption, key.box);
        place (row, scale.caption, scale.box);

        area.removeFromTop (8);
        chordArea = area.removeFromTop (118);
        auto block = chordArea.reduced (8, 8);
        row = block.removeFromTop (50);
        chordOn.setBounds (third (row, 3).withSizeKeepingCentre (170, 28));
        place (third (row, 2), chord.caption, chord.box);
        place (row, inversion.caption, inversion.box);
        row = block;
        third (row, 3);
        place (third (row, 2), strum.caption, strum.slider);
        bass.setBounds (row.withSizeKeepingCentre (row.getWidth() - 12, 28));

        area.removeFromTop (8);
        arpArea = area.removeFromTop (168);
        block = arpArea.reduced (8, 8);
        row = block.removeFromTop (50);
        arpOn.setBounds (third (row, 3).withSizeKeepingCentre (170, 28));
        place (third (row, 2), pattern.caption, pattern.box);
        place (row, rate.caption, rate.box);
        row = block.removeFromTop (50);
        third (row, 3);
        place (third (row, 2), octaves.caption, octaves.box);
        place (row, gate.caption, gate.slider);
        row = block;
        third (row, 3);
        place (third (row, 2), swing.caption, swing.slider);
        latch.setBounds (row.withSizeKeepingCentre (row.getWidth() - 12, 28));

        area.removeFromTop (8);
        write.setBounds (area.removeFromRight (190).removeFromTop (32));
        area.removeFromRight (12);
        note.setBounds (area);
    }
}
