#pragma once

#include "dsp/Fft.h"
#include "dsp/fx/ParametricEq.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <vector>

namespace amt::ui
{
    /**
        Curva del ecualizador paramétrico con el espectro de lo que sale detrás. Cada banda
        tiene un punto que se arrastra (frecuencia a lo ancho, ganancia a lo alto); la rueda
        del ratón cambia la Q de las campanas; doble clic devuelve la banda a cero.
    */
    class EqCurveView final : public juce::Component,
                              private juce::Timer
    {
    public:
        explicit EqCurveView (dsp::fx::ParametricEq& eq);
        ~EqCurveView() override;

        /** Se llama tras cambiar un parámetro desde la curva (para actualizar los mandos del pedal). */
        std::function<void (int param)> onParamChanged;
        /** Si está puesto, los parámetros se cambian por aquí (deshacer, automatización) y no directamente. */
        std::function<void (int param, float value)> setValue;
        /** Al soltar el punto que se arrastraba. */
        std::function<void()> onGestureEnd;

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    private:
        struct Handle
        {
            int freqParam;
            int gainParam;          // -1: sin ganancia (pasos altos y bajos)
            int qParam;             // -1: sin Q
            const char* name;
            juce::Colour colour;
        };

        void timerCallback() override;
        juce::Rectangle<float> plotArea() const;
        float xForFreq (double hz) const;
        double freqForX (float x) const;
        float yForDb (double db) const;
        double dbForY (float y) const;
        juce::Point<float> handlePosition (const Handle& h) const;
        int handleAt (juce::Point<float> p) const;
        void setParam (int index, float value);
        void computeSpectrum();

        dsp::fx::ParametricEq& eq;
        std::vector<Handle> handles;
        int dragging = -1, hovered = -1;

        static constexpr int fftSize = 8192;
        dsp::Fft fft { fftSize };
        std::vector<float> samples = std::vector<float> (fftSize);
        std::vector<double> windowed = std::vector<double> (fftSize), magnitudes;
        std::vector<float> spectrumDb;              // suavizado, bin a bin
        bool hasSpectrum = false;

        // Curva calculada: solo se rehace si cambian los valores, el tamaño o la frecuencia
        juce::Path curvePath;
        std::array<float, dsp::fx::ParametricEq::numParameters> curveValues {};
        juce::Rectangle<float> curveArea;
        double curveRate = 0.0;
        const juce::Path& responseCurve (juce::Rectangle<float> area, double sampleRate);

        static constexpr double minFreq = 20.0, maxFreq = 20000.0, rangeDb = 24.0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqCurveView)
    };
}
