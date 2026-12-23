#pragma once

#include "dsp/Mastering.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Panel avanzado de la masterización (para quien sabe lo que toca): paso alto con pendiente,
        ecualizador paramétrico de 4 bandas, multibanda con cruces, umbral (o automático), ratio,
        ataque, liberación, ganancia y anchura por banda, compresor de bus con rodilla y filtro
        en la detección, saturación, imagen estéreo y limitador (anticipación, liberación,
        sonoridad y techo exactos). Muestra la reducción de cada compresor del último cálculo.
    */
    class MasteringAdvancedPanel final : public juce::Component
    {
    public:
        MasteringAdvancedPanel();
        ~MasteringAdvancedPanel() override;

        void setAdvanced (const dsp::mastering::Advanced& advanced);
        dsp::mastering::Advanced getAdvanced() const;

        void setLoudness (bool normalize, double targetLufs, double ceilingDbTp);
        bool getNormalize() const;
        double getTargetLufs() const;
        double getCeiling() const;

        /** Reducción de cada compresor y umbrales automáticos del último cálculo. */
        void setReport (const dsp::mastering::Report& report);

        int preferredHeight() const noexcept;

        std::function<void()> onChange;
        std::function<void()> onCopyFromSimple, onSavePreset, onLoadPreset;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Ida y vuelta a JSON (presets de usuario). */
        static juce::var toVar (const dsp::mastering::Advanced& a, bool normalize, double target, double ceiling);
        static bool fromVar (const juce::var& v, dsp::mastering::Advanced& a, bool& normalize, double& target, double& ceiling);

    private:
        struct Knob;
        struct CompRow;
        struct EqRow;

        Knob& knob (const char* name, double min, double max, double step, const char* suffix, double centre, const char* help);
        void changed();

        std::vector<std::unique_ptr<Knob>> knobs;
        std::vector<std::unique_ptr<juce::Label>> headers;
        std::vector<std::unique_ptr<EqRow>> eqRows;
        std::vector<std::unique_ptr<CompRow>> bandRows;
        std::unique_ptr<CompRow> glueRow;

        Knob* highPass = nullptr;
        juce::ComboBox highPassOrder;
        Knob *crossLow = nullptr, *crossHigh = nullptr, *sidechain = nullptr;
        Knob *drive = nullptr, *mix = nullptr, *width = nullptr, *monoBass = nullptr;
        Knob *clip = nullptr, *lookahead = nullptr, *release = nullptr, *target = nullptr, *ceiling = nullptr;
        juce::ToggleButton normalizeToggle;
        juce::TextButton copyButton, saveButton, loadButton;
        juce::Label glueReduction;
        bool updating = false;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MasteringAdvancedPanel)
    };
}
