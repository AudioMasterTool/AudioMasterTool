#include "sync/LinkControl.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>

namespace amt::sync
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr const char* enabledKey = "link.enabled";
        constexpr const char* startStopKey = "link.startStop";
    }

    LinkControl::LinkControl (LinkSession& s, studio::StudioEngine& e, juce::PropertiesFile& p) : session (s), studio (e), settings (p)
    {
        session.setStartStopSync (settings.getBoolValue (startStopKey, false));
        if (settings.getBoolValue (enabledKey, false))
            setEnabled (true);
    }

    LinkControl::~LinkControl() { stopTimer(); }

    void LinkControl::setEnabled (bool on)
    {
        settings.setValue (enabledKey, on);
        if (on && studio.hasProject())
            session.setTempo (studio.getTempo());       // si ya hay una sesión, gana la suya
        session.setEnabled (on);
        peers = 0;
        lastSong = lastSession = 0.0;
        lastPlaying = studio.isPlaying();
        lastRemote = session.isSessionPlaying();
        lastText.clear();
        if (on)
            startTimerHz (10);
        else
            stopTimer();
        update();
        sendChangeMessage();
    }

    void LinkControl::setStartStopSync (bool on)
    {
        settings.setValue (startStopKey, on);
        session.setStartStopSync (on);
        lastRemote = session.isSessionPlaying();
        sendChangeMessage();
    }

    bool LinkControl::canAdopt (const studio::StudioEngine& st)
    {
        if (! st.hasProject() || st.isPlaying() || st.isRecording() || st.isExporting() || ! st.getTempoMap().isConstant())
            return false;
        for (int i = 0; i < st.getNumTracks(); ++i)
        {
            const auto& t = st.getTrack (i);
            if (! t.clips.empty() && (! t.isMidi() || t.isFrozen() || ! st.getMidiFollowsTempo()))
                return false;
        }
        return true;
    }

    bool LinkControl::hasOtherTempo() const
    {
        return isEnabled() && peers > 0 && studio.hasProject() && ! LinkSession::isSameTempo (lastSession, studio.getTempo()) && studio.getTempoMap().isConstant();
    }

    void LinkControl::useSongTempo()
    {
        if (studio.hasProject())
            session.setTempo (studio.getTempo());
        update();
    }

    void LinkControl::update()
    {
        if (! isEnabled())
            return;
        peers = session.getNumPeers();
        const double now = session.getTempo();
        if (studio.hasProject())
        {
            const bool sameProject = lastProject == studio.getProjectFolder();
            const double song = studio.getTempo();
            if (lastSong > 0.0 && sameProject && std::abs (song - lastSong) > 1.0e-6)
                session.setTempo (song);                                    // lo ha cambiado el usuario
            else if (! LinkSession::isSameTempo (now, song))
            {
                if (peers == 0 && ! studio.isPlaying())
                    session.setTempo (song);                                // solos, manda la canción
                else if (peers > 0 && canAdopt (studio) && now >= studio::TempoMap::minBpm && now <= studio::TempoMap::maxBpm)
                    studio.setTempo (std::round (now * 100.0) / 100.0);
            }
            lastSong = studio.getTempo();
            lastProject = studio.getProjectFolder();

            if (session.isStartStopSync())
            {
                const bool remote = session.isSessionPlaying(), playing = studio.isPlaying() || studio.isWaitingToPlay();
                if (remote != lastRemote && remote != playing)
                {
                    if (remote)
                        studio.play();
                    else if (! studio.isRecording())
                        studio.stop();
                }
                else if (playing != lastPlaying && playing != remote)
                    session.setSessionPlaying (playing);
                lastPlaying = studio.isPlaying() || studio.isWaitingToPlay();
                lastRemote = session.isSessionPlaying();
            }
        }
        lastSession = session.getTempo();
        if (const auto text = describe(); text != lastText)
        {
            lastText = text;
            sendChangeMessage();
        }
    }

    juce::String LinkControl::describe() const
    {
        if (! isEnabled())
            return u ("Apagado");
        if (peers == 0)
            return u ("Encendido: aún no hay nadie más en la red.");
        auto text = (peers == 1 ? u ("Con otro programa o aparato") : u ("Con otros: ") + juce::String (peers))
                  + u (". Tempo de la sesión: ") + juce::String (lastSession, 2).replaceCharacter ('.', ',') + " BPM.";
        if (studio.isWaitingToPlay())
            text << "\n" << u ("Esperando al principio del compás...");
        else if (hasOtherTempo() || session.getState() == LinkSession::State::otherTempo)
            text << "\n" << u ("La canción va a otro tempo.");
        else if (session.getState() == LinkSession::State::otherPhase)
            text << "\n" << u ("La canción ha saltado a otro tiempo del compás: párala y vuelve a reproducirla.");
        return text;
    }
}
