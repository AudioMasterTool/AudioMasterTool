#pragma once

#include "studio/StudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace amt::modules
{
    /**
        Curva de automatización de un mando, en su carril debajo de la pista.
        Clic: punto nuevo. Arrastrar: moverlo (Mayús: sin rejilla). Alt y arrastrar entre dos puntos: doblar el
        tramo. Doble clic: quitar el punto. Botón derecho: escribir su valor, forma del tramo, apagar la curva...
    */
    class AutomationEditor final : public juce::Component
    {
    public:
        /** Cómo se pasa de tiempo a píxeles (lo comparte con el resto de pistas). */
        struct View
        {
            std::function<double (double seconds)> secondsToX;
            std::function<double (double x)> xToSeconds;
            std::function<std::int64_t (double seconds, bool free)> snap;
            std::function<double()> sampleRate;
        };

        AutomationEditor (studio::StudioEngine& studio, View view);

        void setTarget (int trackIndex, const studio::AutomationId& id);
        const studio::AutomationId& getId() const noexcept { return id; }
        /** El mando ya no existe (se quitó el pedal o el envío). */
        bool targetExists() const { return studio.describeAutomation (track, id).has_value(); }

        std::function<void()> onHide;
        std::function<void()> onSelect;         // clic: su pista pasa a ser la seleccionada

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

    private:
        std::vector<studio::AutomationPoint> shownPoints() const;
        float xOf (std::int64_t position) const;
        float yOf (const studio::StudioEngine::AutomationInfo& info, float value) const;
        float valueAt (const studio::StudioEngine::AutomationInfo& info, float y) const;
        int pointAt (juce::Point<float> p) const;
        std::int64_t positionAt (float x, bool free) const;
        bool locked() const { return studio.isRecording() || studio.isExporting(); }
        void showMenu (int point, int segment);
        /** El tramo que hay en esa columna (la posición del punto donde empieza), o -1. */
        int segmentAt (float x) const;
        static bool canShape (const studio::StudioEngine::AutomationInfo& info) noexcept;
        void askValue (int point);
        void commit (std::vector<studio::AutomationPoint> points, const juce::String& description);

        studio::StudioEngine& studio;
        View view;
        int track = studio::StudioEngine::masterIndex;
        studio::AutomationId id;

        std::vector<studio::AutomationPoint> editing;    // mientras se arrastra
        int dragged = -1;
        bool added = false, moved = false;
        int bending = -1;                                // tramo que se dobla con Alt
        float bendStart = 0.0f;
        int hovered = -1;
    };
}
