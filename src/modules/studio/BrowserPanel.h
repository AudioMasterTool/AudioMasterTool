#pragma once

#include "library/LibraryManager.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <optional>
#include <vector>

namespace amt::modules
{
    /** Algo del explorador que se puede arrastrar a la canción. */
    struct BrowserItem
    {
        enum class Kind
        {
            input,          // entrada de audio: 'number' (desde 0) y 'stereo'
            builtin,        // sonido incluido: 'id' = builtin, synth o builtin-drums
            instrument,     // de la biblioteca: 'number' = EntryKind, 'id' = ubicación
            drumMachine,    // grabar lo que toca la caja de ritmos
            bus,
            folder,
            vca,
            trackPreset,    // 'id' = archivo
            effect,         // pedal incluido: 'id'
            effectPlugin,   // VST3: 'id'
            rhythm,         // 'number' = posición en drums::rhythmPresets()
            file,           // audio o MIDI: 'id' = ruta
            system          // grabar lo que suena en el ordenador (un vídeo...)
        };
        Kind kind = Kind::file;
        juce::String id, name;
        int number = 0;
        bool stereo = false;

        /** Suena con notas MIDI (y no con audio de una entrada). */
        bool isMidi() const noexcept { return kind == Kind::builtin || kind == Kind::instrument || kind == Kind::rhythm; }
        bool isEffect() const noexcept { return kind == Kind::effect || kind == Kind::effectPlugin; }

        juce::var toVar() const;
        static std::optional<BrowserItem> fromVar (const juce::var& v);
    };

    /**
        Explorador del Estudio, a la derecha: instrumentos (reales y MIDI), efectos, ritmos y archivos. Todo se
        arrastra a las pistas; con doble clic (o Intro) se pone en la pista elegida o en una nueva.
    */
    class BrowserPanel final : public juce::Component,
                               private juce::ListBoxModel,
                               private juce::ChangeListener
    {
    public:
        enum class Tab { instruments, effects, loops, files };

        BrowserPanel (library::LibraryManager& library, juce::PropertiesFile& settings);
        ~BrowserPanel() override;

        std::function<int()> numInputs;
        std::function<juce::File()> projectFolder;
        std::function<juce::Array<juce::File>()> trackPresets;
        std::function<void (const BrowserItem&)> onUse;
        /** Escuchar un archivo (vacío: callar). */
        std::function<void (const juce::File&)> onPreview;
        std::function<bool()> isPreviewing;

        void setTab (Tab newTab);
        Tab getTab() const noexcept { return tab; }
        /** Enseña los instrumentos MIDI para ponerle uno a esa pista: mientras dure, el doble clic se lo cambia. */
        void chooseSoundFor (const juce::String& trackName);
        /** Vuelve a lo normal (también al cambiar de pestaña). */
        void stopChoosing();
        bool isChoosingSound() const noexcept { return choosing; }
        void focusSearch() { search.grabKeyboardFocus(); }
        /** Vuelve a mirar qué hay (entradas, biblioteca, presets, archivos). */
        void refresh();
        /** El archivo que se escuchaba ha terminado. */
        void previewChanged();

        void paint (juce::Graphics&) override;
        void paintOverChildren (juce::Graphics&) override;
        void resized() override;

        static bool isMediaFile (const juce::File& file);

    private:
        struct Row
        {
            enum class Type { section, item, folder } type = Type::item;
            juce::String title, detail;
            juce::String section;              // a qué apartado pertenece (o el suyo)
            int count = 0;
            ui::Icon icon = ui::Icon::none;
            BrowserItem item;
            juce::File folder;
        };

        int getNumRows() override { return static_cast<int> (rows.size()); }
        void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override;
        void listBoxItemClicked (int row, const juce::MouseEvent& e) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent& e) override;
        void returnKeyPressed (int row) override;
        void selectedRowsChanged (int row) override;
        juce::var getDragSourceDescription (const juce::SparseSet<int>& selected) override;
        juce::String getTooltipForRow (int row) override;
        void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

        void rebuild();
        void updateHint();
        void addSection (const juce::String& name, std::vector<Row> content, bool closedAtFirst);
        void fillInstruments();
        void fillEffects();
        void fillLoops();
        void fillFiles();
        void use (int row);
        void togglePreview();
        void goTo (const juce::File& newFolder);
        void fillPlaces();
        const Row* rowAt (int row) const { return juce::isPositiveAndBelow (row, static_cast<int> (rows.size())) ? &rows[static_cast<size_t> (row)] : nullptr; }

        library::LibraryManager& libraryManager;
        juce::PropertiesFile& settings;
        Tab tab = Tab::instruments;
        bool choosing = false;                         // eligiendo el instrumento de 'choosingFor'
        juce::String choosingFor;
        int kindBefore = 1;                            // lo que filtraba la lista antes de elegir
        std::vector<Row> rows;
        std::map<juce::String, bool> closed;          // apartados plegados
        juce::File folder;
        std::vector<juce::File> places;

        juce::TextButton tabs[4];
        juce::TextEditor search;
        juce::ComboBox kindBox, placeBox;
        ui::IconTextButton upButton { {}, ui::Icon::chevronLeft };
        ui::IconTextButton previewButton { {}, ui::Icon::play };
        /** Lo que se ve bajo el ratón al arrastrar: el nombre sobre un fondo opaco. */
        class List final : public juce::ListBox
        {
        public:
            explicit List (BrowserPanel& p) : panel (p) {}
            juce::ScaledImage createSnapshotOfRows (const juce::SparseSet<int>& selected, int& x, int& y) override;
        private:
            BrowserPanel& panel;
        };
        List list { *this };
        juce::Label hint;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BrowserPanel)
    };
}
