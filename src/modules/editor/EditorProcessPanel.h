#pragma once

#include "modules/editor/EditorProcessing.h"
#include "modules/studio/PedalboardComponent.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Panel «Procesar» del editor de audio: volumen, panorama, tempo, tono, ajuste fino y
        velocidad con mandos, y una pedalera de efectos (en su propia ventana, para que la onda
        conserve su altura). Con «Escuchar con los cambios» se oye todo al reproducir; «Aplicar»
        lo escribe en la selección (o en todo el archivo).
    */
    class EditorProcessPanel final : public juce::Component
    {
    public:
        EditorProcessPanel (studio::StudioEngine& studio, library::LibraryManager& library);
        ~EditorProcessPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        editorfx::Settings getSettings() const;
        void setSettings (const editorfx::Settings& s);

        bool isPreviewOn() const noexcept { return previewToggle.getToggleState(); }
        void setPreviewOn (bool on);

        /** Panorama solo en estéreo; texto del botón según haya selección; nada mientras trabaja. */
        void update (bool hasAudio, bool stereo, bool hasSelection, bool idle, bool hasChanges);
        /** Nombres de los efectos activos (para el resumen del panel). */
        void setEffectsSummary (const juce::StringArray& activeEffects, int totalEffects);

        /** Ventana de la pedalera. */
        void showEffectsWindow();
        void hideEffectsWindow();
        bool isEffectsWindowVisible() const noexcept;
        juce::Component* getEffectsWindow() const noexcept;

        void setCollapsed (bool collapsed);
        bool isCollapsed() const noexcept { return collapsed; }
        static constexpr int collapsedHeight = 46, openHeight = 150;

        PedalboardComponent& getPedalboard() noexcept { return pedalboard; }

        std::function<void()> onChange;           // algún mando
        std::function<void()> onPreviewToggled;
        std::function<void()> onApply;
        std::function<void()> onReset;
        std::function<void()> onCollapseChanged;

    private:
        struct Knob;
        class EffectsWindow;
        Knob& addKnob (const char* name, double min, double max, double step, double centre, double reset, const char* help);

        bool collapsed = false;
        ui::IconTextButton collapseButton { {}, ui::Icon::chevronLeft };
        juce::Label title, hint;
        juce::ToggleButton previewToggle;
        juce::TextButton resetButton, applyButton, effectsButton;
        juce::Label effectsTitle, effectsSummary;
        std::vector<std::unique_ptr<Knob>> knobs;
        Knob *gain = nullptr, *pan = nullptr, *tempo = nullptr, *semitones = nullptr, *cents = nullptr, *speed = nullptr;
        PedalboardComponent pedalboard;
        std::unique_ptr<EffectsWindow> effectsWindow;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EditorProcessPanel)
    };
}
