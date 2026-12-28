#include "modules/dj/DjModule.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    using namespace djui;

    // =====================================================================================
    // Plato giratorio
    // =====================================================================================
    DjComponent::Platter::Platter (DjComponent& o, int d) : owner (o), deck (d)
    {
        ui::setHelp (*this, u ("Plato\nArrastra en círculo sobre el disco para hacer scratch (la canción sigue a la mano; parado, sirve para buscar). "
                               "Gira el borde para acelerar o frenar un poco y cuadrar los golpes. "
                               "El aro marca lo que lleva sonado y parpadea en rojo en los últimos 30 segundos."));
    }

    /** Se llama en cada fotograma de la pantalla: solo repinta si el disco se ha movido. */
    void DjComponent::Platter::frame()
    {
        const auto& st = *owner.state[static_cast<size_t> (deck)];
        const double pos = owner.dj.player (deck).getPosition();
        const bool blink = st.info != nullptr && st.info->duration - pos < 30.0 && owner.dj.player (deck).isPlaying()
                           && static_cast<int> (nowMs() / 500.0) % 2 == 0;
        if (std::abs (pos - lastPos) > 1e-4 || st.scratching != lastTouch || blink != lastBlink || st.info.get() != lastInfo)
        {
            lastPos = pos;
            lastTouch = st.scratching;
            lastBlink = blink;
            lastInfo = st.info.get();
            repaint();
        }
    }

    void DjComponent::Platter::paint (juce::Graphics& g)
    {
        const auto& st = *owner.state[static_cast<size_t> (deck)];
        const auto* t = st.info.get();
        const auto colour = deckColours[static_cast<size_t> (deck)];
        const auto c = getLocalBounds().toFloat().getCentre();
        const float radius = static_cast<float> (std::min (getWidth(), getHeight())) * 0.5f - 2.0f;
        if (radius < 20.0f)
            return;
        auto circle = [c] (float r) { return juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); };

        // Aro de progreso
        const float ringW = std::max (4.0f, radius * 0.075f);
        g.setColour (ui::Colours::recess);
        g.fillEllipse (circle (radius));
        const double pos = owner.dj.player (deck).getPosition();
        if (t != nullptr && t->duration > 0.0)
        {
            const float frac = static_cast<float> (juce::jlimit (0.0, 1.0, pos / t->duration));
            juce::Path arc;
            arc.addCentredArc (c.x, c.y, radius - ringW * 0.5f, radius - ringW * 0.5f, 0.0f, 0.0f, frac * juce::MathConstants<float>::twoPi, true);
            g.setColour (lastBlink ? ui::Colours::bad : colour.withAlpha (0.85f));
            g.strokePath (arc, juce::PathStrokeType (ringW * 0.7f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
            // Marcas del CUE y de las memorias en el aro
            auto tick = [&] (double seconds, juce::Colour col)
            {
                const float a = static_cast<float> (seconds / t->duration) * juce::MathConstants<float>::twoPi;
                const juce::Point<float> dir (std::sin (a), -std::cos (a));
                g.setColour (col);
                g.drawLine (juce::Line<float> (c + dir * (radius - ringW), c + dir * radius), 2.0f);
            };
            tick (st.cuePoint, ui::Colours::brassLight);
            for (int i = 0; i < dj::numHotCues; ++i)
                if (const auto& h = st.hot[static_cast<size_t> (i)]; h.isSet())
                    tick (h.at, hotCueColour (h, i));
        }

        // Disco con surcos y un brillo fijo
        const float disc = radius - ringW - 2.0f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2622), c.x - disc, c.y - disc, juce::Colour (0xff0c0b0a), c.x + disc, c.y + disc, false));
        g.fillEllipse (circle (disc));
        g.setColour (juce::Colours::white.withAlpha (0.045f));
        for (float k = 0.42f; k < 0.97f; k += 0.045f)
            g.drawEllipse (circle (disc * k), 1.0f);
        juce::Path sheen;
        sheen.addPieSegment (circle (disc * 0.96f), -2.4f, -0.9f, 0.4f);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillPath (sheen);
        g.setColour (st.scratching ? colour : ui::Colours::outline);
        g.drawEllipse (circle (disc), st.scratching ? 3.0f : 1.5f);

        // Etiqueta central y marca que gira con la canción
        const float label = disc * 0.38f;
        g.setColour (t != nullptr ? colour.darker (0.55f) : ui::Colours::panelRaised);
        g.fillEllipse (circle (label));
        g.setColour (colour.withAlpha (0.6f));
        g.drawEllipse (circle (label), 1.0f);
        const float angle = static_cast<float> (std::fmod (pos / secondsPerTurn, 1.0)) * juce::MathConstants<float>::twoPi;
        const juce::Point<float> dir (std::sin (angle), -std::cos (angle));
        g.setColour (t != nullptr ? juce::Colours::white.withAlpha (0.9f) : ui::Colours::textDim);
        g.drawLine (juce::Line<float> (c + dir * (label + 3.0f), c + dir * (disc * 0.93f)), std::max (2.0f, disc * 0.03f));
        g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre (c + dir * (label - 6.0f)));

        g.setColour (ui::Colours::text);
        g.setFont (ui::makeFont (std::max (11.0f, label * 0.55f), true));
        const auto letter = deckLetter (deck);
        const bool showBpm = label > 22.0f;
        g.drawText (letter, (showBpm ? circle (label).withTrimmedBottom (label * 0.98f) : circle (label)).toNearestInt(),
                    showBpm ? juce::Justification::centredBottom : juce::Justification::centred);
        if (showBpm)
        {
            const double bpm = owner.currentBpm (deck);
            g.setFont (ui::makeFont (std::max (9.0f, label * 0.26f)));
            g.setColour (ui::Colours::text.withAlpha (0.8f));
            g.drawText (bpm > 0.0 ? number (bpm, 1) : juce::String ("---"), circle (label).withTrimmedTop (label * 1.1f).toNearestInt(),
                        juce::Justification::centredTop);
        }
    }

    void DjComponent::Platter::mouseDown (const juce::MouseEvent& e)
    {
        mode = Mode::none;
        const auto& st = *owner.state[static_cast<size_t> (deck)];
        if (st.info == nullptr || st.loading || e.mods.isPopupMenu())
            return;
        const auto c = getLocalBounds().toFloat().getCentre();
        const float radius = static_cast<float> (std::min (getWidth(), getHeight())) * 0.5f - 2.0f;
        const float dist = e.position.getDistanceFrom (c);
        if (dist > radius)
            return;
        lastAngle = std::atan2 (e.position.y - c.y, e.position.x - c.x);
        lastMs = nowMs();
        if (dist < radius * 0.84f)
        {
            mode = Mode::scratch;
            owner.platterTouch (deck, true);
        }
        else
            mode = Mode::bend;
    }

    void DjComponent::Platter::mouseDrag (const juce::MouseEvent& e)
    {
        if (mode == Mode::none)
            return;
        const auto c = getLocalBounds().toFloat().getCentre();
        const float radius = static_cast<float> (std::min (getWidth(), getHeight())) * 0.5f;
        const double angle = std::atan2 (e.position.y - c.y, e.position.x - c.x);
        double delta = angle - lastAngle;
        if (delta > juce::MathConstants<double>::pi) delta -= juce::MathConstants<double>::twoPi;
        if (delta < -juce::MathConstants<double>::pi) delta += juce::MathConstants<double>::twoPi;
        lastAngle = angle;
        const double now = nowMs();
        const double dt = std::max (0.004, (now - lastMs) / 1000.0);
        lastMs = now;
        // Muy cerca del centro el ángulo salta con nada: no cuenta
        if (e.position.getDistanceFrom (c) < radius * 0.12f)
            return;
        const double turns = delta / juce::MathConstants<double>::twoPi;    // en pantalla, sentido horario = adelante
        if (mode == Mode::scratch)
            owner.platterScratch (deck, turns);
        else
            owner.platterBend (deck, turns / dt);
    }

    void DjComponent::Platter::mouseUp (const juce::MouseEvent&)
    {
        if (mode == Mode::scratch)
            owner.platterTouch (deck, false);
        else if (mode == Mode::bend)
            owner.platterBend (deck, 0.0);
        mode = Mode::none;
    }

    // =====================================================================================
    // Un plato: cabecera, canción entera, transporte, pads, bucles y tempo
    // =====================================================================================
    DjComponent::DeckView::DeckView (DjComponent& o, int d) : owner (o), deck (d)
    {
        struct Tool { DjButton* b; const char* text; const char* tip; std::function<void()> action; };
        const std::vector<Tool> tools = {
            { &menuButton, nullptr, "Cargar una canción, corregir el tempo y la rejilla, tono y más", [this] { owner.showDeckMenu (deck); } },
            { &playButton, nullptr, nullptr, [this] { owner.togglePlay (deck); } },
            { &cueButton, "CUE", nullptr, nullptr },
            { &syncButton, "SYNC", nullptr, [this] { owner.setSync (deck, ! owner.dj.isSync (deck)); } },
            { &masterButton, "MASTER", "Plato maestro: marca el tempo que siguen los platos con SYNC", [this] { owner.setTempoMaster (deck); } },
            { &keyButton, "KEY", "Bloqueo de tono: al cambiar el tempo, el tono no cambia", [this] { owner.setKeyLock (deck, ! owner.deckState (deck).keyLock); } },
            { &slipButton, "SLIP", "Deslizamiento: la canción sigue por detrás mientras haces un bucle, un scratch, una marcha atrás o saltas a una memoria; al soltar, vuelve a donde estaría",
              [this] { owner.setSlip (deck, ! owner.deckState (deck).slip); } },
            { &reverseButton, "REV", "Marcha atrás. Mantén Mayús (o el clic derecho) para la censura: suena al revés mientras aprietas y luego sigue donde habría ido", nullptr },
            { &loopInButton, nullptr, "Marca el inicio del bucle", [this] { owner.loopIn (deck); } },
            { &loopOutButton, nullptr, "Marca el final del bucle y lo repite", [this] { owner.loopOut (deck); } },
            { &reloopButton, nullptr, "Sale del bucle o vuelve al último", [this] { owner.reloop (deck); } },
            { &halveButton, "½", "Bucle a la mitad (desde el mismo inicio)", nullptr },
            { &loopButton, nullptr, "Bucle automático de estos pulsos desde el pulso actual. Con ½ y ×2 cambia el tamaño", nullptr },
            { &doubleButton, "×2", "Bucle al doble (desde el mismo inicio)", nullptr },
            { &jumpBackButton, nullptr, "Salta hacia atrás los pulsos del tamaño elegido, sin perder el compás", [this] { owner.beatJump (deck, -owner.deckState (deck).autoLoopBeats); } },
            { &jumpForwardButton, nullptr, "Salta hacia delante los pulsos del tamaño elegido, sin perder el compás", [this] { owner.beatJump (deck, owner.deckState (deck).autoLoopBeats); } },
            { &rangeButton, nullptr, "Alcance del fader de tempo", nullptr },
            { &moreModes, "...", "Más modos de los pads", [this] { showPadModeMenu(); } },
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
        playButton.setIcon (ui::Icon::play);
        reloopButton.setIcon (ui::Icon::loop);
        menuButton.setButtonText (juce::String::charToString (0x2261));
        menuButton.setFontHeight (16.0f);
        cueButton.setFontHeight (14.0f);
        jumpBackButton.setButtonText (juce::String::charToString (0x25c0));
        jumpForwardButton.setButtonText (juce::String::charToString (0x25b6));
        for (auto* b : { &jumpBackButton, &jumpForwardButton })
            b->setFontHeight (10.0f);
        cueButton.onPress = [this] (const juce::ModifierKeys& m) { if (! m.isPopupMenu()) { cueHeld = true; owner.cueDown (deck); } };
        cueButton.onRelease = [this] { if (std::exchange (cueHeld, false)) owner.cueUp (deck); };
        reverseButton.onPress = [this] (const juce::ModifierKeys& m)
        {
            const bool censor = m.isShiftDown() || m.isPopupMenu();
            owner.setReverse (deck, censor || ! owner.deckState (deck).reverse, censor);
        };
        reverseButton.onRelease = [this] { if (owner.deckState (deck).censoring) owner.setReverse (deck, false, true); };
        const auto resize = [this] (double factor)
        {
            auto& st = owner.deckState (deck);
            if (st.loopOn)
                owner.scaleLoop (deck, factor);
            else
                st.autoLoopBeats = juce::jlimit (minLoopBeats, maxLoopBeats, st.autoLoopBeats * factor);
            refresh();
        };
        halveButton.onClick = [resize] { resize (0.5); };
        doubleButton.onClick = [resize] { resize (2.0); };
        loopButton.onClick = [this]
        {
            auto& st = owner.deckState (deck);
            owner.setBeatLoop (deck, st.loopOn ? 0.0 : st.autoLoopBeats);
        };
        keyTexts.watch ([this] { updateTips(); });

        for (int m = 0; m < static_cast<int> (PadMode::count); ++m)
        {
            auto& b = modeTabs[static_cast<size_t> (m)];
            b.setButtonText (padModeName (static_cast<PadMode> (m)));
            b.setFontHeight (10.5f);
            b.onClick = [this, m] { owner.setPadMode (deck, static_cast<PadMode> (m)); };
            addAndMakeVisible (b);
        }
        moreModes.setFontHeight (10.5f);
        for (int i = 0; i < numPads; ++i)
        {
            auto& b = pads[static_cast<size_t> (i)];
            b.onPress = [this, i] (const juce::ModifierKeys& m) { owner.padDown (deck, i, m.isShiftDown() || m.isPopupMenu()); };
            b.onRelease = [this, i] { owner.padUp (deck, i); };
            addAndMakeVisible (b);
        }

        pitch.setSliderStyle (juce::Slider::LinearVertical);
        pitch.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        pitch.setWantsKeyboardFocus (false);
        pitch.setRange (-1.0, 1.0, 0.0);
        pitch.setDoubleClickReturnValue (true, 0.0);
        pitch.onValueChange = [this]
        {
            // El plato manda otra vez: si seguía a otro, deja de seguirlo (como en los reproductores de club)
            if (owner.dj.isSync (deck) && owner.dj.getSyncMaster() != deck)
                owner.setSync (deck, false);
            owner.setPitch (deck, 1.0 - pitch.getValue() * rangeValue());        // arriba = más lento
        };
        ui::setHelp (pitch, u ("Tempo\nArriba, más lento; abajo, más rápido (como en los platos). Doble clic: tempo original."));
        addAndMakeVisible (pitch);
        rangeButton.onClick = [this]
        {
            const int next = owner.settings.getIntValue (Keys::range, 1) % 3 + 1;
            owner.settings.setValue (Keys::range, next);
            for (auto& v : owner.deckViews)
                if (v != nullptr)
                {
                    v->setPitchSlider (owner.getPitch (v->deck));
                    v->refresh();
                }
        };
        for (auto* b : { &nudgeDown, &nudgeUp })
        {
            b->setTooltip (u ("Empujón: mantén pulsado para frenar o acelerar un poco y cuadrar los golpes a oído"));
            b->onRelease = [this] { owner.dj.setNudge (deck, 1.0); };
            addAndMakeVisible (*b);
        }
        nudgeDown.onPress = [this] (const juce::ModifierKeys&) { owner.dj.setNudge (deck, 0.96); };
        nudgeUp.onPress = [this] (const juce::ModifierKeys&) { owner.dj.setNudge (deck, 1.04); };
        addAndMakeVisible (platter);
        ui::setHelp (*this, u ("Plato\nEn la canción entera, haz clic para ir a ese punto. Los pads cambian de función con las pestañas de encima; "
                               "clic derecho (o Mayús) en un pad: su segunda función, como borrar una memoria."));
        vblank = std::make_unique<juce::VBlankAttachment> (this, [this] { if (platter.isVisible() && isVisible()) platter.frame(); });
    }

    void DjComponent::DeckView::updateTips()
    {
        const auto tip = [this] (juce::Button& b, const char* text, const char* command)
        {
            const std::string id = std::string (1, static_cast<char> ('a' + deck)) + "." + command;
            const auto key = keys::shortcuts().text ("dj", id);
            b.setTooltip (u (text) + (key.isNotEmpty() ? " (" + key + ")" : juce::String()));
        };
        tip (playButton, "Reproducir / pausa", "play");
        tip (cueButton, "Parado: marca aquí el punto CUE (o, si ya está en él, suena mientras lo mantienes). Sonando: vuelve al CUE y para", "cue");
        tip (syncButton, "SYNC: sigue el tempo y los pulsos del plato maestro hasta que lo apagues", "sync");
    }

    double DjComponent::DeckView::rangeValue() const
    {
        switch (owner.settings.getIntValue (Keys::range, 1))
        {
            case 2: return 0.16;
            case 3: return 0.5;
            default: return 0.08;
        }
    }

    void DjComponent::DeckView::setPitchSlider (double ratio)
    {
        pitch.setValue (juce::jlimit (-1.0, 1.0, -(ratio - 1.0) / rangeValue()), juce::dontSendNotification);
    }

    void DjComponent::DeckView::refresh()
    {
        const auto& st = owner.deckState (deck);
        const auto* t = st.info.get();
        auto& p = owner.dj.player (deck);
        const auto colour = deckColours[static_cast<size_t> (deck)];
        const bool ready = t != nullptr && ! st.loading;
        const bool grid = ready && t->bpm > 0.0 && t->beats.size() > 1;

        playButton.setIcon (p.isPlaying() ? ui::Icon::pause : ui::Icon::play);
        playButton.setLit (p.isPlaying(), ui::Colours::good);
        cueButton.setLit (ready && (st.previewing || (! p.isPlaying() && std::abs (p.getPosition() - st.cuePoint) < 0.02)), ui::Colours::warning);
        syncButton.setLit (owner.dj.isSync (deck), juce::Colour (0xff4f9fe0));
        masterButton.setLit (owner.dj.getSyncMaster() == deck, ui::Colours::warning);
        keyButton.setLit (st.keyLock, colour);
        slipButton.setLit (st.slip, p.isSlipping() && nowMs() * 0.001 - std::floor (nowMs() * 0.001) < 0.5 ? ui::Colours::brassLight : ui::Colours::bad);
        reverseButton.setLit (st.reverse, ui::Colours::bad);
        loopInButton.setLit (st.loopInMark >= 0.0 || st.loopOn, ui::Colours::good);
        loopOutButton.setLit (st.loopOn, ui::Colours::good);
        reloopButton.setLit (st.loopOn, ui::Colours::good);
        loopButton.setButtonText (st.loopOn ? (st.loopBeats > 0.0 ? beatsLabel (st.loopBeats) : juce::String ("~")) : beatsLabel (st.autoLoopBeats));
        loopButton.setLit (st.loopOn, ui::Colours::good);
        rangeButton.setButtonText (juce::String::fromUTF8 ("±") + juce::String (juce::roundToInt (rangeValue() * 100.0)));

        for (auto* b : std::initializer_list<juce::Component*> { &playButton, &cueButton, &nudgeDown, &nudgeUp, &slipButton, &reverseButton, &loopInButton, &masterButton })
            b->setEnabled (ready);
        loopOutButton.setEnabled (ready && (st.loopInMark >= 0.0 || st.loopOn));
        reloopButton.setEnabled (ready && (st.loopOn || st.lastLoopB > st.lastLoopA));
        for (auto* b : std::initializer_list<juce::Component*> { &loopButton, &jumpBackButton, &jumpForwardButton, &syncButton })
            b->setEnabled (grid);
        reverseButton.setEnabled (ready && p.isPlaying());

        for (int m = 0; m < static_cast<int> (PadMode::count); ++m)
            modeTabs[static_cast<size_t> (m)].setLit (static_cast<int> (st.padMode) == m, colour);
        const bool hidden = ! modeTabs[static_cast<size_t> (st.padMode)].isVisible();
        moreModes.setButtonText (hidden ? padModeName (st.padMode) : juce::String ("..."));
        moreModes.setLit (hidden, colour);
        if (helpFor != static_cast<int> (st.padMode))
        {
            helpFor = static_cast<int> (st.padMode);
            for (int i = 0; i < numPads; ++i)
                pads[static_cast<size_t> (i)].setTooltip (padHelp (st.padMode, i));
        }
        for (int i = 0; i < numPads; ++i)
        {
            const auto look = owner.padLook (deck, i);
            auto& b = pads[static_cast<size_t> (i)];
            if (b.getButtonText() != look.text)
                b.setButtonText (look.text);
            b.setDetail (look.detail);
            b.setTint (look.lit ? juce::Colour() : look.colour);
            b.setLit (look.lit, look.colour);
            b.setEnabled (look.enabled);
        }
        // El tempo de un plato sincronizado lo lleva el maestro
        if (owner.dj.isSync (deck) && ! pitch.isMouseButtonDown())
            setPitchSlider (st.pitch);
        repaint (header);
        repaint (overview);
    }

    void DjComponent::DeckView::paint (juce::Graphics& g)
    {
        const auto& st = owner.deckState (deck);
        const auto* t = st.info.get();
        auto& p = owner.dj.player (deck);
        const auto colour = deckColours[static_cast<size_t> (deck)];
        g.setColour (ui::Colours::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
        g.setColour (dropping ? colour : ui::Colours::outline);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 5.0f, dropping ? 2.0f : 1.0f);

        // Cabecera: letra, título y artista; a la derecha tempo y tiempo
        auto r = header;
        auto badge = r.removeFromLeft (26).withSizeKeepingCentre (24, std::min (30, r.getHeight()));
        g.setColour (colour);
        g.fillRoundedRectangle (badge.toFloat(), 4.0f);
        g.setColour (ui::Colours::textOnBrass);
        g.setFont (ui::makeFont (18.0f, true));
        g.drawText (deckLetter (deck), badge, juce::Justification::centred);
        r.removeFromLeft (6);

        const double pos = p.getPosition(), bpm = owner.currentBpm (deck);
        auto tempo = r.removeFromRight (74);
        g.setColour (ui::Colours::text);
        g.setFont (ui::displayFont (20.0f));
        g.drawText (bpm > 0.0 ? number (bpm, 2) : juce::String ("---"), tempo.removeFromTop (r.getHeight() * 58 / 100), juce::Justification::centredRight);
        g.setFont (ui::makeFont (11.0f));
        g.setColour (ui::Colours::textDim);
        g.drawText ((st.pitch >= 1.0 ? "+" : "") + number ((st.pitch - 1.0) * 100.0, 2) + " %", tempo, juce::Justification::centredRight);
        auto times = r.removeFromRight (r.getWidth() > 230 ? 78 : 62);
        if (t != nullptr)
        {
            const double left = t->duration - pos;
            g.setFont (ui::displayFont (16.0f));
            g.setColour (left < 30.0 && p.isPlaying() ? ui::Colours::bad : ui::Colours::amber);
            g.drawText (clock (-left), times.removeFromTop (r.getHeight() * 58 / 100), juce::Justification::centredRight);
            g.setFont (ui::makeFont (11.0f));
            g.setColour (ui::Colours::textDim);
            g.drawText (clock (pos), times, juce::Justification::centredRight);
        }
        // Tonalidad (en verde si encaja con el plato con el que se compara) y pulso del compás
        auto keyArea = r.removeFromRight (r.getWidth() > 170 ? 54 : 40);
        const auto key = owner.currentCamelot (deck);
        const int reference = owner.referenceFor (deck);
        const bool fits = reference >= 0 && dj::camelotCompatible (key, owner.currentCamelot (reference));
        g.setFont (ui::makeFont (15.0f, true));
        g.setColour (fits ? ui::Colours::good : ui::Colours::text);
        auto keyTop = keyArea.removeFromTop (r.getHeight() * 58 / 100);
        g.drawText (key.isNotEmpty() ? key + (st.keyShift != 0 ? (st.keyShift > 0 ? "+" : "") + juce::String (st.keyShift) : juce::String()) : juce::String (t != nullptr ? "--" : ""),
                    keyTop, juce::Justification::centredRight);
        if (t != nullptr && t->beats.size() > 1)
        {
            const int beat = ((beatIndexAt (t->beats, pos) % 4) + 4) % 4;
            auto row = keyArea.withSizeKeepingCentre (36, 7).withRightX (keyArea.getRight());
            for (int i = 0; i < 4; ++i)
            {
                g.setColour (i == beat ? (i == 0 ? ui::Colours::bad : colour) : ui::Colours::recess);
                g.fillRect (row.removeFromLeft (8));
                row.removeFromLeft (1);
            }
        }
        r.removeFromRight (4);
        g.setColour (ui::Colours::text);
        g.setFont (ui::makeFont (14.0f, true));
        const auto title = st.loading ? u ("Cargando...") : t != nullptr ? t->name : u ("Arrastra una canción aquí");
        g.drawText (title, r.removeFromTop (r.getHeight() / 2 + 1), juce::Justification::centredLeft, true);
        g.setColour (ui::Colours::textDim);
        g.setFont (ui::makeFont (12.0f));
        juce::String second = t == nullptr ? juce::String() : t->analysing ? u ("Analizando...") : t->artist;
        if (st.stemsProgress != nullptr)
            second = u ("Separando pistas: ") + juce::String (juce::roundToInt (st.stemsProgress->load() * 100.0)) + " %";
        g.drawText (second, r, juce::Justification::centredLeft, true);
        paintOverview (g);

        // Desfase con el plato de referencia: el punto en el centro es «cuadrado»
        if (reference >= 0 && t != nullptr)
        {
            const double a = owner.dj.getBeat (deck), b = owner.dj.getBeat (reference);
            if (a >= 0.0 && b >= 0.0 && p.isPlaying() && owner.dj.player (reference).isPlaying())
            {
                const double own = owner.currentBpm (deck), other = owner.currentBpm (reference);
                const double ratio = own > 0.0 && other > 0.0 ? std::exp2 (std::round (std::log2 (own / other))) : 1.0;
                double d = ratio > 1.5 ? a / 2.0 - b : ratio < 0.7 ? a - b / 2.0 : a - b;
                d -= std::round (d);
                auto bar = juce::Rectangle<float> (static_cast<float> (header.getX() + 32), static_cast<float> (header.getBottom() - 2),
                                                   std::max (30.0f, static_cast<float> (r.getWidth())), 3.0f);
                g.setColour (ui::Colours::recess);
                g.fillRect (bar);
                g.setColour (std::abs (d) < 0.04 ? ui::Colours::good : ui::Colours::warning);
                g.fillRect (bar.withWidth (8.0f).withCentre ({ bar.getCentreX() + static_cast<float> (d) * bar.getWidth(), bar.getCentreY() }).getIntersection (bar));
            }
        }
    }

    void DjComponent::DeckView::paintOverview (juce::Graphics& g)
    {
        const auto& st = owner.deckState (deck);
        const auto* t = st.info.get();
        const auto r = overview.toFloat();
        if (t == nullptr || t->duration <= 0.0 || t->wave.columns.empty())
        {
            g.setColour (ui::Colours::recess);
            g.fillRect (r);
            return;
        }
        // La onda entera no cambia: se dibuja una vez y se oscurece lo que ya ha sonado
        const int style = owner.settings.getIntValue (Keys::waveStyle, 0);
        if (overviewFor != t || overviewStyle != style || overviewImage.getWidth() != overview.getWidth() || overviewImage.getHeight() != overview.getHeight())
        {
            overviewFor = t;
            overviewStyle = style;
            overviewImage = juce::Image (juce::Image::ARGB, std::max (1, overview.getWidth()), std::max (1, overview.getHeight()), false, juce::SoftwareImageType());
            drawBandWave (overviewImage, t->wave, 0.0, t->duration, style, -1.0);
        }
        g.drawImageAt (overviewImage, overview.getX(), overview.getY());
        const double pos = owner.dj.player (deck).getPosition();
        const auto xOf = [&] (double seconds) { return r.getX() + static_cast<float> (juce::jlimit (0.0, 1.0, seconds / t->duration)) * r.getWidth(); };
        g.setColour (ui::Colours::recess.withAlpha (0.6f));
        g.fillRect (r.withRight (xOf (pos)));
        if (st.loopOn)
        {
            g.setColour (ui::Colours::good.withAlpha (0.4f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (st.loopA), r.getY(), std::max (xOf (st.loopA) + 2.0f, xOf (st.loopB)), r.getBottom()));
        }
        for (const auto& l : st.loops)
            if (l.isSet())
            {
                g.setColour (ui::Colours::good.withAlpha (0.8f));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (l.a), r.getBottom() - 3.0f, std::max (xOf (l.a) + 2.0f, xOf (l.b)), r.getBottom()));
            }
        juce::Path cue;
        const float cx = xOf (st.cuePoint);
        cue.addTriangle (cx - 4.0f, r.getBottom(), cx + 4.0f, r.getBottom(), cx, r.getBottom() - 6.0f);
        g.setColour (ui::Colours::brassLight);
        g.fillPath (cue);
        for (int i = 0; i < dj::numHotCues; ++i)
            if (const auto& h = st.hot[static_cast<size_t> (i)]; h.isSet())
            {
                g.setColour (hotCueColour (h, i));
                g.fillRect (xOf (h.at) - 0.5f, r.getY(), 1.5f, r.getHeight());
                g.fillRect (xOf (h.at) - 0.5f, r.getY(), 5.0f, 5.0f);
            }
        // Posición de la canción que sigue por detrás (deslizamiento)
        if (owner.dj.player (deck).isSlipping())
        {
            g.setColour (ui::Colours::bad);
            g.fillRect (xOf (owner.dj.player (deck).getSlipPosition()) - 1.0f, r.getY(), 2.0f, r.getHeight());
        }
        g.setColour (juce::Colours::white);
        g.fillRect (xOf (pos) - 1.0f, r.getY(), 2.0f, r.getHeight());
    }

    void DjComponent::DeckView::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
            owner.showDeckMenu (deck);
        else
            seekFrom (e);
    }
    void DjComponent::DeckView::mouseDrag (const juce::MouseEvent& e) { if (! e.mods.isPopupMenu()) seekFrom (e); }

    void DjComponent::DeckView::seekFrom (const juce::MouseEvent& e)
    {
        const auto* t = owner.deckState (deck).info.get();
        if (t == nullptr || owner.deckState (deck).loading || ! overview.contains (e.getMouseDownPosition()))
            return;
        const double f = juce::jlimit (0.0, 1.0, static_cast<double> (e.position.x - static_cast<float> (overview.getX())) / std::max (1, overview.getWidth()));
        owner.dj.player (deck).seek (f * t->duration);
        repaint();
    }

    void DjComponent::DeckView::itemDropped (const SourceDetails& d)
    {
        dropping = false;
        repaint();
        const auto paths = juce::StringArray::fromLines (d.description.toString().substring (3));
        if (! paths.isEmpty() && juce::File::isAbsolutePath (paths[0]))
            owner.loadDeck (deck, juce::File (paths[0]));
    }

    void DjComponent::DeckView::showPadModeMenu()
    {
        juce::PopupMenu m;
        for (int i = 0; i < static_cast<int> (PadMode::count); ++i)
            m.addItem (i + 1, padModeName (static_cast<PadMode> (i)), true, static_cast<int> (owner.getPadMode (deck)) == i);
        juce::Component::SafePointer<DeckView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&moreModes), [safe] (int r)
        {
            if (safe != nullptr && r > 0)
                safe->owner.setPadMode (safe->deck, static_cast<PadMode> (r - 1));
        });
    }

    void DjComponent::DeckView::layoutTabs (juce::Rectangle<int> area, int lines)
    {
        // Las que quepan; el resto, en el menú del último hueco
        constexpr int count = static_cast<int> (PadMode::count), gap = 2;
        const int perLine = juce::jlimit (1, count, (area.getWidth() + gap) / (60 + gap));
        const bool all = perLine * lines >= count;
        const int columns = all ? (count + lines - 1) / lines : perLine;
        const int tabs = all ? count : perLine * lines - 1;
        const int w = (area.getWidth() - (columns - 1) * gap) / columns, h = (area.getHeight() - (lines - 1) * gap) / lines;
        const auto cell = [&] (int i)
        {
            const int column = i % columns, line = i / columns;
            const int x = area.getX() + column * (w + gap);
            return juce::Rectangle<int> (x, area.getY() + line * (h + gap), column == columns - 1 ? area.getRight() - x : w, h);
        };
        for (int i = 0; i < count; ++i)
        {
            auto& b = modeTabs[static_cast<size_t> (i)];
            b.setVisible (i < tabs);
            if (i < tabs)
                b.setBounds (cell (i));
        }
        moreModes.setVisible (! all);
        if (! all)
            moreModes.setBounds (cell (tabs));
    }

    void DjComponent::DeckView::resized()
    {
        auto r = getLocalBounds().reduced (6, 5);
        const bool small = r.getHeight() < 230;
        header = r.removeFromTop (small ? 32 : 38);
        r.removeFromTop (3);
        overview = r.removeFromTop (small ? 24 : 34);
        r.removeFromTop (4);

        // Fader de tempo a la derecha, con su alcance y los empujones
        auto tempo = r.removeFromRight (r.getWidth() < 380 ? 40 : 48);
        r.removeFromRight (5);
        if (! small)
        {
            // Como en los reproductores de club: SYNC y MASTER, junto al tempo
            syncButton.setBounds (tempo.removeFromTop (24));
            tempo.removeFromTop (2);
            masterButton.setBounds (tempo.removeFromTop (24));
            tempo.removeFromTop (4);
        }
        rangeButton.setBounds (tempo.removeFromTop (18));
        // Con el plato muy bajo, el recorrido del fader va antes que los empujones (que también están en el plato y en el teclado)
        const bool showNudge = tempo.getHeight() >= 90;
        nudgeDown.setVisible (showNudge);
        nudgeUp.setVisible (showNudge);
        if (showNudge)
        {
            auto nudges = tempo.removeFromBottom (20);
            nudgeDown.setBounds (nudges.removeFromLeft (nudges.getWidth() / 2 - 1));
            nudges.removeFromLeft (2);
            nudgeUp.setBounds (nudges);
        }
        pitch.setBounds (tempo.reduced (0, 2));

        // A la izquierda, el transporte; con sitio, el plato giratorio encima
        const int platterSize = std::min (r.getHeight() - 74, r.getWidth() * 36 / 100);
        const bool showPlatter = platterSize >= 100;
        platter.setVisible (showPlatter);
        auto left = r.removeFromLeft (showPlatter ? platterSize : 52);
        r.removeFromLeft (6);
        if (showPlatter)
        {
            platter.setBounds (left.removeFromTop (platterSize));
            left.removeFromTop (4);
            auto top = left.removeFromTop ((left.getHeight() - 3) * 60 / 100);
            left.removeFromTop (3);
            cueButton.setBounds (top.removeFromLeft (top.getWidth() / 2 - 2));
            top.removeFromLeft (3);
            playButton.setBounds (top);
            const std::array<juce::Component*, 4> row { &keyButton, &slipButton, &reverseButton, &menuButton };
            const int w = (left.getWidth() - 3 * 2) / 4;
            for (auto* c : row)
            {
                c->setBounds (c == row.back() ? left : left.removeFromLeft (w));
                left.removeFromLeft (2);
            }
        }
        else
        {
            auto bottom = left.removeFromBottom (18);
            menuButton.setBounds (bottom);
            left.removeFromBottom (3);
            const int h = (left.getHeight() - 3) / 2;
            cueButton.setBounds (left.removeFromTop (h));
            left.removeFromTop (3);
            playButton.setBounds (left);
        }

        // Pestañas de los pads con SYNC y MASTER; pads; y la fila de bucles y saltos
        const int tabRows = r.getHeight() >= 150 && r.getWidth() < 11 * 64 ? 2 : 1;
        auto tabs = r.removeFromTop (tabRows * (small ? 18 : 20) + (tabRows - 1) * 2);
        if (small)
        {
            auto sync = tabs.removeFromRight (92);
            masterButton.setBounds (sync.removeFromRight (47));
            sync.removeFromRight (2);
            syncButton.setBounds (sync);
            tabs.removeFromRight (4);
        }
        for (auto* b : { &masterButton, &syncButton })
            b->setFontHeight (10.5f);
        layoutTabs (tabs, tabRows);
        r.removeFromTop (3);
        auto loops = r.removeFromBottom (small ? 20 : 26);
        // Sin plato, KEY, SLIP y REV van en su propia fila o, si el plato es bajo, con los bucles; en uno muy
        // estrecho se quedan en el menú
        const bool showExtra = showPlatter || ! small || loops.getWidth() >= 260;
        for (auto* b : { &keyButton, &slipButton, &reverseButton })
            b->setVisible (showExtra);
        if (! showPlatter && showExtra)
        {
            juce::Rectangle<int> extra;
            if (small)
            {
                extra = loops.removeFromRight (loops.getWidth() * 30 / 100);
                loops.removeFromRight (3);
            }
            else
            {
                r.removeFromBottom (3);
                extra = r.removeFromBottom (20);
            }
            const int w = (extra.getWidth() - 4) / 3;
            keyButton.setBounds (extra.removeFromLeft (w));
            extra.removeFromLeft (2);
            slipButton.setBounds (extra.removeFromLeft (w));
            extra.removeFromLeft (2);
            reverseButton.setBounds (extra);
        }
        for (auto* b : { &keyButton, &slipButton, &reverseButton, &loopInButton, &loopOutButton })
            b->setFontHeight (10.5f);
        r.removeFromBottom (3);
        const std::array<juce::Component*, 8> loopRow { &loopInButton, &loopOutButton, &reloopButton, &halveButton, &loopButton, &doubleButton, &jumpBackButton, &jumpForwardButton };
        const int lw = (loops.getWidth() - 7 * 2) / 8;
        for (auto* c : loopRow)
        {
            c->setBounds (c == loopRow.back() ? loops : loops.removeFromLeft (lw));
            loops.removeFromLeft (2);
        }
        const int ph = (r.getHeight() - 3) / 2;
        for (int row = 0; row < 2; ++row)
        {
            auto line = row == 0 ? r.removeFromTop (ph) : r;
            const int pw = (line.getWidth() - 3 * 3) / 4;
            for (int i = 0; i < 4; ++i)
            {
                pads[static_cast<size_t> (row * 4 + i)].setBounds (i == 3 ? line : line.removeFromLeft (pw));
                line.removeFromLeft (3);
            }
            if (row == 0)
                r.removeFromTop (3);
        }
    }
}
