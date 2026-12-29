#pragma once

#include "core/RtPublisher.h"
#include "dsp/Convolver.h"
#include "dsp/fx/Effect.h"
#include "dsp/fx/Filters.h"
#include "dsp/fx/Impulses.h"
#include "dsp/fx/MatchedFilters.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>

namespace amt::dsp::fx
{
    /**
        Pedales que suenan con una respuesta al impulso: la reverb de convolución y la pantalla de guitarra.

        Los mandos que cambian la respuesta (cuál, tamaño, duración) la vuelven a calcular en un hilo aparte y se pasa de
        una a otra con un fundido; el audio nunca espera. settle() la deja al día en el momento (antes de exportar).
        No añade retardo.
    */
    class ImpulseEffect final : public Effect
    {
    public:
        explicit ImpulseEffect (EffectType type);
        ~ImpulseEffect() override;

        void prepare (double sampleRate, int maxBlockSize) override;
        void reset() noexcept override;
        void process (float* left, float* right, int numSamples) noexcept override;
        void settle() override;

        /** Respuesta del usuario (la opción «Archivo propio»). nullptr: ninguna. Cualquier hilo menos el de audio. */
        void setUserImpulse (std::shared_ptr<const Impulse> impulse);
        bool hasUserImpulse() const;
        /** Mando que elige la respuesta (índice) y la opción que usa el archivo. */
        static constexpr int choiceParam = 0;
        int userChoice() const noexcept { return static_cast<int> (descriptor().params[choiceParam].choices.size()) - 1; }

        /** Hilo de cálculo: la vuelve a preparar si ha cambiado algo. */
        void refresh();

    private:
        struct Key
        {
            int choice = -1;
            float size = 0.0f, length = 0.0f;
            double sampleRate = 0.0;
            unsigned user = 0;
            bool operator== (const Key&) const = default;
        };
        struct Engine                       // una respuesta con su estado
        {
            std::unique_ptr<Convolver> left, right;
        };
        struct Stage
        {
            std::shared_ptr<Engine> now, before;     // vacíos: la señal pasa tal cual
            unsigned number = 0;
        };

        Key wantedKey() const noexcept;
        void build();                       // con 'building' cogido
        void runEngine (Engine* engine, const float* inL, const float* inR, float* outL, float* outR, int n, bool mono) noexcept;

        const bool reverb;
        int sizeParam = -1, lengthParam = -1, predelayParam = -1, lowCutParam = -1, highCutParam = -1, widthParam = -1,
            mixParam = -1, wetOnlyParam = -1, levelParam = -1;

        std::atomic<double> sampleRate { 0.0 };
        std::atomic<unsigned> userVersion { 0 };

        mutable std::mutex building;        // nunca se coge en el hilo de audio
        std::shared_ptr<const Impulse> user;
        Impulse source;                     // la propia elegida, para no volver a calcularla al mover «Tamaño»
        int sourceChoice = -1;
        Key built;
        std::shared_ptr<Engine> current;
        unsigned stageNumber = 0;
        RtPublisher<Stage> published;

        // Solo hilo de process()
        static constexpr int chunk = 256;
        unsigned playing = 0;
        int fadeLeft = 0, fadeLength = 1;
        std::array<DelayLine, 2> predelay;
        std::array<BiquadState, 2> lowState, highState;
        std::array<std::array<float, chunk>, 2> in {}, wet {}, old {};
        float dryGain = -1.0f, wetGain = 0.0f;

        std::shared_ptr<void> registration;
    };
}
