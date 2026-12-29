#pragma once

#include "dsp/SpectralEdit.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        El espectro del Editor: tiempo a lo ancho (el mismo que la onda de encima), frecuencias a lo alto y color según lo
        fuerte que suena. Se elige con un rectángulo, un lazo o un pincel, y se borra, se baja, se sube o se rehace solo eso.
    */
    class SpectralPanel final : public juce::Component
    {
    public:
        explicit SpectralPanel (juce::PropertiesFile& settings);
        ~SpectralPanel() override;

        /** Audio que se dibuja (nullptr: ninguno). Quita lo elegido. */
        void setAudio (std::shared_ptr<const juce::AudioBuffer<float>> audio, double sampleRate);
        /** La misma ventana de tiempo que la onda. */
        void setView (double firstSample, double samplesPerPixel);
        /** Cursor y punto que suena (muestras; -1: parado). */
        void setPositions (double cursor, double playing);
        void setBusy (bool busy);

        const std::vector<dsp::spectral::Shape>& getShapes() const noexcept { return shapes; }
        void setShapes (std::vector<dsp::spectral::Shape> newShapes);
        void clearShapes() { setShapes ({}); }
        /** Lo mismo sin avisar: la selección ha cambiado por otro lado. */
        void forgetShapes() { if (! shapes.empty()) { shapes.clear(); refresh(); } }
        dsp::spectral::Settings getSettings (dsp::spectral::Operation operation) const;

        std::function<void (dsp::spectral::Settings)> onApply;
        /** Ha cambiado lo elegido: de qué a qué muestra va (iguales: nada). */
        std::function<void (double from, double to)> onSelection;
        std::function<void (double sample)> onCursor;
        std::function<void (double factor, double anchorSample)> onZoom;
        std::function<void (double samples)> onScroll;

        void paint (juce::Graphics&) override;
        void resized() override;

        // Para las pruebas
        bool isDrawn() const;

    private:
        class Canvas;
        class Renderer;
        enum class Tool { rectangle, lasso, brush };

        void refresh();
        double nyquist() const noexcept { return 0.5 * sampleRate; }

        juce::PropertiesFile& settings;
        std::shared_ptr<const juce::AudioBuffer<float>> audio;
        double sampleRate = 44100.0, viewStart = 0.0, samplesPerPixel = 1.0, cursor = 0.0, playing = -1.0;
        std::vector<dsp::spectral::Shape> shapes;
        Tool tool = Tool::rectangle;
        bool busy = false;

        std::unique_ptr<Canvas> canvas;
        std::unique_ptr<Renderer> renderer;
        juce::TextButton rectangleButton, lassoButton, brushButton, eraseButton, gainButton, healButton, isolateButton;
        juce::ToggleButton harmonicsToggle;
        juce::Slider brushSlider { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox }, gainSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::ComboBox sizeBox, scaleBox;
        juce::Label readout;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpectralPanel)
    };
}
