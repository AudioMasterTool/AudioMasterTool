#pragma once

#include "modules/studio/BrowserPanel.h"
#include "studio/StudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Mezclador del Estudio: una tira por pista (efectos, envíos, salida, panorama, silencio, solo, grabar, volumen y
        medidor) y la del máster, fija a la derecha. Mueve los mismos mandos que las cabeceras de las pistas.
    */
    class MixerPanel final : public juce::Component
    {
    public:
        struct Callbacks
        {
            std::function<bool (int track)> isSelected;
            std::function<void (int track, const juce::ModifierKeys& mods)> selectMore;     // con Ctrl o Mayús
            std::function<void (int track)> select;                                  // masterIndex: el máster
            std::function<void (int track)> showEffects;                              // su pedalera
            std::function<void (int track, juce::Component& target)> showRouting;     // salida y envíos
            std::function<void (int track, const studio::AutomationId&)> showKnobMenu;
            std::function<void (int track)> showTrackMenu;
            std::function<void (int track)> openMastering;
            std::function<void (int track, const BrowserItem&)> dropEffect;
            std::function<std::pair<float, float> (int track)> levels;                // lo que marca su medidor
        };

        MixerPanel (studio::StudioEngine& studio, Callbacks callbacks);
        ~MixerPanel() override;

        /** Al cambiar la canción (pistas, efectos, envíos...). */
        void refresh();
        /** Varias veces por segundo: medidores y mandos. */
        void tick();
        /** Lleva a la vista la tira de una pista. */
        void reveal (int track);

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        class Strip;

        studio::StudioEngine& studio;
        Callbacks calls;
        juce::Viewport viewport;
        juce::Component row;
        std::vector<std::unique_ptr<Strip>> strips;
        std::unique_ptr<Strip> master;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixerPanel)
    };
}
