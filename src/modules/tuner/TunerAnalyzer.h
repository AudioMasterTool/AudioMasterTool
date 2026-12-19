#pragma once

#include "core/InputTap.h"
#include "dsp/PitchDetector.h"
#include "dsp/PitchSmoother.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace amt::modules
{
    /**
        Hilo de análisis del afinador. Lee la entrada desde InputTap, reduce la
        frecuencia de muestreo si es alta (96/192 kHz) y ejecuta el detector YIN
        unas 25 veces por segundo.
    */
    class TunerAnalyzer final : private juce::Thread
    {
    public:
        struct Reading
        {
            bool   hasPitch   = false;
            double frequency  = 0.0;
            double confidence = 0.0;
            double levelDb    = -120.0;
        };

        explicit TunerAnalyzer (InputTap& tap);
        ~TunerAnalyzer() override;

        void startAnalysis();
        void stopAnalysis();

        /** Última lectura (hilo de interfaz). */
        Reading getLatest() const;

    private:
        void run() override;
        void prepareFor (double inputSampleRate);

        InputTap& inputTap;

        dsp::PitchDetector detector;
        dsp::PitchSmoother smoother;

        double preparedRate = 0.0;
        int    decimation = 1;
        int    hopSize = 1024;

        std::vector<float> readBuffer;
        std::vector<float> ring;         // búfer circular (ya diezmado)
        std::vector<float> history;      // copia lineal para el detector
        int    ringWrite = 0;
        int    historyFill = 0;
        int    samplesSinceAnalysis = 0;
        double decimAccumulator = 0.0;
        int    decimCount = 0;

        mutable juce::SpinLock readingLock;
        Reading latest;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TunerAnalyzer)
    };
}
