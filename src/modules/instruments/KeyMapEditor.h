#pragma once

#include "sfz/SfzFile.h"
#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Teclas de un SFZ: lista de sus sonidos y en qué teclas suena cada uno, para cambiarlas.
        El archivo original no se modifica: los cambios se guardan a su lado (sfzfile::changesFileFor)
        y se aplican al cargarlo desde cualquier parte del programa.
    */
    class KeyMapEditor final : public juce::Component,
                               private juce::ListBoxModel
    {
    public:
        /** Lee el archivo y sus cambios. Si no se puede, isValid() es false. */
        explicit KeyMapEditor (const juce::File& sfz);
        ~KeyMapEditor() override;

        bool isValid() const noexcept { return ! rows.empty(); }
        const juce::File& getFile() const noexcept { return file; }
        bool hasUnsavedChanges() const noexcept { return dirty; }
        /** Guarda los cambios junto al SFZ (o quita ese archivo si no queda ninguno). */
        bool save();

        /** Una nota tocada en un teclado MIDI o en pantalla: si se está eligiendo tecla, la usa. */
        void notePlayed (int note);

        std::function<void()> onSaved;                      // hay que volver a cargar el instrumento
        std::function<void (int note, bool on)> onPreview;  // tocar una tecla del dibujo

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

    private:
        /** Las 128 teclas, con las del sonido elegido marcadas. */
        class KeysView;

        struct Row
        {
            sfzfile::Sound original;
            int low = 0, high = 127, root = 60;
            bool onKeyboard = true;
            int transpose = 0;      // solo si la nota original la dice la muestra

            bool changed() const noexcept
            {
                return low != original.low || high != original.high || root != original.root
                    || onKeyboard != original.onKeyboard || transpose != 0;
            }
        };

        int  getNumRows() override { return static_cast<int> (rows.size()); }
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        void selectedRowsChanged (int lastRowSelected) override;
        juce::String getTooltipForRow (int row) override;

        std::vector<sfzfile::KeyChange> currentChanges() const;
        Row* selectedRow();
        void edited();
        void refreshControls();
        void move (int semitones);
        void placeOnKey (int note);
        void setPlacing (bool shouldPlace);
        void restore (bool all);

        juce::File file;
        sfzfile::Document document;
        std::vector<Row> rows;
        bool dirty = false, placing = false, updating = false;

        juce::Label intro, status, fromCaption, toCaption, rootCaption;
        juce::ListBox list { "Sonidos", this };
        juce::ComboBox fromBox, toBox, rootBox;
        juce::ToggleButton enabledToggle;
        juce::TextButton octaveDown, semitoneDown, semitoneUp, octaveUp;
        ui::IconTextButton placeButton, restoreButton, restoreAllButton, saveButton;
        std::unique_ptr<KeysView> keys;
        juce::TooltipWindow tooltips { this };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeyMapEditor)
    };
}
