// Ableton Link: una sesión de verdad entre dos programas de mentira en este mismo ordenador.
#include "TestFramework.h"
#include "sync/LinkControl.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <functional>
#include <iostream>

using amt::sync::LinkSession;

namespace
{
    constexpr double rate = 48000.0;
    double now() { return juce::Time::getMillisecondCounterHiRes(); }

    bool waitFor (const std::function<bool()>& done, int ms)
    {
        for (const double end = now() + ms; now() < end;)
        {
            if (done())
                return true;
            juce::Thread::sleep (20);
        }
        return done();
    }
}

TEST_CASE ("Link: solo, la canción arranca al momento y la sesión se pone con ella")
{
    LinkSession a;
    a.setEnabled (true);
    if (a.getNumPeers() > 0)
        return;                             // hay otro programa con Link en esta red
    const double t = now();
    CHECK (a.samplesToStart (5.0, 97.0, 4, t + 10.0, now(), rate) == 0);
    CHECK (waitFor ([&] { return std::abs (a.getTempo() - 97.0) < 0.001; }, 1000));         // lo del hilo de audio tarda unos milisegundos en llegar
    // Diez segundos de canción, bloque a bloque, con una tarjeta que va un poco más deprisa que el ordenador
    double beat = 5.0, clock = t;
    for (int i = 0; i < 1000; ++i)
    {
        a.follow (beat, 97.0, 4, clock + 10.0, now(), 0.01);
        beat += 0.01 * 97.0 / 60.0;
        clock += 10.0 * (1.0 - 50.0e-6);
    }
    CHECK (a.getState() == LinkSession::State::together);
    CHECK (std::abs (a.getErrorMs()) < 1.0);
    CHECK (a.getTempo() != 97.0 && LinkSession::isSameTempo (a.getTempo(), 97.0));
    CHECK (LinkSession::isSameTempo (300.0, 300.06) && ! LinkSession::isSameTempo (120.0, 120.1));
    a.setEnabled (false);
    CHECK (a.getState() == LinkSession::State::idle);
}

TEST_CASE ("Link: con otro, comparten tempo y la canción espera a su compás")
{
    LinkSession a, b;
    a.setTempo (110.0);
    a.setEnabled (true);
    juce::Thread::sleep (100);
    b.setEnabled (true);
    if (! waitFor ([&] { return a.getNumPeers() > 0 && b.getNumPeers() > 0; }, 8000))
    {
        std::cout << "link: aqui no se ven dos programas entre si (red sin multidifusion); no se comprueba\n";
        return;
    }
    if (a.getNumPeers() > 1)
        return;                             // hay alguien más en esta red: cualquiera puede cambiar el tempo
    CHECK (waitFor ([&] { return std::abs (a.getTempo() - b.getTempo()) < 0.001; }, 3000));
    b.setTempo (128.0);
    CHECK (waitFor ([&] { return std::abs (a.getTempo() - 128.0) < 0.001; }, 3000));

    // 'a' arranca en el primer tiempo; 'b', cuando toque según él. Los dos van al mismo sitio del compás
    juce::Thread::sleep (200);
    const double t = now();
    const int waitA = a.samplesToStart (0.0, 128.0, 4, t, now(), rate), waitB = b.samplesToStart (8.0, 128.0, 4, t, now(), rate);
    const int bar = static_cast<int> (4 * 60.0 / 128.0 * rate);
    CHECK (waitA >= 0 && waitA < bar);
    const int apart = std::abs (waitA - waitB);
    CHECK (std::min (apart, bar - apart) < 150);                 // 3 ms
    // Tras esperar esas muestras, ya
    const double later = t + waitA * 1000.0 / rate;
    CHECK (a.samplesToStart (0.0, 128.0, 4, later, now(), rate) < 5 || a.samplesToStart (0.0, 128.0, 4, later, now(), rate) > bar - 5);

    a.follow (0.0, 128.0, 4, later, now(), 0.01);
    CHECK (a.getState() == LinkSession::State::together && std::abs (a.getErrorMs()) < 2.0);
    a.follow (1.5, 128.0, 4, later, now(), 0.01);
    CHECK (a.getState() == LinkSession::State::otherPhase);
    a.idle();
    a.follow (0.0, 100.0, 4, later, now(), 0.01);
    CHECK (a.getState() == LinkSession::State::otherTempo);
    CHECK (std::abs (b.getTempo() - 128.0) < 0.05);              // no le cambia el tempo a los demás

    a.setStartStopSync (true);
    b.setStartStopSync (true);
    b.setSessionPlaying (true);
    CHECK (waitFor ([&] { return a.isSessionPlaying(); }, 3000));
}

TEST_CASE ("Link: la canción y la sesión se ponen de acuerdo en el tempo, y arrancan y paran juntas")
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-pruebas-link").getNonexistentSibling();
    LinkSession mine, other;
    amt::studio::StudioEngine st;
    st.prepare (rate, 256, 0, 0);
    CHECK (st.newProject (folder).isEmpty());
    st.setTempo (111.0);
    juce::PropertiesFile::Options options;
    options.millisecondsBeforeSaving = -1;
    juce::PropertiesFile settings (folder.getChildFile ("ajustes.xml"), options);
    {
        amt::sync::LinkControl link (mine, st, settings);
        CHECK (! link.isEnabled() && link.describe().isNotEmpty());
        link.setEnabled (true);
        CHECK (std::abs (mine.getTempo() - 111.0) < 0.001);
        st.setTempo (105.0);
        link.update();
        CHECK (std::abs (mine.getTempo() - 105.0) < 0.001);

        juce::Thread::sleep (800);          // gana la sesión más antigua; con menos de medio segundo de diferencia, al azar
        other.setEnabled (true);
        const bool seen = waitFor ([&] { return mine.getNumPeers() > 0 && other.getNumPeers() > 0; }, 8000);
        if (seen && mine.getNumPeers() == 1)
        {
            // Otro lo cambia: una canción vacía y parada le sigue
            CHECK (waitFor ([&] { return std::abs (other.getTempo() - 105.0) < 0.001; }, 3000));
            other.setTempo (133.0);
            CHECK (waitFor ([&] { link.update(); return std::abs (st.getTempo() - 133.0) < 0.001; }, 3000));
            CHECK (! link.hasOtherTempo());

            // Con un tempo que cambia a mitad de canción, no
            st.setTempoMap (amt::studio::TempoMap (133.0, 4, { { 4, 90.0, 4 } }), "tempo");
            CHECK (! amt::sync::LinkControl::canAdopt (st));
            other.setTempo (140.0);
            CHECK (waitFor ([&] { link.update(); return std::abs (link.getSessionTempo() - 140.0) < 0.001; }, 3000));
            CHECK (std::abs (st.getTempo() - 133.0) < 0.001);
            link.useSongTempo();
            CHECK (waitFor ([&] { return std::abs (other.getTempo() - 133.0) < 0.001; }, 3000));

            // Arrancar y parar con los demás
            other.setStartStopSync (true);
            link.setStartStopSync (true);
            link.update();
            other.setSessionPlaying (true);
            CHECK (waitFor ([&] { link.update(); return st.isWaitingToPlay(); }, 3000));
            st.beginBlock (256);
            link.update();
            CHECK (st.isPlaying() && other.isSessionPlaying());
            st.stop();
            st.beginBlock (256);
            CHECK (waitFor ([&] { link.update(); return ! other.isSessionPlaying(); }, 3000));
            juce::Thread::sleep (100);
            link.update();
            CHECK (! st.isWaitingToPlay() && ! st.isPlaying());
        }
        link.setEnabled (false);
        link.setEnabled (true);
    }
    CHECK (settings.getBoolValue ("link.enabled"));
    mine.setEnabled (false);
    st.closeProject();
    folder.deleteRecursively();
}
