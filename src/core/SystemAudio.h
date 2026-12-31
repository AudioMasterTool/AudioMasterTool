#pragma once

#include "dsp/ClockBridge.h"

#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>

namespace amt
{
    /**
        Lo que suena en el ordenador (un vídeo, el navegador, un juego...), sin lo que toca este programa.

        Windows lo permite desde la versión 2004 de Windows 10: se captura la mezcla de todos los programas menos la de
        uno, con sus procesos hijos (los plugins que van aparte). No hace falta ninguna entrada ni «Mezcla estéreo».

        start() y stop(), en el hilo de interfaz; read(), en el de audio.
    */
    class SystemAudio
    {
    public:
        SystemAudio();
        ~SystemAudio();

        /** true si este sistema lo permite. */
        static bool isSupported();

        /** Empieza a capturar a esa frecuencia (o sigue, si ya lo hacía). 'blockSize': el del dispositivo. */
        void start (double sampleRate, int blockSize);
        void stop();
        bool isRunning() const noexcept { return running.load(); }
        /** Por qué no se puede capturar; vacío si va bien o aún está abriéndose. */
        juce::String getError() const;
        /** Muestras de retraso con las que llega lo que suena. */
        int getLatency() const noexcept { return bridge.getTarget(); }

        /** Hilo de audio: las siguientes n muestras (silencio si no se captura). */
        void read (float* left, float* right, int n) noexcept;

        /** Para comprobarlo desde fuera: cuántas muestras han llegado. */
        std::int64_t getCaptured() const noexcept { return captured.load(); }

    private:
        class Worker;
        std::unique_ptr<Worker> worker;
        dsp::ClockBridge bridge;
        std::atomic<bool> running { false };
        std::atomic<std::int64_t> captured { 0 };
        double rate = 0.0;
        int block = 0;
        mutable juce::CriticalSection errorLock;
        juce::String error;

        void setError (const juce::String& text);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SystemAudio)
    };
}
