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
        Instrumentos virtuales: biblioteca (VST3, SFZ, SoundFont), instrumentos
        cargados y teclado en pantalla. Suenan con cualquier teclado MIDI
        conectado, con el ratón o con el teclado del ordenador.

        Se pueden cargar varios a la vez (capas), cada uno con su tramo de teclas y
        su octava. Los controles de la derecha son los de la capa elegida.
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
            void paintOverChildren (juce::Graphics&) override;
            juce::String getWhiteNoteText (int midiNoteNumber) override;

            /**
                Suelta las teclas que el componente cree pulsadas (ratón y teclado del ordenador).
                Hay que llamarlo antes de cambiar la octava del teclado del ordenador: el componente
                calcula la nota al soltar con la octava nueva y la que sonaba no se apagaría nunca.
            */
            void releaseAllKeys();

            /** Tramo de una capa, que se marca con su color encima de las teclas. */
            struct Zone { int low, high; juce::Colour colour; };
            std::vector<Zone> zones;
        };

        /** Un instrumento cargado. Su tramo, octava y silencio están en el LayerRack. */
        struct Layer
        {
            int id = 0;                 // no se repite: identifica la capa mientras se carga algo
            int slot = 0;               // hueco del LayerRack
            juce::String source;        // "builtin" o "sfz|ruta", "sf2|ruta", "vst3i|identificador"
            juce::String loadingName;   // vacío si no se está cargando nada
            double volume = 75.0;
            juce::String state;         // últimos ajustes conocidos del plugin (base64)
            int program = -1;           // programa guardado del SoundFont
        };

        /** Fila con las capas: se pulsa una para elegirla. */
        class LayerStrip;

        /** Dónde se pone una capa nueva respecto a la elegida. */
        enum class Placement { left, right, over };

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

        /** Carga un instrumento en una capa; state es el estado guardado del plugin y program, el del SoundFont (-1: ninguno). */
        void loadEntry (int layerId, const library::LibraryEntry& entry, const juce::String& state = {}, int program = -1);
        void loadBuiltin();
        void install (int layerId, std::unique_ptr<instruments::Instrument> instrument, const juce::String& source);

        Layer& selectedLayer()                       { return layers[static_cast<size_t> (selected)]; }
        Layer* layerWithId (int id);
        instruments::InstrumentHost& hostOf (const Layer& layer);
        juce::Colour colourOf (const Layer& layer) const;
        juce::String nameOf (const Layer& layer);
        int  createLayer();                          // índice de la capa nueva, o -1 si no caben más
        void showAddLayerMenu();
        void addLayer (Placement placement);
        void removeSelectedLayer();
        void selectLayer (int index);
        void applyVolume (Layer& layer);
        void layersChanged();                        // tramos, silencios o número de capas
        void restoreLayers();
        void saveLayers();
        /** Guarda los ajustes que un plugin tiene ahora, para cuando se vuelva a cargar. */
        void rememberPluginState (Layer& layer);
        void openEditor();
        void closeEditor();
        void openKeyMap();
        /** Cierra la ventana de teclas (preguntando antes si hay cambios sin guardar). */
        void requestCloseKeyMap();
        void offerNoteToKeyMap (int key);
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
        juce::Label playerHeader, keysCaption, keysDash, octaveCaption, programCaption, volumeCaption, midiCaption;
        juce::ComboBox programBox, lowKeyBox, highKeyBox, octaveBox;
        juce::Slider volumeSlider;
        ui::IconTextButton editorButton, keysButton, panicButton, builtinButton, addLayerButton, muteLayerButton, removeLayerButton;
        juce::String instrumentName, instrumentKind, midiText;
        std::vector<Layer> layers;                   // nunca vacío después del constructor
        int selected = 0, nextLayerId = 1;
        bool restoring = false;
        std::unique_ptr<LayerStrip> layerStrip;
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
        int keyMapLayer = 0;                         // id de la capa cuyas teclas se cambian
        std::unique_ptr<PluginWindow> pluginWindow;
        int pluginWindowLayer = 0;                   // id de la capa a la que pertenece
        std::unique_ptr<juce::FileChooser> chooser;

        juce::Rectangle<int> libraryPlate, playerPlate, keyboardPlate, displayBounds, meterBounds, midiLampBounds;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (InstrumentsComponent)
    };
}
