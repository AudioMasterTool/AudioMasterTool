#pragma once

#include "tags/AudioTags.h"
#include "ui/Widgets.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Editor de etiquetas: título, artista, álbum, año, pista, género, carátula... de MP3, FLAC,
        Ogg, Opus, M4A, WAV, AIFF y más (TagLib). Varios archivos a la vez, numerar pistas,
        rellenar desde el nombre del archivo y renombrar archivos desde las etiquetas.
        Nada se escribe en disco hasta «Guardar».
    */
    class TagsComponent final : public juce::Component,
                                public juce::FileDragAndDropTarget,
                                private juce::ListBoxModel
    {
    public:
        explicit TagsComponent (juce::PropertiesFile& settings);
        ~TagsComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        bool hasUnsavedChanges() const;

        // --- Estado y operaciones (también para las pruebas) ---------------------------
        struct Entry
        {
            tags::FileInfo info;           // lo que hay en el disco
            tags::TagSet edited;           // lo que se guardará
            bool isDirty() const { return edited != info.tags; }
        };

        /** Añade archivos (y las carpetas, con sus subcarpetas). Devuelve cuántos se añadieron. */
        int addFiles (const juce::Array<juce::File>& files);
        int getNumEntries() const noexcept { return static_cast<int> (entries.size()); }
        const Entry& getEntry (int index) const { return entries[static_cast<size_t> (index)]; }
        void selectRows (const std::vector<int>& rows);
        std::vector<int> selectedRows() const;
        void removeSelected();

        /** Pone un campo en todos los seleccionados. */
        void setField (tags::Field field, const juce::String& value);
        /** Valor común de los seleccionados (vacío si difieren; 'differs' lo indica). */
        juce::String commonValue (tags::Field field, bool* differs = nullptr) const;
        void setCover (const tags::Picture& picture);
        void removeCover();

        void numberTracks();
        /** Rellena desde el nombre del archivo; devuelve cuántos encajaron con el patrón. */
        int fillFromFileNames (const juce::String& pattern);
        /** Renombra los archivos seleccionados; devuelve un resumen (y cuántos se renombraron). */
        juce::String renameFromTags (const juce::String& pattern, int* renamed = nullptr);
        /** Vacía los campos y la carátula de los seleccionados (se escribe al guardar). */
        void clearSelected();
        /** Descarta los cambios sin guardar de los seleccionados (o de todos si no hay selección). */
        void revertSelected();

        /** Guarda todos los cambios (bloquea si 'background' es false). Devuelve el resumen de errores. */
        juce::String saveAll (bool background = true);

    private:
        class FileList;
        class CoverView;
        struct FieldEditor;

        // ListBoxModel
        int getNumRows() override { return getNumEntries(); }
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        void selectedRowsChanged (int lastRowSelected) override;
        void deleteKeyPressed (int lastRowSelected) override;
        juce::String getTooltipForRow (int row) override;

        void addFilesDialog (bool folder);
        void showToolsMenu();
        void askPattern (bool rename);
        void chooseCover();
        void exportCover();
        void refreshEditors();
        void refreshAll();
        void showMessage (const juce::String& title, const juce::String& text, bool warning = false);

        juce::PropertiesFile& settings;
        std::vector<Entry> entries;
        bool busy = false;

        juce::Label titleLabel, infoLabel, statusLabel, headerLabel;
        ui::IconTextButton addButton { "Archivos", ui::Icon::plus }, folderButton { "Carpeta", ui::Icon::folder };
        ui::IconTextButton saveButton { "Guardar", ui::Icon::save };
        juce::TextButton removeButton, revertButton, toolsButton;
        std::unique_ptr<FileList> list;
        std::vector<std::unique_ptr<FieldEditor>> fields;
        juce::ComboBox genreBox;
        juce::Label genreLabel;
        juce::TextEditor lyricsEditor;
        juce::Label lyricsLabel;
        std::unique_ptr<CoverView> cover;
        juce::TextButton coverButton, coverRemoveButton, coverExportButton;
        bool updatingEditors = false;
        juce::Viewport editorView;
        juce::Component editorContent;       // carátula y campos (con desplazamiento si no caben)
        void layoutEditor (int width, int height);

        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TagsComponent)
    };
}
