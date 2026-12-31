#pragma once

#include "studio/StudioEngine.h"
#include "sync/LinkSession.h"

#include <juce_data_structures/juce_data_structures.h>
#include <juce_events/juce_events.h>

#include <functional>

namespace amt::sync
{
    /**
        La parte de Ableton Link que decide: el tempo de la canción y el de la sesión, y arrancar y parar con los demás.
        Hilo de interfaz. Avisa (ChangeBroadcaster) cuando cambia algo que se enseña.

        El último que cambia el tempo manda, como en los demás programas. El de la sesión solo se le pone solo a una canción
        parada que no tenga audio ni cambios de tempo; a las demás hay que decirlo (adoptar puede estirar tomas).
    */
    class LinkControl final : public juce::ChangeBroadcaster,
                              private juce::Timer
    {
    public:
        LinkControl (LinkSession& session, studio::StudioEngine& studio, juce::PropertiesFile& settings);
        ~LinkControl() override;

        void setEnabled (bool on);
        bool isEnabled() const noexcept { return session.isEnabled(); }
        void setStartStopSync (bool on);
        bool isStartStopSync() const { return session.isStartStopSync(); }

        int    getNumPeers() const noexcept    { return peers; }
        double getSessionTempo() const noexcept { return lastSession; }
        /** La canción y la sesión van a tempos distintos (y hay alguien más en ella). */
        bool   hasOtherTempo() const;
        /** Qué pasa ahora, para el botón y su ayuda. */
        juce::String describe() const;

        /** La sesión pasa al tempo de la canción. */
        void useSongTempo();

        static bool canAdopt (const studio::StudioEngine& studio);
        void update();          // lo que hace el temporizador (las pruebas lo llaman a mano)

    private:
        void timerCallback() override { update(); }

        LinkSession& session;
        studio::StudioEngine& studio;
        juce::PropertiesFile& settings;
        int peers = 0;
        double lastSong = 0.0, lastSession = 0.0;
        juce::File lastProject;
        bool lastRemote = false, lastPlaying = false;
        juce::String lastText;
    };
}
