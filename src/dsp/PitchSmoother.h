#pragma once

#include <array>
#include <optional>

namespace amt::dsp
{
    /**
        Estabiliza las lecturas del detector de tono con una mediana móvil.
        Elimina saltos de octava aislados y el temblor de la aguja.
    */
    class PitchSmoother
    {
    public:
        static constexpr int historySize = 5;

        /** Añade una lectura válida y devuelve la frecuencia suavizada. */
        double push (double frequencyHz) noexcept;

        /** Registra una lectura sin tono. Tras varias seguidas se reinicia. */
        void pushSilence() noexcept;

        std::optional<double> current() const noexcept;

        void reset() noexcept;

    private:
        std::array<double, historySize> history {};
        int count = 0;
        int writeIndex = 0;
        int silentFrames = 0;
        double lastValue = 0.0;
    };
}
