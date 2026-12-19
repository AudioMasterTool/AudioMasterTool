#pragma once

#include <array>
#include <optional>

namespace amt::dsp
{
    /**
        Calcula el tempo a partir de pulsaciones del usuario.
        Promedia los últimos intervalos y se reinicia si pasa demasiado tiempo
        entre dos pulsaciones.
    */
    class TapTempo
    {
    public:
        static constexpr double minBpm = 20.0;
        static constexpr double maxBpm = 300.0;
        static constexpr double resetAfterSeconds = 2.5;
        static constexpr int    maxIntervals = 4;

        /** Registra una pulsación. Devuelve el BPM en cuanto hay dos o más. */
        std::optional<double> tap (double timeSeconds) noexcept;

        void reset() noexcept;

    private:
        std::array<double, maxIntervals + 1> times {};
        int count = 0;
    };
}
