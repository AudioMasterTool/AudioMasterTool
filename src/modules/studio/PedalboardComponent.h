#pragma once

#include "library/LibraryManager.h"
#include "studio/StudioEngine.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Pedalera de una pista: una fila de pedales (efectos incluidos o plugins
        VST3) que se pueden añadir, quitar, reordenar, puentear con el
        conmutador de pie y ajustar con sus mandos. Los efectos se aplican al
        reproducir y al escuchar la entrada; la grabación siempre es en seco.
    */
    class PedalboardComponent final : public juce::Component,
                                      public juce::DragAndDropTarget,
                                      private juce::ChangeListener,
                                      private juce::Timer
    {
    public:
        PedalboardComponent (studio::StudioEngine& studio, library::LibraryManager& library);
        ~PedalboardComponent() override;

        /** Pista cuya pedalera se muestra (-1 = ninguna, masterTrack = la del máster). */
        void setTrack (int trackIndex);
        int  getTrack() const noexcept { return trackIndex; }
        static constexpr int masterTrack = -2;
        bool isShowingMaster() const noexcept { return trackIndex == masterTrack; }

        /** Cierra las ventanas de plugins y suelta los pedales (antes de quitar la pista). */
        void detach();

        /** Cadena que no es del estudio (el editor de audio). */
        struct External
        {
            fx::EffectChain* chain = nullptr;
            std::shared_ptr<fx::EffectChain> keep;                    // si puede desaparecer mientras se ve
            juce::String description;                                  // texto de la barra
            std::function<double()> sampleRate;                        // para cargar plugins
            std::function<void()> changed;                             // pedales o mandos cambiados
            std::function<void (const juce::XmlElement&)> loadPreset;  // sustituir la cadena por un preset
            std::function<void()> structureChanged;                    // pedales añadidos, quitados o movidos (si no, 'changed')
            std::function<void (const juce::String& key, const juce::String& description)> beforeChange;   // para deshacer (los cambios seguidos con la misma clave van juntos)
        };
        /** Muestra y edita una cadena externa (sin «Voz fácil»). */
        void setExternal (External e);
        bool isExternal() const noexcept { return external.chain != nullptr; }
        /** Vuelve a leer la cadena (tras cambiarla desde fuera). */
        void refresh() { rebuild(); }
        /** Lo mismo, solo si sus pedales ya no son los que se ven (deshacer). */
        void refreshIfChanged() { if (! displayedMatchesChain()) rebuild(); }

        void paint (juce::Graphics&) override;
        void resized() override;

        /** false: sin el botón de plegar (la muestra y la oculta quien la contiene). */
        void setCollapsible (bool c) { collapsible = c; resized(); }
        void setCollapsed (bool collapsed);
        bool isCollapsed() const noexcept { return collapsed; }
        std::function<void (bool)> onCollapseChanged;
        /** Ver la curva de un mando (posición de la pista o StudioEngine::masterIndex). */
        std::function<void (int trackIndex, const studio::AutomationId&)> onShowAutomation;
        static constexpr int collapsedHeight = 46;

        /** Presets de usuario: Documentos/AudioMasterTool/Presets. */
        static juce::File userPresetFolder();

        /** Abre el asistente "Voz fácil" para la pista mostrada. */
        void openVoiceAssistant();
        juce::Component* getVoiceAssistant() const noexcept { return voiceAssistant.getComponent(); }

        /** Añade un efecto incluido o un plugin VST3 a la cadena que se muestra (at: en qué hueco; -1, al final). */
        void addBuiltin (const juce::String& id, int at = -1);
        void addPlugin (const juce::String& identifier, const juce::String& name, int at = -1);

        // Efectos del explorador y pedales de esta u otra pista, en el hueco en el que se sueltan
        bool isInterestedInDragSource (const SourceDetails& details) override;
        void itemDragMove (const SourceDetails& details) override;
        void itemDragExit (const SourceDetails&) override;
        void itemDropped (const SourceDetails& details) override;
        void paintOverChildren (juce::Graphics& g) override;
        /** La pista está congelada: su pedalera se ve pero no se toca. */
        bool isLocked() const;

    private:
        class Pedal;
        class PluginWindow;

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        juce::String targetName() const;
        void rebuild();
        bool displayedMatchesChain() const;
        void showAddMenu();
        void showPresetMenu();
        void removePedal (int index);
        void movePedal (int from, int to);
        void applyPreset (const juce::XmlElement& chainXml);
        void saveUserPreset();
        void chainChanged();
        void timerCallback() override;
        /** La pista para el motor del estudio (el máster es StudioEngine::masterIndex). */
        int engineTrack() const noexcept { return trackIndex == masterTrack ? studio::StudioEngine::masterIndex : trackIndex; }
        /** Antes de un cambio que no es un mando (añadir, quitar, encender...): paso de deshacer. */
        void beforeChange (const juce::String& description);
        /** Pide un archivo para un pedal que usa uno (respuesta al impulso) y lo carga. */
        void chooseFile (std::shared_ptr<fx::ChainSlot> slot);
        std::unique_ptr<juce::FileChooser> fileChooser;
        juce::File lastFileFolder;
        /** Después de añadir, quitar o mover pedales. */
        void structureChanged();
        /** El usuario mueve un mando de un pedal. */
        void moveParam (fx::ChainSlot& slot, int param, float value, const juce::String& undoKey = {});
        void beginGesture (fx::ChainSlot& slot, int param);
        void endGesture (fx::ChainSlot& slot, int param);
        void showKnobMenu (fx::ChainSlot& slot, int param, std::function<void()> typeValue);
        studio::AutomationId automationId (const fx::ChainSlot& slot, int param) const;

        void dragPedal (Pedal& pedal, fx::ChainSlot& slot);
        /** Hueco de la cadena más cercano a esa posición. */
        int gapAt (juce::Point<int> local) const;
        int dropGap = -1;

        studio::StudioEngine& studio;
        library::LibraryManager& libraryManager;
        int trackIndex = -1;
        fx::EffectChain* chain = nullptr;
        External external;

        bool collapsed = false, collapsible = true;
        bool shownLocked = false;
        ui::IconTextButton collapseButton { {}, ui::Icon::chevronLeft };
        juce::Label title;
        ui::IconTextButton addButton { "Pedal", ui::Icon::plus };
        ui::IconTextButton presetButton { "Presets", ui::Icon::folder };
        ui::IconTextButton voiceButton { "Voz", ui::Icon::mic };
        juce::Component::SafePointer<juce::Component> voiceAssistant;
        juce::Label hint;
        juce::Viewport viewport;
        juce::Component strip;
        std::vector<std::unique_ptr<Pedal>> pedals;
        std::vector<fx::ChainSlot*> displayed;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalboardComponent)
    };
}
