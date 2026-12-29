#include "modules/studio/PitchEditor.h"
#include "keys/Shortcuts.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        const char* const noteNames[] { "Do", "Do#", "Re", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };

        juce::String midiName (int midi)
        {
            return u (noteNames[((midi % 12) + 12) % 12]) + juce::String (midi / 12 - 1);
        }

        constexpr int gutter = 56;
        constexpr int rowHeight = 16;
    }

    // =====================================================================================
    /** Rejilla de semitonos con las notas y la curva de tono. */
    class PitchEditor::NoteView final : public juce::Component
    {
    public:
        explicit NoteView (PitchEditor& o) : owner (o) { setWantsKeyboardFocus (false); }

        double pxPerSecond = 120.0;
        int topMidi = 72, bottomMidi = 48;

        void updateLayout()
        {
            double lo = 200.0, hi = -200.0;
            for (size_t i = 0; i < owner.notes.size(); ++i)
            {
                const double m = owner.notes[i].midi + owner.edits[i].shift;
                lo = std::min ({ lo, m, owner.notes[i].midi });
                hi = std::max ({ hi, m, owner.notes[i].midi });
            }
            if (lo > hi)
            {
                lo = 55.0;
                hi = 67.0;
            }
            topMidi = static_cast<int> (std::ceil (hi)) + 4;
            bottomMidi = static_cast<int> (std::floor (lo)) - 4;
            // Que la rejilla llene la ventana: más semitonos arriba y abajo si sobra sitio
            const int visibleRows = owner.viewport.getMaximumVisibleHeight() / rowHeight;
            while (topMidi - bottomMidi + 1 < visibleRows)
            {
                ++topMidi;
                if (topMidi - bottomMidi + 1 < visibleRows)
                    --bottomMidi;
            }
            const double seconds = owner.source != nullptr ? static_cast<double> (owner.source->length()) / owner.pitchTrack.sampleRate : 1.0;
            setSize (std::max (gutter + static_cast<int> (seconds * pxPerSecond) + 20, owner.viewport.getMaximumVisibleWidth()),
                     (topMidi - bottomMidi + 1) * rowHeight);
        }

        float yFor (double midi) const { return static_cast<float> ((topMidi + 0.5 - midi) * rowHeight); }
        double midiForY (float y) const { return topMidi + 0.5 - y / rowHeight; }
        float xFor (std::int64_t sample) const { return static_cast<float> (gutter + static_cast<double> (sample) / owner.pitchTrack.sampleRate * pxPerSecond); }

        juce::Rectangle<float> noteRect (size_t i) const
        {
            const auto& n = owner.notes[i];
            const double m = n.midi + owner.edits[i].shift;
            const float x1 = xFor (n.start), x2 = xFor (n.end);
            return { x1, yFor (m) - rowHeight * 0.42f, std::max (3.0f, x2 - x1), rowHeight * 0.84f };
        }

        int noteAt (juce::Point<float> p) const
        {
            for (int i = static_cast<int> (owner.notes.size()) - 1; i >= 0; --i)
                if (noteRect (static_cast<size_t> (i)).expanded (0.0f, 3.0f).contains (p))
                    return i;
            return -1;
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (ui::Colours::recess);
            // Filas de semitonos (las negras, más oscuras)
            for (int m = bottomMidi; m <= topMidi; ++m)
            {
                const float y = yFor (m) - rowHeight * 0.5f;
                const int pc = ((m % 12) + 12) % 12;
                const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
                g.setColour (black ? juce::Colours::black.withAlpha (0.25f) : juce::Colours::white.withAlpha (0.02f));
                g.fillRect (0.0f, y, static_cast<float> (getWidth()), static_cast<float> (rowHeight));
                g.setColour (ui::Colours::outline.withAlpha (pc == 0 ? 0.7f : 0.25f));
                g.fillRect (0.0f, y + rowHeight - 1.0f, static_cast<float> (getWidth()), 1.0f);
            }
            // Segundos
            const double seconds = (getWidth() - gutter) / pxPerSecond;
            g.setFont (ui::makeFont (11.0f));
            for (int s = 0; s <= static_cast<int> (seconds); ++s)
            {
                const float x = static_cast<float> (gutter + s * pxPerSecond);
                g.setColour (ui::Colours::outline.withAlpha (0.35f));
                g.fillRect (x, 0.0f, 1.0f, static_cast<float> (getHeight()));
            }

            // Notas: la posición cantada (contorno) y a dónde se ha movido
            for (size_t i = 0; i < owner.notes.size(); ++i)
            {
                const bool isSelected = std::find (owner.selected.begin(), owner.selected.end(), static_cast<int> (i)) != owner.selected.end();
                const auto r = noteRect (i);
                if (std::abs (owner.edits[i].shift) > 0.01)
                {
                    const auto& n = owner.notes[i];
                    const juce::Rectangle<float> was (r.getX(), yFor (n.midi) - rowHeight * 0.42f, r.getWidth(), rowHeight * 0.84f);
                    g.setColour (ui::Colours::textDim.withAlpha (0.5f));
                    g.drawRoundedRectangle (was, 4.0f, 1.0f);
                }
                const auto off = std::abs (owner.notes[i].midi + owner.edits[i].shift - std::round (owner.notes[i].midi + owner.edits[i].shift));
                const auto colour = off < 0.1 ? ui::Colours::good : (off < 0.25 ? ui::Colours::amber : ui::Colours::warning);
                g.setColour (colour.withAlpha (isSelected ? 0.75f : 0.45f));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (isSelected ? ui::Colours::brassLight : colour);
                g.drawRoundedRectangle (r, 4.0f, isSelected ? 2.0f : 1.0f);
            }

            // Curva de tono (con los cambios)
            const auto& pitch = owner.pitchTrack;
            juce::Path curve;
            bool drawing = false;
            size_t noteIndex = 0;
            for (size_t k = 0; k < pitch.midi.size(); ++k)
            {
                const float m = pitch.midi[k];
                if (m < 0.0f)
                {
                    drawing = false;
                    continue;
                }
                const auto sample = static_cast<std::int64_t> (k) * pitch.hop;
                while (noteIndex < owner.notes.size() && owner.notes[noteIndex].end <= sample)
                    ++noteIndex;
                double shown = m;
                if (noteIndex < owner.notes.size() && owner.notes[noteIndex].start <= sample)
                {
                    const auto& e = owner.edits[noteIndex];
                    shown = m + e.shift - e.flatten * (m - owner.notes[noteIndex].midi);
                }
                const juce::Point<float> p (xFor (sample), yFor (shown));
                if (drawing)
                    curve.lineTo (p);
                else
                    curve.startNewSubPath (p);
                drawing = true;
            }
            g.setColour (ui::Colours::text.withAlpha (0.85f));
            g.strokePath (curve, juce::PathStrokeType (1.4f));

            // Nombres de las notas, siempre a la izquierda de lo visible
            const int left = owner.viewport.getViewPositionX();
            g.setColour (ui::Colours::panel);
            g.fillRect (left, 0, gutter, getHeight());
            g.setFont (ui::makeFont (11.0f, true));
            for (int m = bottomMidi; m <= topMidi; ++m)
            {
                const int pc = ((m % 12) + 12) % 12;
                g.setColour (pc == 0 ? ui::Colours::brassLight : ui::Colours::textDim);
                g.drawText (midiName (m), left + 4, static_cast<int> (yFor (m) - rowHeight * 0.5f), gutter - 8, rowHeight,
                            juce::Justification::centredLeft);
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            owner.grabKeyboardFocus();
            const int i = noteAt (e.position);
            dragNote = i;
            dragging = false;
            if (i < 0)
            {
                if (! e.mods.isCommandDown() && ! e.mods.isShiftDown())
                    owner.selected.clear();
                repaint();
                owner.refresh();
                return;
            }
            const bool already = std::find (owner.selected.begin(), owner.selected.end(), i) != owner.selected.end();
            if (! already)
                owner.selectNote (i, e.mods.isCommandDown() || e.mods.isShiftDown());
            startShifts.clear();
            for (int s : owner.selected)
                startShifts.push_back (owner.edits[static_cast<size_t> (s)].shift);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragNote < 0 || std::abs (e.getDistanceFromDragStartY()) < 3)
                return;
            if (! dragging)
            {
                owner.pushHistory();
                dragging = true;
            }
            double delta = -static_cast<double> (e.getDistanceFromDragStartY()) / rowHeight;
            if (! e.mods.isShiftDown())
            {
                // La nota arrastrada cae en un semitono exacto (Mayús: libre, en cents)
                const auto& n = owner.notes[static_cast<size_t> (dragNote)];
                const auto it = std::find (owner.selected.begin(), owner.selected.end(), dragNote);
                const double start = it != owner.selected.end() ? startShifts[static_cast<size_t> (it - owner.selected.begin())] : 0.0;
                delta = std::round (n.midi + start + delta) - (n.midi + start);
            }
            for (size_t k = 0; k < owner.selected.size() && k < startShifts.size(); ++k)
                owner.edits[static_cast<size_t> (owner.selected[k])].shift = std::clamp (startShifts[k] + delta, -12.0, 12.0);
            owner.refresh();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            dragging = false;
            dragNote = -1;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int i = noteAt (e.position);
            if (i < 0)
                return;
            owner.pushHistory();
            owner.edits[static_cast<size_t> (i)].shift = dsp::shiftToNearestSemitone (owner.notes[static_cast<size_t> (i)]);
            owner.refresh();
        }

    private:
        PitchEditor& owner;
        int dragNote = -1;
        bool dragging = false;
        std::vector<double> startShifts;
    };

    // =====================================================================================
    PitchEditor::PitchEditor (studio::StudioEngine& s, int t, int clipIndex) : studio (s), track (t)
    {
        setWantsKeyboardFocus (true);
        if (! juce::isPositiveAndBelow (track, studio.getNumTracks())
            || ! juce::isPositiveAndBelow (clipIndex, static_cast<int> (studio.getTrack (track).clips.size())))
        {
            error = u ("La toma ya no existe.");
        }
        else
        {
            clipId = studio.getTrack (track).clips[static_cast<size_t> (clipIndex)].clipId;
            if (auto clip = studio.getClip (clipId))
            {
                clipFile = clip->file;
                loadSidecar (clipFile);
            }
            else
            {
                error = u ("La toma ya no existe.");
            }
        }

        title.setFont (ui::makeFont (18.0f, true));
        title.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        title.setText (u ("Afinar a mano: ") + clipFile.getFileNameWithoutExtension(), juce::dontSendNotification);
        info.setFont (ui::makeFont (13.0f));
        info.setColour (juce::Label::textColourId, ui::Colours::textDim);
        info.setJustificationType (juce::Justification::topLeft);
        flattenLabel.setText (u ("Aplanar vibrato"), juce::dontSendNotification);
        flattenLabel.setFont (ui::makeFont (13.0f));
        flattenLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        for (auto* l : { &title, &info, &flattenLabel })
            addAndMakeVisible (*l);

        voiceBox.addItem (u ("Voz grave"), 1);
        voiceBox.addItem (u ("Voz media"), 2);
        voiceBox.addItem (u ("Voz aguda"), 3);
        voiceBox.setSelectedId (static_cast<int> (voice) + 1, juce::dontSendNotification);
        voiceBox.onChange = [this]
        {
            voice = static_cast<dsp::VoiceType> (voiceBox.getSelectedId() - 1);
            analyse();
        };
        ui::setHelp (voiceBox, u ("Tipo de voz\nPara detectar bien las notas. Si salen notas de más o faltan, prueba otro. Cambiarlo vuelve a analizar la toma y quita los cambios."));
        addAndMakeVisible (voiceBox);

        tuneAllButton.setButtonText (u ("Afinar todas"));
        tuneAllButton.onClick = [this] { tuneAll(); };
        ui::setHelp (tuneAllButton, u ("Afinar todas\nLleva cada nota al semitono más cercano (o solo las seleccionadas, si hay)."));
        resetButton.setButtonText (u ("Como se cantó"));
        resetButton.onClick = [this] { resetEdits(); };
        ui::setHelp (resetButton, u ("Como se cantó\nQuita todos los cambios (o los de las notas seleccionadas)."));
        applyButton.setButtonText (u ("Aplicar"));
        ui::setPrimary (applyButton);
        applyButton.onClick = [this] { if (const auto e = apply (false); e.isNotEmpty()) info.setText (e, juce::dontSendNotification); };
        ui::setHelp (applyButton, u ("Aplicar\nCrea la toma afinada y la pone en la pista. El original no se toca y en el estudio se puede deshacer (Ctrl+Z)."));
        playButton.setButtonText (u ("Aplicar y escuchar"));
        playButton.onClick = [this] { if (const auto e = apply (true); e.isNotEmpty()) info.setText (e, juce::dontSendNotification); };
        closeButton.setButtonText (u ("Cerrar"));
        closeButton.onClick = [this] { if (onClose) onClose(); };
        for (auto* b : { &tuneAllButton, &resetButton, &applyButton, &playButton, &closeButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*b);
        }

        flattenSlider.setRange (0.0, 100.0, 1.0);
        flattenSlider.setTextValueSuffix (" %");
        flattenSlider.setPopupDisplayEnabled (true, true, this);
        flattenSlider.onDragStart = [this] { pushHistory(); };
        flattenSlider.onValueChange = [this] { setFlattenForSelection (flattenSlider.getValue() / 100.0); };
        ui::setHelp (flattenSlider, u ("Aplanar vibrato\nQuita el vibrato y la deriva de las notas seleccionadas (o de todas): 0 % como se cantó, 100 % recta."));
        addAndMakeVisible (flattenSlider);

        zoomSlider.setRange (30.0, 600.0, 1.0);
        zoomSlider.setSkewFactorFromMidPoint (150.0);
        zoomSlider.setValue (120.0, juce::dontSendNotification);
        zoomSlider.onValueChange = [this] { view->pxPerSecond = zoomSlider.getValue(); view->updateLayout(); };
        zoomSlider.setTooltip (u ("Zoom"));
        ui::setHelp (zoomSlider, u ("Zoom\nAcerca o aleja la vista en el tiempo."));
        addAndMakeVisible (zoomSlider);

        view = std::make_unique<NoteView> (*this);
        ui::setHelp (*view, u ("Notas cantadas\nCada barra es una nota: verde = afinada, ámbar = un poco fuera, naranja = desafinada. Arrástrala arriba o abajo "
                               "(se ajusta a semitonos; con Mayús, libre). Doble clic: al semitono más cercano. Ctrl+clic: elegir varias. "
                               "Flechas: subir o bajar un semitono. Ctrl+Z: deshacer el último cambio."));
        viewport.setViewedComponent (view.get(), false);
        viewport.setScrollBarsShown (true, true);
        viewport.onScroll = [this] { if (view != nullptr) view->repaint(); };
        addAndMakeVisible (viewport);

        refresh();
        setSize (980, 620);
    }

    PitchEditor::~PitchEditor()
    {
        viewport.setViewedComponent (nullptr, false);
    }

    void PitchEditor::loadSidecar (const juce::File& file)
    {
        sourceFile = file;
        const auto side = sidecarFor (file);
        if (side.existsAsFile())
        {
            if (auto xml = juce::XmlDocument::parse (side); xml != nullptr && xml->hasTagName ("PITCHEDIT"))
            {
                const auto sourceRel = xml->getStringAttribute ("source");
                const auto candidate = studio.getProjectFolder().getChildFile (sourceRel);
                juce::String loadError;
                if (sourceRel.isNotEmpty() && candidate.existsAsFile())
                    if (auto audio = studio.loadProjectAudio (candidate, loadError))
                    {
                        source = audio;
                        sourceFile = candidate;
                        voice = static_cast<dsp::VoiceType> (juce::jlimit (0, 2, xml->getIntAttribute ("voice", 1)));
                        analyse();
                        // Las notas guardadas (si la frecuencia es la misma): se recuperan con sus cambios
                        if (std::abs (xml->getDoubleAttribute ("sampleRate") - pitchTrack.sampleRate) < 0.5)
                        {
                            std::vector<dsp::SungNote> savedNotes;
                            std::vector<dsp::NoteEdit> savedEdits;
                            for (auto* nx : xml->getChildWithTagNameIterator ("NOTE"))
                            {
                                dsp::SungNote n;
                                n.start = static_cast<std::int64_t> (nx->getDoubleAttribute ("start"));
                                n.end = static_cast<std::int64_t> (nx->getDoubleAttribute ("end"));
                                n.midi = nx->getDoubleAttribute ("midi", 60.0);
                                dsp::NoteEdit e;
                                e.shift = juce::jlimit (-12.0, 12.0, nx->getDoubleAttribute ("shift"));
                                e.flatten = juce::jlimit (0.0, 1.0, nx->getDoubleAttribute ("flatten"));
                                if (n.end > n.start && n.start >= 0 && n.end <= source->length())
                                {
                                    savedNotes.push_back (n);
                                    savedEdits.push_back (e);
                                }
                            }
                            if (! savedNotes.empty())
                            {
                                notes = std::move (savedNotes);
                                edits = std::move (savedEdits);
                            }
                        }
                        return;
                    }
            }
        }
        source = studio.getClip (clipId);
        analyse();
    }

    void PitchEditor::analyse()
    {
        notes.clear();
        edits.clear();
        selected.clear();
        history.clear();
        if (source == nullptr)
            return;
        // Mezcla mono para analizar
        const auto whole = source->samples();
        if (whole == nullptr)
            return;
        const auto& audio = *whole;
        std::vector<float> mono (static_cast<size_t> (audio.getNumSamples()), 0.0f);
        for (int c = 0; c < audio.getNumChannels(); ++c)
            for (int i = 0; i < audio.getNumSamples(); ++i)
                mono[static_cast<size_t> (i)] += audio.getSample (c, i) / static_cast<float> (audio.getNumChannels());
        const double sr = source->sampleRate > 0.0 ? source->sampleRate : studio.getSampleRate();
        pitchTrack = dsp::analysePitch (mono.data(), mono.size(), sr > 0.0 ? sr : 48000.0, voice);
        notes = dsp::segmentNotes (pitchTrack);
        edits.assign (notes.size(), {});
        if (view != nullptr)
            refresh();
    }

    void PitchEditor::pushHistory()
    {
        history.push_back (edits);
        if (history.size() > 200)
            history.erase (history.begin());
    }

    bool PitchEditor::undoEdit()
    {
        if (history.empty())
            return false;
        edits = history.back();
        history.pop_back();
        refresh();
        return true;
    }

    void PitchEditor::selectNote (int index, bool add)
    {
        if (! add)
            selected.clear();
        if (juce::isPositiveAndBelow (index, static_cast<int> (notes.size()))
            && std::find (selected.begin(), selected.end(), index) == selected.end())
            selected.push_back (index);
        refresh();
    }

    void PitchEditor::shiftSelected (double semitones)
    {
        if (selected.empty())
            return;
        pushHistory();
        for (int i : selected)
            edits[static_cast<size_t> (i)].shift = juce::jlimit (-12.0, 12.0, edits[static_cast<size_t> (i)].shift + semitones);
        refresh();
    }

    void PitchEditor::tuneAll()
    {
        pushHistory();
        for (size_t i = 0; i < notes.size(); ++i)
            if (selected.empty() || std::find (selected.begin(), selected.end(), static_cast<int> (i)) != selected.end())
                edits[i].shift = dsp::shiftToNearestSemitone (notes[i]);
        refresh();
    }

    void PitchEditor::setFlattenForSelection (double amount)
    {
        for (size_t i = 0; i < notes.size(); ++i)
            if (selected.empty() || std::find (selected.begin(), selected.end(), static_cast<int> (i)) != selected.end())
                edits[i].flatten = juce::jlimit (0.0, 1.0, amount);
        refresh();
    }

    void PitchEditor::resetEdits()
    {
        pushHistory();
        for (size_t i = 0; i < notes.size(); ++i)
            if (selected.empty() || std::find (selected.begin(), selected.end(), static_cast<int> (i)) != selected.end())
                edits[i] = {};
        refresh();
    }

    void PitchEditor::refresh()
    {
        if (view != nullptr)
        {
            view->updateLayout();
            view->repaint();
        }
        int changed = 0, outOfTune = 0;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            changed += edits[i].isNeutral() ? 0 : 1;
            const double m = notes[i].midi + edits[i].shift;
            outOfTune += std::abs (m - std::round (m)) > 0.25 ? 1 : 0;
        }
        if (error.isNotEmpty())
            info.setText (error, juce::dontSendNotification);
        else
            info.setText (juce::String (static_cast<int> (notes.size())) + u (" notas · ") + juce::String (changed) + u (" cambiadas · ")
                              + juce::String (outOfTune) + u (" a más de 25 cents de un semitono")
                              + (selected.empty() ? juce::String() : u (" · ") + juce::String (static_cast<int> (selected.size())) + u (" seleccionadas")),
                          juce::dontSendNotification);
        // El deslizador muestra el aplanado de lo seleccionado
        double flat = 0.0;
        int count = 0;
        for (size_t i = 0; i < notes.size(); ++i)
            if (selected.empty() || std::find (selected.begin(), selected.end(), static_cast<int> (i)) != selected.end())
            {
                flat += edits[i].flatten;
                ++count;
            }
        if (! flattenSlider.isMouseButtonDown())
            flattenSlider.setValue (count > 0 ? std::round (100.0 * flat / count) : 0.0, juce::dontSendNotification);
        applyButton.setEnabled (source != nullptr && ! studio.isRecording());
        playButton.setEnabled (source != nullptr && ! studio.isRecording());
    }

    juce::String PitchEditor::apply (bool thenPlay)
    {
        if (source == nullptr)
            return u ("No hay audio que afinar.");
        if (studio.isRecording())
            return u ("Espera a que termine la grabación.");
        if (! juce::isPositiveAndBelow (track, studio.getNumTracks()))
            return u ("La pista ya no existe.");

        // Cada canal con las mismas notas (analizadas en la mezcla mono)
        const auto whole = source->samples();
        if (whole == nullptr)
            return u ("Error al leer el audio: ") + source->file.getFileName();
        const auto& audio = *whole;
        juce::AudioBuffer<float> rendered (audio.getNumChannels(), audio.getNumSamples());
        for (int c = 0; c < audio.getNumChannels(); ++c)
        {
            const auto out = dsp::renderPitchEdit (audio.getReadPointer (c), static_cast<size_t> (audio.getNumSamples()),
                                                   pitchTrack.sampleRate, pitchTrack, notes, edits);
            rendered.copyFrom (c, 0, out.data(), audio.getNumSamples());
        }

        int newId = 0;
        juce::File newFile;
        const auto result = studio.replaceClipAudio (track, clipId, rendered, u ("-afinada"), u ("Afinar a mano"), &newId, &newFile);
        if (newId == 0)
            return result;

        // Junto a la toma nueva: de qué audio sale y los cambios (para volver a editarla)
        juce::XmlElement xml ("PITCHEDIT");
        xml.setAttribute ("source", sourceFile.getRelativePathFrom (studio.getProjectFolder()).replaceCharacter ('\\', '/'));
        xml.setAttribute ("voice", static_cast<int> (voice));
        xml.setAttribute ("sampleRate", pitchTrack.sampleRate);
        for (size_t i = 0; i < notes.size(); ++i)
        {
            auto* nx = xml.createNewChildElement ("NOTE");
            nx->setAttribute ("start", static_cast<double> (notes[i].start));
            nx->setAttribute ("end", static_cast<double> (notes[i].end));
            nx->setAttribute ("midi", notes[i].midi);
            nx->setAttribute ("shift", edits[i].shift);
            nx->setAttribute ("flatten", edits[i].flatten);
        }
        xml.writeTo (sidecarFor (newFile));
        clipId = newId;
        clipFile = newFile;
        title.setText (u ("Afinar a mano: ") + clipFile.getFileNameWithoutExtension(), juce::dontSendNotification);

        if (thenPlay)
        {
            for (const auto& tc : studio.getTrack (track).clips)
                if (tc.clipId == clipId)
                {
                    if (studio.isPlaying())
                        studio.stop();
                    studio.locate (tc.start);
                    studio.play();
                    break;
                }
        }
        refresh();
        info.setText (info.getText() + u (" · aplicado") + (result.isNotEmpty() ? u (" (") + result + ")" : juce::String()),
                      juce::dontSendNotification);
        return {};
    }

    bool PitchEditor::keyPressed (const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::escapeKey)
        {
            if (onClose)
                onClose();
            return true;
        }
        const auto command = keys::find ("pitch", key);
        if (command == "undo")
        {
            undoEdit();
            return true;
        }
        if (command == "select.all")
        {
            selected.clear();
            for (int i = 0; i < static_cast<int> (notes.size()); ++i)
                selected.push_back (i);
            refresh();
            return true;
        }
        if (command == "up")        { shiftSelected (1.0); return true; }
        if (command == "down")      { shiftSelected (-1.0); return true; }
        if (command == "fine.up")   { shiftSelected (0.1); return true; }
        if (command == "fine.down") { shiftSelected (-0.1); return true; }
        if (command == "reset")
        {
            if (! selected.empty())
                resetEdits();
            return true;
        }
        return false;
    }

    void PitchEditor::paint (juce::Graphics& g)
    {
        g.fillAll (ui::Colours::background);
        ui::drawPlate (g, getLocalBounds().reduced (4).toFloat(), true, 10.0f);
    }

    void PitchEditor::resized()
    {
        auto area = getLocalBounds().reduced (20, 16);
        auto top = area.removeFromTop (28);
        closeButton.setBounds (top.removeFromRight (90));
        top.removeFromRight (8);
        voiceBox.setBounds (top.removeFromRight (130));
        top.removeFromRight (8);
        title.setBounds (top);
        area.removeFromTop (4);
        info.setBounds (area.removeFromTop (20));
        area.removeFromTop (6);

        auto bar = area.removeFromBottom (32);
        playButton.setBounds (bar.removeFromRight (160));
        bar.removeFromRight (8);
        applyButton.setBounds (bar.removeFromRight (100));
        bar.removeFromRight (16);
        tuneAllButton.setBounds (bar.removeFromLeft (120));
        bar.removeFromLeft (8);
        resetButton.setBounds (bar.removeFromLeft (130));
        bar.removeFromLeft (16);
        flattenLabel.setBounds (bar.removeFromLeft (110));
        flattenSlider.setBounds (bar.removeFromLeft (180));
        bar.removeFromLeft (16);
        zoomSlider.setBounds (bar.removeFromLeft (std::min (140, bar.getWidth())));
        area.removeFromBottom (8);
        viewport.setBounds (area);
        if (view != nullptr)
            view->updateLayout();
    }
}
