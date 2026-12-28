#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /** Lo que se puede hacer en el Estudio con el teclado. */
    enum class StudioCommand
    {
        none, play, record, toStart, tapTempo, capture, loop, click,
        undo, redo, cut, copy, paste, duplicate, remove, split, selectAll, selectTrack,
        marker, nextMarker, previousMarker, write, taller, shorter, zoomIn, zoomOut,
        save, saveAs, exportMix, addTrack, meters, mono, dim,
        newProject, openProject, importFile, masterMix, masterTrack,
        showMixer, showEditor, showEffects, showBrowser, browseInstruments, browseEffects, browseLoops, browseFiles,
        toolArrow, toolRange, toolSplit, toolErase, toolPaint, snap,
        mute, solo, arm, monitor, automation, loopSelection, zoomFull, zoomSelection
    };

    /**
        Atajos de teclado del Estudio. Hay un juego de teclas como el de Studio One, otro como el de Pro Tools y el que
        tenía este programa. Sobre el elegido se puede cambiar cualquiera: en los ajustes solo se
        guarda lo que cambia (así, los que se añadan en otra versión llegan a todos).
    */
    class StudioShortcuts
    {
    public:
        explicit StudioShortcuts (juce::PropertiesFile& settings);

        struct Info
        {
            StudioCommand command;
            const char* id;                  // en los ajustes
            const char* name;                // en español (se traduce al enseñarlo)
            const char* group;
            std::vector<juce::KeyPress> classic;     // las de siempre: son las que llevan escritas los textos
            std::vector<juce::KeyPress> studioOne;
            std::vector<juce::KeyPress> proTools;
        };
        enum class Scheme { studioOne, proTools, classic };
        Scheme getScheme() const noexcept { return scheme; }
        /** Pone todas las teclas de ese juego (también las que se hubieran cambiado). */
        void setScheme (Scheme newScheme);
        static const std::vector<Info>& all();
        static const Info& info (StudioCommand command);

        /** La orden de esa tecla, o none. */
        StudioCommand find (const juce::KeyPress& key) const;
        const std::vector<juce::KeyPress>& keysFor (StudioCommand command) const;
        bool isDefault (StudioCommand command) const;

        /** Pone una tecla (vacía: ninguna). Se la quita a la orden que la tuviera. */
        void set (StudioCommand command, const juce::KeyPress& key);
        void reset (StudioCommand command);
        void resetAll();
        std::function<void()> onChange;

        /** Por qué no se puede usar esa tecla (la usa el programa para otra cosa), o vacío. */
        static juce::String reserved (const juce::KeyPress& key);
        /** «Ctrl+Mayús+Z», «Supr», «Espacio»: como se escriben en los menús. */
        static juce::String text (const juce::KeyPress& key);
        /** La primera tecla de una orden, o vacío si no tiene. */
        juce::String text (StudioCommand command) const;
        /**
            Un texto ya traducido que lleva escrita la tecla de serie («Dividir en el cursor (S)») con la que tiene ahora.
            Sin tecla, desaparece el paréntesis.
        */
        juce::String withKey (const juce::String& translated, StudioCommand command) const;

    private:
        void load();
        void save();
        const std::vector<juce::KeyPress>& defaultsFor (const Info& i) const noexcept;

        Scheme scheme = Scheme::studioOne;

        juce::PropertiesFile& settings;
        std::vector<std::vector<juce::KeyPress>> keys;       // en el orden de all()
    };

    /** Lista de atajos para verlos y cambiarlos. */
    class ShortcutsPanel final : public juce::Component,
                                 private juce::ListBoxModel
    {
    public:
        explicit ShortcutsPanel (StudioShortcuts& shortcuts);
        ~ShortcutsPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;

    private:
        class Row;
        int getNumRows() override;
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
        juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;
        void startLearning (int index);
        void refresh (const juce::String& message = {});

        StudioShortcuts& shortcuts;
        int learning = -1;                   // posición en all() de la orden que espera una tecla
        juce::Label intro, status, schemeCaption;
        juce::ComboBox schemeBox;
        juce::ListBox list;
        juce::TextButton resetAllButton;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShortcutsPanel)
    };
}
