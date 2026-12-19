#pragma once

#include <vector>

namespace amt::dsp
{
    /**
        Detector de tono monofónico basado en el algoritmo YIN
        (de Cheveigné y Kawahara, 2002) con interpolación parabólica.

        No reserva memoria en process(); toda la memoria se reserva en prepare().
        No es seguro para hilos: úsalo desde un único hilo de análisis.
    */
    class PitchDetector
    {
    public:
        struct Result
        {
            bool   valid      = false;  ///< true si se detectó un tono fiable.
            double frequency  = 0.0;    ///< Hz.
            double confidence = 0.0;    ///< 0..1 (1 = periodicidad perfecta).
            double rmsDb      = -120.0; ///< Nivel RMS de la ventana en dBFS.
        };

        /**
            @param sampleRate  Frecuencia de muestreo de la señal.
            @param minFreqHz   Frecuencia más grave a detectar (p. ej. 27 Hz para un bajo de 5 cuerdas).
            @param maxFreqHz   Frecuencia más aguda a detectar.
        */
        void prepare (double sampleRate, double minFreqHz, double maxFreqHz);

        /** Número de muestras que necesita process(). */
        int getWindowSize() const noexcept { return windowSize; }

        double getSampleRate() const noexcept { return sampleRate; }

        /** Umbral de YIN (por defecto 0.15). Valores más bajos son más estrictos. */
        void setThreshold (double newThreshold) noexcept { threshold = newThreshold; }

        /** Por debajo de este nivel RMS se considera silencio (por defecto -55 dBFS). */
        void setSilenceThresholdDb (double db) noexcept { silenceDb = db; }

        /** Analiza exactamente getWindowSize() muestras. */
        Result process (const float* samples) noexcept;

    private:
        double sampleRate = 0.0;
        int    windowSize = 0;   // muestras analizadas
        int    tauMin     = 2;
        int    tauMax     = 2;
        int    integrationLength = 0;
        double threshold  = 0.15;
        double silenceDb  = -55.0;

        std::vector<double> difference; // función de diferencia normalizada
    };
}
