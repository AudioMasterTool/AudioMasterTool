#pragma once

#include "core/RtPublisher.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace amt::practice
{
    /** Canción cargada en memoria (siempre en estéreo) y su forma de onda resumida. */
    struct Track
    {
        juce::AudioBuffer<float> audio;
        double sampleRate = 44100.0;
        juce::String name;
        juce::File file;
        int originalChannels = 2;                    // 1 si el archivo era mono (audio siempre trae 2 canales)
        static constexpr int peakBin = 512;          // muestras por barra de la forma de onda
        std::vector<float> peaks;                    // máximo |muestra| por barra (0..1)
        /** Si está, se reproduce este audio compartido en vez de 'audio' (mono o estéreo; sin copias). */
        std::shared_ptr<const juce::AudioBuffer<float>> shared;

        const juce::AudioBuffer<float>& data() const noexcept { return shared != nullptr ? *shared : audio; }
        double lengthSeconds() const noexcept { return data().getNumSamples() / sampleRate; }
        void computePeaks();
    };

    /**
        Reproductor de práctica: cambia el tempo sin cambiar el tono y el tono sin
        cambiar el tempo (Signalsmith Stretch), con bucle A-B.

        Hilos: process() es del hilo de audio (sin reservas ni bloqueos); el resto, del de
        interfaz. prepare() reserva memoria y nunca coincide con process().
    */
    class PracticePlayer
    {
    public:
        static constexpr int maxChunk = 2048;
        static constexpr double minTempo = 0.25, maxTempo = 2.0;
        static constexpr double maxPitch = 12.0;
        static constexpr double minSpeed = 0.5, maxSpeed = 2.0;

        PracticePlayer();
        ~PracticePlayer();

        void prepare (double sampleRate, int maxBlockSize);
        void deviceStopped();

        /** Cambia la canción (la anterior se devuelve ya fuera de uso). Para y vuelve al principio. */
        std::unique_ptr<Track> setTrack (std::unique_ptr<Track> track);
        /** Cambia el audio sin parar: sigue sonando desde el mismo segundo (el editor, tras cada cambio). */
        std::unique_ptr<Track> replaceTrack (std::unique_ptr<Track> track);
        const Track* getTrack() const noexcept { return trackPublisher.get(); }

        void play();
        void pause();
        bool isPlaying() const noexcept { return playing.load(); }
        void seek (double seconds);
        /** Segundo que se oye ahora (aprox., ya descontado el retardo del procesado). */
        double getPosition() const noexcept { return position.load(); }

        void setTempo (double ratio) noexcept      { tempo.store (juce::jlimit (minTempo, maxTempo, ratio)); }
        double getTempo() const noexcept           { return tempo.load(); }
        /** Semitonos (con decimales para afinar en cents). */
        void setPitch (double semitones) noexcept  { pitch.store (juce::jlimit (-maxPitch, maxPitch, semitones)); }
        double getPitch() const noexcept           { return pitch.load(); }
        void setVolume (float v) noexcept          { volume.store (juce::jlimit (0.0f, 2.0f, v)); }
        /** Velocidad de cinta: cambia el tempo y el tono a la vez (0,5 a 2). */
        void setSpeed (double ratio) noexcept      { speed.store (juce::jlimit (minSpeed, maxSpeed, ratio)); }
        double getSpeed() const noexcept           { return speed.load(); }
        /**
            Con tempo 1 y tono 0, lee el audio directamente (solo interpolación, sin el estirador):
            suena exactamente el archivo. Lo usa el editor; en práctica siempre pasa por el estirador.
        */
        void setDirectWhenNeutral (bool direct) noexcept { directWhenNeutral.store (direct); }

        /** Bucle entre a y b (segundos). */
        void setLoop (double a, double b, bool enabled);
        /** Vueltas completadas del bucle desde que se activó (para subir el tempo poco a poco). */
        int getLoopCount() const noexcept { return loopCount.load(); }

        /**
            Modo vinilo (para los platos de la mesa de DJ): lectura directa a velocidad variable,
            también hacia atrás o parada, sin estirador ni bucle. Mientras está activo, play y
            pausa no cuentan; al salir sigue desde donde se quedó. Hilo de interfaz.
            - vinylFollow: la reproducción persigue una posición (la del disco bajo la mano: scratch).
            - vinylRamp: la velocidad va de 'fromRate' a 'toRate' en 'seconds' (freno, rebobinado).
        */
        void vinylFollow (double targetSeconds) noexcept;
        void vinylRamp (double fromRate, double toRate, double seconds) noexcept;
        void vinylEnd() noexcept { vinylMode.store (0); }
        bool isVinyl() const noexcept { return vinylMode.load() != 0; }
        /** Velocidad a la que suena en modo vinilo (1 = normal; negativa = hacia atrás). */
        double getVinylRate() const noexcept { return vinylRateNow.load(); }
        /** La última rampa ya ha llegado a su velocidad final. */
        bool isVinylRampDone() const noexcept { return vinylRampDone.load(); }
        static constexpr double maxVinylRate = 8.0;

        /** Hilo de audio: escribe (no suma) n muestras estéreo. */
        void process (float* left, float* right, int n) noexcept;

        /**
            Genera el audio con el tempo y el tono dados, de 'from' a 'to' (segundos; to <= 0 =
            hasta el final). Independiente de la reproducción. Bloquea: hilo de trabajo.
        */
        static juce::String render (const Track& track, double outputRate, double tempo, double semitones,
                                    double from, double to, juce::AudioBuffer<float>& out,
                                    const std::function<bool (double)>& keepGoing);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        void processVinyl (const Track& track, int mode, float* left, float* right, int n) noexcept;

        RtPublisher<Track> trackPublisher;

        std::atomic<double> sampleRate { 0.0 };
        std::atomic<bool> prepared { false };
        std::atomic<bool> playing { false };
        std::atomic<double> tempo { 1.0 }, pitch { 0.0 }, speed { 1.0 };
        std::atomic<bool> directWhenNeutral { false };
        std::atomic<float> volume { 1.0f };
        std::atomic<double> position { 0.0 };
        std::atomic<double> seekTarget { 0.0 };
        std::atomic<bool> seekRequested { false };
        std::atomic<double> loopA { 0.0 }, loopB { 0.0 };
        std::atomic<bool> loopEnabled { false };
        std::atomic<int> loopCount { 0 };
        std::atomic<int> vinylMode { 0 };                  // 0 no, 1 seguir posición, 2 rampa
        std::atomic<double> vinylTarget { 0.0 };
        std::atomic<double> rampFrom { 0.0 }, rampTo { 0.0 }, rampSeconds { 0.0 };
        std::atomic<int> rampSerial { 0 };
        std::atomic<double> vinylRateNow { 0.0 };
        std::atomic<bool> vinylRampDone { true };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PracticePlayer)
    };

    /**
        Estira un audio (1 o 2 canales) siguiendo una curva: 'sourceAt' dice qué muestra de la entrada toca en cada
        muestra de la salida (nunca hacia atrás). El tono no cambia con ello; 'semitones' lo sube o lo baja. Bloquea.
    */
    juce::AudioBuffer<float> warpAudio (const juce::AudioBuffer<float>& input, double sampleRate, std::int64_t outLength,
                                        const std::function<double (std::int64_t)>& sourceAt, double semitones);
}
