#pragma once

#include "dsp/fx/Effect.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Los mandos que trae un instrumento de la biblioteca (los controladores MIDI de un SFZ): micrófonos, sala, vibrato...
        No guarda el instrumento: pregunta y cambia con las funciones de Access, que tienen que valer aunque se haya quitado.
    */
    class InstrumentControlsPanel final : public juce::Component,
                                          private juce::Timer
    {
    public:
        struct Access
        {
            std::function<float (int index)> get;
            std::function<void (int index, float value)> set;
            std::function<void (int index)> begin, end;     // el gesto entero, para deshacerlo de una vez (pueden faltar)
            std::function<void (const std::vector<float>& values)> setAll;      // todos a la vez (si falta, uno a uno)
        };

        InstrumentControlsPanel (const std::vector<dsp::fx::ParamInfo>& infos, Access access);
        ~InstrumentControlsPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct Control;
        void timerCallback() override;

        const Access access;
        juce::Label note;
        juce::TextButton resetButton;
        juce::Component holder;
        juce::Viewport viewport;
        std::vector<std::unique_ptr<Control>> controls;
        static constexpr int cellWidth = 104, cellHeight = 112;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentControlsPanel)
    };
}
