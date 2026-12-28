#include "modules/dj/DjModule.h"

// Florituras (freno, rebobinado, eco de salida, redoble, barrido y subida), mezcla automática y Auto DJ

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    using namespace djui;

    // =====================================================================================
    // Florituras
    // =====================================================================================
    juce::String DjComponent::moveName (Move m)
    {
        switch (m)
        {
            case Move::brake:    return u ("Freno");
            case Move::spinback: return u ("Rebobinar");
            case Move::echoOut:  return u ("Eco de salida");
            case Move::roll:     return u ("Redoble");
            case Move::sweep:    return u ("Barrido");
            case Move::buildUp:  return u ("Subida");
            case Move::none: case Move::count: break;
        }
        return {};
    }

    DjComponent::Move DjComponent::currentMove (int deck) const
    {
        return deckState (deck).move;
    }

    void DjComponent::setLoopAtBeat (int deck, double index, double beats, double offset)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.info->beats.size() < 2 || ! (beats > 0.0))
            return;
        const auto& b = st.info->beats;
        // El reproductor no hace bucles de menos de 50 ms (a tempos muy rápidos, 1/8 de pulso se queda en 1/4)
        while (beatTime (b, index + beats) - beatTime (b, index) < 0.05 && beats < 1.0)
        {
            const double grown = beats * 2.0;
            index = std::floor (index / grown) * grown;
            beats = grown;
        }
        const double a = beatTime (b, index), end = std::min (beatTime (b, index + beats), st.info->duration);
        if (end - a < 0.05)
            return;
        setLoopRange (deck, a, end, beats, index);
        dj.player (deck).seek (beatTime (b, index + std::fmod (std::max (0.0, offset), beats)));
    }

    bool DjComponent::startMove (int deck, Move m)
    {
        if (m == Move::none || m == Move::count)
            return false;
        auto& st = deckState (deck);
        auto& p = dj.player (deck);
        if (st.move == m)
        {
            cancelMove (deck);
            return true;
        }
        if (st.info == nullptr || st.loading)
            return false;
        if (st.move != Move::none)
            cancelMove (deck);
        if (! p.isPlaying() || st.scratching)
        {
            showMessage (u ("Las florituras se hacen con el plato sonando."));
            return false;
        }
        const double bpm = currentBpm (deck);
        const bool grid = bpm > 0.0 && st.info->beats.size() > 1;
        if ((m == Move::roll || m == Move::buildUp) && ! grid)
        {
            showMessage (u ("El redoble y la subida necesitan el tempo analizado de la canción."));
            return false;
        }
        st.previewing = false;                          // si se estaba oyendo con el CUE, sigue sonando
        st.move = m;
        st.moveT0 = nowMs();
        st.moveStepT = st.moveT0;
        st.moveGrid = grid;
        st.moveBpm = grid ? bpm : 120.0;
        st.moveBeat0 = grid ? beatPosition (deck) : 0.0;
        st.moveStep = 0;
        st.moveEnd = 0.0;
        st.savedFilter = mixer->channels[static_cast<size_t> (deck)].filter.getValue();
        switch (m)
        {
            case Move::brake:
                // Como un tocadiscos al que le cortan la corriente: se para en 2 pulsos (entre 0,5 y 2 s)
                p.vinylRamp (dj.getEffectiveTempo (deck), 0.0, juce::jlimit (0.5, 2.0, 2.0 * 60.0 / st.moveBpm));
                break;
            case Move::spinback:
                p.vinylRamp (-4.0, 0.0, 1.6);
                break;
            case Move::echoOut:
            {
                // Corta en el siguiente pulso; si acaba de pasar uno (menos de 1/16), ya
                dj.setPadFx (deck, dj::DjEngine::FxType::echo, true, 0.85, 0.75);
                const double frac = grid ? st.moveBeat0 - std::floor (st.moveBeat0) : 0.0;
                const double wait = (! grid || frac < 0.0625) ? 0.0 : 1.0 - frac;
                st.moveCutAt = st.moveT0 + wait * 60000.0 / st.moveBpm;
                break;
            }
            case Move::roll:
                break;
            case Move::sweep:
                // Hasta el final del compás que acaba al menos 8 pulsos después
                st.moveEnd = grid ? std::ceil ((st.moveBeat0 + 8.0) / 4.0) * 4.0 - st.moveBeat0 : 8.0;
                break;
            case Move::buildUp:
                // El golpe cae en el primer pulso de compás que esté al menos 12 pulsos después
                st.moveEnd = std::ceil ((st.moveBeat0 + 12.0) / 4.0) * 4.0 - st.moveBeat0;
                dj.setPadFx (deck, dj::DjEngine::FxType::echo, true, 0.0, 0.5);
                break;
            case Move::none: case Move::count: break;
        }
        ensureMoveClock();
        refreshDeck (deck);
        return true;
    }

    void DjComponent::cancelMove (int deck)
    {
        if (deckState (deck).move != Move::none)
            endMove (deck);
    }

    void DjComponent::endMove (int deck)
    {
        auto& st = deckState (deck);
        auto& p = dj.player (deck);
        const Move m = st.move;
        st.move = Move::none;
        const double now = nowMs();
        const double elapsed = (now - st.moveT0) / 1000.0 * st.moveBpm / 60.0;
        auto& filter = mixer->channels[static_cast<size_t> (deck)].filter;
        switch (m)
        {
            case Move::brake:
            case Move::spinback:
                p.vinylEnd();          // cancelada a medias: sigue desde donde está
                break;
            case Move::echoOut:
                dj.setPerformanceGain (deck, 1.0);
                dj.setPadFx (deck, dj::DjEngine::FxType::echo, false, 0.85, 0.75);      // la cola sigue sonando
                break;
            case Move::roll:
            case Move::buildUp:
                if (st.moveStep > 0 && st.info != nullptr)
                {
                    // Fuera el bucle y la canción sigue donde habría ido sin el redoble
                    clearLoop (deck);
                    p.seek (juce::jlimit (0.0, st.info->duration, beatTime (st.info->beats, st.moveBeat0 + elapsed)));
                }
                if (m == Move::buildUp)
                {
                    filter.setValue (st.savedFilter, juce::sendNotificationSync);
                    dj.setPadFx (deck, dj::DjEngine::FxType::echo, false, 0.5, 0.5);
                }
                break;
            case Move::sweep:
                filter.setValue (st.savedFilter, juce::sendNotificationSync);
                break;
            case Move::none: case Move::count: break;
        }
        st.moveStep = 0;
        refreshDeck (deck);
    }

    void DjComponent::tickMove (int deck, double now)
    {
        auto& st = deckState (deck);
        auto& p = dj.player (deck);
        if (st.info == nullptr)
        {
            st.move = Move::none;
            return;
        }
        const double elapsed = (now - st.moveT0) / 1000.0 * st.moveBpm / 60.0;    // pulsos desde el inicio
        auto& filter = mixer->channels[static_cast<size_t> (deck)].filter;

        // Redoble desde el pulso 'anchor': 2 pulsos a 1/2, 1 a 1/4 y 1 a 1/8. Devuelve true al terminar.
        auto roll = [&] (double anchor, double s)
        {
            const int step = s < 0.0 ? 0 : s < 2.0 ? 1 : s < 3.0 ? 2 : s < 4.0 ? 3 : 4;
            if (step == 4)
                return true;
            if (step != st.moveStep && step > 0)
            {
                const double size = step == 1 ? 0.5 : step == 2 ? 0.25 : 0.125;
                const double index = anchor + std::floor (s / size) * size;
                setLoopAtBeat (deck, index, size, anchor + s - index);
                st.moveStep = step;
                refreshDeck (deck);
            }
            return false;
        };

        switch (st.move)
        {
            case Move::brake:
            case Move::spinback:
                if (p.isVinylRampDone())
                {
                    st.move = Move::none;
                    p.pause();
                    p.vinylEnd();
                    refreshDeck (deck);
                }
                break;
            case Move::echoOut:
                if (st.moveStep == 0 && now >= st.moveCutAt)
                {
                    // Corte: el plato se calla y el eco deja de recibir; su cola sigue sonando
                    dj.setPerformanceGain (deck, 0.0);
                    dj.setPadFx (deck, dj::DjEngine::FxType::echo, false, 0.85, 0.75);
                    st.moveStep = 1;
                    st.moveStepT = now;
                }
                else if (st.moveStep == 1 && now - st.moveStepT > 40.0)
                {
                    p.pause();
                    endMove (deck);
                }
                break;
            case Move::roll:
            {
                // Desde el pulso más cercano: si se pulsa justo antes de un pulso, empieza en él
                const double anchor = std::floor (st.moveBeat0 + 0.5);
                if (roll (anchor, st.moveBeat0 + elapsed - anchor))
                    endMove (deck);
                break;
            }
            case Move::sweep:
            {
                const double x = elapsed / st.moveEnd;
                if (x >= 1.0)
                    endMove (deck);
                else
                    filter.setValue (lerp (st.savedFilter, 0.78, x * x), juce::sendNotificationSync);
                break;
            }
            case Move::buildUp:
            {
                const double length = st.moveEnd;
                if (elapsed >= length)
                {
                    endMove (deck);
                    break;
                }
                filter.setValue (lerp (st.savedFilter, 0.6, std::pow (elapsed / length, 1.5)), juce::sendNotificationSync);
                dj.setPadFx (deck, dj::DjEngine::FxType::echo, true, lerp (0.0, 0.5, (elapsed - length * 0.4) / std::max (1.0, length * 0.6 - 4.0)), 0.5);
                const double anchor = st.moveBeat0 + length - 4.0;       // pulso entero: 4 antes del golpe
                roll (anchor, st.moveBeat0 + elapsed - anchor);
                break;
            }
            case Move::none: case Move::count: break;
        }
    }

    void DjComponent::ensureMoveClock()
    {
        if (moveClock != nullptr && ! moveClock->isTimerRunning())
            moveClock->startTimer (10);
    }

    void DjComponent::tickMoves()
    {
        const double now = nowMs();
        bool busy = false;
        for (int d = 0; d < numDecks; ++d)
        {
            auto& st = deckState (d);
            if (st.move != Move::none)
            {
                tickMove (d, now);
                busy = true;
            }
            if (st.bendUntil > 0.0)
            {
                if (now > st.bendUntil)
                {
                    st.bendUntil = 0.0;
                    dj.setNudge (d, 1.0);
                }
                else
                    busy = true;
            }
        }
        tickAutoMix (now);
        if (autoMix->active || autoMix->gliding)
            busy = true;
        if (! busy)
            moveClock->stopTimer();
    }

    // =====================================================================================
    // Mezcla automática y Auto DJ
    // =====================================================================================
    juce::String DjComponent::mixStyleName (MixStyle s)
    {
        switch (s)
        {
            case MixStyle::bass16:   return u ("Graves (16)");
            case MixStyle::long32:   return u ("Larga (32)");
            case MixStyle::short8:   return u ("Corta (8)");
            case MixStyle::filter16: return u ("Filtro (16)");
            case MixStyle::echo:     return u ("Eco de salida");
            case MixStyle::cut:      return u ("Corte seco");
            case MixStyle::count:    break;
        }
        return {};
    }

    void DjComponent::setAutoMixStyle (MixStyle s)
    {
        mixStyle = static_cast<MixStyle> (juce::jlimit (0, static_cast<int> (MixStyle::count) - 1, static_cast<int> (s)));
        settings.setValue (Keys::mixStyle, static_cast<int> (mixStyle));
    }

    bool DjComponent::isAutoMixing() const noexcept
    {
        return autoMix != nullptr && autoMix->active;
    }

    double DjComponent::getAutoMixProgress() const noexcept
    {
        return autoMix != nullptr ? autoMix->progress : -1.0;
    }

    double DjComponent::sideGain (int deck) const
    {
        const auto cross = dj::DjEngine::crossfaderGains (mixer->crossfader.getValue(), settings.getBoolValue (Keys::sharp, false));
        const auto side = dj.getSide (deck);
        return side == dj::DjEngine::Side::left ? cross[0] : side == dj::DjEngine::Side::right ? cross[1] : 1.0;
    }

    double DjComponent::audibility (int deck) const
    {
        return dj.player (deck).isPlaying() ? mixer->channels[static_cast<size_t> (deck)].fader.getValue() * sideGain (deck) : 0.0;
    }

    bool DjComponent::matchTempo (int deck, int reference, bool quiet)
    {
        const auto& me = deckState (deck);
        const auto* them = reference >= 0 ? deckState (reference).info.get() : nullptr;
        if (me.info == nullptr || them == nullptr || me.info->bpm <= 0.0 || them->bpm <= 0.0)
        {
            if (! quiet)
                showMessage (u ("Para SYNC hacen falta dos canciones cargadas y con el tempo analizado."));
            return false;
        }
        // El tempo del otro plato (también al doble o a la mitad si queda más cerca del original)
        const double target = currentBpm (reference);
        double best = target / me.info->bpm;
        for (double factor : { 0.5, 2.0 })
        {
            const double candidate = target * factor / me.info->bpm;
            if (std::abs (std::log (candidate)) < std::abs (std::log (best)))
                best = candidate;
        }
        if (best < 0.5 || best > 2.0)
        {
            if (! quiet)
                showMessage (u ("Los tempos están demasiado lejos para igualarlos."));
            return false;
        }
        setPitch (deck, best);
        deckViews[static_cast<size_t> (deck)]->setPitchSlider (best);
        return true;
    }

    std::pair<int, int> DjComponent::autoMixDecks() const
    {
        // Del que más se oye al que se le está mezclando o, si no hay, a uno parado con canción: primero el de enfrente (A y B, C y D)
        int from = -1;
        for (int d = 0; d < visibleDecks; ++d)
            if (dj.player (d).isPlaying() && (from < 0 || audibility (d) > audibility (from) + 1e-6))
                from = d;
        if (from < 0)
            return { -1, -1 };
        std::vector<int> candidates { from ^ 1 };
        for (int d = 0; d < visibleDecks; ++d)
            if (d != from && d != (from ^ 1))
                candidates.push_back (d);
        for (const bool stopped : { false, true })
            for (const int d : candidates)
                if (d < visibleDecks && deckState (d).info != nullptr && ! deckState (d).loading && dj.player (d).isPlaying() != stopped)
                    return { from, d };
        return { from, from ^ 1 };
    }

    bool DjComponent::startAutoMix()
    {
        auto& am = *autoMix;
        if (am.active)
        {
            finishAutoMix();
            return true;
        }
        const auto [from, to] = autoMixDecks();
        if (from < 0)
        {
            showMessage (u ("Para mezclar tiene que estar sonando un plato."));
            return false;
        }
        const auto letterTo = deckLetter (to);
        auto& fs = deckState (from);
        auto& ts = deckState (to);
        if (ts.info == nullptr || ts.loading)
        {
            showMessage (u ("Carga una canción en el plato ") + letterTo + u (" para mezclar."));
            return false;
        }
        if (ts.info->analysing)
        {
            showMessage (u ("Espera a que termine el análisis del plato ") + letterTo + ".");
            return false;
        }
        for (int d = 0; d < numDecks; ++d)
        {
            if (deckState (d).scratching)
                platterTouch (d, false);
            cancelMove (d);
        }
        am.gliding = false;
        auto& fp = dj.player (from);
        auto& tp = dj.player (to);
        const bool toPlaying = tp.isPlaying();

        // Por pulsos si hay tempo y rejilla en los dos y los tempos están a menos de un 12 % (si no, suena forzado)
        bool synced = fs.info != nullptr && fs.info->bpm > 0.0 && ts.info->bpm > 0.0 && fs.info->beats.size() > 1 && ts.info->beats.size() > 1;
        if (synced)
        {
            const double target = currentBpm (from);
            double best = target / ts.info->bpm;
            for (double factor : { 0.5, 2.0 })
                if (std::abs (std::log (target * factor / ts.info->bpm)) < std::abs (std::log (best)))
                    best = target * factor / ts.info->bpm;
            synced = std::abs (std::log (best)) < std::log (1.12);
            if (synced)
            {
                // Mientras dura la mezcla, el que entra sigue enganchado al que sale: la fase no se escapa
                dj.setSync (from, false);
                synced = matchTempo (to, from, true);
                if (synced)
                {
                    manualMaster = false;
                    dj.setSyncMaster (from);
                    dj.setSync (to, true);
                }
            }
        }

        auto& ch = mixer->channels;
        const auto& fc = ch[static_cast<size_t> (from)];
        const auto& tc = ch[static_cast<size_t> (to)];
        const double kill = tc.low.getMinimum();
        am.from = from;
        am.to = to;
        am.style = mixStyle;
        am.synced = synced;
        am.progress = -1.0;
        am.crossStart = mixer->crossfader.getValue();
        const auto toSide = dj.getSide (to), fromSide = dj.getSide (from);
        am.useCross = toSide != dj::DjEngine::Side::thru && fromSide != toSide;
        am.crossEnd = ! am.useCross ? am.crossStart : toSide == dj::DjEngine::Side::right ? 1.0 : -1.0;
        am.fromFader = fc.fader.getValue();
        am.fromLow = fc.low.getValue();
        am.fromMid = fc.mid.getValue();
        am.fromHigh = fc.high.getValue();
        am.fromFilter = fc.filter.getValue();
        am.toFader = tc.fader.getValue() > 0.05 ? tc.fader.getValue() : 1.0;
        am.toLow = tc.low.getValue() < -20.0 ? 0.0 : tc.low.getValue();
        am.toFilter = std::abs (tc.filter.getValue()) > 0.5 ? 0.0 : tc.filter.getValue();
        am.toFaderStart = toPlaying ? tc.fader.getValue() : 0.0;
        am.toLowStart = toPlaying ? tc.low.getValue() : kill;
        am.toFilterStart = toPlaying ? tc.filter.getValue() : -0.75;
        am.echoStarted = false;

        const double now = nowMs();
        const double remainingSeconds = audioEnd (*fs.info) - fp.getPosition();
        if (synced)
        {
            // Empieza en el siguiente compás del que suena
            am.bpm = currentBpm (from);
            const double bOut = beatPosition (from);
            const double nextBar = std::ceil ((bOut + 0.05) / 4.0) * 4.0;
            const double wait = nextBar - bOut;
            am.t0 = now + wait * 60000.0 / am.bpm;
            const double style = am.style == MixStyle::long32 ? 32.0 : am.style == MixStyle::short8 ? 8.0
                               : (am.style == MixStyle::bass16 || am.style == MixStyle::filter16) ? 16.0 : 0.0;
            am.beats = style;
            // Si no queda tanta canción, la mezcla se acorta a los compases que queden (o se hace un corte)
            const double available = remainingSeconds * fs.info->bpm / 60.0 - wait;
            if (am.beats > 0.0 && available < am.beats + 1.0)
            {
                am.beats = std::floor ((available - 1.0) / 4.0) * 4.0;
                if (am.beats < 4.0)
                {
                    am.beats = 0.0;
                    am.style = MixStyle::cut;
                }
            }
            if (available < 0.5)
                am.t0 = now;
            if (! toPlaying)
            {
                // El que entra arranca ya, en silencio, para que su primer pulso de compás caiga en ese compás
                const auto& tb = ts.info->beats;
                double startIndex = 0.0;
                if (ts.cuePoint > 0.05)
                {
                    const int i = std::clamp (beatIndexAt (tb, ts.cuePoint), 0, static_cast<int> (tb.size()) - 2);
                    startIndex = i + (ts.cuePoint - tb[static_cast<size_t> (i)]) / (tb[static_cast<size_t> (i) + 1] - tb[static_cast<size_t> (i)]);
                }
                else
                {
                    const double first = audioStart (*ts.info) - 0.05;
                    int i = 0;
                    while (i < static_cast<int> (tb.size()) && (tb[static_cast<size_t> (i)] < first || i % 4 != 0))
                        ++i;
                    startIndex = i < static_cast<int> (tb.size()) ? i : 0.0;
                }
                // La espera va en pulsos del que suena; el que entra puede ir al doble o a la mitad
                const double toWait = currentBpm (from) > 0.0 ? wait * currentBpm (to) / currentBpm (from) : wait;
                double startAt = beatTime (tb, startIndex - toWait);
                for (int guard = 0; startAt < 0.0 && guard < 64; ++guard)
                {
                    startIndex += 4.0;
                    startAt = beatTime (tb, startIndex - toWait);
                }
                ch[static_cast<size_t> (to)].fader.setValue (0.0, juce::sendNotificationSync);
                clearLoop (to);
                tp.seek (juce::jlimit (0.0, ts.info->duration, startAt));
                tp.play();
                logTrack (to);
            }
        }
        else
        {
            am.bpm = 120.0;
            am.t0 = now;
            am.seconds = juce::jlimit (1.0, 8.0, remainingSeconds - 0.5);
            if (! toPlaying)
            {
                ch[static_cast<size_t> (to)].fader.setValue (0.0, juce::sendNotificationSync);
                clearLoop (to);
                tp.seek (ts.cuePoint > 0.05 ? ts.cuePoint : audioStart (*ts.info));
                tp.play();
                logTrack (to);
            }
        }
        if (am.style != MixStyle::echo && am.style != MixStyle::cut && ! toPlaying)
        {
            // Los estilos de graves y de filtro empiezan con el que entra sin graves o apagado
            if (am.style == MixStyle::filter16 && synced)
                ch[static_cast<size_t> (to)].filter.setValue (am.toFilterStart, juce::sendNotificationSync);
            else if (synced)
                ch[static_cast<size_t> (to)].low.setValue (am.toLowStart, juce::sendNotificationSync);
        }
        am.active = true;
        ensureMoveClock();
        showMessage (u ("Mezcla ") + deckLetter (from) + juce::String::fromUTF8 (" → ") + deckLetter (to) + u (": ")
                     + (synced ? mixStyleName (am.style) + u (" a ") + number (am.bpm, 1) + u (" BPM, en el siguiente compás")
                               : u ("fundido de ") + number (am.seconds, 0) + u (" s (sin tempo común)")));
        return true;
    }

    void DjComponent::tickAutoMix (double now)
    {
        auto& am = *autoMix;
        if (am.gliding)
        {
            if (! autoDj || am.active || deckState (am.glideDeck).info == nullptr)
                am.gliding = false;
            else
            {
                const double f = (now - am.glideT0) / 1000.0 / am.glideSeconds;
                const double pitch = lerp (am.glideFrom, 1.0, f);
                if (std::abs (pitch - deckState (am.glideDeck).pitch) > 0.0002 || f >= 1.0)
                {
                    setPitch (am.glideDeck, pitch);
                    deckViews[static_cast<size_t> (am.glideDeck)]->setPitchSlider (pitch);
                }
                if (f >= 1.0)
                    am.gliding = false;
            }
        }
        if (! am.active)
            return;
        auto& ch = mixer->channels;
        auto& fc = ch[static_cast<size_t> (am.from)];
        auto& tc = ch[static_cast<size_t> (am.to)];
        const auto send = juce::sendNotificationSync;
        const double beatMs = 60000.0 / am.bpm;

        // Eco de salida: el eco se sube un pulso antes del compás y corta justo en él
        if (am.style == MixStyle::echo && ! am.echoStarted && now >= am.t0 - beatMs)
        {
            am.echoStarted = true;
            if (startMove (am.from, Move::echoOut))
                deckState (am.from).moveCutAt = am.t0;
        }
        if (now < am.t0)
        {
            am.progress = -1.0;
            return;
        }
        // Si alguien ha parado el plato que entra, la mezcla se abandona donde está
        if (! dj.player (am.to).isPlaying())
        {
            am.active = false;
            am.progress = -1.0;
            return;
        }
        if (am.style == MixStyle::echo || am.style == MixStyle::cut)
        {
            finishAutoMix();
            return;
        }
        const double x = am.synced ? (now - am.t0) / beatMs / am.beats
                                   : (now - am.t0) / 1000.0 / am.seconds;
        am.progress = juce::jlimit (0.0, 1.0, x);

        if (! am.synced)
        {
            // Fundido por segundos: entra el otro, el crossfader cruza y el que sale baja al final
            tc.fader.setValue (lerp (am.toFaderStart, am.toFader, smoothstep (x / 0.3)), send);
            mixer->crossfader.setValue (lerp (am.crossStart, am.crossEnd, smoothstep (x)), send);
            fc.fader.setValue (lerp (am.fromFader, 0.0, smoothstep ((x - 0.7) / 0.3)), send);
        }
        else
        {
            // Crossfader: al centro durante el primer cuarto (si no lo estaba) y al lado del que entra en el último
            if (! am.useCross)
            {
                // Los dos canales al mismo lado (o directos): lo hacen los faders
            }
            else if (x < 0.5)
                mixer->crossfader.setValue (lerp (am.crossStart, 0.0, smoothstep (x / 0.25)), send);
            else
                mixer->crossfader.setValue (lerp (0.0, am.crossEnd, smoothstep ((x - 0.75) / 0.25)), send);
            tc.fader.setValue (lerp (am.toFaderStart, am.toFader, smoothstep (x / 0.25)), send);
            fc.fader.setValue (lerp (am.fromFader, 0.0, smoothstep ((x - 0.75) / 0.25)), send);
            if (am.style == MixStyle::filter16)
            {
                tc.filter.setValue (lerp (am.toFilterStart, am.toFilter, smoothstep (x / 0.6)), send);
                fc.filter.setValue (lerp (am.fromFilter, 0.8, smoothstep ((x - 0.3) / 0.6)), send);
            }
            else
            {
                // Cambio de graves a mitad de la mezcla (en un compás), en un pulso
                const double k = ((now - am.t0) / beatMs - am.beats * 0.5);
                fc.low.setValue (lerp (am.fromLow, fc.low.getMinimum(), k), send);
                tc.low.setValue (lerp (am.toLowStart, am.toLow, k), send);
                fc.high.setValue (lerp (am.fromHigh, am.fromHigh - 8.0, (x - 0.5) / 0.5), send);
            }
        }
        if (x >= 1.0)
            finishAutoMix();
    }

    void DjComponent::finishAutoMix()
    {
        auto& am = *autoMix;
        if (! am.active)
            return;
        am.active = false;
        am.progress = -1.0;
        auto& ch = mixer->channels;
        auto& fc = ch[static_cast<size_t> (am.from)];
        auto& tc = ch[static_cast<size_t> (am.to)];
        const auto send = juce::sendNotificationSync;
        auto& fs = deckState (am.from);
        // El que entra pasa a llevar el tempo que tenía
        if (dj.isSync (am.to))
            setSync (am.to, false);
        dj.setSyncMaster (am.to);

        // Suena el que entra, con sus mandos en su sitio
        mixer->crossfader.setValue (am.crossEnd, send);
        tc.fader.setValue (am.toFader, send);
        if (am.style != MixStyle::echo && am.style != MixStyle::cut)
        {
            tc.low.setValue (am.toLow, send);
            tc.filter.setValue (am.toFilter, send);
        }
        // El que sale se para (o lo para el eco) y sus mandos vuelven a como estaban
        if (fs.move == Move::echoOut)
            fs.moveCutAt = std::min (fs.moveCutAt, nowMs());
        else
        {
            cancelMove (am.from);
            dj.player (am.from).pause();
        }
        fc.fader.setValue (am.fromFader, send);
        fc.low.setValue (am.fromLow, send);
        fc.mid.setValue (am.fromMid, send);
        fc.high.setValue (am.fromHigh, send);
        fc.filter.setValue (am.fromFilter, send);

        // Auto DJ: el tempo vuelve poco a poco (32 pulsos) al original de la canción que suena
        if (autoDj && am.synced && std::abs (deckState (am.to).pitch - 1.0) > 0.002 && currentBpm (am.to) > 0.0)
        {
            am.gliding = true;
            am.glideDeck = am.to;
            am.glideFrom = deckState (am.to).pitch;
            am.glideT0 = nowMs();
            am.glideSeconds = 32.0 * 60.0 / currentBpm (am.to);
            ensureMoveClock();
        }
        for (int d = 0; d < numDecks; ++d)
            refreshDeck (d);
        showMessage (u ("Mezcla terminada: suena el plato ") + deckLetter (am.to) + ".");
    }

    void DjComponent::setAutoDj (bool on)
    {
        if (on == autoDj)
            return;
        autoDj = on;
        autoDjPlayed.clear();
        autoDjTried.clear();
        autoDjStart = false;
        if (! on)
        {
            autoMix->gliding = false;
            showMessage (u ("Auto DJ apagado."));
            return;
        }
        for (int d = 0; d < numDecks; ++d)
            if (const auto& info = deckState (d).info; info != nullptr && dj.player (d).isPlaying())
                autoDjPlayed.addIfNotAlreadyThere (info->file.getFullPathName());
        bool playing = false;
        for (int d = 0; d < visibleDecks; ++d)
            playing = playing || dj.player (d).isPlaying();
        if (! playing)
        {
            // No suena nada: arranca con lo que haya cargado o con la canción elegida de la lista
            int ready = -1;
            for (int d = 0; d < numDecks && ready < 0; ++d)
                if (deckState (d).info != nullptr && ! deckState (d).loading)
                    ready = d;
            if (ready >= 0)
                startDeckForAutoDj (ready);
            else if (loadNextForAutoDj (0))
                autoDjStart = true;
            else
            {
                autoDj = false;
                showMessage (u ("Auto DJ: no hay canciones en la lista."));
                return;
            }
        }
        showMessage (u ("Auto DJ en marcha: mezcla las canciones de la lista en orden con el estilo «") + mixStyleName (mixStyle) + u ("»."));
    }

    void DjComponent::startDeckForAutoDj (int deck)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.loading)
            return;
        if (const auto side = dj.getSide (deck); side != dj::DjEngine::Side::thru)
            mixer->crossfader.setValue (side == dj::DjEngine::Side::left ? -1.0 : 1.0, juce::sendNotificationSync);
        auto& fader = mixer->channels[static_cast<size_t> (deck)].fader;
        if (fader.getValue() < 0.05)
            fader.setValue (1.0, juce::sendNotificationSync);
        auto& p = dj.player (deck);
        if (p.getPosition() < 0.05 && st.cuePoint <= 0.05)
            p.seek (audioStart (*st.info));
        if (engine.getDeviceSampleRate() <= 0.0)
            showMessage (u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
        p.play();
        logTrack (deck);
        autoDjPlayed.addIfNotAlreadyThere (st.info->file.getFullPathName());
        refreshDeck (deck);
    }

    bool DjComponent::loadNextForAutoDj (int deck)
    {
        const auto& shown = libraryView->shown();
        if (shown.empty())
            return false;
        // La siguiente de la lista a la que suena (o a la elegida), sin repetir ni volver al principio
        const auto indexOf = [&shown] (const juce::String& path)
        {
            const auto it = std::find (shown.begin(), shown.end(), path);
            return it != shown.end() ? static_cast<int> (it - shown.begin()) : -1;
        };
        // Lo que esté en «Preparar» y no haya sonado va antes
        for (const auto& path : library.prepare)
            if (! autoDjPlayed.contains (path) && ! autoDjTried.contains (path) && juce::File (path).existsAsFile())
            {
                autoDjTried.add (path);
                return loadDeck (deck, juce::File (path)).isEmpty();
            }
        const auto selected = libraryView->selectedPath();
        const bool nothingPlayed = autoDjPlayed.isEmpty() && autoDjTried.isEmpty();
        int start = selected.isNotEmpty() ? indexOf (selected) - (nothingPlayed ? 1 : 0) : -1;
        for (int d = 0; d < numDecks; ++d)
            if (const auto& info = deckState (d).info; info != nullptr && dj.player (d).isPlaying())
                if (const int i = indexOf (info->file.getFullPathName()); i >= 0)
                    start = i;
        for (int row = std::max (-1, start) + 1; row < static_cast<int> (shown.size()); ++row)
        {
            const auto path = shown[static_cast<size_t> (row)];
            if (autoDjPlayed.contains (path) || autoDjTried.contains (path))
                continue;
            autoDjTried.add (path);
            libraryView->select (path);
            return loadDeck (deck, juce::File (path)).isEmpty();
        }
        return false;
    }

    void DjComponent::tickAutoDj()
    {
        if (! autoDj)
            return;
        auto ready = [this] (int d)
        {
            const auto& s = deckState (d);
            return s.info != nullptr && ! s.loading && ! s.info->analysing;
        };
        if (autoDjStart)
        {
            for (int d = 0; d < numDecks; ++d)
                if (deckState (d).info != nullptr && ! deckState (d).loading)
                {
                    autoDjStart = false;
                    startDeckForAutoDj (d);
                    return;
                }
            bool loading = false;
            for (int d = 0; d < visibleDecks; ++d)
                loading = loading || deckState (d).loading;
            if (! loading)
            {
                autoDjStart = false;              // no se pudo cargar
                autoDj = false;
            }
            return;
        }
        if (isAutoMixing())
            return;
        const int current = autoMixDecks().first;
        if (current < 0)
            return;                                   // parado a mano: espera
        const int other = current ^ 1;
        const auto& cs = deckState (current);
        if (cs.info == nullptr)
            return;
        autoDjPlayed.addIfNotAlreadyThere (cs.info->file.getFullPathName());
        const auto& os = deckState (other);
        // El plato libre, con la siguiente canción
        if (! os.loading && ! dj.player (other).isPlaying()
            && (os.info == nullptr || autoDjPlayed.contains (os.info->file.getFullPathName())))
        {
            if (! loadNextForAutoDj (other) && ! os.loading)
            {
                // No quedan canciones: suena la última hasta el final
                const double left = cs.info->duration - dj.player (current).getPosition();
                if (left < 1.0)
                {
                    autoDj = false;
                    showMessage (u ("Auto DJ: se ha terminado la lista."));
                }
            }
            return;
        }
        if (! ready (other) || dj.player (other).isPlaying())
            return;
        // ¿Toca mezclar? Con tiempo para esperar al compás, la mezcla y un compás de margen antes del final
        const double pos = dj.player (current).getPosition();
        const double end = audioEnd (*cs.info);
        double lead = 10.0;
        if (cs.info->bpm > 0.0)
        {
            const double beats = mixStyle == MixStyle::long32 ? 32.0 : mixStyle == MixStyle::short8 ? 8.0
                               : (mixStyle == MixStyle::bass16 || mixStyle == MixStyle::filter16) ? 16.0 : 0.0;
            lead = (beats + 8.0) * 60.0 / cs.info->bpm;
        }
        if (end - pos <= lead)
            startAutoMix();
    }
}
