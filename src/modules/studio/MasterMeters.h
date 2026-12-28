#pragma once

#include "dsp/Fft.h"
#include "studio/StudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace amt::modules
{
    /**
        Medidores del máster: espectro de lo que sale (con su media y sus picos), vectorscopio, correlación de fase,
        balance y sonoridad. Lee la salida del estudio después de los pedales del máster y del volumen general.
    */
    class MasterMeters final : public juce::Component,
                               private juce::Timer
    {
    public:
        MasterMeters (const studio::StudioEngine& studio, juce::PropertiesFile& settings);

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        bool keyPressed (const juce::KeyPress& key) override { return onKey != nullptr && onKey (key); }
        /** Las teclas del Estudio (reproducir, parar...) también valen con esta ventana delante. */
        std::function<bool (const juce::KeyPress&)> onKey;

    private:
        static constexpr int fftSize = 8192;
        static constexpr int scopeSamples = 2048;
        static constexpr double minFreq = 20.0, maxFreq = 20000.0;

        void timerCallback() override;
        void readAudio();
        void renderScope();
        void paintSpectrum (juce::Graphics&);
        void paintScope (juce::Graphics&);
        void paintReadings (juce::Graphics&);
        float xForFreq (double hz) const;
        double freqForX (float x) const;
        float yForDb (double db) const;
        /** Nivel entre dos frecuencias (el pico, o interpolado si no hay ninguna medida entre ellas). */
        float levelBetween (const std::vector<float>& db, double from, double to, double sampleRate) const;
        void clearPeaks();

        const studio::StudioEngine& studio;
        juce::PropertiesFile& settings;
        dsp::Fft fft { fftSize };
        std::vector<float> left, right;
        std::vector<double> windowed, window, magnitudes;
        std::vector<float> fast, average, peaks;         // en dB, por casilla de la FFT
        std::vector<juce::Point<float>> scope;           // x: lados, y: centro
        juce::Image scopeImage;
        std::uint32_t lastPosition = 0;
        int idleTicks = 0;
        double balance = 0.0;                            // dB de diferencia: negativo, más fuerte a la izquierda
        juce::ComboBox source, slope;
        juce::ToggleButton hold;
        juce::TextButton clear;
        juce::Rectangle<int> spectrumArea, scopeArea, readingsArea;
        juce::Point<float> mouse { -1.0f, -1.0f };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasterMeters)
    };
}
