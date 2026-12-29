#pragma once

#include "keys/Shortcuts.h"
#include "core/AudioEngine.h"
#include "library/LibraryManager.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Caja de ritmos: rejilla de pasos por carril, 16 patrones (A-P) con su
        propio compás, figura y swing, modo canción, kit sintetizado o cualquier
        instrumento de la biblioteca, sincronía con el estudio y exportación a
        WAV, MIDI o a una pista del estudio.
    */
    class DrumMachineComponent final : public juce::Component,
                                       private juce::Timer,
                                       private juce::ChangeListener
    {
    public:
        DrumMachineComponent (AudioEngine& engine, library::LibraryManager& library, juce::PropertiesFile& settings);
        ~DrumMachineComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

        /** Al cerrar el programa: guarda la sesión. */
        void saveOnExit();

    private:
        class Grid;
        class SequenceStrip;
        class PluginWindow;

        void timerCallback() override;
        void changeListenerCallback (juce::ChangeBroadcaster*) override;

        void refreshControls();
        void selectPattern (int index);
        void applyShapeControls();
        void showSoundMenu();
        void showPresetMenu();
        void showCopyMenu();
        void showFileMenu();
        void showExportMenu();
        void showLaneMenu (int lane);
        void chooseSample (int lane);
        /** Archivos de audio: el primero, a ese carril, y los demás a los siguientes (se añaden los que falten). */
        void loadSamplesFrom (int lane, const juce::StringArray& files);
        void warnMissingSamples();
        void sendToStudio();
        void exportWav();
        void exportMidi();
        void loadInstrument (const library::LibraryEntry& entry, int program, const juce::String& state = {});
        void restoreInstrument();
        void openPluginEditor();
        void saveSessionFile() const;
        juce::File sessionFile() const;
        static juce::File rhythmsFolder();
        void render (int repeats, std::function<void (juce::AudioBuffer<float>&, juce::String)> done, double tempo = 0.0);
        void showMessage (const juce::String& title, const juce::String& text, bool warning = true);

        AudioEngine& engine;
        drums::DrumEngine& drums;
        library::LibraryManager& libraryManager;
        juce::PropertiesFile& settings;

        // Transporte y sonido
        ui::IconTextButton playButton { {}, ui::Icon::play };
        juce::Slider tempoSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::ComboBox modeBox;
        juce::ToggleButton loopToggle;
        ui::IconTextButton soundButton { {}, ui::Icon::piano };
        ui::IconTextButton editorButton { "Interfaz", ui::Icon::window };
        juce::Slider volumeKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
        ui::IconTextButton fileButton { "Archivo", ui::Icon::folder };
        ui::IconTextButton exportButton { "Exportar", ui::Icon::upload };
        ui::IconTextButton studioButton { "Al estudio", ui::Icon::studio };
        juce::Label tempoCaption, modeCaption, soundCaption, volumeCaption;

        // Patrón
        std::vector<std::unique_ptr<juce::TextButton>> patternButtons;
        juce::ComboBox beatsBox, unitBox, stepsBox, barsBox;
        juce::Slider swingSlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };
        juce::Label beatsCaption, stepsCaption, barsCaption, swingCaption, patternCaption;
        ui::IconTextButton presetButton { "Ritmos", ui::Icon::star };
        ui::IconTextButton copyButton { "Copiar", ui::Icon::plus };
        ui::IconTextButton clearButton { "Borrar", ui::Icon::trash };
        ui::IconTextButton addLaneButton { "Carril", ui::Icon::plus };

        std::unique_ptr<Grid> grid;
        juce::Viewport gridViewport;
        std::unique_ptr<SequenceStrip> sequence;
        juce::Label sequenceCaption;

        std::unique_ptr<PluginWindow> pluginWindow;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::Rectangle<int> transportArea, patternArea, gridArea, sequenceArea, meterArea;
        float level = 0.0f;
        bool loadingInstrument = false;
        bool busy = false;
        int lastActivePattern = -1;
        juce::String soundName;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        keys::Watcher keyTexts;              // los textos que enseñan teclas

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumMachineComponent)
    };
}
