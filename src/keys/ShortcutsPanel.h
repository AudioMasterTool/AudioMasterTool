#pragma once

#include "keys/Shortcuts.h"
#include "ui/Widgets.h"

namespace amt::keys
{
    /**
        Ver, buscar y cambiar los atajos de todas las herramientas, elegir los de otro programa y guardar o abrir
        una configuración entera.
    */
    class ShortcutsPanel final : public juce::Component,
                                 private juce::ListBoxModel,
                                 private juce::ChangeListener
    {
    public:
        explicit ShortcutsPanel (const juce::String& area = {});
        ~ShortcutsPanel() override;

        void showArea (const juce::String& area);
        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;

        /** La ventana de atajos (una para todo el programa), abierta en un área. */
        static void showWindow (const juce::String& area = {});
        static void closeWindow();
        /** Al salir del programa: la quita ya, antes que el aspecto que usa. */
        static void destroyWindow();

    private:
        class RowView;
        struct Row { const Area* area; const Command* command; };        // sin orden: el título de un área
        enum class Waiting { nothing, replace, add, search };

        int getNumRows() override { return static_cast<int> (rows.size()); }
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override {}
        juce::Component* refreshComponentForRow (int row, bool selected, juce::Component* existing) override;
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void rebuild();
        void refreshBoxes();
        void wait (Waiting what, int row = -1);
        void say (const juce::String& message);
        void fileMenu();

        std::vector<Row> rows;
        Waiting waiting = Waiting::nothing;
        int waitingRow = -1;
        juce::KeyPress wantedKey;                // buscando por tecla
        juce::Label status, areaCaption, dawCaption, djCaption;
        juce::ComboBox areaBox, dawBox, djBox;
        juce::TextEditor search;
        juce::TextButton byKeyButton, resetButton, fileButton;
        juce::ListBox list;
        std::unique_ptr<juce::FileChooser> chooser;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShortcutsPanel)
    };
}
