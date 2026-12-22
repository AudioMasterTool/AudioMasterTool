#pragma once

#include "core/AudioEngine.h"
#include "core/DeviceHub.h"
#include "library/LibraryManager.h"
#include "ui/Widgets.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Instrumentos virtuales: biblioteca (VST3, SFZ, SoundFont), instrumento
        activo y teclado en pantalla. El instrumento suena con cualquier teclado
        MIDI conectado, con el ratón o con el teclado del ordenador.
    */
    class InstrumentsComponent final : public juce::Component,
                                       private juce::ListBoxModel,
                                       private juce::ChangeListener,
                                       private juce::MidiKeyboardState::Listener,
                                       private juce::Timer
    {
    public:
        InstrumentsComponent (AudioEngine& engine, DeviceHub& hub, library::LibraryManager& library,
                              juce::PropertiesFile& settings);
        ~InstrumentsComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void visibilityChanged() override;
        bool keyPressed (const juce::KeyPress&) override;

        /** Hay teclas de un SFZ cambiadas en su ventana y sin guardar. */
        bool hasUnsavedKeys() const;

    private:
        /** Teclado con los nombres Do, Re, Mi... y colores del tema. */
        class Keyboard final : public juce::MidiKeyboardComponent
        {
        public:
            explicit Keyboard (juce::MidiKeyboardState& keyboardState);
            juce::String getWhiteNoteText (int midiNoteNumber) override;

            /**
                Suelta las teclas que el componente cree pulsadas (ratón y teclado del ordenador).
                Hay que llamarlo antes de cambiar la octava del teclado del ordenador: el componente
                calcula la nota al soltar con la octava nueva y la que sonaba no se apagaría nunca.
            */
            void releaseAllKeys();
        };

        /** Ventana con la interfaz propia de un plugin. */
        class PluginWindow;
        /** Ventana para cambiar las teclas de un SFZ. */
        class KeyMapWindow;

        // ListBoxModel
        int  getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
        void returnKeyPressed (int lastRowSelected) override;
        juce::String getTooltipForRow (int row) override;

        // MidiKeyboardState::Listener (teclado en pantalla y del ordenador)
        void handleNoteOn (juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber, float velocity) override;
        void handleNoteOff (juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber, float velocity) override;

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;

        void refreshList();
        void refreshScanStatus();
        void refreshInstrumentInfo();
        const library::LibraryEntry* entryForRow (int row) const;

        void loadEntry (const library::LibraryEntry& entry);
        void loadBuiltin();
        void install (std::unique_ptr<instruments::Instrument> instrument);
        void restoreLastInstrument();
        void saveCurrentPluginState();
        void openEditor();
        void closeEditor();
        void openKeyMap();
        /** Cierra la ventana de teclas (preguntando antes si hay cambios sin guardar). */
        void requestCloseKeyMap();
        void sendNote (int note, bool on, float velocity = 0.8f);
        void showScanMenu();
        void showFoldersDialog();
        void shiftOctave (int delta);
        /** Suelta todo lo que se toca desde la página (teclas y notas del teclado en pantalla). */
        void releaseScreenKeyboard();

        AudioEngine& engine;
        DeviceHub& hub;
        library::LibraryManager& libraryManager;
        juce::PropertiesFile& settings;

        // --- Biblioteca ---------------------------------------------------------
        juce::Label libraryHeader, scanLabel, emptyHint;
        juce::TextEditor searchBox;
        juce::ComboBox filterBox;
        ui::IconTextButton foldersButton, scanButton, loadButton;
        juce::ListBox list { "Biblioteca", this };
        std::vector<std::size_t> visibleRows;

        // --- Instrumento activo -------------------------------------------------
        juce::Label playerHeader, programCaption, volumeCaption, midiCaption;
        juce::ComboBox programBox;
        juce::Slider volumeSlider;
        ui::IconTextButton editorButton, keysButton, panicButton, builtinButton;
        juce::String instrumentName, instrumentKind, statusText, midiText;
        bool loading = false;
        float outputLevel = 0.0f, midiFlash = 0.0f;
        juce::uint32 lastMidiCount = 0;

        // --- Teclado ------------------------------------------------------------
        juce::MidiKeyboardState keyboardState;
        Keyboard keyboard { keyboardState };
        ui::IconTextButton octaveDown, octaveUp;
        juce::Label keyboardHint;
        int baseOctave = 4;
        bool echoingExternal = false;

        std::unique_ptr<KeyMapWindow> keyMapWindow;
        std::unique_ptr<PluginWindow> pluginWindow;
        std::unique_ptr<juce::FileChooser> chooser;

        juce::Rectangle<int> libraryPlate, playerPlate, keyboardPlate, displayBounds, meterBounds, midiLampBounds;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentsComponent)
    };
}
