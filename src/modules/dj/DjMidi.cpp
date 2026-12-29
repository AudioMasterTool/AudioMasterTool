#include "modules/dj/DjModule.h"

// Controladores MIDI de la mesa: panel de asignaciones, qué hace cada mando y luces de los botones

#include <algorithm>
#include <cmath>
#include <optional>

namespace amt::modules
{
    using namespace djui;

    void DjComponent::MidiPoll::timerCallback()
    {
        owner.devices.getControlQueue().popAll ([this] (const midi::MidiEvent& ev)
        {
            owner.handleMidi (ev.data, ev.size, owner.devices.nameForSource (ev.source));
        });
    }

    // =====================================================================================
    /** Panel de los controladores MIDI: qué dispositivo es un controlador, aprender e importar de Mixxx. */
    class DjComponent::MidiPanel final : public juce::Component, private juce::ListBoxModel, private juce::Timer
    {
    public:
        explicit MidiPanel (DjComponent& o) : owner (o)
        {
            deviceLabel.setText (u ("Controlador:"), juce::dontSendNotification);
            addAndMakeVisible (deviceLabel);
            deviceBox.onChange = [this] { refresh(); };
            addAndMakeVisible (deviceBox);
            isController.setButtonText (u ("Es un controlador de DJ (sus botones no suenan como notas en el instrumento)"));
            isController.onClick = [this]
            {
                owner.setControllerDevice (deviceBox.getText(), isController.getToggleState());
            };
            addAndMakeVisible (isController);
            lights.setButtonText (u ("Encender las luces de sus botones (los que tengan la misma nota para la luz que para el botón)"));
            lights.setToggleState (owner.settings.getBoolValue (Keys::lights, true), juce::dontSendNotification);
            lights.onClick = [this]
            {
                owner.settings.setValue (Keys::lights, lights.getToggleState());
                owner.lightOutputs.clear();
                owner.lightState.clear();
                owner.lightRetry = 0;
            };
            addAndMakeVisible (lights);
            importButton.setButtonText (u ("Importar de Mixxx..."));
            importButton.setTooltip (u ("Mixxx tiene mapeos de cientos de controladores (archivos .midi.xml). Se usan las asignaciones directas; "
                                        "los platos de jog y las funciones con SHIFT de Mixxx dependen de sus guiones y no se importan."));
            importButton.onClick = [this] { importMixxx(); };
            learnButton.setButtonText (u ("Aprender"));
            learnButton.onClick = [this] { learnSelected(); };
            clearButton.setButtonText (u ("Quitar asignación"));
            clearButton.onClick = [this]
            {
                const int row = list.getSelectedRow();
                if (juce::isPositiveAndBelow (row, static_cast<int> (rows.size())))
                {
                    owner.mapFor (deviceBox.getText()).remove (rows[static_cast<size_t> (row)].first, rows[static_cast<size_t> (row)].second);
                    owner.saveMidiMaps();
                    list.repaint();
                }
            };
            invertButton.setButtonText (u ("Invertir"));
            invertButton.setTooltip (u ("Da la vuelta al mando elegido (si el fader o la rueda van al revés de lo que esperas)"));
            invertButton.onClick = [this]
            {
                const int row = list.getSelectedRow();
                if (! juce::isPositiveAndBelow (row, getNumRows()))
                    return;
                auto& map = owner.mapFor (deviceBox.getText());
                const auto [control, deck] = rows[static_cast<size_t> (row)];
                if (const auto* b = map.find (control, deck))
                {
                    auto changed = *b;
                    changed.invert = ! changed.invert;
                    map.remove (control, deck);
                    map.add (changed);
                    owner.saveMidiMaps();
                    list.repaint();
                }
            };
            clearAllButton.setButtonText (u ("Borrar todo"));
            clearAllButton.onClick = [this]
            {
                owner.mapFor (deviceBox.getText()).clear();
                owner.saveMidiMaps();
                list.repaint();
            };
            for (auto* b : std::initializer_list<juce::Component*> { &importButton, &learnButton, &clearButton, &invertButton, &clearAllButton })
                addAndMakeVisible (b);
            hint.setFont (ui::makeFont (13.0f));
            hint.setColour (juce::Label::textColourId, ui::Colours::verdigris);
            addAndMakeVisible (hint);
            for (int c = 0; c < dj::numControls; ++c)
            {
                const auto control = static_cast<dj::Control> (c);
                if (dj::isDeckControl (control))
                {
                    for (int d = 0; d < numDecks; ++d)
                        rows.emplace_back (control, d);
                }
                else
                {
                    rows.emplace_back (control, 0);
                }
            }
            list.setModel (this);
            list.setRowHeight (24);
            list.setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
            addAndMakeVisible (list);
            fillDevices();
            owner.onMidiChanged = [this] { fillDevices(); list.repaint(); };
            setSize (760, 600);
            startTimerHz (10);
        }

        ~MidiPanel() override
        {
            owner.cancelLearning();
            owner.onMidiChanged = nullptr;
        }

        void fillDevices()
        {
            const auto current = deviceBox.getText();
            deviceBox.clear (juce::dontSendNotification);
            juce::StringArray names;
            for (const auto& d : owner.devices.getMidiInputs())
                names.addIfNotAlreadyThere (d.info.name);
            for (const auto& [name, map] : owner.midiMaps)
                names.addIfNotAlreadyThere (name);
            for (int i = 0; i < names.size(); ++i)
                deviceBox.addItem (names[i], i + 1);
            if (names.contains (owner.lastLearned))
                deviceBox.setText (owner.lastLearned, juce::dontSendNotification);
            else if (names.contains (current))
                deviceBox.setText (current, juce::dontSendNotification);
            else if (! names.isEmpty())
                deviceBox.setSelectedItemIndex (0, juce::dontSendNotification);
            refresh();
        }

        void refresh()
        {
            const bool has = deviceBox.getText().isNotEmpty();
            isController.setToggleState (has && owner.isControllerDevice (deviceBox.getText()), juce::dontSendNotification);
            for (auto* b : std::initializer_list<juce::Component*> { &isController, &importButton, &clearAllButton })
                b->setEnabled (has);
            if (! owner.isLearning())
                hint.setText (has ? u ("Elige un mando de la lista y pulsa «Aprender»; luego muévelo o púlsalo en el controlador.")
                                  : u ("Conecta el controlador (y actívalo en «Dispositivos») o pulsa «Aprender» y mueve cualquier mando."),
                              juce::dontSendNotification);
            list.repaint();
        }

        int getNumRows() override { return static_cast<int> (rows.size()); }
        void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
        {
            if (! juce::isPositiveAndBelow (row, getNumRows()))
                return;
            const auto [control, deck] = rows[static_cast<size_t> (row)];
            if (selected)
            {
                g.setColour (ui::Colours::brass.withAlpha (0.28f));
                g.fillRect (0, 0, width, height);
            }
            g.setFont (ui::makeFont (13.0f));
            g.setColour (ui::Colours::text);
            const auto name = u (dj::controlName (control)) + (dj::isDeckControl (control) ? juce::String::fromUTF8 ("  ·  ") + deckLetter (deck) : juce::String());
            g.drawText (name, 8, 0, width / 2, height, juce::Justification::centredLeft, true);
            const auto* b = owner.mapFor (deviceBox.getText()).find (control, deck);
            const bool waiting = owner.isLearning() && owner.learnControl == control && owner.learnDeck == deck;
            g.setColour (waiting ? ui::Colours::amber : b != nullptr ? ui::Colours::verdigris : ui::Colours::textDim);
            g.drawText (waiting ? u ("Muévelo en el controlador...")
                        : b != nullptr ? b->describe() + (b->invert ? u ("  (invertido)") : juce::String()) : u ("sin asignar"),
                        width / 2, 0, width / 2 - 8, height, juce::Justification::centredLeft, true);
        }
        void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { learnSelected(); }

        void learnSelected()
        {
            const int row = list.getSelectedRow();
            if (! juce::isPositiveAndBelow (row, getNumRows()))
                return;
            owner.startLearning (rows[static_cast<size_t> (row)].first, rows[static_cast<size_t> (row)].second);
            hint.setText (u ("Esperando: mueve el mando o pulsa el botón en el controlador..."), juce::dontSendNotification);
            list.repaint();
        }

        void importMixxx()
        {
            owner.chooser = std::make_unique<juce::FileChooser> (u ("Mapeo de Mixxx"), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                                                                 "*.midi.xml;*.xml");
            juce::Component::SafePointer<MidiPanel> safe (this);
            owner.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [safe] (const juce::FileChooser& fc)
                {
                    if (safe == nullptr || fc.getResult() == juce::File())
                        return;
                    const auto summary = safe->owner.importMixxx (fc.getResult(), safe->deviceBox.getText());
                    safe->hint.setText (summary, juce::dontSendNotification);
                    safe->list.repaint();
                });
        }

        void timerCallback() override
        {
            if (! owner.isLearning() && waitingRepaint)
            {
                waitingRepaint = false;
                fillDevices();
                hint.setText (u ("Asignado. Elige otro mando o cierra esta ventana."), juce::dontSendNotification);
            }
            waitingRepaint = owner.isLearning();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            auto top = r.removeFromTop (28);
            deviceLabel.setBounds (top.removeFromLeft (100));
            deviceBox.setBounds (top);
            r.removeFromTop (6);
            isController.setBounds (r.removeFromTop (26));
            lights.setBounds (r.removeFromTop (26));
            r.removeFromTop (6);
            auto buttons = r.removeFromTop (30);
            const int w = (buttons.getWidth() - 4 * 6) / 5;
            for (auto* b : std::initializer_list<juce::Component*> { &importButton, &learnButton, &clearButton, &invertButton, &clearAllButton })
            {
                b->setBounds (buttons.removeFromLeft (w));
                buttons.removeFromLeft (6);
            }
            r.removeFromTop (6);
            hint.setBounds (r.removeFromBottom (40));
            list.setBounds (r);
        }

        DjComponent& owner;
        juce::Label deviceLabel, hint;
        juce::ComboBox deviceBox;
        juce::ToggleButton isController, lights;
        juce::TextButton importButton, learnButton, clearButton, invertButton, clearAllButton;
        juce::ListBox list;
        std::vector<std::pair<dj::Control, int>> rows;
        bool waitingRepaint = false;
    };

    // =====================================================================================
    // Controladores MIDI
    // =====================================================================================
    juce::File DjComponent::midiMapFile() const
    {
        return settings.getFile().getSiblingFile ("dj-midi.xml");
    }

    void DjComponent::loadMidiMaps()
    {
        midiMaps.clear();
        if (auto xml = juce::XmlDocument::parse (midiMapFile()))
            for (auto* e : xml->getChildWithTagNameIterator ("DJMIDI"))
            {
                auto m = dj::MidiMap::fromXml (*e);
                if (m.deviceName.isNotEmpty())
                    midiMaps[m.deviceName] = std::move (m);
            }
    }

    void DjComponent::saveMidiMaps()
    {
        juce::XmlElement root ("DJMIDIMAPS");
        for (const auto& [name, map] : midiMaps)
            if (! map.bindings().empty())
                root.addChildElement (map.toXml().release());
        root.writeTo (midiMapFile());
        settings.setValue (Keys::controllers, controllerNames.joinIntoString ("\n"));
    }

    dj::MidiMap& DjComponent::mapFor (const juce::String& deviceName)
    {
        auto& m = midiMaps[deviceName];
        m.deviceName = deviceName;
        return m;
    }

    void DjComponent::setControllerDevice (const juce::String& deviceName, bool isController)
    {
        if (deviceName.isEmpty())
            return;
        if (isController)
            controllerNames.addIfNotAlreadyThere (deviceName);
        else
            controllerNames.removeString (deviceName);
        devices.setControllerDevices (controllerNames);
        saveMidiMaps();
    }

    bool DjComponent::isControllerDevice (const juce::String& deviceName) const
    {
        return controllerNames.contains (deviceName);
    }

    juce::String DjComponent::importMixxx (const juce::File& file, const juce::String& deviceName)
    {
        auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || (! xml->hasTagName ("MixxxControllerPreset") && ! xml->hasTagName ("MixxxMIDIPreset")))
            return u ("Ese archivo no es un mapeo MIDI de Mixxx.");
        int imported = 0, skipped = 0;
        juce::String name;
        auto map = dj::MidiMap::fromMixxx (*xml, &imported, &skipped, &name);
        if (imported == 0)
            return u ("El mapeo no tiene asignaciones directas que se puedan usar (todo va por guiones de Mixxx).");
        const auto target = deviceName.isNotEmpty() ? deviceName : (name.isNotEmpty() ? name : file.getFileNameWithoutExtension());
        map.deviceName = target;
        midiMaps[target] = std::move (map);
        setControllerDevice (target, true);
        if (onMidiChanged)
            onMidiChanged();
        return juce::String (imported) + u (" mandos asignados desde «") + (name.isNotEmpty() ? name : file.getFileName()) + u ("»")
               + (skipped > 0 ? u ("; ") + juce::String (skipped) + u (" no se pueden usar (jog, SHIFT, luces o guiones de Mixxx).") : u ("."));
    }

    void DjComponent::startLearning (dj::Control c, int deck)
    {
        learning = true;
        learnControl = c;
        learnDeck = deck;
    }

    void DjComponent::handleMidi (const juce::uint8* data, int size, const juce::String& deviceName)
    {
        if (data == nullptr || size < 2)
            return;
        const auto name = deviceName.isNotEmpty() ? deviceName : u ("Teclado en pantalla");
        if (learning)
        {
            if (auto b = dj::learnFrom (data, size, learnControl, learnDeck))
            {
                mapFor (name).add (*b);
                learning = false;
                lastLearned = name;
                saveMidiMaps();
                showMessage (u ("Asignado: ") + u (dj::controlName (learnControl)) + u (" → ") + b->describe() + u (" (") + name + ")");
                if (onMidiChanged)
                    onMidiChanged();
            }
            return;
        }
        const auto it = midiMaps.find (name);
        if (it == midiMaps.end())
            return;
        if (const auto action = it->second.translate (data, size))
            handleAction (*action);
    }

    void DjComponent::handleAction (const dj::Action& a)
    {
        using dj::Control;
        const int d = juce::jlimit (0, numDecks - 1, a.deck);
        auto& deckView = *deckViews[static_cast<size_t> (d)];
        auto& ch = mixer->channels[static_cast<size_t> (d)];
        const bool press = a.pressed;
        const auto send = juce::sendNotificationSync;
        // Mandos con el centro en 0 dB: la mitad izquierda baja hasta quitar la banda; la derecha sube hasta +6
        const auto eqValue = [] (float v) { return v < 0.5f ? dsp::DjEq::killDb * (1.0 - v / 0.5) : 6.0 * (v - 0.5) / 0.5; };
        const auto levelDb = [] (float v) { return v < 0.8f ? -40.0 + 40.0 * v / 0.8 : 6.0 * (v - 0.8) / 0.2; };
        const auto fxUnit = [this] (int unit, const std::function<void (FxUnitState&)>& change)
        {
            auto s = getFxUnit (unit);
            change (s);
            setFxUnit (unit, s);
        };
        const auto nextFx = [] (FxUnitState& s) { s.type = s.type % (dsp::DjBeatFx::numTypes - 1) + 1; };
        // «Efecto del plato» de las versiones anteriores: la unidad que tenga asignada (A y C, la 1; B y D, la 2)
        const auto deckUnit = [this, d]
        {
            for (int k = 0; k < dj::DjEngine::numFxUnits; ++k)
                if (getFxUnit (k).assigned[static_cast<size_t> (d)])
                    return k;
            return d % 2;
        };
        switch (a.control)
        {
            case Control::play:      if (press) togglePlay (d); break;
            case Control::cue:       if (press) cueDown (d); else cueUp (d); break;
            case Control::sync:      if (press) setSync (d, ! dj.isSync (d)); break;
            case Control::tempoMaster: if (press) setTempoMaster (d); break;
            case Control::keyLock:   if (press) setKeyLock (d, ! deckState (d).keyLock); break;
            case Control::pfl:       if (press) ch.cue.onClick(); break;
            case Control::load:
                if (press)
                    if (const auto path = libraryView->selectedPath(); path.isNotEmpty())
                        loadDeck (d, juce::File (path));
                break;
            case Control::fader:     ch.fader.setValue (a.value, send); break;
            case Control::trim:      ch.trim.setValue (a.value < 0.5f ? -24.0 * (1.0 - a.value / 0.5) : 12.0 * (a.value - 0.5) / 0.5, send); break;
            case Control::eqHigh:    ch.high.setValue (eqValue (a.value), send); break;
            case Control::eqMid:     ch.mid.setValue (eqValue (a.value), send); break;
            case Control::eqLow:     ch.low.setValue (eqValue (a.value), send); break;
            case Control::filter:    ch.filter.setValue (a.value * 2.0 - 1.0, send); break;
            case Control::pitch:
            {
                // Fader de tempo físico: 0..127 → -alcance..+alcance (más rápido hacia el valor alto)
                if (dj.isSync (d) && dj.getSyncMaster() != d)
                    setSync (d, false);
                const double ratio = 1.0 + (a.value * 2.0 - 1.0) * deckView.rangeValue();
                deckView.setPitchSlider (ratio);
                setPitch (d, ratio);
                break;
            }
            case Control::hotCue1: case Control::hotCue2: case Control::hotCue3: case Control::hotCue4:
            case Control::hotCue5: case Control::hotCue6: case Control::hotCue7: case Control::hotCue8:
            {
                const int c = static_cast<int> (a.control);
                const int index = c >= static_cast<int> (Control::hotCue5) ? c - static_cast<int> (Control::hotCue5) + 4 : c - static_cast<int> (Control::hotCue1);
                if (press) hotCueDown (d, index, false);
                else       hotCueUp (d, index);
                break;
            }
            case Control::pad1: case Control::pad2: case Control::pad3: case Control::pad4:
            case Control::pad5: case Control::pad6: case Control::pad7: case Control::pad8:
            {
                const int pad = static_cast<int> (a.control) - static_cast<int> (Control::pad1);
                if (press) padDown (d, pad, false);
                else       padUp (d, pad);
                break;
            }
            case Control::padMode:
                if (press)
                    setPadMode (d, static_cast<PadMode> ((static_cast<int> (getPadMode (d)) + 1) % static_cast<int> (PadMode::count)));
                break;
            case Control::loop1: case Control::loop2: case Control::loop4: case Control::loop8:
                if (press)
                {
                    const double sizes[4] = { 1.0, 2.0, 4.0, 8.0 };
                    const double beats = sizes[static_cast<int> (a.control) - static_cast<int> (Control::loop1)];
                    const auto& st = deckState (d);
                    setBeatLoop (d, st.loopOn && std::abs (st.loopBeats - beats) < 1e-9 ? 0.0 : beats);
                }
                break;
            case Control::loopHalve:  if (press) scaleLoop (d, 0.5); break;
            case Control::loopDouble: if (press) scaleLoop (d, 2.0); break;
            case Control::loopOff:    if (press) setBeatLoop (d, 0); break;
            case Control::loopIn:     if (press) loopIn (d); break;
            case Control::loopOut:    if (press) loopOut (d); break;
            case Control::reloop:     if (press) reloop (d); break;
            case Control::beatJumpBack:    if (press) beatJump (d, -deckState (d).autoLoopBeats); break;
            case Control::beatJumpForward: if (press) beatJump (d, deckState (d).autoLoopBeats); break;
            case Control::slip:       if (press) setSlip (d, ! deckState (d).slip); break;
            case Control::reverse:    if (press) setReverse (d, ! deckState (d).reverse, false); break;
            case Control::censor:     setReverse (d, press, true); break;
            case Control::quantize:   if (press) setQuantize (! quantize); break;
            case Control::stemVocals: if (press) toggleStem (d, 0); break;
            case Control::stemDrums:  if (press) toggleStem (d, 1); break;
            case Control::stemBass:   if (press) toggleStem (d, 2); break;
            case Control::stemOther:  if (press) toggleStem (d, 3); break;
            case Control::fxAmount:   fxUnit (deckUnit(), [&a] (auto& s) { s.amount = a.value; }); break;
            case Control::fxSelect:   if (press) fxUnit (deckUnit(), nextFx); break;
            case Control::fx1On:      if (press) fxUnit (0, [] (auto& s) { s.on = ! s.on; }); break;
            case Control::fx2On:      if (press) fxUnit (1, [] (auto& s) { s.on = ! s.on; }); break;
            case Control::fx1Amount:  fxUnit (0, [&a] (auto& s) { s.amount = a.value; }); break;
            case Control::fx2Amount:  fxUnit (1, [&a] (auto& s) { s.amount = a.value; }); break;
            case Control::fx1Select:  if (press) fxUnit (0, nextFx); break;
            case Control::fx2Select:  if (press) fxUnit (1, nextFx); break;
            case Control::micOn:      if (press) micPanel->setOn (! micPanel->isOn()); break;
            case Control::preview:
                if (press)
                {
                    const auto path = libraryView->selectedPath();
                    if (dj.previewPlayer().isPlaying() && path == previewPath)
                        stopPreview();
                    else if (path.isNotEmpty())
                        previewTrack (path, 0.2);
                }
                break;
            case Control::prepare:    if (press) libraryView->addToPrepare (libraryView->selectedPaths()); break;
            case Control::nudgeDown:  dj.setNudge (d, press ? 0.96 : 1.0); break;
            case Control::nudgeUp:    dj.setNudge (d, press ? 1.04 : 1.0); break;
            case Control::crossfader: mixer->crossfader.setValue (a.value * 2.0 - 1.0, send); break;
            case Control::master:     mixer->masterKnob.setValue (levelDb (a.value), send); break;
            case Control::cueMix:     mixer->cueMix.setValue (a.value, send); break;
            case Control::cueVolume:  mixer->cueVol.setValue (levelDb (a.value), send); break;
            case Control::record:
                if (press)
                {
                    if (dj.isRecording())
                        stopRecording();
                    else
                        startRecording();
                }
                break;
            case Control::browse:
                if (const int step = a.relative ? juce::roundToInt (a.value) : (press ? 1 : 0); step != 0)
                    libraryView->moveSelection (step);
                break;
            case Control::jog:
            {
                if (! a.relative)
                    break;
                // Hay controladores que mandan 64 ± pasos y otros complemento a dos: se aceptan los dos
                const int raw = juce::roundToInt (a.value);
                const int byte = raw < 0 ? raw + 128 : raw;
                const int steps = (byte >= 32 && byte <= 96) ? byte - 64 : raw;
                constexpr double ticksPerTurn = 256.0;
                if (deckState (d).scratching)
                    platterScratch (d, steps / ticksPerTurn);
                else
                    platterBend (d, steps / ticksPerTurn * 30.0);     // ~30 mensajes por segundo al girar
                break;
            }
            case Control::jogTouch:  platterTouch (d, press); break;
            case Control::brake:     if (press) startMove (d, Move::brake); break;
            case Control::spinback:  if (press) startMove (d, Move::spinback); break;
            case Control::echoOut:   if (press) startMove (d, Move::echoOut); break;
            case Control::roll:      if (press) startMove (d, Move::roll); break;
            case Control::sweep:     if (press) startMove (d, Move::sweep); break;
            case Control::buildUp:   if (press) startMove (d, Move::buildUp); break;
            case Control::autoMix:   if (press) startAutoMix(); break;
            case Control::count: break;
        }
    }

    // =====================================================================================
    // Luces
    // =====================================================================================
    void DjComponent::updateLights()
    {
        if (! settings.getBoolValue (Keys::lights, true) || controllerNames.isEmpty())
            return;
        // La salida del controlador se llama igual que su entrada; si no está, se vuelve a buscar cada 5 s
        if (--lightRetry <= 0)
        {
            lightRetry = 150;
            for (const auto& name : controllerNames)
                if (midiMaps.count (name) != 0 && lightOutputs[name] == nullptr)
                    for (const auto& device : juce::MidiOutput::getAvailableDevices())
                        if (device.name == name)
                        {
                            lightOutputs[name] = juce::MidiOutput::openDevice (device.identifier);
                            lightState[name].clear();
                            break;
                        }
        }
        using dj::Control;
        const auto stateOf = [this] (Control c, int d) -> std::optional<bool>
        {
            const auto& st = deckState (d);
            const int k = static_cast<int> (c);
            if (k >= static_cast<int> (Control::hotCue1) && k <= static_cast<int> (Control::hotCue4))
                return st.hot[static_cast<size_t> (k - static_cast<int> (Control::hotCue1))].isSet();
            if (k >= static_cast<int> (Control::hotCue5) && k <= static_cast<int> (Control::hotCue8))
                return st.hot[static_cast<size_t> (k - static_cast<int> (Control::hotCue5) + 4)].isSet();
            if (k >= static_cast<int> (Control::pad1) && k <= static_cast<int> (Control::pad8))
                return padLook (d, k - static_cast<int> (Control::pad1)).lit;
            if (c == Control::play)
                return dj.player (d).isPlaying();
            if (c == Control::cue)
                return st.info != nullptr && ! dj.player (d).isPlaying();
            if (c == Control::sync)
                return dj.isSync (d);
            if (c == Control::tempoMaster)
                return dj.getSyncMaster() == d;
            if (c == Control::keyLock)
                return st.keyLock;
            if (c == Control::pfl)
                return dj.isCue (d);
            if (c == Control::slip)
                return st.slip;
            if (c == Control::reverse || c == Control::censor)
                return st.reverse;
            if (c == Control::loopIn || c == Control::loopOut || c == Control::reloop)
                return st.loopOn;
            if (c == Control::loop1)
                return st.loopOn && std::abs (st.loopBeats - 1.0) < 1e-9;
            if (c == Control::loop2)
                return st.loopOn && std::abs (st.loopBeats - 2.0) < 1e-9;
            if (c == Control::loop4)
                return st.loopOn && std::abs (st.loopBeats - 4.0) < 1e-9;
            if (c == Control::loop8)
                return st.loopOn && std::abs (st.loopBeats - 8.0) < 1e-9;
            if (c == Control::stemVocals)
                return st.stemOn[0];
            if (c == Control::stemDrums)
                return st.stemOn[1];
            if (c == Control::stemBass)
                return st.stemOn[2];
            if (c == Control::stemOther)
                return st.stemOn[3];
            if (c == Control::quantize)
                return quantize;
            if (c == Control::fx1On)
                return getFxUnit (0).on;
            if (c == Control::fx2On)
                return getFxUnit (1).on;
            if (c == Control::micOn)
                return micPanel->isOn();
            if (c == Control::record)
                return dj.isRecording();
            if (c == Control::autoMix)
                return isAutoMixing();
            return std::nullopt;
        };
        for (auto& [name, output] : lightOutputs)
        {
            const auto map = midiMaps.find (name);
            if (output == nullptr || map == midiMaps.end())
                continue;
            auto& known = lightState[name];
            for (const auto& b : map->second.bindings())
                if (b.type == 0x90)
                    if (const auto on = stateOf (b.control, juce::jlimit (0, numDecks - 1, b.deck)))
                    {
                        const int key = b.channel * 128 + b.number;
                        if (const auto it = known.find (key); it != known.end() && it->second == *on)
                            continue;
                        known[key] = *on;
                        output->sendMessageNow (juce::MidiMessage::noteOn (b.channel + 1, b.number, static_cast<juce::uint8> (*on ? 127 : 0)));
                    }
        }
    }

    void DjComponent::openMidiPanel()
    {
        if (midiWindow != nullptr)
        {
            midiWindow->toFront (true);
            return;
        }
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (new MidiPanel (*this));
        options.dialogTitle = u ("Controladores MIDI de la mesa de DJ");
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.componentToCentreAround = this;
        if (auto* w = options.create())
        {
            midiWindow = w;
            w->setVisible (true);
            w->enterModalState (false, nullptr, true);
        }
    }
}
