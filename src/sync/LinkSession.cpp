#include "sync/LinkSession.h"

#if defined (_MSC_VER)
 #pragma warning (push, 0)
#elif defined (__clang__)
 #pragma clang diagnostic push
 #pragma clang diagnostic ignored "-Weverything"
#elif defined (__GNUC__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wall"
 #pragma GCC diagnostic ignored "-Wextra"
#endif
#include <ableton/Link.hpp>
#if defined (_MSC_VER)
 #pragma warning (pop)
#elif defined (__clang__)
 #pragma clang diagnostic pop
#elif defined (__GNUC__)
 #pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <chrono>
#include <cmath>

namespace amt::sync
{
    namespace
    {
        constexpr double maxDrift = 2.0e-4;         // lo más que se corrige el tempo de la sesión
        constexpr double checkSeconds = 1.0;
        constexpr double outOfPhaseMs = 40.0;
    }

    struct LinkSession::Impl
    {
        ableton::Link link { 120.0 };

        /** La hora de Link que corresponde a una hora del que llama. */
        std::chrono::microseconds time (double at, double now) const
        {
            return link.clock().micros() + std::chrono::microseconds (std::llround ((at - now) * 1000.0));
        }
    };

    LinkSession::LinkSession() : impl (std::make_unique<Impl>()) {}
    LinkSession::~LinkSession() { impl->link.enable (false); }

    void LinkSession::setEnabled (bool on)
    {
        impl->link.enable (on);
        enabled.store (on);
        if (! on)
            state.store (State::idle);
    }

    bool LinkSession::isSameTempo (double a, double b) noexcept { return std::abs (a - b) < std::max (0.05, 1.5 * maxDrift * std::max (a, b)); }

    int LinkSession::getNumPeers() const { return static_cast<int> (impl->link.numPeers()); }
    double LinkSession::getTempo() const { return impl->link.captureAppSessionState().tempo(); }

    void LinkSession::setTempo (double bpm)
    {
        auto s = impl->link.captureAppSessionState();
        s.setTempo (bpm, impl->link.clock().micros());
        impl->link.commitAppSessionState (s);
    }

    void LinkSession::setStartStopSync (bool on) { impl->link.enableStartStopSync (on); }
    bool LinkSession::isStartStopSync() const { return impl->link.isStartStopSyncEnabled(); }
    bool LinkSession::isSessionPlaying() const { return impl->link.captureAppSessionState().isPlaying(); }

    void LinkSession::setSessionPlaying (bool playing)
    {
        auto s = impl->link.captureAppSessionState();
        if (s.isPlaying() == playing)
            return;
        s.setIsPlaying (playing, impl->link.clock().micros());
        impl->link.commitAppSessionState (s);
    }

    void LinkSession::idle() noexcept
    {
        state.store (State::idle);
        lastBpm = errorSum = sinceCheck = drift = 0.0;
        errorCount = 0;
    }

    int LinkSession::samplesToStart (double beat, double bpm, int beatsPerBar, double heardAt, double now, double sampleRate) noexcept
    {
        const double quantum = std::max (1, beatsPerBar);
        const auto at = impl->time (heardAt, now);
        auto s = impl->link.captureAudioSessionState();
        if (impl->link.numPeers() == 0)
        {
            // Solos: la sesión se coloca donde está la canción, y quien llegue después se pone con ella
            s.setTempo (bpm, at);
            s.requestBeatAtTime (beat, at, quantum);
            impl->link.commitAudioSessionState (s);
            idle();
            lastBpm = bpm;
            return 0;
        }
        const double wanted = beat - quantum * std::floor (beat / quantum);
        double ahead = wanted - s.phaseAtTime (at, quantum);        // pulsos que faltan
        ahead -= quantum * std::floor (ahead / quantum);
        const double samples = ahead * 60.0 / s.tempo() * sampleRate;
        const double whole = quantum * 60.0 / s.tempo() * sampleRate;
        if (samples < 1.0 || samples > whole - 1.0)
        {
            idle();
            lastBpm = bpm;
            return 0;
        }
        return static_cast<int> (std::min (samples, 1.0e9));
    }

    void LinkSession::follow (double beat, double bpm, int beatsPerBar, double heardAt, double now, double seconds) noexcept
    {
        const double quantum = std::max (1, beatsPerBar);
        const auto at = impl->time (heardAt, now);
        auto s = impl->link.captureAudioSessionState();

        // Un cambio de tempo de la canción se lleva a la sesión, si hasta ahora iban juntas
        const bool changed = lastBpm > 0.0 && std::abs (bpm - lastBpm) > 1.0e-6;
        const bool matched = isSameTempo (s.tempo(), changed ? lastBpm : bpm);
        if (changed && matched)
        {
            s.setTempo (bpm, at);
            impl->link.commitAudioSessionState (s);
            errorSum = sinceCheck = 0.0;
            errorCount = 0;
        }
        lastBpm = bpm;
        if (! isSameTempo (s.tempo(), bpm))
        {
            state.store (State::otherTempo);
            return;
        }

        const double gap = beat - s.beatAtTime (at, quantum);
        const double error = (gap - quantum * std::round (gap / quantum)) * 60000.0 / bpm;      // positivo: la canción va por delante
        errorMs.store (error);
        const bool alone = impl->link.numPeers() == 0;
        if (std::abs (error) > outOfPhaseMs)
        {
            // Se ha saltado a otro sitio de la canción
            if (alone)
            {
                s.requestBeatAtTime (beat, at, quantum);
                impl->link.commitAudioSessionState (s);
                state.store (State::together);
            }
            else
                state.store (State::otherPhase);
            errorSum = sinceCheck = 0.0;
            errorCount = 0;
            return;
        }
        state.store (State::together);

        errorSum += error;
        ++errorCount;
        sinceCheck += seconds;
        if (sinceCheck < checkSeconds)
            return;
        const double mean = errorSum / errorCount;
        errorSum = sinceCheck = 0.0;
        errorCount = 0;
        // La tarjeta y el ordenador no cuentan igual los segundos: se corrige el error y se recuerda la deriva
        drift = std::clamp (drift + mean * 1.0e-3 * 0.01, -maxDrift, maxDrift);
        const double wanted = bpm * (1.0 + std::clamp (drift + mean * 1.0e-3 * 0.1, -maxDrift, maxDrift));
        if (std::abs (wanted - s.tempo()) > bpm * 2.0e-6)
        {
            s.setTempo (wanted, at);
            impl->link.commitAudioSessionState (s);
        }
    }
}
