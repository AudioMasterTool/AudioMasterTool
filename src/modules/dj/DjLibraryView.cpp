#include "modules/dj/DjModule.h"

#include "core/Paths.h"
#include "practice/TrackLoader.h"
#include "tags/AudioTags.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace amt::modules
{
    using namespace djui;

    namespace
    {
        constexpr int maxFilesPerFolder = 50000;
        const juce::String star = juce::String::charToString (0x2605), emptyStar = juce::String::charToString (0x2606);

        juce::StringArray draggedPaths (const juce::var& description)
        {
            const auto text = description.toString();
            auto paths = text.startsWith ("dj:") ? juce::StringArray::fromLines (text.substring (3)) : juce::StringArray();
            paths.removeEmptyStrings();
            return paths;
        }

        juce::String dateText (juce::int64 ms) { return ms > 0 ? juce::Time (ms).formatted ("%d/%m/%Y") : juce::String(); }
    }

    // =====================================================================================
    /** Lista de orígenes: carpetas, listas, inteligentes e historial. Se le pueden soltar canciones encima. */
    class DjComponent::LibraryView::Sources final : public juce::ListBox, public juce::ListBoxModel, public juce::DragAndDropTarget
    {
    public:
        explicit Sources (LibraryView& v) : juce::ListBox ("origenes", nullptr), view (v)
        {
            setModel (this);
            setRowHeight (21);
            setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
            setWantsKeyboardFocus (false);
        }
        ~Sources() override { setModel (nullptr); }
        int getNumRows() override { return static_cast<int> (view.sources.size()); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
        {
            if (! juce::isPositiveAndBelow (row, getNumRows()))
                return;
            const auto& s = view.sources[static_cast<size_t> (row)];
            const bool now = ! s.heading && s.id() == view.currentId;
            if (now || row == dropRow)
            {
                g.setColour (ui::Colours::brass.withAlpha (row == dropRow ? 0.45f : 0.28f));
                g.fillRect (0, 0, w, h);
            }
            g.setColour (s.heading ? ui::Colours::textDim : ui::Colours::text);
            g.setFont (ui::makeFont (s.heading ? 10.5f : 13.0f, s.heading));
            g.drawText (s.name, 8 + s.depth * 10, 0, w - 12 - s.depth * 10, h, juce::Justification::centredLeft, true);
        }
        void listBoxItemClicked (int row, const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
                view.showSourceMenu (row);
            else
                view.selectSource (row);
        }
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
        {
            if (juce::isPositiveAndBelow (row, getNumRows()) && view.sources[static_cast<size_t> (row)].kind == SourceKind::smart
                && ! view.sources[static_cast<size_t> (row)].heading)
                view.editSmartList (view.sources[static_cast<size_t> (row)].index);
        }
        bool isInterestedInDragSource (const SourceDetails& d) override { return ! draggedPaths (d.description).isEmpty(); }
        void itemDragMove (const SourceDetails& d) override
        {
            const int row = getRowContainingPosition (d.localPosition.x, d.localPosition.y);
            const bool ok = juce::isPositiveAndBelow (row, getNumRows()) && ! view.sources[static_cast<size_t> (row)].heading
                            && (view.sources[static_cast<size_t> (row)].kind == SourceKind::list || view.sources[static_cast<size_t> (row)].kind == SourceKind::prepare);
            if (const int next = ok ? row : -1; next != dropRow)
            {
                dropRow = next;
                repaint();
            }
        }
        void itemDragExit (const SourceDetails&) override { dropRow = -1; repaint(); }
        void itemDropped (const SourceDetails& d) override
        {
            const int row = std::exchange (dropRow, -1);
            repaint();
            if (row >= 0)
                view.dropOnSource (row, draggedPaths (d.description));
        }
    private:
        LibraryView& view;
        int dropRow = -1;
    };

    /** La tabla: además, soltar canciones dentro de una lista cambia su orden. */
    class DjComponent::LibraryView::Table final : public juce::TableListBox, public juce::DragAndDropTarget
    {
    public:
        explicit Table (LibraryView& v) : juce::TableListBox ("canciones", &v), view (v)
        {
            setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
            setRowHeight (24);
            setMultipleSelectionEnabled (true);
        }
        bool isInterestedInDragSource (const SourceDetails& d) override
        {
            const auto* s = view.current();
            return s != nullptr && s->kind == SourceKind::list && view.sortByOrder && ! draggedPaths (d.description).isEmpty();
        }
        void itemDropped (const SourceDetails& d) override
        {
            const auto* s = view.current();
            if (s == nullptr || ! juce::isPositiveAndBelow (s->index, static_cast<int> (view.owner.library.playlists.size())))
                return;
            auto& list = view.owner.library.playlists[static_cast<size_t> (s->index)].paths;
            const auto moved = draggedPaths (d.description);
            const int row = getInsertionIndexForPosition (d.localPosition.x, d.localPosition.y);
            const juce::String before = juce::isPositiveAndBelow (row, static_cast<int> (view.rows.size())) ? view.rows[static_cast<size_t> (row)] : juce::String();
            if (moved.contains (before))
                return;
            std::erase_if (list, [&] (const auto& p) { return moved.contains (p); });
            auto at = before.isEmpty() ? list.end() : std::find (list.begin(), list.end(), before);
            for (const auto& p : moved)
                at = std::next (list.insert (at, p));
            view.owner.libraryChanged (true);
            view.refreshTracks();
        }
    private:
        LibraryView& view;
    };

    // =====================================================================================
    DjComponent::LibraryView::LibraryView (DjComponent& o) : owner (o)
    {
        // Al pulsar un botón o un origen, el teclado se queda aquí (y las teclas de la mesa funcionan), no en el buscador
        setWantsKeyboardFocus (true);
        sourceList = std::make_unique<Sources> (*this);
        table = std::make_unique<Table> (*this);
        addAndMakeVisible (*sourceList);
        addAndMakeVisible (*table);
        ui::setHelp (*sourceList, u ("Orígenes\nCarpetas con tu música, lista de preparación, listas, listas inteligentes (se rellenan solas con lo que cumpla las condiciones) "
                                     "e historial de lo que ha sonado. Arrastra canciones a una lista para añadirlas; clic derecho para cambiarle el nombre, exportarla o borrarla."));
        ui::setHelp (*table, u ("Canciones\nDoble clic: carga en el plato que no está sonando. También se pueden arrastrar a un plato, a una lista o a una muestra. "
                                "En verde, las que encajan en tempo y tonalidad (rueda Camelot) con la que suena. Clic en la onda: preescucha por los auriculares desde ese punto. "
                                "Clic derecho en la cabecera: qué columnas se ven."));

        auto& h = table->getHeader();
        const int shownFlags = juce::TableHeaderComponent::defaultFlags;
        const auto column = [&] (const char* name, int id, int w, int min, bool visible)
        {
            h.addColumn (uc (name), id, w, min, -1, visible ? shownFlags : shownFlags & ~juce::TableHeaderComponent::visible);
        };
        column ("Plato", colPlayed, 40, 30, true);
        column ("Onda", colWave, 120, 60, true);
        column ("Título", colTitle, 260, 80, true);
        column ("Artista", colArtist, 170, 60, true);
        column ("BPM", colBpm, 58, 44, true);
        column ("Tono", colKey, 48, 38, true);
        column ("Duración", colTime, 58, 44, true);
        column ("Valoración", colRating, 80, 66, true);
        column ("Género", colGenre, 100, 50, true);
        column ("Álbum", colAlbum, 140, 50, false);
        column ("Año", colYear, 48, 36, false);
        column ("Comentario", colComment, 140, 50, false);
        column ("Veces", colPlays, 50, 36, true);
        column ("Última vez", colLast, 82, 60, false);
        column ("Añadida", colAdded, 82, 60, false);
        column ("Archivo", colFile, 220, 60, false);
        if (const auto saved = owner.settings.getValue (Keys::columns); saved.isNotEmpty())
            h.restoreFromString (saved);
        else
            h.setSortColumnId (colTitle, true);
        h.setColour (juce::TableHeaderComponent::backgroundColourId, ui::Colours::panelRaised);
        h.setColour (juce::TableHeaderComponent::textColourId, ui::Colours::textDim);
        h.setColour (juce::TableHeaderComponent::outlineColourId, ui::Colours::outline);
        if (h.getSortColumnId() != 0)
        {
            sortColumn = h.getSortColumnId();
            sortForwards = h.isSortedForwards();
        }

        struct Tool { DjButton* b; const char* text; const char* tip; std::function<void()> action; };
        const std::vector<Tool> tools = {
            { &addFolderButton, "+ Carpeta", "Añadir una carpeta con música (se leen también las de dentro)", [this] { chooseFolder(); } },
            { &newListButton, "+ Lista", "Crear una lista o una lista inteligente", [this]
              {
                  juce::PopupMenu m;
                  m.addItem (1, u ("Lista nueva..."));
                  m.addItem (2, u ("Lista inteligente nueva..."));
                  juce::Component::SafePointer<LibraryView> safe (this);
                  m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&newListButton), [safe] (int r)
                  {
                      if (safe == nullptr)
                          return;
                      if (r == 1)
                          safe->askName (u ("Lista nueva"), u ("Mi lista"), [safe] (juce::String name)
                          {
                              auto& lib = safe->owner.library;
                              lib.playlists.push_back ({ lib.uniqueListName (name), {} });
                              safe->owner.libraryChanged (true);
                              safe->rebuildSources();
                          });
                      else if (r == 2)
                          safe->editSmartList (-1);
                  });
              } },
            { &importButton, "Importar...", "Traer la colección de rekordbox (XML) o listas M3U", [this] { showImportMenu(); } },
            { &compatibleButton, "Compatibles", "Solo las que encajan en tempo (±6 %) y tonalidad con la que suena", [this]
              {
                  compatibleButton.setLit (! compatibleButton.isLit(), ui::Colours::good);
                  refreshTracks();
              } },
            { &analyseButton, "Analizar todo", "Analiza el tempo, la tonalidad y la sonoridad de todas las canciones de la lista (en segundo plano). Se guarda: no hace falta repetirlo.",
              [this] { owner.queueAnalysis (rows); } },
        };
        for (const auto& t : tools)
        {
            t.b->setButtonText (u (t.text));
            t.b->setTooltip (u (t.tip));
            t.b->onClick = t.action;
            addAndMakeVisible (*t.b);
        }
        search.setTextToShowWhenEmpty (u ("Buscar título, artista, género..."), ui::Colours::textDim);
        search.onTextChange = [this] { refreshTracks(); };
        search.onEscapeKey = [this] { search.clear(); refreshTracks(); owner.grabKeyboardFocus(); };
        search.onReturnKey = [this]
        {
            if (! rows.empty())
                table->selectRow (std::max (0, table->getSelectedRow()));
            owner.grabKeyboardFocus();
        };
        addAndMakeVisible (search);
        countLabel.setFont (ui::makeFont (12.0f));
        countLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        countLabel.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (countLabel);

        folders = juce::StringArray::fromLines (owner.settings.getValue (Keys::folders));
        folders.removeEmptyStrings();
        if (folders.isEmpty())
        {
            // De las versiones anteriores, o la carpeta de música del sistema
            const auto old = fileFromPath (owner.settings.getValue (Keys::folder));
            const auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
            const auto first = old.isDirectory() ? old : music;
            if (first.isDirectory())
                folders.add (first.getFullPathName());
        }
        currentId = owner.settings.getValue (Keys::source);
        rebuildSources();
        rescan();
    }

    DjComponent::LibraryView::~LibraryView()
    {
        *alive = false;
        ++*scanSerial;
        owner.settings.setValue (Keys::columns, table->getHeader().toString());
        scanPool.removeAllJobs (true, 10000);
        table->setModel (nullptr);
    }

    // --- Carpetas -------------------------------------------------------------------------------
    void DjComponent::LibraryView::addFolder (const juce::File& f)
    {
        if (! f.isDirectory())
            return;
        folders.addIfNotAlreadyThere (f.getFullPathName());
        owner.settings.setValue (Keys::folders, folders.joinIntoString ("\n"));
        currentId = juce::String (static_cast<int> (SourceKind::folder)) + "|" + f.getFullPathName();
        rebuildSources();
        rescan();
    }

    void DjComponent::LibraryView::chooseFolder()
    {
        owner.chooser = std::make_unique<juce::FileChooser> (u ("Carpeta de canciones"), folders.isEmpty() ? juce::File() : juce::File (folders[0]));
        juce::Component::SafePointer<LibraryView> safe (this);
        owner.chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [safe] (const juce::FileChooser& fc)
        {
            if (safe != nullptr && fc.getResult().isDirectory())
                safe->addFolder (fc.getResult());
        });
    }

    void DjComponent::LibraryView::rescan()
    {
        // Se recorre en segundo plano (una colección grande o un disco lento tardan) y se van enseñando las carpetas
        const int serial = ++*scanSerial;
        countLabel.setText (u ("Leyendo carpetas..."), juce::dontSendNotification);
        const auto all = folders;
        std::weak_ptr<bool> weak = alive;
        scanPool.addJob ([this, weak, all, serial, current = scanSerial]
        {
            const auto patterns = juce::StringArray::fromTokens (practice::trackPatterns(), ";", {});
            std::set<juce::String> extensions;
            for (const auto& p : patterns)
                extensions.insert (p.trim().fromLastOccurrenceOf (".", true, false).toLowerCase());
            for (const auto& folder : all)
            {
                struct Found { juce::String path; juce::int64 size, modified; };
                auto found = std::make_shared<std::vector<Found>>();
                for (const auto& entry : juce::RangedDirectoryIterator (juce::File (folder), true, "*", juce::File::findFiles, juce::File::FollowSymlinks::noCycles))
                {
                    if (current->load() != serial)
                        return;
                    if (static_cast<int> (found->size()) >= maxFilesPerFolder)
                        break;
                    const auto f = entry.getFile();
                    if (extensions.count (f.getFileExtension().toLowerCase()) != 0 && ! f.getFileName().startsWithChar ('.'))
                        found->push_back ({ f.getFullPathName(), entry.getFileSize(), entry.getModificationTime().toMilliseconds() });
                }
                juce::MessageManager::callAsync ([this, weak, folder, found, serial, current, last = folder == all[all.size() - 1]]
                {
                    if (weak.lock() == nullptr || current->load() != serial)
                        return;
                    auto& files = folderFiles[folder];
                    files.clear();
                    for (const auto& f : *found)
                    {
                        owner.library.touch (f.path, f.size, f.modified);
                        files.push_back (f.path);
                    }
                    owner.libraryChanged();
                    rebuildSources();
                    refreshTracks();
                    if (last)
                        readTags();
                });
            }
        });
        if (folders.isEmpty())
            refreshTracks();
    }

    /** Etiquetas de las canciones que aún no se han leído, por tandas. */
    void DjComponent::LibraryView::readTags()
    {
        auto pending = std::make_shared<std::vector<juce::String>>();
        for (const auto& [folder, files] : folderFiles)
            for (const auto& path : files)
                if (const auto* r = owner.library.find (path); r != nullptr && ! r->tagsRead)
                    pending->push_back (path);
        if (pending->empty())
            return;
        const int serial = scanSerial->load();
        std::weak_ptr<bool> weak = alive;
        scanPool.addJob ([this, weak, pending, serial, current = scanSerial]
        {
            constexpr size_t batch = 100;
            for (size_t from = 0; from < pending->size(); from += batch)
            {
                auto infos = std::make_shared<std::vector<std::pair<juce::String, tags::FileInfo>>>();
                for (size_t i = from; i < std::min (pending->size(), from + batch); ++i)
                {
                    if (current->load() != serial)
                        return;
                    const juce::File f ((*pending)[i]);
                    auto info = tags::isSupported (f) ? tags::read (f) : tags::FileInfo();
                    info.tags.pictures.clear();
                    infos->emplace_back ((*pending)[i], std::move (info));
                }
                juce::MessageManager::callAsync ([this, weak, infos]
                {
                    if (weak.lock() == nullptr)
                        return;
                    for (const auto& [path, info] : *infos)
                        if (auto* r = owner.library.find (path))
                        {
                            r->tagsRead = true;
                            if (! info.ok)
                                continue;
                            r->title = info.tags.get (tags::Field::title);
                            r->artist = info.tags.get (tags::Field::artist);
                            r->album = info.tags.get (tags::Field::album);
                            r->genre = info.tags.get (tags::Field::genre);
                            r->year = info.tags.get (tags::Field::year);
                            r->comment = info.tags.get (tags::Field::comment).replaceCharacters ("\r\n", "  ");
                            if (info.seconds > 0.0)
                                r->duration = info.seconds;
                        }
                    owner.libraryChanged();
                    triggerAsyncUpdate();
                });
            }
        });
    }

    // --- Orígenes -------------------------------------------------------------------------------------
    void DjComponent::LibraryView::rebuildSources()
    {
        sources.clear();
        const auto add = [this] (SourceKind kind, const juce::String& name, const juce::String& path = {}, int index = -1, int depth = 0, bool heading = false)
        {
            sources.push_back ({ kind, name, path, index, depth, heading });
        };
        add (SourceKind::all, u ("Toda la colección"));
        add (SourceKind::prepare, u ("Preparar") + " (" + juce::String (static_cast<int> (owner.library.prepare.size())) + ")");
        add (SourceKind::folder, u ("CARPETAS"), {}, -1, 0, true);
        for (const auto& f : folders)
        {
            add (SourceKind::folder, juce::File (f).getFileName().isNotEmpty() ? juce::File (f).getFileName() : f, f);
            // Subcarpetas de primer nivel que tienen canciones
            const auto it = folderFiles.find (f);
            if (it == folderFiles.end())
                continue;
            std::set<juce::String> children;
            const auto prefix = f.endsWithChar (juce::File::getSeparatorChar()) ? f : f + juce::File::getSeparatorString();
            for (const auto& path : it->second)
                if (const auto rest = path.substring (prefix.length()); rest.containsChar (juce::File::getSeparatorChar()))
                    children.insert (rest.upToFirstOccurrenceOf (juce::File::getSeparatorString(), false, false));
            for (const auto& c : children)
                add (SourceKind::folder, c, prefix + c, -1, 1);
        }
        add (SourceKind::list, u ("LISTAS"), {}, -1, 0, true);
        for (size_t i = 0; i < owner.library.playlists.size(); ++i)
            add (SourceKind::list, owner.library.playlists[i].name, {}, static_cast<int> (i));
        if (! owner.library.smartLists.empty())
            add (SourceKind::smart, u ("INTELIGENTES"), {}, -1, 0, true);
        for (size_t i = 0; i < owner.library.smartLists.size(); ++i)
            add (SourceKind::smart, owner.library.smartLists[i].name, {}, static_cast<int> (i));
        if (! owner.library.history.empty())
            add (SourceKind::history, u ("HISTORIAL"), {}, -1, 0, true);
        for (size_t i = owner.library.history.size(); i-- > 0;)
            add (SourceKind::history, juce::Time (owner.library.history[i].started).formatted ("%d/%m/%Y %H:%M"), {}, static_cast<int> (i));
        if (current() == nullptr)
        {
            // El que había ya no está: la primera carpeta, o toda la colección
            const auto it = std::find_if (sources.begin(), sources.end(), [] (const auto& s) { return s.kind == SourceKind::folder && ! s.heading; });
            currentId = (it != sources.end() ? *it : sources.front()).id();
        }
        sourceList->updateContent();
        sourceList->repaint();
    }

    const DjComponent::LibraryView::Source* DjComponent::LibraryView::current() const
    {
        for (const auto& s : sources)
            if (! s.heading && (s.kind == SourceKind::prepare || s.kind == SourceKind::all ? currentId.startsWith (juce::String (static_cast<int> (s.kind)) + "|") : s.id() == currentId))
                return &s;
        return nullptr;
    }

    void DjComponent::LibraryView::selectSource (int index)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int> (sources.size())) || sources[static_cast<size_t> (index)].heading)
            return;
        currentId = sources[static_cast<size_t> (index)].id();
        owner.settings.setValue (Keys::source, currentId);
        // Las listas, el historial y la preparación tienen su propio orden hasta que se ordene por una columna
        const auto kind = sources[static_cast<size_t> (index)].kind;
        sortByOrder = kind == SourceKind::list || kind == SourceKind::history || kind == SourceKind::prepare;
        sourceList->repaint();
        table->deselectAllRows();
        refreshTracks (false);
    }

    std::vector<juce::String> DjComponent::LibraryView::tracksOf (const Source& s) const
    {
        const auto& lib = owner.library;
        std::vector<juce::String> out;
        switch (s.kind)
        {
            case SourceKind::all:
            {
                std::set<juce::String> seen;
                for (const auto& [folder, files] : folderFiles)
                    for (const auto& p : files)
                        if (seen.insert (p).second)
                            out.push_back (p);
                // Lo que está en listas o se ha importado, aunque no esté en ninguna carpeta añadida
                for (const auto& l : lib.playlists)
                    for (const auto& p : l.paths)
                        if (seen.insert (p).second)
                            out.push_back (p);
                break;
            }
            case SourceKind::folder:
            {
                const auto prefix = s.path.endsWithChar (juce::File::getSeparatorChar()) ? s.path : s.path + juce::File::getSeparatorString();
                for (const auto& [folder, files] : folderFiles)
                    if (folder == s.path || prefix.startsWith (folder))
                    {
                        for (const auto& p : files)
                            if (p.startsWith (prefix))
                                out.push_back (p);
                        break;
                    }
                break;
            }
            case SourceKind::prepare: out = lib.prepare; break;
            case SourceKind::list:
                if (juce::isPositiveAndBelow (s.index, static_cast<int> (lib.playlists.size())))
                    out = lib.playlists[static_cast<size_t> (s.index)].paths;
                break;
            case SourceKind::smart:
                if (juce::isPositiveAndBelow (s.index, static_cast<int> (lib.smartLists.size())))
                    out = lib.smartTracks (lib.smartLists[static_cast<size_t> (s.index)].rule, juce::Time::currentTimeMillis());
                break;
            case SourceKind::history:
                if (juce::isPositiveAndBelow (s.index, static_cast<int> (lib.history.size())))
                    for (const auto& [at, path] : lib.history[static_cast<size_t> (s.index)].plays)
                        out.push_back (path);
                break;
        }
        return out;
    }

    void DjComponent::LibraryView::refreshTracks (bool keepSelection)
    {
        const auto before = keepSelection ? selectedPaths() : std::vector<juce::String>();
        rows.clear();
        const auto* s = current();
        if (s == nullptr)
        {
            table->updateContent();
            return;
        }
        auto words = juce::StringArray::fromTokens (search.getText().toLowerCase(), " ", {});
        words.removeEmptyStrings();
        int reference = -1;
        if (compatibleButton.isLit())
        {
            double best = -1.0;
            for (int d = 0; d < numDecks; ++d)
                if (owner.deckState (d).info != nullptr && owner.audibility (d) + (owner.dj.player (d).isPlaying() ? 1.0 : 0.0) > best)
                {
                    best = owner.audibility (d) + (owner.dj.player (d).isPlaying() ? 1.0 : 0.0);
                    reference = d;
                }
        }
        for (const auto& path : tracksOf (*s))
        {
            const auto* r = owner.library.find (path);
            if (! dj::Library::matches (path, r, words))
                continue;
            if (reference >= 0 && (r == nullptr || ! dj::bpmCompatible (r->bpm, owner.currentBpm (reference))
                                   || ! dj::camelotCompatible (r->camelot, owner.currentCamelot (reference))))
                continue;
            rows.push_back (path);
        }
        if (! sortByOrder)
            sortRows();
        table->updateContent();
        juce::SparseSet<int> selection;
        for (size_t i = 0; i < rows.size() && ! before.empty(); ++i)
            if (std::find (before.begin(), before.end(), rows[i]) != before.end())
                selection.addRange ({ static_cast<int> (i), static_cast<int> (i) + 1 });
        table->setSelectedRows (selection, juce::dontSendNotification);
        table->repaint();
        double seconds = 0.0;
        for (const auto& p : rows)
            if (const auto* r = owner.library.find (p))
                seconds += r->duration;
        countLabel.setText (juce::String (static_cast<int> (rows.size())) + u (" canciones") + (seconds > 0.0 ? juce::String::fromUTF8 (" · ") + juce::String (static_cast<int> (seconds / 3600.0)) + " h "
                            + juce::String (static_cast<int> (seconds / 60.0) % 60) + " min" : juce::String()), juce::dontSendNotification);
    }

    void DjComponent::LibraryView::sortRows()
    {
        struct Key { juce::String path, text; double value; };
        std::vector<Key> keys;
        keys.reserve (rows.size());
        const bool numeric = sortColumn == colBpm || sortColumn == colKey || sortColumn == colTime || sortColumn == colRating || sortColumn == colPlays
                             || sortColumn == colLast || sortColumn == colAdded || sortColumn == colPlayed || sortColumn == colWave;
        for (const auto& p : rows)
        {
            const auto* r = owner.library.find (p);
            Key k { p, {}, 0.0 };
            const dj::TrackRecord none;
            const auto& t = r != nullptr ? *r : none;
            switch (sortColumn)
            {
                case colArtist:  k.text = t.artist; break;
                case colGenre:   k.text = t.genre; break;
                case colAlbum:   k.text = t.album; break;
                case colYear:    k.text = t.year; break;
                case colComment: k.text = t.comment; break;
                case colFile:    k.text = p; break;
                case colBpm:     k.value = t.bpm; break;
                case colKey:     k.value = dj::camelotOrder (t.camelot); break;
                case colTime:    k.value = t.duration; break;
                case colRating:  k.value = t.rating; break;
                case colPlays:   k.value = t.plays; break;
                case colLast:    k.value = static_cast<double> (t.lastPlayed); break;
                case colAdded:   k.value = static_cast<double> (t.added); break;
                case colWave:    k.value = t.analysed ? 1.0 : 0.0; break;
                case colPlayed:
                    for (int d = 0; d < numDecks; ++d)
                        if (const auto& info = owner.deckState (d).info; info != nullptr && info->file.getFullPathName() == p)
                            k.value = numDecks - d;
                    break;
                default:         k.text = dj::Library::displayTitle (p, r); break;
            }
            keys.push_back (std::move (k));
        }
        std::stable_sort (keys.begin(), keys.end(), [&] (const Key& a, const Key& b)
        {
            // Lo que no tiene dato va siempre al final
            const bool ea = numeric ? juce::exactlyEqual (a.value, 0.0) : a.text.isEmpty(), eb = numeric ? juce::exactlyEqual (b.value, 0.0) : b.text.isEmpty();
            if (ea != eb)
                return eb;
            if (numeric)
                return sortForwards ? a.value < b.value : b.value < a.value;
            const int c = a.text.compareNatural (b.text);
            return sortForwards ? c < 0 : c > 0;
        });
        for (size_t i = 0; i < keys.size(); ++i)
            rows[i] = keys[i].path;
    }

    void DjComponent::LibraryView::sortOrderChanged (int column, bool forwards)
    {
        if (column == 0)
            return;
        sortColumn = column;
        sortForwards = forwards;
        sortByOrder = false;
        refreshTracks();
    }

    // --- Tabla ------------------------------------------------------------------------------------------
    void DjComponent::LibraryView::repaintTable() { table->repaint(); }

    void DjComponent::LibraryView::paintRowBackground (juce::Graphics& g, int row, int w, int h, bool selected)
    {
        if (selected)
        {
            g.setColour (ui::Colours::brass.withAlpha (0.30f));
            g.fillRect (0, 0, w, h);
        }
        else if (row % 2 == 1)
        {
            g.setColour (juce::Colours::white.withAlpha (0.025f));
            g.fillRect (0, 0, w, h);
        }
        if (juce::isPositiveAndBelow (row, getNumRows()))
            if (const auto* r = owner.library.find (rows[static_cast<size_t> (row)]); r != nullptr && r->colour != 0)
            {
                g.setColour (juce::Colour (r->colour));
                g.fillRect (0, 1, 3, h - 2);
            }
    }

    void DjComponent::LibraryView::paintCell (juce::Graphics& g, int row, int column, int w, int h, bool)
    {
        if (! juce::isPositiveAndBelow (row, getNumRows()))
            return;
        const auto& path = rows[static_cast<size_t> (row)];
        const auto* r = owner.library.find (path);
        const dj::TrackRecord none;
        const auto& t = r != nullptr ? *r : none;
        juce::String loadedOn;
        for (int d = 0; d < numDecks; ++d)
            if (const auto& info = owner.deckState (d).info; info != nullptr && info->file.getFullPathName() == path)
                loadedOn << deckLetter (d);
        const auto text = [&] (const juce::String& s, juce::Justification j = juce::Justification::centredLeft)
        {
            g.drawText (s, 5, 0, w - 8, h, j, true);
        };
        g.setFont (ui::makeFont (13.0f));
        g.setColour (loadedOn.isNotEmpty() ? ui::Colours::amber : t.plays > 0 && t.lastPlayed >= owner.sessionStarted ? ui::Colours::textDim : ui::Colours::text);
        // Con qué plato se compara: el maestro o el que suene
        const int master = owner.dj.getSyncMaster();
        const int ref = master >= 0 ? master : 0;
        const bool compare = owner.deckState (ref).info != nullptr;
        switch (column)
        {
            case colPlayed:
                g.setFont (ui::makeFont (13.0f, true));
                if (loadedOn.isNotEmpty())
                    text (loadedOn, juce::Justification::centred);
                else if (path == owner.previewPath)
                    ui::drawIcon (g, ui::Icon::headphones, juce::Rectangle<float> (static_cast<float> (w), static_cast<float> (h)).withSizeKeepingCentre (15.0f, 15.0f), ui::Colours::good);
                break;
            case colWave:
            {
                if (t.mini.isEmpty())
                    break;
                const juce::Colour bands[3] = { juce::Colour (0xff2f6fd6), juce::Colour (0xffe0913a), juce::Colour (0xfff3ece0) };
                const int n = t.mini.length();
                const float step = static_cast<float> (w - 6) / static_cast<float> (n), mid = static_cast<float> (h) * 0.5f;
                for (int i = 0; i < n; ++i)
                {
                    const auto [level, band] = dj::miniWaveColumn (t.mini, i);
                    const float half = std::max (0.5f, level * (mid - 2.0f));
                    g.setColour (bands[band]);
                    g.fillRect (3.0f + static_cast<float> (i) * step, mid - half, std::max (0.8f, step), 2.0f * half);
                }
                if (path == owner.previewPath && t.duration > 0.0)
                {
                    g.setColour (ui::Colours::bad);
                    g.fillRect (3.0f + static_cast<float> (owner.dj.previewPlayer().getPosition() / t.duration) * static_cast<float> (w - 6), 1.0f, 2.0f, static_cast<float> (h - 2));
                }
                break;
            }
            case colTitle: text (dj::Library::displayTitle (path, r)); break;
            case colArtist: text (t.artist); break;
            case colBpm:
                if (compare && dj::bpmCompatible (t.bpm, owner.currentBpm (ref)))
                    g.setColour (ui::Colours::good);
                text (t.bpm > 0.0 ? number (t.bpm, 1) : juce::String(), juce::Justification::centredRight);
                break;
            case colKey:
                if (compare && dj::camelotCompatible (t.camelot, owner.currentCamelot (ref)))
                    g.setColour (ui::Colours::good);
                text (t.camelot, juce::Justification::centredRight);
                break;
            case colTime: text (t.duration > 0.0 ? shortClock (t.duration) : juce::String(), juce::Justification::centredRight); break;
            case colRating:
                g.setFont (juce::Font (juce::FontOptions (14.0f)));
                for (int i = 0; i < 5; ++i)
                {
                    g.setColour (i < t.rating ? ui::Colours::brassLight : ui::Colours::textDim.withAlpha (0.35f));
                    g.drawText (i < t.rating ? star : emptyStar, 4 + i * 14, 0, 14, h, juce::Justification::centred);
                }
                break;
            case colGenre: text (t.genre); break;
            case colAlbum: text (t.album); break;
            case colYear: text (t.year); break;
            case colComment: text (t.comment); break;
            case colPlays: text (t.plays > 0 ? juce::String (t.plays) : juce::String(), juce::Justification::centredRight); break;
            case colLast: text (dateText (t.lastPlayed)); break;
            case colAdded: text (dateText (t.added)); break;
            case colFile: text (path); break;
            default: break;
        }
    }

    void DjComponent::LibraryView::cellClicked (int row, int column, const juce::MouseEvent& e)
    {
        if (! juce::isPositiveAndBelow (row, getNumRows()))
            return;
        if (e.mods.isPopupMenu())
        {
            showTrackMenu();
            return;
        }
        const auto path = rows[static_cast<size_t> (row)];
        const auto cell = table->getCellPosition (column, row, true);
        const int x = e.getEventRelativeTo (table.get()).x - cell.getX();
        if (column == colWave && ! e.mods.isAnyModifierKeyDown())
            owner.previewTrack (path, juce::jlimit (0.0, 1.0, static_cast<double> (x - 3) / std::max (1, cell.getWidth() - 6)));
        else if (column == colPlayed && path == owner.previewPath)
            owner.stopPreview();
        else if (column == colRating && ! e.mods.isAnyModifierKeyDown())
        {
            if (auto* r = owner.library.find (path))
            {
                const int stars = juce::jlimit (1, 5, (x - 4) / 14 + 1);
                r->rating = r->rating == stars ? 0 : stars;       // la misma estrella otra vez: sin valorar
                owner.libraryChanged();
                table->repaintRow (row);
            }
        }
    }

    void DjComponent::LibraryView::cellDoubleClicked (int row, int column, const juce::MouseEvent&)
    {
        if (! juce::isPositiveAndBelow (row, getNumRows()) || column == colWave || column == colRating)
            return;
        returnKeyPressed (row);
    }

    void DjComponent::LibraryView::returnKeyPressed (int row)
    {
        if (! juce::isPositiveAndBelow (row, getNumRows()))
            return;
        // Al plato que no suena: primero uno vacío y, si no, el primero parado
        int target = -1;
        for (const bool wantEmpty : { true, false })
            for (int d = 0; d < owner.visibleDecks && target < 0; ++d)
                if (! owner.dj.player (d).isPlaying() && ! owner.deckState (d).loading && (! wantEmpty || owner.deckState (d).info == nullptr))
                    target = d;
        if (target < 0)
            owner.showMessage (u ("Todos los platos están sonando: para uno antes de cargar otra canción."));
        else
            owner.loadDeck (target, juce::File (rows[static_cast<size_t> (row)]));
    }

    void DjComponent::LibraryView::deleteKeyPressed (int)
    {
        const auto* s = current();
        if (s == nullptr || (s->kind != SourceKind::list && s->kind != SourceKind::prepare))
            return;
        auto& lib = owner.library;
        auto* list = s->kind == SourceKind::prepare ? &lib.prepare
                   : juce::isPositiveAndBelow (s->index, static_cast<int> (lib.playlists.size())) ? &lib.playlists[static_cast<size_t> (s->index)].paths : nullptr;
        if (list == nullptr)
            return;
        const auto gone = selectedPaths();
        std::erase_if (*list, [&] (const auto& p) { return std::find (gone.begin(), gone.end(), p) != gone.end(); });
        owner.libraryChanged (true);
        rebuildSources();
        refreshTracks (false);
    }

    juce::var DjComponent::LibraryView::getDragSourceDescription (const juce::SparseSet<int>& selected)
    {
        juce::StringArray paths;
        for (int i = 0; i < selected.size(); ++i)
            if (juce::isPositiveAndBelow (selected[i], getNumRows()))
                paths.add (rows[static_cast<size_t> (selected[i])]);
        return paths.isEmpty() ? juce::var() : juce::var ("dj:" + paths.joinIntoString ("\n"));
    }

    juce::String DjComponent::LibraryView::selectedPath() const
    {
        const int row = table->getSelectedRow();
        return juce::isPositiveAndBelow (row, static_cast<int> (rows.size())) ? rows[static_cast<size_t> (row)] : juce::String();
    }
    std::vector<juce::String> DjComponent::LibraryView::selectedPaths() const
    {
        std::vector<juce::String> out;
        const auto selected = table->getSelectedRows();
        for (int i = 0; i < selected.size(); ++i)
            if (juce::isPositiveAndBelow (selected[i], static_cast<int> (rows.size())))
                out.push_back (rows[static_cast<size_t> (selected[i])]);
        return out;
    }
    void DjComponent::LibraryView::moveSelection (int step)
    {
        if (rows.empty())
            return;
        const int row = juce::jlimit (0, getNumRows() - 1, table->getSelectedRow() < 0 ? 0 : table->getSelectedRow() + step);
        table->selectRow (row);
        table->scrollToEnsureRowIsOnscreen (row);
    }
    void DjComponent::LibraryView::select (const juce::String& path)
    {
        const auto it = std::find (rows.begin(), rows.end(), path);
        if (it == rows.end())
            return;
        table->selectRow (static_cast<int> (it - rows.begin()));
        table->scrollToEnsureRowIsOnscreen (static_cast<int> (it - rows.begin()));
    }

    void DjComponent::LibraryView::addToPrepare (const std::vector<juce::String>& paths)
    {
        auto& list = owner.library.prepare;
        for (const auto& p : paths)
            if (std::find (list.begin(), list.end(), p) == list.end())
                list.push_back (p);
        owner.libraryChanged (true);
        rebuildSources();
        if (const auto* s = current(); s != nullptr && s->kind == SourceKind::prepare)
            refreshTracks();
    }

    void DjComponent::LibraryView::showTrackMenu()
    {
        const auto paths = selectedPaths();
        if (paths.empty())
            return;
        const auto* s = current();
        juce::PopupMenu m, load, rate, colour, lists;
        for (int d = 0; d < owner.visibleDecks; ++d)
            load.addItem (100 + d, u ("Plato ") + deckLetter (d), ! owner.dj.player (d).isPlaying());
        for (int i = 0; i <= 5; ++i)
            rate.addItem (200 + i, i == 0 ? u ("Sin valorar") : juce::String::repeatedString (star, i));
        colour.addItem (300, u ("Sin color"));
        const char* names[] = { "Verde", "Rojo", "Naranja", "Azul", "Morado", "Turquesa", "Rosa", "Amarillo" };
        for (int i = 0; i < 8; ++i)
            colour.addColouredItem (301 + i, u (names[i]), cueColours[static_cast<size_t> (i)]);
        for (size_t i = 0; i < owner.library.playlists.size(); ++i)
            lists.addItem (1000 + static_cast<int> (i), owner.library.playlists[i].name);
        lists.addSeparator();
        lists.addItem (999, u ("Lista nueva..."));
        m.addSubMenu (u ("Cargar en"), load, paths.size() == 1);
        m.addItem (1, u ("Preescuchar por los auriculares"), paths.size() == 1);
        m.addSeparator();
        m.addItem (2, u ("Añadir a «Preparar»"));
        m.addSubMenu (u ("Añadir a la lista"), lists);
        if (s != nullptr && (s->kind == SourceKind::list || s->kind == SourceKind::prepare))
            m.addItem (3, u ("Quitar de la lista"));
        m.addSeparator();
        m.addSubMenu (u ("Valoración"), rate);
        m.addSubMenu (u ("Color"), colour);
        m.addItem (6, u ("Borrar las veces que ha sonado"));
        m.addSeparator();
        m.addItem (4, u ("Analizar"));
        m.addItem (5, u ("Abrir la carpeta del archivo"), paths.size() == 1);
        juce::Component::SafePointer<LibraryView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, paths] (int r)
        {
            if (safe == nullptr || r == 0)
                return;
            auto& o = safe->owner;
            const auto each = [&] (const std::function<void (dj::TrackRecord&)>& f)
            {
                for (const auto& p : paths)
                    if (auto* t = o.library.find (p))
                        f (*t);
                o.libraryChanged();
                safe->repaintTable();
            };
            if (r == 1)      o.previewTrack (paths.front(), 0.2);
            else if (r == 2) safe->addToPrepare (paths);
            else if (r == 3) safe->deleteKeyPressed (0);
            else if (r == 4) o.queueAnalysis (paths);
            else if (r == 5) juce::File (paths.front()).revealToUser();
            else if (r == 6) each ([] (auto& t) { t.plays = 0; t.lastPlayed = 0; });
            else if (r >= 100 && r < 104) o.loadDeck (r - 100, juce::File (paths.front()));
            else if (r >= 200 && r <= 205) each ([r] (auto& t) { t.rating = r - 200; });
            else if (r >= 300 && r <= 308) each ([r] (auto& t) { t.colour = r == 300 ? 0 : cueColours[static_cast<size_t> (r - 301)].getARGB(); });
            else if (r == 999)
                safe->askName (u ("Lista nueva"), u ("Mi lista"), [safe, paths] (juce::String name)
                {
                    auto& lib = safe->owner.library;
                    lib.playlists.push_back ({ lib.uniqueListName (name), paths });
                    safe->owner.libraryChanged (true);
                    safe->rebuildSources();
                });
            else if (r >= 1000 && r - 1000 < static_cast<int> (o.library.playlists.size()))
            {
                auto& list = o.library.playlists[static_cast<size_t> (r - 1000)].paths;
                for (const auto& p : paths)
                    if (std::find (list.begin(), list.end(), p) == list.end())
                        list.push_back (p);
                o.libraryChanged (true);
                safe->refreshTracks();
            }
        });
    }

    void DjComponent::LibraryView::dropOnSource (int index, const juce::StringArray& paths)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int> (sources.size())))
            return;
        const auto s = sources[static_cast<size_t> (index)];
        std::vector<juce::String> list (paths.begin(), paths.end());
        if (s.kind == SourceKind::prepare)
            addToPrepare (list);
        else if (s.kind == SourceKind::list && juce::isPositiveAndBelow (s.index, static_cast<int> (owner.library.playlists.size())))
        {
            auto& to = owner.library.playlists[static_cast<size_t> (s.index)].paths;
            for (const auto& p : list)
                if (std::find (to.begin(), to.end(), p) == to.end())
                    to.push_back (p);
            owner.libraryChanged (true);
            refreshTracks();
            owner.showMessage (u ("Añadidas a «") + s.name + u ("»."));
        }
    }

    void DjComponent::LibraryView::showSourceMenu (int index)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int> (sources.size())))
            return;
        const auto s = sources[static_cast<size_t> (index)];
        juce::PopupMenu m;
        if (s.kind == SourceKind::folder)
        {
            m.addItem (1, u ("Añadir una carpeta..."));
            m.addItem (2, u ("Volver a leer las carpetas"));
            if (! s.heading && s.depth == 0)
                m.addItem (3, u ("Quitar esta carpeta de la mesa (no borra los archivos)"));
        }
        else if (! s.heading)
        {
            if (s.kind == SourceKind::smart)
                m.addItem (4, u ("Cambiar las condiciones..."));
            if (s.kind == SourceKind::list || s.kind == SourceKind::smart)
                m.addItem (5, u ("Cambiar el nombre..."));
            m.addItem (6, u ("Exportar como M3U8..."));
            if (s.kind == SourceKind::history)
                m.addItem (9, u ("Convertir en lista"));
            if (s.kind == SourceKind::prepare)
                m.addItem (8, u ("Vaciar"));
            if (s.kind != SourceKind::prepare && s.kind != SourceKind::all)
            {
                m.addSeparator();
                m.addItem (7, u ("Borrar (las canciones no se tocan)"));
            }
        }
        if (m.getNumItems() == 0)
            return;
        juce::Component::SafePointer<LibraryView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, s] (int r)
        {
            if (safe == nullptr || r == 0)
                return;
            auto& lib = safe->owner.library;
            const auto i = static_cast<size_t> (std::max (0, s.index));
            const auto changed = [&safe]
            {
                safe->owner.libraryChanged (true);
                safe->rebuildSources();
                safe->refreshTracks (false);
            };
            switch (r)
            {
                case 1: safe->chooseFolder(); break;
                case 2: safe->rescan(); break;
                case 3:
                    safe->folders.removeString (s.path);
                    safe->folderFiles.erase (s.path);
                    safe->owner.settings.setValue (Keys::folders, safe->folders.joinIntoString ("\n"));
                    safe->rebuildSources();
                    safe->refreshTracks (false);
                    break;
                case 4: safe->editSmartList (s.index); break;
                case 5:
                    safe->askName (u ("Nombre de la lista"), s.name, [safe, s, i] (juce::String name)
                    {
                        auto& l = safe->owner.library;
                        if (name == s.name)
                            return;
                        name = l.uniqueListName (name);
                        if (s.kind == SourceKind::list && i < l.playlists.size())        l.playlists[i].name = name;
                        else if (s.kind == SourceKind::smart && i < l.smartLists.size()) l.smartLists[i].name = name;
                        safe->owner.libraryChanged (true);
                        safe->rebuildSources();
                        safe->refreshTracks (false);
                    });
                    break;
                case 6:
                {
                    const auto paths = safe->tracksOf (s);
                    safe->owner.chooser = std::make_unique<juce::FileChooser> (u ("Exportar la lista"),
                        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (juce::File::createLegalFileName (s.name.replaceCharacter ('/', '-')) + ".m3u8"), "*.m3u8");
                    safe->owner.chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                        [safe, paths] (const juce::FileChooser& fc)
                        {
                            if (safe == nullptr || fc.getResult() == juce::File())
                                return;
                            const auto file = fc.getResult().withFileExtension ("m3u8");
                            safe->owner.showMessage (safe->owner.library.exportM3u (file, paths) ? u ("Lista guardada en ") + file.getFullPathName()
                                                                                                 : u ("No se puede escribir en ") + file.getFullPathName());
                        });
                    break;
                }
                case 7:
                    if (s.kind == SourceKind::list && i < lib.playlists.size())        lib.playlists.erase (lib.playlists.begin() + static_cast<std::ptrdiff_t> (i));
                    else if (s.kind == SourceKind::smart && i < lib.smartLists.size()) lib.smartLists.erase (lib.smartLists.begin() + static_cast<std::ptrdiff_t> (i));
                    else if (s.kind == SourceKind::history && i < lib.history.size())  lib.history.erase (lib.history.begin() + static_cast<std::ptrdiff_t> (i));
                    changed();
                    break;
                case 8: lib.prepare.clear(); changed(); break;
                case 9:
                    lib.playlists.push_back ({ lib.uniqueListName (u ("Sesión ") + s.name.replaceCharacter ('/', '-')), safe->tracksOf (s) });
                    changed();
                    break;
                default: break;
            }
        });
    }

    void DjComponent::LibraryView::askName (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done)
    {
        auto* w = new juce::AlertWindow (title, {}, juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("nombre", initial, u ("Nombre:"));
        w->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<LibraryView> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, done] (int r)
        {
            const auto name = w->getTextEditorContents ("nombre").trim();
            if (safe != nullptr && r == 1 && name.isNotEmpty())
                done (name);
        }), true);
    }

    /** Condiciones de una lista inteligente (index < 0: nueva). */
    void DjComponent::LibraryView::editSmartList (int index)
    {
        auto& lib = owner.library;
        const bool existing = juce::isPositiveAndBelow (index, static_cast<int> (lib.smartLists.size()));
        const auto list = existing ? lib.smartLists[static_cast<size_t> (index)] : dj::SmartList { u ("Lista inteligente"), {} };
        const auto text = [] (double v) { return v > 0.0 ? number (v, std::abs (v - std::round (v)) < 0.005 ? 0 : 2) : juce::String(); };
        auto* w = new juce::AlertWindow (u ("Lista inteligente"), u ("Se rellena sola con las canciones que cumplan todas las condiciones. Deja vacías las que no quieras."),
                                         juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("nombre", list.name, u ("Nombre:"));
        w->addTextEditor ("texto", list.rule.text, u ("Contiene (título, artista, álbum, comentario):"));
        w->addTextEditor ("genero", list.rule.genre, u ("Género:"));
        w->addTextEditor ("desde", text (list.rule.bpmFrom), u ("BPM desde:"));
        w->addTextEditor ("hasta", text (list.rule.bpmTo), u ("BPM hasta:"));
        w->addTextEditor ("tono", list.rule.camelot, u ("Encaja con la tonalidad (8A, Am...):"));
        w->addTextEditor ("dias", list.rule.addedDays > 0 ? juce::String (list.rule.addedDays) : juce::String(), u ("Añadida en los últimos días:"));
        w->addComboBox ("estrellas", { u ("Cualquiera"), u ("1 estrella o más"), u ("2 estrellas o más"), u ("3 estrellas o más"), u ("4 estrellas o más"), u ("5 estrellas") }, u ("Valoración:"));
        w->getComboBoxComponent ("estrellas")->setSelectedItemIndex (list.rule.minRating);
        w->addComboBox ("sonada", { u ("Da igual"), u ("Solo las que no han sonado nunca") }, u ("Ha sonado:"));
        w->getComboBoxComponent ("sonada")->setSelectedItemIndex (list.rule.neverPlayed ? 1 : 0);
        w->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<LibraryView> safe (this);
        w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, index, existing, old = list.name] (int r)
        {
            if (safe == nullptr || r != 1)
                return;
            const auto value = [w] (const char* id) { return w->getTextEditorContents (id).trim(); };
            const auto num = [&] (const char* id) { return std::max (0.0, value (id).replaceCharacter (',', '.').getDoubleValue()); };
            dj::SmartList s;
            s.rule.text = value ("texto");
            s.rule.genre = value ("genero");
            s.rule.bpmFrom = num ("desde");
            s.rule.bpmTo = num ("hasta");
            s.rule.camelot = dj::camelotFromText (value ("tono"));
            s.rule.addedDays = juce::jlimit (0, 36500, value ("dias").getIntValue());
            s.rule.minRating = w->getComboBoxComponent ("estrellas")->getSelectedItemIndex();
            s.rule.neverPlayed = w->getComboBoxComponent ("sonada")->getSelectedItemIndex() == 1;
            auto name = value ("nombre");
            if (name.isEmpty())
                name = u ("Lista inteligente");
            auto& l = safe->owner.library;
            s.name = existing && name == old ? name : l.uniqueListName (name);
            if (existing && juce::isPositiveAndBelow (index, static_cast<int> (l.smartLists.size())))
                l.smartLists[static_cast<size_t> (index)] = s;
            else
                l.smartLists.push_back (s);
            safe->currentId = juce::String (static_cast<int> (SourceKind::smart)) + "|" + s.name;
            safe->owner.libraryChanged (true);
            safe->rebuildSources();
            safe->sortByOrder = false;
            safe->refreshTracks (false);
        }), true);
    }

    void DjComponent::LibraryView::showImportMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, u ("Colección de rekordbox (XML)..."));
        m.addItem (2, u ("Listas M3U o M3U8..."));
        juce::Component::SafePointer<LibraryView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&importButton), [safe] (int r)
        {
            if (safe == nullptr || r == 0)
                return;
            const bool rekordbox = r == 1;
            safe->owner.chooser = std::make_unique<juce::FileChooser> (rekordbox ? u ("Archivo XML exportado desde rekordbox (Archivo > Exportar colección en formato xml)") : u ("Listas M3U"),
                                                                       juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), rekordbox ? "*.xml" : "*.m3u;*.m3u8");
            const int mode = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | (rekordbox ? 0 : juce::FileBrowserComponent::canSelectMultipleItems);
            safe->owner.chooser->launchAsync (mode, [safe, rekordbox] (const juce::FileChooser& fc)
            {
                if (safe == nullptr || fc.getResults().isEmpty())
                    return;
                dj::Library::ImportResult total;
                for (const auto& f : fc.getResults())
                {
                    const auto one = rekordbox ? safe->owner.library.importRekordbox (f) : safe->owner.library.importM3u (f);
                    total.tracks += one.tracks;
                    total.missing += one.missing;
                    total.lists += one.lists;
                    if (one.error.isNotEmpty())
                        total.error = f.getFileName();
                }
                safe->owner.libraryChanged (true);
                safe->owner.libraryChanged();
                safe->rebuildSources();
                safe->refreshTracks();
                if (total.error.isNotEmpty() && total.tracks == 0)
                    safe->owner.showMessage (u ("No se ha podido leer ") + total.error);
                else
                    safe->owner.showMessage (u ("Importado: ") + juce::String (total.tracks) + u (" canciones y ") + juce::String (total.lists) + u (" listas")
                                             + (total.missing > 0 ? u (" (faltan ") + juce::String (total.missing) + u (" archivos que ya no están en su sitio)") : juce::String()) + ".");
            });
        });
    }

    // =====================================================================================
    void DjComponent::LibraryView::paint (juce::Graphics& g)
    {
        g.setColour (ui::Colours::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 5.0f);
    }

    void DjComponent::LibraryView::resized()
    {
        auto r = getLocalBounds().reduced (4);
        auto top = r.removeFromTop (24);
        r.removeFromTop (3);
        const int sourcesW = juce::jlimit (130, 210, r.getWidth() * 17 / 100);
        const auto put = [&top] (juce::Component& c, int w)
        {
            c.setBounds (top.removeFromLeft (w));
            top.removeFromLeft (3);
        };
        put (addFolderButton, 72);
        put (newListButton, 58);
        put (importButton, 74);
        analyseButton.setBounds (top.removeFromRight (86));
        top.removeFromRight (3);
        compatibleButton.setBounds (top.removeFromRight (84));
        top.removeFromRight (6);
        countLabel.setBounds (top.removeFromRight (std::min (170, top.getWidth() / 3)));
        search.setBounds (top);
        sourceList->setBounds (r.removeFromLeft (sourcesW));
        r.removeFromLeft (4);
        table->setBounds (r);
    }
}
