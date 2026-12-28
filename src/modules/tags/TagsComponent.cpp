#include "modules/tags/TagsComponent.h"
#include "keys/Shortcuts.h"
#include "i18n/I18n.h"

#include "core/Paths.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <algorithm>
#include <set>

namespace amt::modules
{
    using tags::Field;

    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        namespace Keys
        {
            constexpr const char* folder = "tags.folder";
            constexpr const char* parsePattern = "tags.parsePattern";
            constexpr const char* renamePattern = "tags.renamePattern";
        }

        juce::String duration (double seconds)
        {
            const int s = juce::roundToInt (seconds);
            return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
        }

        constexpr int maxFilesPerAdd = 5000;
    }

    // =====================================================================================
    /** Lista de archivos con columnas dibujadas a mano. */
    class TagsComponent::FileList final : public juce::ListBox
    {
    public:
        FileList (TagsComponent& o) : juce::ListBox ("archivos", &o)
        {
            setMultipleSelectionEnabled (true);
            setRowHeight (26);
            setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
            setColour (juce::ListBox::outlineColourId, ui::Colours::outline);
            setOutlineThickness (1);
        }
    };

    /** Carátula (o un hueco con el motivo). */
    class TagsComponent::CoverView final : public juce::Component
    {
    public:
        void setImage (const juce::Image& i, const juce::String& text)
        {
            image = i;
            message = text;
            repaint();
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (ui::Colours::recess);
            g.fillRoundedRectangle (r, 6.0f);
            if (image.isValid())
            {
                g.drawImage (image, r.reduced (3.0f), juce::RectanglePlacement::centred);
            }
            else
            {
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (13.0f));
                g.drawFittedText (message, getLocalBounds().reduced (10), juce::Justification::centred, 3);
            }
            g.setColour (ui::Colours::outline);
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        }
        juce::Image image;
        juce::String message;
    };

    struct TagsComponent::FieldEditor
    {
        Field field;
        juce::Label label;
        juce::TextEditor editor;
    };

    // =====================================================================================
    TagsComponent::TagsComponent (juce::PropertiesFile& s) : settings (s)
    {
        setWantsKeyboardFocus (true);
        titleLabel.setFont (ui::makeFont (18.0f, true));
        titleLabel.setColour (juce::Label::textColourId, ui::Colours::brassLight);
        statusLabel.setFont (ui::makeFont (13.0f));
        statusLabel.setColour (juce::Label::textColourId, ui::Colours::verdigris);
        infoLabel.setFont (ui::makeFont (12.5f));
        infoLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        infoLabel.setJustificationType (juce::Justification::topLeft);
        headerLabel.setFont (ui::makeFont (12.0f, true));
        headerLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        for (auto* l : { &titleLabel, &statusLabel, &infoLabel, &headerLabel })
            addAndMakeVisible (*l);

        struct Tool { juce::Button* b; const char* text; const char* tip; std::function<void()> action; };
        const std::vector<Tool> tools = {
            { &addButton, nullptr, "Añadir archivos de audio a la lista (también se pueden arrastrar)", [this] { addFilesDialog (false); } },
            { &folderButton, nullptr, "Añadir todos los archivos de audio de una carpeta y sus subcarpetas", [this] { addFilesDialog (true); } },
            { &removeButton, "Quitar de la lista", "Quitar los archivos seleccionados de la lista (no se borran del disco)", [this] { removeSelected(); } },
            { &revertButton, "Deshacer cambios", "Volver a lo que hay guardado en los seleccionados (o en todos)", [this] { revertSelected(); } },
            { &toolsButton, "Herramientas...", "Numerar pistas, rellenar desde el nombre del archivo, renombrar archivos y vaciar etiquetas", [this] { showToolsMenu(); } },
            { &saveButton, nullptr, "Escribir los cambios en los archivos (Ctrl+S)", [this] { saveAll(); } },
            { &coverButton, "Cambiar carátula...", "Poner una imagen JPEG o PNG como carátula de los seleccionados", [this] { chooseCover(); } },
            { &coverRemoveButton, "Quitar carátula", "Quitar las imágenes de los seleccionados", [this] { removeCover(); } },
            { &coverExportButton, "Guardar imagen...", "Guardar la carátula en un archivo", [this] { exportCover(); } },
        };
        for (const auto& t : tools)
        {
            if (t.text != nullptr)
                t.b->setButtonText (u (t.text));
            t.b->setTooltip (u (t.tip));
            t.b->onClick = t.action;
            t.b->setWantsKeyboardFocus (false);
            addAndMakeVisible (*t.b);
        }
        ui::setPrimary (saveButton);

        list = std::make_unique<FileList> (*this);
        addAndMakeVisible (*list);
        cover = std::make_unique<CoverView>();
        addAndMakeVisible (*cover);

        for (const auto f : { Field::title, Field::artist, Field::album, Field::albumArtist, Field::year, Field::track, Field::trackTotal,
                              Field::disc, Field::discTotal, Field::composer, Field::bpm, Field::comment })
        {
            auto fe = std::make_unique<FieldEditor>();
            fe->field = f;
            fe->label.setText (u (tags::fieldLabel (f)), juce::dontSendNotification);
            fe->label.setFont (ui::makeFont (13.0f));
            fe->label.setColour (juce::Label::textColourId, ui::Colours::textDim);
            fe->label.setJustificationType (juce::Justification::centredRight);
            const bool numeric = f == Field::track || f == Field::trackTotal || f == Field::disc || f == Field::discTotal || f == Field::bpm;
            if (numeric)
                fe->editor.setInputRestrictions (6, "0123456789");
            if (f == Field::year)
                fe->editor.setInputRestrictions (10, "0123456789-");
            auto* raw = fe.get();
            fe->editor.onTextChange = [this, raw]
            {
                if (! updatingEditors)
                    setField (raw->field, raw->editor.getText());
            };
            addAndMakeVisible (fe->label);
            addAndMakeVisible (fe->editor);
            fields.push_back (std::move (fe));
        }
        genreLabel.setText (u ("Género"), juce::dontSendNotification);
        genreLabel.setFont (ui::makeFont (13.0f));
        genreLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        genreLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (genreLabel);
        genreBox.setEditableText (true);
        for (int i = 0; i < tags::commonGenres().size(); ++i)
            genreBox.addItem (tags::commonGenres()[i], i + 1);
        genreBox.onChange = [this]
        {
            if (! updatingEditors)
                setField (Field::genre, genreBox.getText());
        };
        addAndMakeVisible (genreBox);
        lyricsLabel.setText (u ("Letra"), juce::dontSendNotification);
        lyricsLabel.setFont (ui::makeFont (13.0f));
        lyricsLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        addAndMakeVisible (lyricsLabel);
        lyricsEditor.setMultiLine (true, true);
        lyricsEditor.setReturnKeyStartsNewLine (true);
        lyricsEditor.setScrollbarsShown (true);
        lyricsEditor.onTextChange = [this]
        {
            if (! updatingEditors)
                setField (Field::lyrics, lyricsEditor.getText());
        };
        addAndMakeVisible (lyricsEditor);

        // La carátula y los campos van en un panel con desplazamiento (pantallas bajas)
        for (auto* c : std::initializer_list<juce::Component*> { cover.get(), &coverButton, &coverRemoveButton, &coverExportButton, &infoLabel,
                                                                 &genreLabel, &genreBox, &lyricsLabel, &lyricsEditor })
            editorContent.addAndMakeVisible (c);
        for (auto& fe : fields)
        {
            editorContent.addAndMakeVisible (fe->label);
            editorContent.addAndMakeVisible (fe->editor);
        }
        editorView.setViewedComponent (&editorContent, false);
        editorView.setScrollBarsShown (true, false);
        addAndMakeVisible (editorView);

        ui::setHelp (*list, u ("Archivos\nClic para elegir uno; Ctrl+clic o Mayús+clic para varios. Lo que escribas a la derecha se aplica a todos "
                               "los seleccionados. El punto ● indica cambios sin guardar."));
        ui::setHelp (genreBox, u ("Género\nElige uno de la lista o escribe el que quieras. Para varios, sepáralos con punto y coma."));
        refreshAll();
    }

    TagsComponent::~TagsComponent()
    {
        *alive = false;
        list->setModel (nullptr);
    }

    void TagsComponent::showMessage (const juce::String& title, const juce::String& text, bool warning)
    {
        juce::AlertWindow::showMessageBoxAsync (warning ? juce::MessageBoxIconType::WarningIcon : juce::MessageBoxIconType::InfoIcon, title, text);
    }

    bool TagsComponent::hasUnsavedChanges() const
    {
        return std::any_of (entries.begin(), entries.end(), [] (const Entry& e) { return e.isDirty(); });
    }

    // =====================================================================================
    int TagsComponent::addFiles (const juce::Array<juce::File>& input)
    {
        juce::Array<juce::File> files;
        for (const auto& f : input)
        {
            if (f.isDirectory())
            {
                // En orden de carpeta y nombre (así «Numerar pistas» sigue el orden del disco)
                juce::Array<juce::File> found;
                for (const auto& entry : juce::RangedDirectoryIterator (f, true, "*", juce::File::findFiles))
                    if (tags::isSupported (entry.getFile()))
                        found.add (entry.getFile());
                std::sort (found.begin(), found.end(), [] (const juce::File& a, const juce::File& b)
                {
                    return a.getFullPathName().compareNatural (b.getFullPathName()) < 0;
                });
                files.addArray (found);
            }
            else if (tags::isSupported (f))
            {
                files.add (f);
            }
        }
        std::set<juce::String> present;
        for (const auto& e : entries)
            present.insert (e.info.file.getFullPathName());
        int added = 0, unreadable = 0;
        juce::String firstError;
        for (const auto& f : files)
        {
            if (static_cast<int> (entries.size()) >= maxFilesPerAdd || ! present.insert (f.getFullPathName()).second)
                continue;
            auto info = tags::read (f);
            if (! info.ok)
            {
                ++unreadable;
                if (firstError.isEmpty())
                    firstError = f.getFileName() + ": " + info.error;
                continue;
            }
            Entry e;
            e.edited = info.tags;
            e.info = std::move (info);
            entries.push_back (std::move (e));
            ++added;
        }
        list->updateContent();
        if (added > 0 && list->getNumSelectedRows() == 0)
            list->selectRow (static_cast<int> (entries.size()) - added);
        statusLabel.setText (juce::String (added) + u (" archivo(s) añadidos")
                                 + (unreadable > 0 ? u (" · ") + juce::String (unreadable) + u (" sin etiquetas legibles (") + firstError + ")" : juce::String())
                                 + (files.isEmpty() ? u (" · ninguno con un formato que admita etiquetas") : juce::String()),
                             juce::dontSendNotification);
        refreshAll();
        return added;
    }

    void TagsComponent::selectRows (const std::vector<int>& rows)
    {
        juce::SparseSet<int> set;
        for (int r : rows)
            if (juce::isPositiveAndBelow (r, getNumEntries()))
                set.addRange ({ r, r + 1 });
        list->setSelectedRows (set);
        refreshEditors();
    }

    std::vector<int> TagsComponent::selectedRows() const
    {
        std::vector<int> rows;
        const auto set = list->getSelectedRows();
        for (int i = 0; i < set.size(); ++i)
            if (juce::isPositiveAndBelow (set[i], getNumEntries()))
                rows.push_back (set[i]);
        std::sort (rows.begin(), rows.end());
        return rows;
    }

    void TagsComponent::removeSelected()
    {
        auto rows = selectedRows();
        if (rows.empty() || busy)
            return;
        int dirtyCount = 0;
        for (int r : rows)
            dirtyCount += entries[static_cast<size_t> (r)].isDirty() ? 1 : 0;
        auto doRemove = [this, rows]
        {
            for (auto it = rows.rbegin(); it != rows.rend(); ++it)
                entries.erase (entries.begin() + *it);
            list->deselectAllRows();
            list->updateContent();
            refreshAll();
        };
        if (dirtyCount == 0)
        {
            doRemove();
            return;
        }
        std::weak_ptr<bool> weak = alive;
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle (u ("Quitar de la lista"))
                                          .withMessage (juce::String (dirtyCount) + u (" archivo(s) tienen cambios sin guardar. ¿Quitarlos igualmente?"))
                                          .withButton (u ("Quitar")).withButton (u ("Cancelar")).withAssociatedComponent (this),
                                      [weak, doRemove] (int r)
                                      {
                                          if (weak.lock() != nullptr && r == 1)
                                              doRemove();
                                      });
    }

    // =====================================================================================
    void TagsComponent::setField (Field field, const juce::String& value)
    {
        const auto rows = selectedRows();
        for (int r : rows)
            entries[static_cast<size_t> (r)].edited.set (field, value);
        if (! rows.empty())
        {
            list->repaint();
            refreshAll();
        }
    }

    juce::String TagsComponent::commonValue (Field field, bool* differs) const
    {
        const auto rows = selectedRows();
        if (differs != nullptr)
            *differs = false;
        if (rows.empty())
            return {};
        const auto& first = entries[static_cast<size_t> (rows.front())].edited.get (field);
        for (int r : rows)
            if (entries[static_cast<size_t> (r)].edited.get (field) != first)
            {
                if (differs != nullptr)
                    *differs = true;
                return {};
            }
        return first;
    }

    void TagsComponent::setCover (const tags::Picture& picture)
    {
        int skipped = 0;
        for (int r : selectedRows())
        {
            auto& e = entries[static_cast<size_t> (r)];
            if (! e.info.picturesSupported)
            {
                ++skipped;
                continue;
            }
            // Sustituye la carátula delantera y conserva el resto de imágenes (contraportada...)
            auto& pics = e.edited.pictures;
            pics.erase (std::remove_if (pics.begin(), pics.end(), [] (const tags::Picture& p) { return p.type.equalsIgnoreCase ("Front Cover"); }),
                        pics.end());
            pics.insert (pics.begin(), picture);
        }
        if (skipped > 0)
            statusLabel.setText (juce::String (skipped) + u (" archivo(s) no admiten carátula en su formato."), juce::dontSendNotification);
        list->repaint();
        refreshAll();
    }

    void TagsComponent::removeCover()
    {
        for (int r : selectedRows())
            entries[static_cast<size_t> (r)].edited.pictures.clear();
        list->repaint();
        refreshAll();
    }

    void TagsComponent::numberTracks()
    {
        const auto rows = selectedRows();
        if (rows.empty())
            return;
        int n = 0;
        for (int r : rows)
        {
            auto& t = entries[static_cast<size_t> (r)].edited;
            t.set (Field::track, juce::String (++n));
            t.set (Field::trackTotal, juce::String (static_cast<int> (rows.size())));
        }
        statusLabel.setText (u ("Pistas numeradas del 1 al ") + juce::String (static_cast<int> (rows.size())) + u (" en el orden de la lista."),
                             juce::dontSendNotification);
        list->repaint();
        refreshAll();
    }

    int TagsComponent::fillFromFileNames (const juce::String& pattern)
    {
        int matched = 0;
        for (int r : selectedRows())
        {
            auto& e = entries[static_cast<size_t> (r)];
            auto t = e.edited;
            if (tags::parseFileName (pattern, e.info.file.getFileNameWithoutExtension(), t))
            {
                e.edited = t;
                ++matched;
            }
        }
        const auto total = static_cast<int> (selectedRows().size());
        statusLabel.setText (juce::String (matched) + u (" de ") + juce::String (total) + u (" nombres encajan con «") + pattern + u ("»."),
                             juce::dontSendNotification);
        list->repaint();
        refreshAll();
        return matched;
    }

    juce::String TagsComponent::renameFromTags (const juce::String& pattern, int* renamed)
    {
        int done = 0;
        juce::StringArray problems;
        for (int r : selectedRows())
        {
            auto& e = entries[static_cast<size_t> (r)];
            const auto base = tags::nameFromPattern (pattern, e.edited);
            const auto& file = e.info.file;
            if (base.isEmpty())
            {
                problems.add (file.getFileName() + u (": faltan las etiquetas del patrón"));
                continue;
            }
            auto target = file.getSiblingFile (base + file.getFileExtension());
            if (target == file)
                continue;
            for (int i = 2; target.exists(); ++i)
                target = file.getSiblingFile (base + " (" + juce::String (i) + ")" + file.getFileExtension());
            if (! file.moveFileTo (target))
            {
                problems.add (file.getFileName() + u (": no se ha podido renombrar (¿está abierto en otro programa?)"));
                continue;
            }
            e.info.file = target;
            ++done;
        }
        if (renamed != nullptr)
            *renamed = done;
        list->repaint();
        refreshAll();
        return juce::String (done) + u (" archivo(s) renombrados.") + (problems.isEmpty() ? juce::String() : "\n" + problems.joinIntoString ("\n"));
    }

    void TagsComponent::clearSelected()
    {
        for (int r : selectedRows())
        {
            auto& t = entries[static_cast<size_t> (r)].edited;
            for (int i = 0; i < tags::numFields; ++i)
                t.set (static_cast<Field> (i), {});
            t.pictures.clear();
        }
        list->repaint();
        refreshAll();
    }

    void TagsComponent::revertSelected()
    {
        auto rows = selectedRows();
        if (rows.empty())
            for (int i = 0; i < getNumEntries(); ++i)
                rows.push_back (i);
        for (int r : rows)
            entries[static_cast<size_t> (r)].edited = entries[static_cast<size_t> (r)].info.tags;
        list->repaint();
        refreshAll();
    }

    // =====================================================================================
    juce::String TagsComponent::saveAll (bool background)
    {
        if (busy)
            return u ("Ya se está guardando.");
        std::vector<size_t> dirty;
        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].isDirty())
                dirty.push_back (i);
        if (dirty.empty())
        {
            statusLabel.setText (u ("No hay cambios que guardar."), juce::dontSendNotification);
            return {};
        }

        struct Job
        {
            juce::File file;
            tags::TagSet tags;
            bool pictures;
            juce::String error;
            tags::FileInfo reread;
        };
        auto jobs = std::make_shared<std::vector<Job>>();
        for (auto i : dirty)
        {
            const auto& e = entries[i];
            jobs->push_back ({ e.info.file, e.edited, e.edited.pictures != e.info.tags.pictures, {}, {} });
        }
        auto runOne = [] (Job& j)
        {
            j.error = tags::write (j.file, j.tags, j.pictures);
            j.reread = tags::read (j.file);
        };
        auto finish = [this, jobs]
        {
            juce::StringArray problems;
            int ok = 0;
            for (const auto& j : *jobs)
            {
                for (auto& e : entries)
                {
                    if (e.info.file != j.file)
                        continue;
                    if (j.error.isEmpty() && j.reread.ok)
                    {
                        e.info = j.reread;
                        e.edited = j.reread.tags;
                        ++ok;
                    }
                    else
                    {
                        problems.add (j.file.getFileName() + ": " + (j.error.isNotEmpty() ? j.error : j.reread.error));
                    }
                }
            }
            busy = false;
            statusLabel.setText (juce::String (ok) + u (" archivo(s) guardados") + (problems.isEmpty() ? juce::String() : u (" · ") + juce::String (problems.size()) + u (" con errores")),
                                 juce::dontSendNotification);
            list->repaint();
            refreshAll();
            return problems.joinIntoString ("\n");
        };

        busy = true;
        refreshAll();
        if (! background)
        {
            for (auto& j : *jobs)
                runOne (j);
            return finish();
        }

        class SaveJob final : public juce::ThreadWithProgressWindow
        {
        public:
            SaveJob (std::shared_ptr<std::vector<Job>> j, std::function<void (Job&)> one, std::function<void (bool)> d)
                : juce::ThreadWithProgressWindow (u ("Guardando las etiquetas..."), true, true), jobs (std::move (j)), runOne (std::move (one)), done (std::move (d)) {}
            void run() override
            {
                for (size_t i = 0; i < jobs->size() && ! threadShouldExit(); ++i)
                {
                    setProgress (static_cast<double> (i) / static_cast<double> (jobs->size()));
                    setStatusMessage ((*jobs)[i].file.getFileName());
                    runOne ((*jobs)[i]);
                }
            }
            void threadComplete (bool cancelled) override
            {
                done (cancelled);
                delete this;
            }
        private:
            std::shared_ptr<std::vector<Job>> jobs;
            std::function<void (Job&)> runOne;
            std::function<void (bool)> done;
        };
        // Los que no llegaron a escribirse (cancelado) quedan como estaban, con sus cambios pendientes
        for (auto& j : *jobs)
            j.error = u ("Cancelado.");
        std::weak_ptr<bool> weak = alive;
        auto* job = new SaveJob (jobs, [runOne] (Job& j) { runOne (j); }, [this, weak, finish] (bool)
        {
            if (weak.lock() == nullptr)
                return;
            const auto problems = finish();
            if (problems.isNotEmpty())
                showMessage (u ("Guardar etiquetas"), problems, true);
        });
        job->launchThread();
        return {};
    }

    // =====================================================================================
    void TagsComponent::addFilesDialog (bool folder)
    {
        if (busy)
            return;
        auto start = fileFromPath (settings.getValue (Keys::folder));
        if (! start.isDirectory())
            start = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        chooser = std::make_unique<juce::FileChooser> (folder ? u ("Elige una carpeta") : u ("Elige archivos de audio"), start,
                                                       folder ? juce::String() : tags::filePatterns());
        const int chooserFlags = juce::FileBrowserComponent::openMode
                                 | (folder ? juce::FileBrowserComponent::canSelectDirectories
                                           : juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems);
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (chooserFlags, [this, weak] (const juce::FileChooser& fc)
        {
            if (weak.lock() == nullptr || fc.getResults().isEmpty())
                return;
            const auto first = fc.getResults()[0];
            settings.setValue (Keys::folder, (first.isDirectory() ? first : first.getParentDirectory()).getFullPathName());
            addFiles (fc.getResults());
        });
    }

    bool TagsComponent::isInterestedInFileDrag (const juce::StringArray& files)
    {
        return ! busy && ! files.isEmpty();
    }

    void TagsComponent::filesDropped (const juce::StringArray& files, int, int)
    {
        juce::Array<juce::File> dropped;
        for (const auto& f : files)
            dropped.add (juce::File (f));
        addFiles (dropped);
    }

    void TagsComponent::showToolsMenu()
    {
        const bool sel = ! selectedRows().empty();
        juce::PopupMenu m;
        m.addItem (1, u ("Numerar pistas en el orden de la lista"), sel);
        m.addItem (2, u ("Rellenar desde el nombre del archivo..."), sel);
        m.addItem (3, u ("Renombrar archivos desde las etiquetas..."), sel);
        m.addSeparator();
        m.addItem (4, u ("Seleccionar todo (Ctrl+A)"), getNumEntries() > 0);
        m.addItem (5, u ("Vaciar los campos y la carátula"), sel);
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&toolsButton), [this, weak] (int r)
        {
            if (weak.lock() == nullptr)
                return;
            switch (r)
            {
                case 1: numberTracks(); break;
                case 2: askPattern (false); break;
                case 3: askPattern (true); break;
                case 4: list->selectRangeOfRows (0, getNumEntries() - 1); break;
                case 5: clearSelected(); break;
                default: break;
            }
        });
    }

    void TagsComponent::askPattern (bool rename)
    {
        const auto key = rename ? Keys::renamePattern : Keys::parsePattern;
        const auto fallback = rename ? u ("{pista} - {artista} - {titulo}") : u ("{artista} - {titulo}");
        auto* w = new juce::AlertWindow (rename ? u ("Renombrar archivos") : u ("Rellenar desde el nombre"),
                                         (rename ? u ("Nombre nuevo de cada archivo seleccionado a partir de sus etiquetas (los cambios sin guardar también cuentan). "
                                                      "Los archivos se renombran ya en el disco.\n")
                                                 : u ("Cómo están escritos los nombres de los archivos. Por ejemplo, «{pista} - {titulo}» "
                                                      "para «03 - Mi canción». Los campos se rellenan aquí y se escriben al guardar.\n"))
                                             + u ("Claves: ") + tags::patternHelp(),
                                         juce::MessageBoxIconType::QuestionIcon, this);
        w->addTextEditor ("pattern", settings.getValue (key, fallback), u ("Patrón:"));
        // Ejemplo con el primero seleccionado
        const auto rows = selectedRows();
        if (! rows.empty())
        {
            const auto& e = entries[static_cast<size_t> (rows.front())];
            w->addTextBlock (rename ? u ("Ejemplo: ") + tags::nameFromPattern (settings.getValue (key, fallback), e.edited) + e.info.file.getFileExtension()
                                    : u ("Primer archivo: ") + e.info.file.getFileNameWithoutExtension());
        }
        w->addButton (rename ? u ("Renombrar") : u ("Rellenar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        std::weak_ptr<bool> weak = alive;
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, weak, w, rename, key] (int r)
        {
            if (weak.lock() == nullptr || r != 1)
                return;
            const auto pattern = w->getTextEditorContents ("pattern").trim();
            if (pattern.isEmpty())
                return;
            settings.setValue (key, pattern);
            if (rename)
                showMessage (u ("Renombrar archivos"), renameFromTags (pattern));
            else if (fillFromFileNames (pattern) == 0)
                showMessage (u ("Rellenar desde el nombre"), u ("Ningún nombre encaja con «") + pattern + u ("». Revisa los separadores (espacios, guiones)."), true);
        }), true);
    }

    void TagsComponent::chooseCover()
    {
        if (selectedRows().empty())
            return;
        chooser = std::make_unique<juce::FileChooser> (u ("Elige la carátula"), fileFromPath (settings.getValue (Keys::folder)), "*.jpg;*.jpeg;*.png");
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, weak] (const juce::FileChooser& fc)
        {
            if (weak.lock() == nullptr || fc.getResult() == juce::File())
                return;
            tags::Picture p;
            if (const auto error = tags::loadPicture (fc.getResult(), p); error.isNotEmpty())
            {
                showMessage (u ("Carátula"), error, true);
                return;
            }
            const auto image = juce::ImageFileFormat::loadFrom (p.data.getData(), p.data.getSize());
            if (! image.isValid())
            {
                showMessage (u ("Carátula"), u ("La imagen está dañada."), true);
                return;
            }
            if (image.getWidth() > 3000 || image.getHeight() > 3000)
                statusLabel.setText (u ("Aviso: imagen muy grande (") + juce::String (image.getWidth()) + "x" + juce::String (image.getHeight())
                                         + u ("); algunos reproductores no muestran carátulas de más de 1000 px."), juce::dontSendNotification);
            setCover (p);
        });
    }

    void TagsComponent::exportCover()
    {
        const auto rows = selectedRows();
        if (rows.empty())
            return;
        const auto* p = entries[static_cast<size_t> (rows.front())].edited.frontCover();
        if (p == nullptr)
            return;
        const auto picture = *p;
        const auto& file = entries[static_cast<size_t> (rows.front())].info.file;
        chooser = std::make_unique<juce::FileChooser> (u ("Guardar la carátula"), file.getSiblingFile (u ("Carátula") + tags::extensionFor (picture)),
                                                       "*" + tags::extensionFor (picture));
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [this, weak, picture] (const juce::FileChooser& fc)
            {
                if (weak.lock() == nullptr || fc.getResult() == juce::File())
                    return;
                const auto target = fc.getResult().withFileExtension (tags::extensionFor (picture).substring (1));
                if (! target.replaceWithData (picture.data.getData(), picture.data.getSize()))
                    showMessage (u ("Carátula"), u ("No se ha podido guardar en ") + target.getFullPathName(), true);
                else
                    statusLabel.setText (u ("Carátula guardada: ") + target.getFullPathName(), juce::dontSendNotification);
            });
    }

    // =====================================================================================
    void TagsComponent::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
    {
        if (! juce::isPositiveAndBelow (row, getNumEntries()))
            return;
        const auto& e = entries[static_cast<size_t> (row)];
        if (selected)
        {
            g.setColour (ui::Colours::brass.withAlpha (0.28f));
            g.fillRect (0, 0, width, height);
        }
        else if (row % 2 == 1)
        {
            g.setColour (ui::Colours::panel.withAlpha (0.35f));
            g.fillRect (0, 0, width, height);
        }
        g.setFont (ui::makeFont (13.0f));
        auto r = juce::Rectangle<int> (0, 0, width, height).reduced (6, 0);
        auto mark = r.removeFromLeft (14);
        if (e.isDirty())
        {
            g.setColour (ui::Colours::amber);
            g.fillEllipse (mark.toFloat().withSizeKeepingCentre (7.0f, 7.0f));
        }
        const int w = r.getWidth();
        const auto cell = [&] (const juce::String& text, int cellWidth, juce::Colour colour)
        {
            g.setColour (colour);
            g.drawText (text, r.removeFromLeft (cellWidth).reduced (4, 0), juce::Justification::centredLeft, true);
        };
        const auto& t = e.edited;
        cell (t.get (Field::track), w * 6 / 100, ui::Colours::textDim);
        cell (t.get (Field::title).isNotEmpty() ? t.get (Field::title) : u ("(sin título)"), w * 30 / 100,
              t.get (Field::title).isNotEmpty() ? ui::Colours::text : ui::Colours::textDim);
        cell (t.get (Field::artist), w * 22 / 100, ui::Colours::text);
        cell (t.get (Field::album), w * 20 / 100, ui::Colours::textDim);
        cell (e.info.file.getFileName(), r.getWidth(), ui::Colours::textDim);
    }

    void TagsComponent::selectedRowsChanged (int)
    {
        refreshEditors();
    }

    void TagsComponent::deleteKeyPressed (int)
    {
        removeSelected();
    }

    juce::String TagsComponent::getTooltipForRow (int row)
    {
        return juce::isPositiveAndBelow (row, getNumEntries()) ? entries[static_cast<size_t> (row)].info.file.getFullPathName() : juce::String();
    }

    bool TagsComponent::keyPressed (const juce::KeyPress& key)
    {
        const auto command = keys::find ("tags", key);
        if (command == "save")
        {
            saveAll();
            return true;
        }
        if (command == "select.all" && getNumEntries() > 0)
        {
            list->selectRangeOfRows (0, getNumEntries() - 1);
            return true;
        }
        return false;
    }

    // =====================================================================================
    void TagsComponent::refreshEditors()
    {
        const auto rows = selectedRows();
        const bool any = ! rows.empty() && ! busy;
        const juce::ScopedValueSetter<bool> guard (updatingEditors, true);
        for (auto& fe : fields)
        {
            bool differs = false;
            const auto value = commonValue (fe->field, &differs);
            if (! fe->editor.hasKeyboardFocus (true))
                fe->editor.setText (value, false);
            fe->editor.setTextToShowWhenEmpty (differs ? u ("(varios valores)") : juce::String(), ui::Colours::textDim);
            fe->editor.setEnabled (any);
        }
        bool differs = false;
        const auto genre = commonValue (Field::genre, &differs);
        genreBox.setText (genre, juce::dontSendNotification);
        genreBox.setTextWhenNothingSelected (differs ? u ("(varios valores)") : juce::String());
        genreBox.setEnabled (any);
        const auto lyrics = commonValue (Field::lyrics, &differs);
        if (! lyricsEditor.hasKeyboardFocus (true))
            lyricsEditor.setText (lyrics, false);
        lyricsEditor.setTextToShowWhenEmpty (differs ? u ("(varios valores)") : juce::String(), ui::Colours::textDim);
        lyricsEditor.setEnabled (any);

        // Carátula común
        juce::Image image;
        juce::String message = rows.empty() ? u ("Elige un archivo de la lista") : u ("Sin carátula");
        const tags::Picture* firstCover = nullptr;
        bool sameCover = true, anyPictureSupport = false;
        for (size_t k = 0; k < rows.size(); ++k)
        {
            const auto& e = entries[static_cast<size_t> (rows[k])];
            anyPictureSupport = anyPictureSupport || e.info.picturesSupported;
            const auto* c = e.edited.frontCover();
            if (k == 0)
                firstCover = c;
            else if ((c == nullptr) != (firstCover == nullptr) || (c != nullptr && ! (c->data == firstCover->data)))
                sameCover = false;
        }
        if (! sameCover)
            message = u ("(varias carátulas)");
        else if (firstCover != nullptr)
            image = juce::ImageFileFormat::loadFrom (firstCover->data.getData(), firstCover->data.getSize());
        if (! rows.empty() && ! anyPictureSupport)
            message = u ("Este formato no guarda carátula");
        cover->setImage (image, message);
        coverButton.setEnabled (any && anyPictureSupport);
        coverRemoveButton.setEnabled (any && (firstCover != nullptr || ! sameCover));
        coverExportButton.setEnabled (any && sameCover && firstCover != nullptr);

        // Datos del archivo (uno) o del grupo
        if (rows.size() == 1)
        {
            const auto& info = entries[static_cast<size_t> (rows.front())].info;
            infoLabel.setText (info.format + u (" · ") + duration (info.seconds)
                                   + (info.bitrateKbps > 0 ? u (" · ") + juce::String (info.bitrateKbps) + " kbps" : juce::String())
                                   + (info.sampleRate > 0 ? u (" · ") + juce::String (info.sampleRate / 1000.0, 1) + " kHz" : juce::String())
                                   + (info.channels == 1 ? u (" · mono") : info.channels == 2 ? u (" · estéreo") : juce::String())
                                   + "\n" + info.file.getFullPathName()
                                   + (firstCover != nullptr && image.isValid() ? u ("\nCarátula: ") + juce::String (image.getWidth()) + "x" + juce::String (image.getHeight())
                                                                                     + u (" px, ") + juce::String (static_cast<int> (firstCover->data.getSize() / 1024)) + " KB"
                                                                               : juce::String()),
                               juce::dontSendNotification);
        }
        else
        {
            infoLabel.setText (rows.empty() ? u ("Añade archivos con los botones de arriba o arrastrándolos aquí.")
                                            : juce::String (static_cast<int> (rows.size())) + u (" archivos seleccionados: lo que escribas se pone en todos."),
                               juce::dontSendNotification);
        }
    }

    void TagsComponent::refreshAll()
    {
        int dirty = 0;
        for (const auto& e : entries)
            dirty += e.isDirty() ? 1 : 0;
        titleLabel.setText (entries.empty() ? u ("Editor de etiquetas")
                                            : juce::String (getNumEntries()) + u (" archivo(s)") + (dirty > 0 ? u (" · ") + juce::String (dirty) + u (" con cambios") : juce::String()),
                            juce::dontSendNotification);
        saveButton.setButtonText (dirty > 0 ? u ("Guardar (") + juce::String (dirty) + ")" : u ("Guardar"));
        saveButton.setEnabled (dirty > 0 && ! busy);
        const bool sel = ! selectedRows().empty();
        removeButton.setEnabled (sel && ! busy);
        revertButton.setEnabled (dirty > 0 && ! busy);
        toolsButton.setEnabled (getNumEntries() > 0 && ! busy);
        addButton.setEnabled (! busy);
        folderButton.setEnabled (! busy);
        refreshEditors();
    }

    // =====================================================================================
    void TagsComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().reduced (16, 10).toFloat(), true, 10.0f);
    }

    void TagsComponent::resized()
    {
        auto r = getLocalBounds().reduced (34, 24);
        auto top = r.removeFromTop (36);
        const bool narrow = top.getWidth() < 900;
        const int wide = narrow ? 104 : 140, small = narrow ? 100 : 120;
        addButton.setBounds (top.removeFromLeft (small));
        top.removeFromLeft (6);
        folderButton.setBounds (top.removeFromLeft (small));
        top.removeFromLeft (6);
        removeButton.setButtonText (narrow ? u ("Quitar") : u ("Quitar de la lista"));
        removeButton.setBounds (top.removeFromLeft (narrow ? 80 : wide));
        top.removeFromLeft (6);
        revertButton.setButtonText (narrow ? u ("Deshacer") : u ("Deshacer cambios"));
        revertButton.setBounds (top.removeFromLeft (narrow ? 90 : wide));
        saveButton.setBounds (top.removeFromRight (narrow ? 120 : 140));
        top.removeFromRight (6);
        toolsButton.setBounds (top.removeFromRight (narrow ? 110 : 140));
        top.removeFromRight (12);
        titleLabel.setBounds (top.withTrimmedLeft (12));
        titleLabel.setVisible (top.getWidth() > 120);
        statusLabel.setBounds (r.removeFromTop (24));
        r.removeFromTop (6);

        // Derecha: carátula y campos (con desplazamiento si no caben)
        auto right = r.removeFromRight (juce::jlimit (380, 520, r.getWidth() * 45 / 100));
        r.removeFromRight (14);
        headerLabel.setBounds (r.removeFromTop (20).withTrimmedLeft (26));
        headerLabel.setText (u ("Pista · Título · Artista · Álbum · Archivo"), juce::dontSendNotification);
        list->setBounds (r);
        editorView.setBounds (right);
        layoutEditor (right.getWidth() - editorView.getScrollBarThickness() - 2, right.getHeight());
    }

    void TagsComponent::layoutEditor (int width, int viewHeight)
    {
        constexpr int rowH = 28, labelW = 120, coverSize = 170, lyricsMin = 120;
        const int needed = coverSize + 10 + 12 * (rowH + 4) + 20 + lyricsMin;
        editorContent.setSize (width, std::max (viewHeight, needed));
        auto right = editorContent.getLocalBounds();

        auto coverRow = right.removeFromTop (coverSize);
        cover->setBounds (coverRow.removeFromLeft (coverSize));
        coverRow.removeFromLeft (10);
        // Botones de la carátula en columna (caben en cualquier anchura)
        for (auto* b : { &coverButton, &coverRemoveButton, &coverExportButton })
        {
            b->setBounds (coverRow.removeFromTop (28).withWidth (std::min (150, coverRow.getWidth())));
            coverRow.removeFromTop (4);
        }
        coverRow.removeFromTop (2);
        infoLabel.setBounds (coverRow);
        right.removeFromTop (10);

        auto fieldRow = [&] () { auto row = right.removeFromTop (rowH); right.removeFromTop (4); return row; };
        auto byField = [this] (Field f) -> FieldEditor*
        {
            for (auto& fe : fields)
                if (fe->field == f)
                    return fe.get();
            return nullptr;
        };
        auto place = [&] (Field f)
        {
            auto row = fieldRow();
            auto* fe = byField (f);
            fe->label.setBounds (row.removeFromLeft (labelW).withTrimmedRight (8));
            fe->editor.setBounds (row);
        };
        auto placePair = [&] (Field a, Field b)
        {
            auto row = fieldRow();
            auto* fa = byField (a);
            auto* fb = byField (b);
            fa->label.setBounds (row.removeFromLeft (labelW).withTrimmedRight (8));
            fa->editor.setBounds (row.removeFromLeft (70));
            fb->label.setBounds (row.removeFromLeft (labelW).withTrimmedRight (8));
            fb->editor.setBounds (row.removeFromLeft (70));
        };
        place (Field::title);
        place (Field::artist);
        place (Field::album);
        place (Field::albumArtist);
        {
            auto row = fieldRow();
            auto* year = byField (Field::year);
            auto* bpm = byField (Field::bpm);
            year->label.setBounds (row.removeFromLeft (labelW).withTrimmedRight (8));
            year->editor.setBounds (row.removeFromLeft (90));
            bpm->label.setBounds (row.removeFromLeft (labelW - 20).withTrimmedRight (8));
            bpm->editor.setBounds (row.removeFromLeft (70));
        }
        placePair (Field::track, Field::trackTotal);
        placePair (Field::disc, Field::discTotal);
        {
            auto row = fieldRow();
            genreLabel.setBounds (row.removeFromLeft (labelW).withTrimmedRight (8));
            genreBox.setBounds (row);
        }
        place (Field::composer);
        place (Field::comment);
        lyricsLabel.setBounds (right.removeFromTop (20));
        lyricsEditor.setBounds (right);
    }
}
