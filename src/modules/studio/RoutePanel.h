#pragma once

#include "studio/StudioEngine.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /** Salida y envíos de una pista (o de un bus), en una burbuja junto a su botón. */
    class RoutePanel final : public juce::Component,
                             private juce::ChangeListener,
                             private juce::Timer
    {
    public:
        RoutePanel (studio::StudioEngine& studio, int trackIndex);
        ~RoutePanel() override;

        /** Ver la curva de un envío. */
        std::function<void (int trackIndex, const studio::AutomationId&)> onShowAutomation;

        void paint (juce::Graphics&) override;
        void resized() override;

    private:
        struct SendRow;
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;
        void rebuild();
        int track() const { return studio.trackIndexForId (trackId); }
        /** Crea un bus y manda la pista: por él, o una copia con un envío. */
        void createBus (bool asOutput);

        studio::StudioEngine& studio;
        const int trackId;
        juce::String structure;                       // qué se está enseñando, para no rehacerlo al arrastrar
        juce::Label title, outputLabel, hint;
        juce::ComboBox output, addBox;
        std::vector<std::unique_ptr<SendRow>> rows;
        static constexpr int rowHeight = 30, width = 380;
        static constexpr int directItem = 1, newBusItem = 2, firstBusItem = 10;
    };
}
