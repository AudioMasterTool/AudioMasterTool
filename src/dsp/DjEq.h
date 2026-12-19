#pragma once

#include <array>
#include <cstddef>

namespace amt::dsp
{
    /**
        Ecualizador de canal de una mesa de DJ (C++ puro, con tests): aislador de 3 bandas con
        cruces Linkwitz-Riley de 4.º orden (por defecto 250 Hz y 2,5 kHz) y un filtro de un solo
        mando (a la izquierda paso bajo, a la derecha paso alto). Con todo en el centro, la suma
        de las bandas es plana en amplitud (solo gira la fase); cada banda se puede quitar del todo.
        Los cambios de los mandos se suavizan para que no chasquee.

        prepare() reserva; process() no reserva ni bloquea (hilo de audio).
    */
    class DjEq
    {
    public:
        static constexpr double killDb = -60.0;      // por debajo de esto, la banda se quita del todo

        void prepare (double sampleRate, double lowCrossover = 250.0, double highCrossover = 2500.0);
        void reset() noexcept;

        /** Ganancias en dB (-60 o menos = quitar la banda, hasta +6). */
        void setGains (double lowDb, double midDb, double highDb) noexcept;
        /** -1 (paso bajo a 60 Hz) .. 0 (sin filtro) .. +1 (paso alto a 10 kHz). */
        void setFilter (double amount) noexcept;

        /** En el sitio; left == right vale para mono. */
        void process (float* left, float* right, int numSamples) noexcept;

        /** Frecuencia de corte del filtro para un valor del mando (0 si está apagado). */
        static double filterCutoff (double amount) noexcept;

    private:
        struct Biquad
        {
            double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
            std::array<double, 2> z1 {}, z2 {};
            void setLowPass (double sr, double f, double q) noexcept;
            void setHighPass (double sr, double f, double q) noexcept;
            double run (int ch, double x) noexcept
            {
                const double y = b0 * x + z1[static_cast<std::size_t> (ch)];
                z1[static_cast<std::size_t> (ch)] = b1 * x - a1 * y + z2[static_cast<std::size_t> (ch)];
                z2[static_cast<std::size_t> (ch)] = b2 * x - a2 * y;
                return y;
            }
            void clear() noexcept { z1 = {}; z2 = {}; }
        };
        /** Linkwitz-Riley de 4.º orden = dos Butterworth de 2.º orden iguales en serie. */
        struct LR4
        {
            Biquad a, b;
            double run (int ch, double x) noexcept { return b.run (ch, a.run (ch, x)); }
            void clear() noexcept { a.clear(); b.clear(); }
        };

        double sampleRate = 44100.0;
        LR4 lowLp, lowHp, highLp, highHp;            // cruce bajo y cruce alto (sobre lo que no es grave)
        LR4 midAllpassLp, midAllpassHp;             // el grave pasa por el mismo giro de fase que el resto
        Biquad filterA, filterB;                      // filtro del mando (4.º orden)
        double targetGain[3] { 1, 1, 1 }, gain[3] { 1, 1, 1 };
        double targetFilter = 0.0, filterAmount = 0.0, appliedFilter = 1e9;
        bool filterWasOn = false;
    };
}
