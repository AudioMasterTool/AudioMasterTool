#pragma once

#include "dsp/fx/Effect.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace amt::dsp
{
    /**
        Un efecto de mesa de DJ que va con el tempo, con el juego de los mezcladores de club: ecos y retardos, reverb,
        cortes (trans), redoble, filtro, flanger, phaser, lo-fi y ruido.

        Los de cola (ecos, espiral, reverb) reciben la señal mientras están encendidos y, al apagarlos o al cerrar el
        canal, su cola sigue sonando. Los demás transforman la señal: la cantidad es la mezcla.

        prepare() reserva la memoria de todos: cambiar de efecto no reserva nada. process() es del hilo de audio.
    */
    class DjBeatFx
    {
    public:
        enum class Type { none = 0, echo, lowCutEcho, pingPong, delay, spiral, reverb, trans, roll, filter, flanger, phaser, crush, noise, count };
        static constexpr int numTypes = static_cast<int> (Type::count);
        static const char* name (Type t) noexcept;          // en español, UTF-8
        /** Con la cola sonando después de apagarlo. */
        static bool hasTail (Type t) noexcept;
        /** Usa la duración en pulsos. */
        static bool usesBeats (Type t) noexcept;

        DjBeatFx();
        void prepare (double sampleRate, int maxBlock);
        void reset() noexcept;

        struct Settings
        {
            Type type = Type::none;
            bool on = false;
            float amount = 0.5f;           // 0..1
            double beatMs = 500.0;         // lo que dura un pulso
            double beats = 1.0;            // duración elegida, en pulsos
            double beat = -1.0;            // pulso de la canción al empezar el bloque (negativo: sin rejilla)
        };
        /** En el sitio, n <= maxBlock. */
        void process (float* left, float* right, int n, const Settings& settings) noexcept;

        static constexpr double maxDelaySeconds = 4.0;

    private:
        void processEcho (float* l, float* r, int n, const Settings& s) noexcept;
        void processRoll (float* l, float* r, int n, const Settings& s) noexcept;
        void processTrans (float* l, float* r, int n, const Settings& s) noexcept;
        void processFilter (float* l, float* r, int n, const Settings& s) noexcept;
        void processNoise (float* l, float* r, int n, const Settings& s) noexcept;
        void processPedal (fx::Effect& e, float* l, float* r, int n, const Settings& s) noexcept;
        void processReverb (float* l, float* r, int n, const Settings& s) noexcept;
        float readLine (const std::vector<float>& line, double delay) const noexcept;

        double sampleRate = 44100.0;
        Type active = Type::none;
        float level = 0.0f;                    // cantidad aplicada (suavizada)
        // Línea de los ecos y del redoble
        std::vector<float> lineL, lineR;
        int write = 0;
        double delayNow = 0.0;
        std::array<float, 4> tone {};          // filtros del camino de vuelta
        double spiralPhase = 0.0;
        // Redoble
        bool rolling = false;
        int rollLength = 0, rollPos = 0, rollFilled = 0;
        // Cortes, filtro y ruido
        double phase = 0.0;
        float gate = 1.0f;
        std::array<float, 4> svf {};
        unsigned int seed = 0x1234567;
        std::unique_ptr<fx::Effect> reverb, flanger, phaser, crush;
        std::vector<float> wetL, wetR;
    };

    /**
        Efecto de color de cada canal, en un solo mando con el centro en reposo (como en los mezcladores de club):
        a la izquierda actúa sobre los graves, a la derecha sobre los agudos. El filtro lo hace DjEq.
    */
    class DjColorFx
    {
    public:
        enum class Type { filter = 0, dubEcho, space, crush, noise, count };
        static constexpr int numTypes = static_cast<int> (Type::count);
        static const char* name (Type t) noexcept;

        DjColorFx();
        void prepare (double sampleRate, int maxBlock);
        void reset() noexcept;
        /** amount de -1 a 1. Con Type::filter no hace nada. */
        void process (float* left, float* right, int n, Type type, float amount, double beatMs) noexcept;

    private:
        double sampleRate = 44100.0;
        Type active = Type::filter;
        float amountNow = 0.0f;
        std::vector<float> lineL, lineR, wetL, wetR;
        int write = 0;
        std::array<float, 8> lp {};
        unsigned int seed = 0x7654321;
        std::unique_ptr<fx::Effect> reverb, crush;
    };
}
