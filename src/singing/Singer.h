#pragma once

#include "singing/VocalLine.h"
#include "singing/VoiceStore.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::singing
{
    constexpr double voiceSampleRate = 44100.0;

    struct SingOptions
    {
        double expression = 100.0;      // 0..100: cuánto se mueve el tono (vibrato, portamentos)
        double breath = 0.0;            // -100..100: aire
        double tension = 0.0;           // -100..100: suave o con fuerza
        double gender = 0.0;            // -100..100: más aguda (aniñada) o más grave (formantes)
        bool draft = false;             // borrador: menos pasos, peor timbre
        /** Aire y tensión que cambian por el camino, además de los de arriba: recta entre puntos y plano en los extremos. */
        struct Point { double seconds = 0.0, value = 0.0; };         // desde el principio de la melodía; -100..100
        std::vector<Point> breathCurve {}, tensionCurve {};
        static double curveAt (const std::vector<Point>& curve, double seconds) noexcept;
    };

    struct SungAudio
    {
        juce::AudioBuffer<float> audio;     // mono, 44,1 kHz
        double startSeconds = 0.0;          // dónde empieza respecto a la melodía (negativo: las consonantes de antes)
    };

    /**
        Canta frases con un banco DiffSinger (modelos ONNX): duraciones, tono, expresión, espectrograma y
        vocoder. Preparar las entradas sigue a OpenUtau (MIT). Usa el procesador y ONNX Runtime, que se carga
        al usarlo. Bloquea: hilo de trabajo, y un solo hilo a la vez.
    */
    class Singer
    {
    public:
        Singer();
        ~Singer();

        /** Carga los modelos (tarda unos segundos). Devuelve el error o vacío. */
        juce::String load (std::shared_ptr<const VoiceBank> bank);
        bool isLoaded() const noexcept;
        std::shared_ptr<const VoiceBank> getBank() const noexcept;

        /** keepGoing recibe el progreso (0..1) y devuelve false para cancelar (se mira entre modelo y modelo). */
        juce::String sing (const std::vector<Phrase>& phrases, const SingOptions& options, SungAudio& out,
                           const std::function<bool (double)>& keepGoing);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;

        JUCE_DECLARE_NON_COPYABLE (Singer)
    };

    /** true si este programa puede cantar (tiene ONNX Runtime); si no, 'reason' dice por qué. */
    bool canSing (juce::String& reason);
}
