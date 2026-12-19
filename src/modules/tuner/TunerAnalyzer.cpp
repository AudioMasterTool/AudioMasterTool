#include "modules/tuner/TunerAnalyzer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace amt::modules
{
    namespace
    {
        constexpr double minFrequency   = 27.0;   // Si0 del bajo de 5 cuerdas ≈ 30.9 Hz
        constexpr double maxFrequency   = 4200.0; // Do8 ≈ 4186 Hz
        constexpr double analysesPerSec = 25.0;
        constexpr int    readChunk      = 4096;
    }

    TunerAnalyzer::TunerAnalyzer (InputTap& tap)
        : juce::Thread ("AudioMasterTool afinador"),
          inputTap (tap),
          readBuffer (static_cast<size_t> (readChunk), 0.0f)
    {
    }

    TunerAnalyzer::~TunerAnalyzer()
    {
        stopAnalysis();
    }

    void TunerAnalyzer::startAnalysis()
    {
        if (isThreadRunning())
            return;

        inputTap.clear();          // descarta audio antiguo
        smoother.reset();
        preparedRate = 0.0;   // fuerza a reiniciar la ventana en el hilo
        startThread (juce::Thread::Priority::normal);
    }

    void TunerAnalyzer::stopAnalysis()
    {
        stopThread (2000);

        const juce::SpinLock::ScopedLockType lock (readingLock);
        latest = {};
    }

    TunerAnalyzer::Reading TunerAnalyzer::getLatest() const
    {
        const juce::SpinLock::ScopedLockType lock (readingLock);
        return latest;
    }

    void TunerAnalyzer::prepareFor (double inputSampleRate)
    {
        preparedRate = inputSampleRate;

        // 88.2/96 kHz → /2, 176.4/192 kHz → /4. El promediado de bloque actúa
        // como filtro paso bajo suficiente para fundamentales por debajo de 4.2 kHz.
        decimation = std::max (1, static_cast<int> (std::floor (inputSampleRate / 44100.0)));
        const double analysisRate = inputSampleRate / decimation;

        detector.prepare (analysisRate, minFrequency, maxFrequency);
        history.assign (static_cast<size_t> (detector.getWindowSize()), 0.0f);
        ring.assign (history.size(), 0.0f);
        ringWrite = 0;
        historyFill = 0;
        samplesSinceAnalysis = 0;
        decimAccumulator = 0.0;
        decimCount = 0;
        hopSize = std::max (256, static_cast<int> (analysisRate / analysesPerSec));
        smoother.reset();
    }

    void TunerAnalyzer::run()
    {
        while (! threadShouldExit())
        {
            const double rate = inputTap.getSampleRate();
            if (rate <= 0.0)
            {
                // Sin dispositivo de audio: no hay nada que analizar.
                wait (100);
                continue;
            }

            if (! juce::exactlyEqual (rate, preparedRate))
                prepareFor (rate);

            const int got = inputTap.read (readBuffer.data(), readChunk);
            if (got == 0)
            {
                wait (5);
                continue;
            }

            const int windowSize = detector.getWindowSize();

            for (int i = 0; i < got; ++i)
            {
                decimAccumulator += readBuffer[static_cast<size_t> (i)];
                if (++decimCount < decimation)
                    continue;

                const auto sample = static_cast<float> (decimAccumulator / decimation);
                decimAccumulator = 0.0;
                decimCount = 0;

                // Búfer circular: O(1) por muestra.
                ring[static_cast<size_t> (ringWrite)] = sample;
                ringWrite = (ringWrite + 1) % windowSize;
                historyFill = std::min (historyFill + 1, windowSize);
                ++samplesSinceAnalysis;
            }

            if (historyFill < windowSize || samplesSinceAnalysis < hopSize)
                continue;

            samplesSinceAnalysis = 0;

            // Copia ordenada (de la muestra más antigua a la más reciente).
            const auto tail = static_cast<size_t> (windowSize - ringWrite);
            std::memcpy (history.data(), ring.data() + ringWrite, sizeof (float) * tail);
            std::memcpy (history.data() + tail, ring.data(), sizeof (float) * static_cast<size_t> (ringWrite));

            const auto result = detector.process (history.data());

            Reading reading;
            reading.levelDb = result.rmsDb;

            if (result.valid && result.confidence > 0.80)
            {
                reading.hasPitch   = true;
                reading.frequency  = smoother.push (result.frequency);
                reading.confidence = result.confidence;
            }
            else
            {
                smoother.pushSilence();
                if (const auto held = smoother.current())
                {
                    // Mantiene la última nota unos instantes para que la aguja no parpadee.
                    reading.hasPitch  = true;
                    reading.frequency = *held;
                }
            }

            const juce::SpinLock::ScopedLockType lock (readingLock);
            latest = reading;
        }
    }
}
