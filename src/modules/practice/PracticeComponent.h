#pragma once

#include "keys/Shortcuts.h"
#include "core/AudioEngine.h"
#include "practice/PracticePlayer.h"
#include "ui/Widgets.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <memory>

namespace amt::modules
{
    /**
        Reproductor de práctica: abre una canción, cambia el tempo sin cambiar el tono
        (y al revés), repite un tramo A-B (con subida de tempo en cada vuelta si se quiere)
        y guarda el resultado en WAV o en el estudio.
    */
    class PracticeComponent final : public juce::Component,
                                    public juce::FileDragAndDropTarget,
                                    private juce::Timer
    {
    public:
        PracticeComponent (AudioEngine& engine, juce::PropertiesFile& settings);
        ~PracticeComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        void saveOnExit();
        /** Carga una canción (en segundo plano). */
        void load (const juce::File& file);
        bool isLoading() const noexcept { return loading; }
        /** Abre una pista ya cargada en memoria (p. ej. la mezcla del separador). */
        void setTrack (std::unique_ptr<practice::Track> track);

        void setLoopPoints (double a, double b, bool enabled);
        double getLoopStart() const noexcept { return loopA; }
        double getLoopEnd() const noexcept { return loopB; }

    private:
        class Waveform;
        class RenderJob;

        void openDialog();
        void showExportMenu();
        void exportAudio (bool toStudio, bool onlyLoop);
        void togglePlay();
        void seekRelative (double seconds);
        void setA();
        void setB();
        void applyLoop();
        void applyTempo (double ratio);
        void applyPitch();
        void refreshControls();
        void timerCallback() override;
        void showMessage (const juce::String& title, const juce::String& text, bool warning = false);

        AudioEngine& engine;
        practice::PracticePlayer& player;
        juce::PropertiesFile& settings;

        std::unique_ptr<Waveform> waveform;
        juce::Label titleLabel, timeLabel, hintLabel;
        juce::Label tempoCaption, pitchCaption, centsCaption, volumeCaption, trainerCaption;
        juce::Slider tempoSlider, pitchSlider, centsSlider, volumeSlider;
        juce::ComboBox trainerBox;

        ui::IconTextButton openButton { {}, ui::Icon::open }, exportButton { {}, ui::Icon::upload };
        ui::IconTextButton playButton { {}, ui::Icon::play }, backButton { {}, ui::Icon::chevronLeft };
        juce::TextButton rewindButton, forwardButton;
        juce::TextButton aButton { "A" }, bButton { "B" }, loopButton, clearLoopButton;
        juce::TextButton tempoDown, tempoUp, tempoReset, pitchReset;

        double loopA = 0.0, loopB = 0.0;
        bool loopOn = false;
        int lastLoopCount = 0;
        bool loading = false;
        bool busy = false;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        keys::Watcher keyTexts;              // los textos que enseñan teclas

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PracticeComponent)
    };
}
