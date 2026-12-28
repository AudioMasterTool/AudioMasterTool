#include "modules/dj/DjModule.h"

#include "practice/TrackLoader.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    using namespace djui;

    // =====================================================================================
    // Barra de arriba
    // =====================================================================================
    DjComponent::Toolbar::Toolbar (DjComponent& o) : owner (o)
    {
        struct Tool { DjButton* b; const char* text; const char* tip; std::function<void()> action; };
        const auto flip = [this] (const char* key)
        {
            owner.settings.setValue (key, ! owner.settings.getBoolValue (key, false));
            owner.relayout();
        };
        const std::vector<Tool> tools = {
            { &decksButton, nullptr, "Dos o cuatro platos", [this] { owner.setDeckCount (owner.visibleDecks == 2 ? 4 : 2); } },
            { &fxButton, "EFECTOS", "Enseña u oculta las dos unidades de efectos", [flip] { flip (Keys::showFx); } },
            { &samplerButton, "MUESTRAS", "Enseña u oculta los pads de muestras (sirenas, voces, bases...)", [flip] { flip (Keys::showSampler); } },
            { &micButton, "MICRO", "Enseña u oculta el micrófono", [flip] { flip (Keys::showMic); } },
            { &libraryButton, "BIBLIOTECA", "Agranda la biblioteca: esconde el mezclador y los platos se quedan en las ondas", [flip] { flip (Keys::bigLibrary); } },
            { &quantizeButton, "Q", "Cuantizar: las memorias, los bucles y los saltos caen en el pulso", [this] { owner.setQuantize (! owner.quantize); } },
            { &mixButton, nullptr, nullptr, [this] { owner.startAutoMix(); } },
            { &styleButton, nullptr, nullptr, nullptr },
            { &autoDjButton, "Auto DJ", "Auto DJ: mezcla sola las canciones de la lista, en orden, con el estilo elegido (carga la siguiente en el plato libre y mezcla al llegar al final de la que suena)",
              [this] { owner.setAutoDj (! owner.autoDj); } },
            { &recButton, nullptr, "Grabar la sesión (lo que sale por el máster) en Documentos/AudioMasterTool/Sesiones DJ", [this]
              {
                  if (owner.dj.isRecording())
                      owner.stopRecording();
                  else if (const auto e = owner.startRecording(); e.isNotEmpty())
                      owner.showMessage (e);
              } },
            { &recordingsButton, "Grabaciones", "Abrir o pulir las sesiones grabadas", [this] { owner.showRecordingsMenu (recordingsButton); } },
            { &midiButton, "MIDI...", "Controladores de DJ y teclados MIDI: aprender mandos o importar un mapeo de Mixxx", [this] { owner.openMidiPanel(); } },
            { &helpButton, "?", "Ayuda de la mesa de DJ", [this] { if (owner.onHelp) owner.onHelp(); } },
            { &optionsButton, "Opciones", "Crossfader, limitador, ganancia automática, salidas de auriculares y de cabina, y aspecto de las ondas", [this] { owner.showOptions (optionsButton); } },
        };
        for (const auto& t : tools)
        {
            if (t.text != nullptr)
                t.b->setButtonText (u (t.text));
            if (t.tip != nullptr)
                t.b->setTooltip (u (t.tip));
            if (t.action)
                t.b->onClick = t.action;
            addAndMakeVisible (*t.b);
        }
        mixKeyText.watch ([this]
        {
            ui::setHelp (mixButton, keys::shortcuts().withKey (u ("Mezcla automática (T)\nPasa del plato que suena al otro: iguala el tempo, arranca el otro plato en fase y "
                                       "en el siguiente compás, y hace la transición con el estilo elegido. Pulsa otra vez para terminarla en el acto."), "dj", "autoMix"));
        });
        ui::setHelp (styleButton, u ("Estilo de la mezcla (en pulsos)\n"
                                     "Graves: entra el otro plato sin graves, a mitad se cambian los graves de uno a otro y el que sale se va.\n"
                                     "Filtro: el que entra se abre desde apagado y el que sale se queda sin graves.\n"
                                     "Eco de salida: en el compás entra el otro de golpe y el que sale se va con eco.\n"
                                     "Corte seco: cambio de golpe en el compás."));
        styleButton.onClick = [this]
        {
            juce::PopupMenu m;
            for (int s = 0; s < static_cast<int> (MixStyle::count); ++s)
                m.addItem (s + 1, mixStyleName (static_cast<MixStyle> (s)), true, static_cast<int> (owner.getAutoMixStyle()) == s);
            juce::Component::SafePointer<Toolbar> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&styleButton), [safe] (int r)
            {
                if (safe != nullptr && r > 0)
                    safe->owner.setAutoMixStyle (static_cast<MixStyle> (r - 1));
            });
        };
        status.setFont (ui::makeFont (13.0f));
        status.setColour (juce::Label::textColourId, ui::Colours::verdigris);
        status.setMinimumHorizontalScale (0.8f);
        addAndMakeVisible (status);
    }

    int DjComponent::Toolbar::heightFor (int width) const { return width >= 1180 ? 26 : 26 + 3 + 26; }

    void DjComponent::Toolbar::resized()
    {
        auto r = getLocalBounds();
        const bool two = getWidth() < 1180;
        const auto put = [] (juce::Rectangle<int>& row, std::initializer_list<std::pair<DjButton*, int>> list)
        {
            for (const auto& [b, w] : list)
            {
                b->setBounds (row.removeFromLeft (w));
                row.removeFromLeft (3);
            }
        };
        auto first = r.removeFromTop (26);
        put (first, { { &decksButton, 70 }, { &fxButton, 66 }, { &samplerButton, 74 }, { &micButton, 56 }, { &libraryButton, 80 }, { &quantizeButton, 28 } });
        r.removeFromTop (3);
        auto& second = two ? r : first;
        second.removeFromLeft (two ? 0 : 8);
        put (second, { { &mixButton, 122 }, { &styleButton, 96 }, { &autoDjButton, 62 } });
        second.removeFromLeft (8);
        put (second, { { &recButton, 88 }, { &recordingsButton, 84 }, { &midiButton, 52 }, { &optionsButton, 68 }, { &helpButton, 24 } });
        if (two)
            status.setBounds (first);
        else
            status.setBounds (second);
    }

    void DjComponent::Toolbar::update()
    {
        const auto& s = owner.settings;
        decksButton.setButtonText (juce::String (owner.visibleDecks) + u (" PLATOS"));
        fxButton.setLit (s.getBoolValue (Keys::showFx, false));
        samplerButton.setLit (s.getBoolValue (Keys::showSampler, false));
        micButton.setLit (s.getBoolValue (Keys::showMic, false), owner.micPanel != nullptr && owner.micPanel->isOn() ? ui::Colours::bad : ui::Colours::brass);
        libraryButton.setLit (s.getBoolValue (Keys::bigLibrary, false));
        quantizeButton.setLit (owner.quantize, ui::Colours::bad);
        autoDjButton.setLit (owner.autoDj, ui::Colours::good);
        styleButton.setButtonText (mixStyleName (owner.getAutoMixStyle()));

        // Botón de mezcla: dirección o progreso
        juce::String text = u ("MEZCLAR");
        if (owner.isAutoMixing())
        {
            const double p = owner.getAutoMixProgress();
            text = p < 0.0 ? u ("Al compás...") : u ("Mezclando ") + juce::String (juce::roundToInt (p * 100.0)) + " %";
        }
        else if (const auto [from, to] = owner.autoMixDecks(); from >= 0 && to >= 0)
            text = u ("MEZCLAR ") + deckLetter (from) + juce::String::fromUTF8 (" → ") + deckLetter (to);
        mixButton.setButtonText (text);
        mixButton.setLit (owner.isAutoMixing(), ui::Colours::good);

        const bool recording = owner.dj.isRecording();
        recButton.setButtonText (recording ? juce::String::fromUTF8 ("■ ") + shortClock (owner.dj.recordedSeconds()) : u ("● GRABAR"));
        recButton.setLit (recording, ui::Colours::bad);
    }

    // =====================================================================================
    // Efectos
    // =====================================================================================
    DjComponent::FxPanel::FxPanel (DjComponent& o) : owner (o)
    {
        for (int k = 0; k < dj::DjEngine::numFxUnits; ++k)
        {
            auto& unit = units[static_cast<size_t> (k)];
            const auto change = [this, k] (const std::function<void (FxUnitState&)>& f)
            {
                auto s = owner.getFxUnit (k);
                f (s);
                owner.setFxUnit (k, s);
            };
            unit.on.setButtonText ("FX " + juce::String (k + 1));
            unit.on.setTooltip (u ("Enciende o apaga el efecto. Los ecos y la reverb siguen sonando hasta que se apagan solos"));
            unit.on.onClick = [change] { change ([] (auto& s) { s.on = ! s.on; }); };
            unit.name.setTooltip (u ("Elegir el efecto"));
            unit.name.onClick = [this, k, change]
            {
                juce::PopupMenu m;
                const int now = owner.getFxUnit (k).type;
                for (int t = 1; t < dsp::DjBeatFx::numTypes; ++t)
                    m.addItem (t, u (dsp::DjBeatFx::name (static_cast<dsp::DjBeatFx::Type> (t))), true, t == now);
                juce::Component::SafePointer<FxPanel> safe (this);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&units[static_cast<size_t> (k)].name), [safe, change] (int r)
                {
                    if (safe != nullptr && r > 0)
                        change ([r] (auto& s) { s.type = r; });
                });
            };
            unit.beatsDown.setButtonText (juce::String::charToString (0x25c0));
            unit.beatsUp.setButtonText (juce::String::charToString (0x25b6));
            for (auto* b : { &unit.beatsDown, &unit.beatsUp })
                b->setFontHeight (10.0f);
            unit.beats.setTooltip (u ("Duración del efecto, en pulsos de la canción"));
            unit.beatsDown.onClick = [change] { change ([] (auto& s) { s.beatIndex = std::max (0, s.beatIndex - 1); }); };
            unit.beatsUp.onClick = [change] { change ([] (auto& s) { s.beatIndex = std::min (numFxBeats - 1, s.beatIndex + 1); }); };
            unit.amount.setSliderStyle (juce::Slider::LinearHorizontal);
            unit.amount.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            unit.amount.setRange (0.0, 1.0, 0.0);
            unit.amount.setValue (0.5, juce::dontSendNotification);
            unit.amount.setDoubleClickReturnValue (true, 0.5);
            unit.amount.setWantsKeyboardFocus (false);
            unit.amount.onValueChange = [this, k, change] { change ([v = units[static_cast<size_t> (k)].amount.getValue()] (auto& s) { s.amount = v; }); };
            ui::setHelp (unit.amount, u ("Cantidad de efecto\nDoble clic: a la mitad."));
            for (auto* c : std::initializer_list<juce::Component*> { &unit.on, &unit.name, &unit.beatsDown, &unit.beats, &unit.beatsUp, &unit.amount })
                addAndMakeVisible (c);
            for (int t = 0; t <= numDecks; ++t)
            {
                auto& b = unit.assign[static_cast<size_t> (t)];
                b.setButtonText (t == numDecks ? u ("MÁST.") : deckLetter (t));
                b.setFontHeight (11.0f);
                b.setTooltip (t == numDecks ? u ("Aplica el efecto a toda la mezcla") : u ("Aplica el efecto al plato ") + deckLetter (t));
                b.onClick = [change, t] { change ([t] (auto& s) { s.assigned[static_cast<size_t> (t)] = ! s.assigned[static_cast<size_t> (t)]; }); };
                addAndMakeVisible (b);
            }
        }
        ui::setHelp (*this, u ("Efectos\nDos unidades que van al tempo. Elige el efecto, los pulsos y la cantidad, y a qué platos (o a toda la mezcla) se aplica."));
    }

    void DjComponent::FxPanel::refresh()
    {
        for (int k = 0; k < dj::DjEngine::numFxUnits; ++k)
        {
            auto& unit = units[static_cast<size_t> (k)];
            const auto& s = owner.getFxUnit (k);
            const auto type = static_cast<dsp::DjBeatFx::Type> (s.type);
            unit.on.setLit (s.on, ui::Colours::warning);
            unit.name.setButtonText (u (dsp::DjBeatFx::name (type)));
            unit.beats.setButtonText (fxBeatNames[s.beatIndex]);
            for (auto* b : { &unit.beatsDown, &unit.beats, &unit.beatsUp })
                b->setEnabled (dsp::DjBeatFx::usesBeats (type));
            unit.amount.setValue (s.amount, juce::dontSendNotification);
            for (int t = 0; t <= numDecks; ++t)
                unit.assign[static_cast<size_t> (t)].setLit (s.assigned[static_cast<size_t> (t)], t < numDecks ? deckColours[static_cast<size_t> (t)] : ui::Colours::brassLight);
        }
    }

    void DjComponent::FxPanel::paint (juce::Graphics& g)
    {
        for (int k = 0; k < 2; ++k)
        {
            auto r = getLocalBounds().toFloat();
            r = (k == 0 ? r.removeFromLeft (r.getWidth() * 0.5f - 3.0f) : r.removeFromRight (r.getWidth() * 0.5f - 3.0f)).reduced (0.5f);
            g.setColour (ui::Colours::panel);
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (ui::Colours::outline);
            g.drawRoundedRectangle (r, 5.0f, 1.0f);
        }
    }

    void DjComponent::FxPanel::resized()
    {
        for (int k = 0; k < 2; ++k)
        {
            auto& unit = units[static_cast<size_t> (k)];
            auto r = getLocalBounds();
            r = (k == 0 ? r.removeFromLeft (r.getWidth() / 2 - 3) : r.removeFromRight (r.getWidth() / 2 - 3)).reduced (5, 4);
            unit.on.setBounds (r.removeFromLeft (44));
            r.removeFromLeft (4);
            unit.name.setBounds (r.removeFromLeft (std::clamp (r.getWidth() / 4, 84, 120)));
            r.removeFromLeft (4);
            unit.beatsDown.setBounds (r.removeFromLeft (20));
            unit.beats.setBounds (r.removeFromLeft (32).reduced (1, 0));
            unit.beatsUp.setBounds (r.removeFromLeft (20));
            const int targets = owner.visibleDecks + 1;
            auto right = r.removeFromRight ((targets - 1) * 23 + 42);
            for (int t = 0; t <= numDecks; ++t)
            {
                auto& b = unit.assign[static_cast<size_t> (t)];
                const bool visible = t == numDecks || t < owner.visibleDecks;
                b.setVisible (visible);
                if (visible)
                    b.setBounds (t == numDecks ? right : right.removeFromLeft (23).withTrimmedRight (2));
            }
            r.removeFromLeft (4);
            unit.amount.setBounds (r.withTrimmedRight (4));
        }
    }

    // =====================================================================================
    // Muestras
    // =====================================================================================
    DjComponent::SamplerPanel::SamplerPanel (DjComponent& o) : owner (o)
    {
        for (int b = 0; b < dj::DjSampler::numBanks; ++b)
        {
            auto& button = banks[static_cast<size_t> (b)];
            button.setButtonText (juce::String (b + 1));
            button.setTooltip (u ("Banco de muestras ") + juce::String (b + 1));
            button.onClick = [this, b] { owner.sampleBank = b; refresh(); };
            addAndMakeVisible (button);
        }
        stopAll.setIcon (ui::Icon::stop);
        stopAll.setTooltip (u ("Parar todas las muestras"));
        stopAll.onClick = [this] { owner.dj.getSampler().stopAll(); };
        cueButton.setIcon (ui::Icon::headphones);
        cueButton.setTooltip (u ("Escuchar las muestras también por los auriculares"));
        cueButton.onClick = [this]
        {
            cueButton.setLit (! cueButton.isLit(), ui::Colours::warning);
            owner.dj.setSamplerCue (cueButton.isLit());
        };
        addAndMakeVisible (stopAll);
        addAndMakeVisible (cueButton);
        for (int i = 0; i < dj::DjSampler::slotsPerBank; ++i)
        {
            auto& p = pads[static_cast<size_t> (i)];
            const auto slot = [this, i] { return owner.sampleBank * dj::DjSampler::slotsPerBank + i; };
            p.onPress = [this, slot, i] (const juce::ModifierKeys& m)
            {
                if (m.isPopupMenu())
                    owner.showSampleMenu (slot(), pads[static_cast<size_t> (i)]);
                else if (owner.dj.getSampler().getSample (slot()) == nullptr)
                    owner.chooseSample (slot());
                else
                    owner.triggerSample (slot(), true);
            };
            p.onRelease = [this, slot] { owner.triggerSample (slot(), false); };
            p.setTooltip (u ("Muestra: clic para lanzarla (vacía, para elegir un archivo), o arrastra aquí una canción o un sonido. Clic derecho: modo, volumen y tempo"));
            addAndMakeVisible (p);
            auto& m = menus[static_cast<size_t> (i)];
            m.setButtonText (juce::String::charToString (0x2261));
            m.onClick = [this, slot, i] { owner.showSampleMenu (slot(), menus[static_cast<size_t> (i)]); };
            m.setTooltip (u ("Modo, volumen, tempo y archivo de esta muestra"));
            addAndMakeVisible (m);
        }
        startTimerHz (15);
    }

    void DjComponent::SamplerPanel::refresh()
    {
        if (! isVisible())
            return;
        for (int b = 0; b < dj::DjSampler::numBanks; ++b)
            banks[static_cast<size_t> (b)].setLit (owner.sampleBank == b);
        const char* modes[] = { "Una vez", "Bucle", "Mientras aprietas" };
        for (int i = 0; i < dj::DjSampler::slotsPerBank; ++i)
        {
            const int slot = owner.sampleBank * dj::DjSampler::slotsPerBank + i;
            const auto& s = owner.samples[static_cast<size_t> (slot)];
            auto& p = pads[static_cast<size_t> (i)];
            const bool full = owner.dj.getSampler().getSample (slot) != nullptr;
            const auto text = full ? s.name : u ("Vacía");
            if (p.getButtonText() != text)
                p.setButtonText (text);
            p.setDetail (full ? u (modes[juce::jlimit (0, 2, s.mode)]) + (s.sync ? juce::String::fromUTF8 (" · SYNC") : juce::String()) : juce::String());
            p.setTint (full ? cueColours[static_cast<size_t> (i)] : juce::Colour());
            p.setLit (owner.dj.getSampler().isPlaying (slot), cueColours[static_cast<size_t> (i)]);
        }
    }

    int DjComponent::SamplerPanel::slotAt (juce::Point<int> p) const
    {
        for (int i = 0; i < dj::DjSampler::slotsPerBank; ++i)
            if (pads[static_cast<size_t> (i)].getBounds().contains (p) || menus[static_cast<size_t> (i)].getBounds().contains (p))
                return owner.sampleBank * dj::DjSampler::slotsPerBank + i;
        return -1;
    }

    void DjComponent::SamplerPanel::itemDropped (const SourceDetails& d)
    {
        const auto paths = juce::StringArray::fromLines (d.description.toString().substring (3));
        if (const int slot = slotAt (d.localPosition); slot >= 0 && ! paths.isEmpty() && juce::File::isAbsolutePath (paths[0]))
            owner.loadSample (slot, juce::File (paths[0]));
    }

    void DjComponent::SamplerPanel::resized()
    {
        auto r = getLocalBounds();
        auto left = r.removeFromLeft (62);
        auto top = left.removeFromTop (left.getHeight() / 2 - 1);
        left.removeFromTop (2);
        banks[0].setBounds (top.removeFromLeft (30));
        banks[1].setBounds (top.withTrimmedLeft (2));
        stopAll.setBounds (left.removeFromLeft (30));
        cueButton.setBounds (left.withTrimmedLeft (2));
        r.removeFromLeft (4);
        const int w = (r.getWidth() - 7 * 4) / 8;
        for (int i = 0; i < dj::DjSampler::slotsPerBank; ++i)
        {
            auto cell = i == 7 ? r : r.removeFromLeft (w);
            menus[static_cast<size_t> (i)].setBounds (cell.removeFromRight (18));
            cell.removeFromRight (2);
            pads[static_cast<size_t> (i)].setBounds (cell);
            r.removeFromLeft (4);
        }
    }

    // =====================================================================================
    // Micrófono
    // =====================================================================================
    DjComponent::MicPanel::MicPanel (DjComponent& o) : owner (o)
    {
        onButton.setButtonText (u ("MICRO"));
        onButton.setIcon (ui::Icon::mic);
        onButton.setTooltip (u ("Enciende el micrófono (cuidado con los pitidos si lo acercas a los altavoces)"));
        onButton.onClick = [this] { setOn (! onButton.isLit()); };
        inputButton.setTooltip (u ("Entrada de la interfaz donde está el micrófono"));
        inputButton.onClick = [this]
        {
            juce::PopupMenu m;
            const int inputs = owner.engine.getNumActiveInputs(), now = owner.settings.getIntValue (Keys::micInput, 0);
            for (int i = 0; i < inputs; ++i)
                m.addItem (i + 1, u ("Entrada ") + juce::String (i + 1), true, i == now);
            if (inputs == 0)
                m.addItem (1000, u ("No hay entradas activas: actívalas en «Ajustes»"), false);
            juce::Component::SafePointer<MicPanel> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&inputButton), [safe] (int r)
            {
                if (safe == nullptr || r < 1 || r >= 1000)
                    return;
                safe->owner.settings.setValue (Keys::micInput, r - 1);
                safe->apply();
            });
        };
        talkButton.setButtonText ("TALKOVER");
        talkButton.setTooltip (u ("Al hablar, la música baja sola"));
        talkButton.setLit (owner.settings.getBoolValue (Keys::talkover, true), ui::Colours::warning);
        talkButton.onClick = [this]
        {
            talkButton.setLit (! talkButton.isLit(), ui::Colours::warning);
            owner.settings.setValue (Keys::talkover, talkButton.isLit());
            apply();
        };
        styleKnob (level, -40.0, 12.0, 0.0, 0.0, " dB");
        styleKnob (low, -24.0, 6.0, 0.0, 0.0, " dB");
        styleKnob (mid, -24.0, 6.0, 0.0, 0.0, " dB");
        styleKnob (high, -24.0, 6.0, 0.0, 0.0, " dB");
        styleKnob (talkover, 3.0, 24.0, 12.0, 12.0, " dB");
        styleCaption (levelL, u ("VOLUMEN"));
        styleCaption (lowL, u ("GRAVES"));
        styleCaption (midL, u ("MEDIOS"));
        styleCaption (highL, u ("AGUDOS"));
        styleCaption (talkoverL, u ("BAJA"));
        ui::setHelp (talkover, u ("Cuánto baja la música al hablar"));
        for (auto* s : { &level, &low, &mid, &high, &talkover })
            s->onValueChange = [this] { apply(); };
        for (auto* c : std::initializer_list<juce::Component*> { &onButton, &inputButton, &talkButton, &level, &low, &mid, &high, &talkover, &levelL, &lowL, &midL, &highL, &talkoverL })
            addAndMakeVisible (c);
        ui::setHelp (*this, u ("Micrófono\nSale por el máster y se graba con la sesión, pero no por la cabina (para que no se acople)."));
        apply();
    }

    void DjComponent::MicPanel::setOn (bool on)
    {
        if (on && owner.engine.getNumActiveInputs() <= owner.settings.getIntValue (Keys::micInput, 0))
        {
            owner.showMessage (u ("Esa entrada no está activa: actívala en «Ajustes» o elige otra."));
            on = false;
        }
        onButton.setLit (on, ui::Colours::bad);
        apply();
    }

    void DjComponent::MicPanel::apply()
    {
        const int input = owner.settings.getIntValue (Keys::micInput, 0);
        inputButton.setButtonText (u ("Entrada ") + juce::String (input + 1));
        owner.dj.setMicDb (level.getValue());
        owner.dj.setMicEq (low.getValue(), mid.getValue(), high.getValue());
        owner.dj.setTalkover (talkButton.isLit() ? talkover.getValue() : 0.0);
        owner.dj.setMicInput (onButton.isLit() ? input : -1);
    }

    void DjComponent::MicPanel::update()
    {
        meter = std::max (owner.dj.consumeMicPeak(), meter * 0.85f);
        if (isVisible())
            repaint (meterArea);
    }

    void DjComponent::MicPanel::paint (juce::Graphics& g)
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (ui::Colours::panel);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (ui::Colours::outline);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        g.setColour (ui::Colours::recess);
        g.fillRect (meterArea);
        const float db = juce::Decibels::gainToDecibels (meter, -48.0f);
        g.setColour (db > -1.0f ? ui::Colours::bad : db > -9.0f ? ui::Colours::warning : ui::Colours::good);
        g.fillRect (meterArea.toFloat().withWidth (static_cast<float> (meterArea.getWidth()) * juce::jlimit (0.0f, 1.0f, (db + 48.0f) / 48.0f)));
    }

    void DjComponent::MicPanel::resized()
    {
        auto r = getLocalBounds().reduced (6, 4);
        const auto put = [&r] (juce::Component& c, int w)
        {
            c.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, std::min (26, r.getHeight())));
            r.removeFromLeft (5);
        };
        put (onButton, 80);
        put (inputButton, 84);
        const auto knob = [&r] (juce::Slider& s, juce::Label& l)
        {
            auto cell = r.removeFromLeft (52);
            l.setBounds (cell.removeFromTop (11));
            s.setBounds (cell.withSizeKeepingCentre (cell.getHeight() + 4, cell.getHeight()));
        };
        knob (level, levelL);
        knob (low, lowL);
        knob (mid, midL);
        knob (high, highL);
        r.removeFromLeft (6);
        put (talkButton, 78);
        knob (talkover, talkoverL);
        r.removeFromLeft (8);
        meterArea = r.withSizeKeepingCentre (r.getWidth(), 8);
    }
}
