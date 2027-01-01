#pragma once

#include <atomic>
#include <memory>

namespace amt::sync
{
    /**
        Ableton Link: tocar a la vez que otros programas y aparatos de la misma red, con el mismo tempo y el mismo compás.

        La canción es una grabación que va al paso de la tarjeta de sonido, no se estira para seguir a la red. Así que:
        - Al arrancar espera al principio del compás de los demás.
        - Mientras suena, corrige la sesión lo poquísimo que se separan los dos relojes (menos de 0,02 % de tempo).
        - El tempo de la sesión se le pone a la canción desde la interfaz (LinkControl), nunca desde aquí.

        Sin JUCE. Las horas van en milisegundos del reloj de quien llama; now() dice cuál es ahora para él.
    */
    class LinkSession
    {
    public:
        LinkSession();
        ~LinkSession();

        // --- Hilo de interfaz ------------------------------------------------------------------
        void setEnabled (bool on);
        bool isEnabled() const noexcept { return enabled.load (std::memory_order_relaxed); }
        /** Cuántos más hay en la sesión. */
        int  getNumPeers() const;
        double getTempo() const;
        void setTempo (double bpm);
        /** Arrancar y parar cuando lo hagan los demás. */
        void setStartStopSync (bool on);
        bool isStartStopSync() const;
        bool isSessionPlaying() const;
        void setSessionPlaying (bool playing);

        /** Dos tempos que son el mismo, contando con la corrección de los relojes. */
        static bool isSameTempo (double a, double b) noexcept;

        /** Cómo va la canción que suena respecto a la sesión. */
        enum class State { idle, together, otherTempo, otherPhase };
        State getState() const noexcept { return state.load(); }
        /** Lo que se separa ahora de la sesión (ms). */
        double getErrorMs() const noexcept { return errorMs.load(); }

        // --- Hilo de audio ---------------------------------------------------------------------
        /**
            La canción quiere arrancar en 'beat': cuántas muestras faltan para que caiga en el mismo tiempo del compás que
            los demás, contando desde la muestra que se oirá a 'heardAt' (ms, con 'now' la hora actual en ese mismo reloj).
            Con 0, la canción arranca: solo entonces cambia algo en la sesión.
        */
        int samplesToStart (double beat, double bpm, int beatsPerBar, double heardAt, double now, double sampleRate) noexcept;
        /** La muestra que se oirá a 'heardAt' es el pulso 'beat' de la canción. Una vez por bloque mientras suena. */
        void follow (double beat, double bpm, int beatsPerBar, double heardAt, double now, double seconds) noexcept;
        /** La canción está parada. */
        void idle() noexcept;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        std::atomic<bool> enabled { false };
        std::atomic<State> state { State::idle };
        std::atomic<double> errorMs { 0.0 };

        // Hilo de audio
        double lastBpm = 0.0, errorSum = 0.0, sinceCheck = 0.0, drift = 0.0;
        int errorCount = 0;
    };
}
