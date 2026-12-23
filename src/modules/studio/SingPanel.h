#pragma once

#include "singing/VocalTake.h"
#include "studio/StudioEngine.h"

#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <memory>

namespace amt::modules
{
    /**
        Cantar una letra con la melodía de una toma MIDI. Enseña al escribir qué sílaba va en cada nota,
        instala la voz si falta (con sus condiciones de uso delante) y deja lo cantado como una toma de audio.
        Abierta sobre una toma ya cantada, recupera su letra y sus ajustes para cambiarlos.
    */
    class SingPanel final : public juce::Component,
                            private juce::Timer
    {
    public:
        SingPanel (studio::StudioEngine& studio, juce::PropertiesFile& settings, int trackIndex, int clipIndex);
        ~SingPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        std::function<void()> onClose;

        // Para el anfitrión y las pruebas
        juce::String getError() const { return error; }
        void setLyrics (const juce::String& text);
        const singing::VocalPlan& getPlan() const noexcept { return plan; }

    private:
        class SingJob;
        class InstallJob;

        void timerCallback() override;
        singing::VocalSettings currentSettings() const;
        void applySettings (const singing::VocalSettings& s);
        void replan();
        void refreshVoice();
        void fillTargets();
        void askAndInstall (const juce::File& zip);
        void install (const juce::File& zip);
        void sing();
        void rememberSettings();
        void showMessage (const juce::String& title, const juce::String& text, bool warning);

        studio::StudioEngine& studio;
        juce::PropertiesFile& settings;
        juce::File project;
        std::vector<singing::MelodyNote> melody;
        std::int64_t melodyStart = 0;               // muestras del proyecto
        int targetTrackId = 0;                      // Track::id (0: pista nueva)
        int replacedClip = 0;                       // toma que se está cambiando (0: ninguna)
        juce::String error;
        std::vector<singing::SingOptions::Point> breathCurve, tensionCurve;
        singing::VocalPlan plan;
        std::shared_ptr<const singing::VoiceBank> bank;
        std::shared_ptr<singing::Singer> singer = std::make_shared<singing::Singer>();
        bool busy = false;

        juce::Label titleLabel, lyricsLabel, helpLabel, planLabel, statusLabel, voiceLabel, creditLabel, languageLabel, octaveLabel, targetLabel;
        juce::TextEditor lyricsEditor, planView;
        juce::ComboBox languageBox, octaveBox, targetBox;
        juce::ToggleButton draftToggle;
        struct Knob
        {
            juce::Label label;
            juce::Slider slider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        };
        Knob expression, breath, tension, gender;
        juce::TextButton installButton, zipButton, termsButton, removeButton, singButton, closeButton;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SingPanel)
    };
}
