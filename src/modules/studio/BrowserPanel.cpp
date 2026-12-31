#include "modules/studio/BrowserPanel.h"

#include "core/DataFolder.h"
#include "core/Paths.h"
#include "core/SystemAudio.h"
#include "drums/DrumPattern.h"
#include "dsp/fx/Effect.h"
#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

#include <algorithm>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String fx (const char* text) { return juce::String::fromUTF8 (amt::i18n::trc ("efecto", text)); }

        constexpr const char* folderKey = "studio.browser.folder";
        constexpr const char* tabKey = "studio.browser.tab";
        constexpr const char* mediaFiles = "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.mid;*.midi";
        constexpr int maxFiles = 3000;

        /** Todas las palabras de la búsqueda están en el texto (sin mirar tildes ni mayúsculas). */
        bool matches (const juce::StringArray& words, const juce::String& text)
        {
            if (words.isEmpty())
                return true;
            const auto t = juce::String::fromUTF8 (library::normaliseForSearch (text.toStdString()).c_str());
            return std::all_of (words.begin(), words.end(), [&t] (const juce::String& w) { return t.contains (w); });
        }
    }

    juce::var BrowserItem::toVar() const
    {
        juce::DynamicObject::Ptr o = new juce::DynamicObject();
        o->setProperty ("amtItem", static_cast<int> (kind));
        o->setProperty ("id", id);
        o->setProperty ("name", name);
        o->setProperty ("number", number);
        o->setProperty ("stereo", stereo);
        return o.get();
    }

    std::optional<BrowserItem> BrowserItem::fromVar (const juce::var& v)
    {
        const auto* o = v.getDynamicObject();
        if (o == nullptr || ! o->hasProperty ("amtItem"))
            return std::nullopt;
        BrowserItem item;
        item.kind = static_cast<Kind> (static_cast<int> (o->getProperty ("amtItem")));
        item.id = o->getProperty ("id").toString();
        item.name = o->getProperty ("name").toString();
        item.number = o->getProperty ("number");
        item.stereo = o->getProperty ("stereo");
        return item;
    }

    bool BrowserPanel::isMediaFile (const juce::File& file) { return file.hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;mid;midi"); }

    BrowserPanel::BrowserPanel (library::LibraryManager& l, juce::PropertiesFile& s) : libraryManager (l), settings (s)
    {
        const char* names[] = { "Instrum.", "Efectos", "Ritmos", "Archivos" };
        const char* tips[] = { "Instrumentos: los de verdad (entradas de audio) y los que suenan por MIDI. Arrástralos a las pistas",
                               "Efectos: arrástralos encima de una pista",
                               "Ritmos de batería: arrástralos a la canción. Se ponen como notas MIDI, con el tempo de la canción",
                               "Audio y MIDI del ordenador: escúchalos y arrástralos a la canción" };
        for (int i = 0; i < 4; ++i)
        {
            tabs[i].setButtonText (u (names[i]));
            tabs[i].setTooltip (u (tips[i]));
            tabs[i].setWantsKeyboardFocus (false);
            tabs[i].setColour (juce::TextButton::buttonOnColourId, ui::Colours::brassDark);
            tabs[i].setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 3 ? juce::Button::ConnectedOnRight : 0));
            tabs[i].onClick = [this, i] { setTab (static_cast<Tab> (i)); };
            addAndMakeVisible (tabs[i]);
        }

        search.setTextToShowWhenEmpty (u ("Buscar..."), ui::Colours::textDim);
        search.setFont (ui::makeFont (14.5f));
        search.onTextChange = [this] { rebuild(); };
        search.onEscapeKey = [this]
        {
            search.clear();
            rebuild();
            if (auto* parent = getParentComponent())
                parent->grabKeyboardFocus();
        };
        search.onReturnKey = [this]
        {
            for (int i = 0; i < getNumRows(); ++i)
                if (rows[static_cast<size_t> (i)].type == Row::Type::item)
                {
                    list.selectRow (i);
                    list.grabKeyboardFocus();
                    return;
                }
        };
        addAndMakeVisible (search);

        kindBox.addItem (u ("Reales y MIDI"), 1);
        kindBox.addItem (u ("Reales (micrófono, línea)"), 2);
        kindBox.addItem (u ("MIDI (virtuales)"), 3);
        kindBox.setSelectedId (1, juce::dontSendNotification);
        kindBox.setWantsKeyboardFocus (false);
        kindBox.setTooltip (u ("Reales: los que grabas tú con un micrófono o un cable. MIDI: los que toca el programa a partir de notas"));
        kindBox.onChange = [this] { rebuild(); };
        addChildComponent (kindBox);

        placeBox.setWantsKeyboardFocus (false);
        placeBox.setTooltip (u ("Ir a una carpeta"));
        placeBox.onChange = [this]
        {
            const int id = placeBox.getSelectedId();
            if (id == 1000)
            {
                auto chooser = std::make_shared<juce::FileChooser> (u ("Elegir una carpeta"), folder);
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                      [safe = juce::Component::SafePointer<BrowserPanel> (this), chooser] (const juce::FileChooser& fc)
                                      {
                                          if (safe != nullptr && fc.getResult().isDirectory())
                                              safe->goTo (fc.getResult());
                                      });
            }
            else if (juce::isPositiveAndBelow (id - 1, static_cast<int> (places.size())))
                goTo (places[static_cast<size_t> (id - 1)]);
        };
        addChildComponent (placeBox);
        upButton.setTooltip (u ("Subir a la carpeta de encima"));
        upButton.setWantsKeyboardFocus (false);
        upButton.onClick = [this] { goTo (folder.getParentDirectory()); };
        addChildComponent (upButton);
        previewButton.setTooltip (u ("Escuchar el archivo elegido"));
        previewButton.setWantsKeyboardFocus (false);
        previewButton.onClick = [this] { togglePreview(); };
        addChildComponent (previewButton);

        list.setModel (this);
        list.setRowHeight (25);
        list.setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
        list.setOutlineThickness (0);
        addAndMakeVisible (list);

        hint.setFont (ui::makeFont (12.0f));
        hint.setColour (juce::Label::textColourId, ui::Colours::textDim);
        hint.setMinimumHorizontalScale (0.75f);
        hint.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (hint);

        folder = fileFromPath (settings.getValue (folderKey));
        if (! folder.isDirectory())
            folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
        libraryManager.addChangeListener (this);
        setTab (static_cast<Tab> (juce::jlimit (0, 3, settings.getIntValue (tabKey, 0))));
    }

    BrowserPanel::~BrowserPanel()
    {
        libraryManager.removeChangeListener (this);
        list.setModel (nullptr);
    }

    void BrowserPanel::chooseSoundFor (const juce::String& trackName)
    {
        stopChoosing();
        kindBefore = kindBox.getSelectedId();
        setTab (Tab::instruments);
        choosing = true;
        choosingFor = trackName;
        kindBox.setSelectedId (3, juce::dontSendNotification);
        updateHint();
        rebuild();
    }

    void BrowserPanel::stopChoosing()
    {
        if (! choosing)
            return;
        choosing = false;
        choosingFor.clear();
        kindBox.setSelectedId (kindBefore, juce::dontSendNotification);
        updateHint();
        rebuild();
    }

    void BrowserPanel::updateHint()
    {
        const char* hints[] = { "Arrastra a las pistas · doble clic: pista nueva", "Arrastra a una pista · doble clic: en la elegida", "Arrastra a la canción: notas MIDI, a su tempo",
                                "Arrastra a la canción" };
        hint.setText (choosing ? u ("Doble clic: ponerlo en ") + choosingFor : u (hints[static_cast<int> (tab)]), juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, choosing ? ui::Colours::amber : ui::Colours::textDim);
    }

    void BrowserPanel::setTab (Tab newTab)
    {
        stopChoosing();
        tab = newTab;
        settings.setValue (tabKey, static_cast<int> (tab));
        for (int i = 0; i < 4; ++i)
            tabs[i].setToggleState (i == static_cast<int> (tab), juce::dontSendNotification);
        kindBox.setVisible (tab == Tab::instruments);
        for (auto* c : std::initializer_list<juce::Component*> { &placeBox, &upButton, &previewButton })
            c->setVisible (tab == Tab::files);
        updateHint();
        search.setText ({}, juce::dontSendNotification);
        resized();
        refresh();
        list.setVerticalPosition (0.0);
    }

    void BrowserPanel::refresh()
    {
        if (tab == Tab::files)
            fillPlaces();
        rebuild();
    }

    void BrowserPanel::rebuild()
    {
        const auto* before = rowAt (list.getSelectedRow());
        const auto kept = before != nullptr ? before->section + before->title : juce::String();
        rows.clear();
        switch (tab)
        {
            case Tab::instruments: fillInstruments(); break;
            case Tab::effects:     fillEffects(); break;
            case Tab::loops:       fillLoops(); break;
            case Tab::files:       fillFiles(); break;
        }
        list.updateContent();
        int again = -1;
        for (int i = 0; i < getNumRows() && again < 0; ++i)
            if (kept.isNotEmpty() && rows[static_cast<size_t> (i)].section + rows[static_cast<size_t> (i)].title == kept)
                again = i;
        if (again >= 0)
            list.selectRow (again, true);
        else
            list.deselectAllRows();
        list.repaint();
    }

    void BrowserPanel::addSection (const juce::String& name, std::vector<Row> content, bool closedAtFirst)
    {
        const auto words = juce::StringArray::fromTokens (juce::String::fromUTF8 (library::normaliseForSearch (search.getText().toStdString()).c_str()), true);
        std::erase_if (content, [&] (const Row& r) { return ! matches (words, r.title + " " + r.detail + " " + name); });
        if (content.empty())
            return;
        // Buscando se abre todo; si no, como lo dejó el usuario
        const auto known = closed.find (name);
        const bool isClosed = words.isEmpty() && (known != closed.end() ? known->second : closedAtFirst);
        Row header;
        header.type = Row::Type::section;
        header.title = header.section = name;
        header.count = static_cast<int> (content.size());
        header.icon = isClosed ? ui::Icon::chevronRight : ui::Icon::none;
        rows.push_back (std::move (header));
        if (! isClosed)
            for (auto& r : content)
            {
                r.section = name;
                rows.push_back (std::move (r));
            }
    }

    void BrowserPanel::fillInstruments()
    {
        using Kind = BrowserItem::Kind;
        const auto make = [] (Kind kind, const juce::String& title, const juce::String& detail, ui::Icon icon)
        {
            Row r;
            r.title = r.item.name = title;
            r.detail = detail;
            r.icon = icon;
            r.item.kind = kind;
            return r;
        };
        const int wanted = kindBox.getSelectedId();
        if (wanted != 3)
        {
            std::vector<Row> inputs;
            const int count = std::max (1, numInputs != nullptr ? numInputs() : 1);
            for (int ch = 0; ch < count; ++ch)
            {
                auto r = make (Kind::input, u ("Entrada ") + juce::String (ch + 1), u ("micrófono, guitarra, bajo..."), ui::Icon::mic);
                r.item.number = ch;
                inputs.push_back (std::move (r));
            }
            for (int ch = 0; ch + 1 < count; ch += 2)
            {
                auto r = make (Kind::input, u ("Entradas ") + juce::String (ch + 1) + "-" + juce::String (ch + 2), u ("estéreo: teclado, mesa..."), ui::Icon::mic);
                r.item.number = ch;
                r.item.stereo = true;
                inputs.push_back (std::move (r));
            }
            if (SystemAudio::isSupported())
                inputs.push_back (make (Kind::system, u ("Audio del ordenador"), u ("un vídeo, el navegador..."), ui::Icon::headphones));
            inputs.push_back (make (Kind::drumMachine, u ("Caja de ritmos"), u ("graba lo que toca"), ui::Icon::drum));
            addSection (u ("Reales (se graba audio)"), std::move (inputs), false);
        }
        if (wanted != 2)
        {
            std::vector<Row> included;
            included.push_back (make (Kind::builtin, u ("Sintetizador incluido"), {}, ui::Icon::piano));
            included.back().item.id = "builtin";
            included.push_back (make (Kind::builtin, u ("Sintetizador con mandos"), u ("bajos, leads, pads"), ui::Icon::sliders));
            included.back().item.id = "synth";
            included.push_back (make (Kind::builtin, u ("Batería incluida"), {}, ui::Icon::drum));
            included.back().item.id = "builtin-drums";
            addSection (u ("MIDI: incluidos"), std::move (included), false);

            std::vector<Row> favourites, sfz, sf2, plugins;
            for (const auto& e : libraryManager.index().entries())
            {
                if (! library::isPlayable (e.kind))
                    continue;
                const bool plugin = e.kind == library::EntryKind::pluginInstrument;
                auto r = make (Kind::instrument, juce::String::fromUTF8 (e.name.c_str()), juce::String::fromUTF8 (e.vendor.c_str()), plugin ? ui::Icon::plug : ui::Icon::piano);
                r.item.number = static_cast<int> (e.kind);
                r.item.id = juce::String::fromUTF8 (e.location.c_str());
                if (e.favourite)
                    favourites.push_back (r);
                (plugin ? plugins : e.kind == library::EntryKind::sf2 ? sf2 : sfz).push_back (std::move (r));
            }
            const bool any = ! (sfz.empty() && sf2.empty() && plugins.empty());
            addSection (u ("MIDI: favoritos"), std::move (favourites), false);
            addSection (u ("MIDI: plugins VST3"), std::move (plugins), false);
            const auto longList = [] (const std::vector<Row>& r) { return r.size() > 20; };
            const bool closeSfz = longList (sfz), closeSf2 = longList (sf2);
            addSection (u ("MIDI: muestras SFZ"), std::move (sfz), closeSfz);
            addSection (u ("MIDI: SoundFont"), std::move (sf2), closeSf2);
            if (! any && search.isEmpty())
            {
                Row none;
                none.type = Row::Type::section;
                none.title = u ("Más, en Biblioteca y en Instrumentos");
                none.icon = ui::Icon::library;
                rows.push_back (none);
            }
        }
        if (wanted == 1)
        {
            std::vector<Row> presets;
            for (const auto& f : trackPresets != nullptr ? trackPresets() : juce::Array<juce::File>())
            {
                presets.push_back (make (Kind::trackPreset, f.getFileNameWithoutExtension(), {}, ui::Icon::star));
                presets.back().item.id = f.getFullPathName();
            }
            addSection (u ("Mis presets de pista"), std::move (presets), false);
            std::vector<Row> other;
            other.push_back (make (Kind::bus, u ("Bus"), u ("grupo o reverb compartida"), ui::Icon::mixer));
            other.push_back (make (Kind::folder, u ("Carpeta"), u ("ordena las pistas"), ui::Icon::folder));
            other.push_back (make (Kind::vca, "VCA", u ("un volumen para varias"), ui::Icon::sliders));
            addSection (u ("Otros"), std::move (other), false);
        }
    }

    void BrowserPanel::fillEffects()
    {
        std::vector<juce::String> order;
        std::map<juce::String, std::vector<Row>> byCategory;
        for (const auto& d : dsp::fx::effectCatalog())
        {
            const auto category = fx (d.category);
            if (byCategory.find (category) == byCategory.end())
                order.push_back (category);
            Row r;
            r.title = r.item.name = u (d.name);
            r.icon = ui::Icon::pedal;
            r.item.kind = BrowserItem::Kind::effect;
            r.item.id = d.id;
            byCategory[category].push_back (std::move (r));
        }
        for (const auto& c : order)
            addSection (c, std::move (byCategory[c]), false);
        std::vector<Row> plugins;
        for (const auto& e : libraryManager.index().entries())
            if (e.kind == library::EntryKind::pluginEffect)
            {
                Row r;
                r.title = r.item.name = juce::String::fromUTF8 (e.name.c_str());
                r.detail = juce::String::fromUTF8 (e.vendor.c_str());
                r.icon = ui::Icon::plug;
                r.item.kind = BrowserItem::Kind::effectPlugin;
                r.item.id = juce::String::fromUTF8 (e.location.c_str());
                plugins.push_back (std::move (r));
            }
        addSection (u ("Plugins VST3"), std::move (plugins), false);
    }

    void BrowserPanel::fillLoops()
    {
        std::vector<juce::String> order;
        std::map<juce::String, std::vector<Row>> byStyle;
        const auto& presets = drums::rhythmPresets();
        for (size_t i = 0; i < presets.size(); ++i)
        {
            const auto style = u (presets[i].style);
            if (byStyle.find (style) == byStyle.end())
                order.push_back (style);
            Row r;
            r.title = r.item.name = u (presets[i].name);
            r.detail = juce::String (presets[i].shape.beatsPerBar) + "/" + juce::String (presets[i].shape.beatUnit)
                       + juce::String::fromUTF8 (" · ") + juce::String (juce::roundToInt (presets[i].tempo)) + " BPM";
            r.icon = ui::Icon::drum;
            r.item.kind = BrowserItem::Kind::rhythm;
            r.item.number = static_cast<int> (i);
            byStyle[style].push_back (std::move (r));
        }
        for (const auto& s : order)
            addSection (s, std::move (byStyle[s]), false);
    }

    void BrowserPanel::fillPlaces()
    {
        places.clear();
        placeBox.clear (juce::dontSendNotification);
        const auto add = [this] (const juce::String& name, const juce::File& f)
        {
            if (f.isDirectory() && std::find (places.begin(), places.end(), f) == places.end())
            {
                places.push_back (f);
                placeBox.addItem (name, static_cast<int> (places.size()));
            }
        };
        const auto documents = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory);
        if (projectFolder != nullptr && projectFolder().isDirectory())
            add (u ("Audio de esta canción"), projectFolder().getChildFile ("Audio"));
        add ("AudioMasterTool", folders::root());
        add (u ("Música"), juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        add (u ("Escritorio"), juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        add (u ("Documentos"), documents);
        juce::Array<juce::File> drives;
        juce::File::findFileSystemRoots (drives);
        for (const auto& d : drives)
            add (d.getFullPathName(), d);
        placeBox.addSeparator();
        placeBox.addItem (u ("Otra carpeta..."), 1000);
        placeBox.setText (folder.getFileName().isNotEmpty() ? folder.getFileName() : folder.getFullPathName(), juce::dontSendNotification);
        upButton.setEnabled (folder.getParentDirectory() != folder);
    }

    void BrowserPanel::fillFiles()
    {
        const auto words = juce::StringArray::fromTokens (juce::String::fromUTF8 (library::normaliseForSearch (search.getText().toStdString()).c_str()), true);
        auto folders = folder.findChildFiles (juce::File::findDirectories | juce::File::ignoreHiddenFiles, false);
        auto files = folder.findChildFiles (juce::File::findFiles | juce::File::ignoreHiddenFiles, false, mediaFiles);
        const auto byName = [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; };
        std::sort (folders.begin(), folders.end(), byName);
        std::sort (files.begin(), files.end(), byName);
        for (const auto& f : folders)
            if (matches (words, f.getFileName()))
            {
                Row r;
                r.type = Row::Type::folder;
                r.title = f.getFileName();
                r.icon = ui::Icon::folder;
                r.folder = f;
                rows.push_back (std::move (r));
            }
        for (int i = 0; i < std::min (files.size(), maxFiles); ++i)
        {
            const auto& f = files.getReference (i);
            if (! matches (words, f.getFileName()))
                continue;
            Row r;
            r.title = f.getFileNameWithoutExtension();
            r.item.name = r.title;
            r.detail = f.getFileExtension().trimCharactersAtStart (".").toUpperCase();
            r.icon = f.hasFileExtension ("mid;midi") ? ui::Icon::piano : ui::Icon::editor;
            r.item.kind = BrowserItem::Kind::file;
            r.item.id = f.getFullPathName();
            rows.push_back (std::move (r));
        }
    }

    void BrowserPanel::goTo (const juce::File& newFolder)
    {
        if (! newFolder.isDirectory())
            return;
        folder = newFolder;
        settings.setValue (folderKey, folder.getFullPathName());
        search.setText ({}, juce::dontSendNotification);
        refresh();
        list.setVerticalPosition (0.0);
    }

    void BrowserPanel::paintListBoxItem (int index, juce::Graphics& g, int width, int height, bool selected)
    {
        const auto* r = rowAt (index);
        if (r == nullptr)
            return;
        auto area = juce::Rectangle<int> (0, 0, width, height).toFloat();
        if (r->type == Row::Type::section)
        {
            g.setColour (ui::Colours::panelRaised);
            g.fillRect (area.withTrimmedBottom (1.0f));
            auto arrow = area.removeFromLeft (22.0f).withSizeKeepingCentre (8.0f, 8.0f);
            g.setColour (ui::Colours::brass);
            if (r->count > 0)
            {
                juce::Path p;
                if (r->icon == ui::Icon::chevronRight)
                    p.addTriangle (arrow.getX() + 1.0f, arrow.getY(), arrow.getX() + 1.0f, arrow.getBottom(), arrow.getRight(), arrow.getCentreY());
                else
                    p.addTriangle (arrow.getX(), arrow.getY() + 1.0f, arrow.getRight(), arrow.getY() + 1.0f, arrow.getCentreX(), arrow.getBottom());
                g.fillPath (p);
            }
            g.setFont (ui::makeFont (13.0f, true));
            g.drawText (r->title, area.withTrimmedRight (36.0f), juce::Justification::centredLeft, true);
            if (r->count > 0)
            {
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (12.0f));
                g.drawText (juce::String (r->count), area.withTrimmedRight (8.0f), juce::Justification::centredRight);
            }
            return;
        }
        if (selected)
        {
            g.setColour (ui::Colours::brass.withAlpha (0.28f));
            g.fillRect (area);
        }
        area.removeFromLeft (8.0f);
        const bool midi = r->type == Row::Type::item && r->item.isMidi();
        const auto colour = r->type == Row::Type::folder ? ui::Colours::brass : midi ? ui::Colours::verdigris : ui::Colours::amber;
        ui::drawIcon (g, r->icon, area.removeFromLeft (17.0f).withSizeKeepingCentre (16.0f, 16.0f), colour, 1.6f);
        area.removeFromLeft (7.0f);
        area.removeFromRight (8.0f);
        // La etiqueta dice de qué tipo será la pista
        if (tab == Tab::instruments && (midi || r->item.kind == BrowserItem::Kind::input || r->item.kind == BrowserItem::Kind::system || r->item.kind == BrowserItem::Kind::drumMachine))
        {
            const auto badge = area.removeFromRight (40.0f).withSizeKeepingCentre (40.0f, 15.0f);
            g.setColour (colour.withAlpha (0.8f));
            g.drawRoundedRectangle (badge, 3.0f, 1.0f);
            g.setFont (ui::makeFont (10.5f, true));
            g.drawText (midi ? "MIDI" : "AUDIO", badge, juce::Justification::centred);
            area.removeFromRight (6.0f);
        }
        const auto font = ui::makeFont (14.0f);
        const float titleWidth = std::min (area.getWidth(), juce::GlyphArrangement::getStringWidth (font, r->title) + 8.0f);
        g.setFont (font);
        g.setColour (ui::Colours::text);
        g.drawText (r->title, area.removeFromLeft (titleWidth), juce::Justification::centredLeft, true);
        if (r->detail.isNotEmpty() && area.getWidth() > 24.0f)
        {
            g.setFont (ui::makeFont (12.0f));
            g.setColour (ui::Colours::textDim);
            g.drawText (r->detail, area, tab == Tab::instruments ? juce::Justification::centredLeft : juce::Justification::centredRight, true);
        }
    }

    juce::ScaledImage BrowserPanel::List::createSnapshotOfRows (const juce::SparseSet<int>& chosen, int& x, int& y)
    {
        const auto* r = chosen.isEmpty() ? nullptr : panel.rowAt (chosen[0]);
        if (r == nullptr)
            return ListBox::createSnapshotOfRows (chosen, x, y);
        const auto font = ui::makeFont (14.0f, true);
        const int width = std::min (280, juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, r->title)) + 44), height = 28;
        juce::Image image (juce::Image::ARGB, width * 2, height * 2, true);
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (2.0f));
        g.fillAll (ui::Colours::panelRaised);
        g.setColour (r->item.isMidi() ? ui::Colours::verdigris : ui::Colours::brass);
        g.drawRect (0, 0, width, height, 1);
        ui::drawIcon (g, r->icon, { 8.0f, 6.0f, 16.0f, 16.0f }, r->item.isMidi() ? ui::Colours::verdigris : ui::Colours::amber, 1.6f);
        g.setColour (ui::Colours::text);
        g.setFont (font);
        g.drawText (r->title, 32, 0, width - 38, height, juce::Justification::centredLeft, true);
        // Debajo y a la derecha del puntero: no tapa dónde va a caer
        const auto mouse = getMouseXYRelative();
        x = mouse.x + 12;
        y = mouse.y + 14;
        return { image, 2.0 };
    }

    juce::String BrowserPanel::getTooltipForRow (int index)
    {
        const auto* r = rowAt (index);
        if (r == nullptr || r->type == Row::Type::section)
            return {};
        return r->detail.isEmpty() ? r->title : r->title + juce::String::fromUTF8 (" · ") + r->detail;
    }

    void BrowserPanel::listBoxItemClicked (int index, const juce::MouseEvent&)
    {
        const auto* r = rowAt (index);
        if (r == nullptr || r->type != Row::Type::section || r->count == 0)
            return;
        closed[r->section] = r->icon != ui::Icon::chevronRight;
        list.deselectAllRows();
        rebuild();
    }

    void BrowserPanel::listBoxItemDoubleClicked (int index, const juce::MouseEvent&) { use (index); }
    void BrowserPanel::returnKeyPressed (int index) { use (index); }

    void BrowserPanel::use (int index)
    {
        const auto* r = rowAt (index);
        if (r == nullptr || r->type == Row::Type::section)
            return;
        if (r->type == Row::Type::folder)
        {
            const auto target = r->folder;          // goTo rehace las filas
            goTo (target);
            return;
        }
        if (onUse != nullptr)
        {
            const auto item = r->item;
            onUse (item);
        }
    }

    void BrowserPanel::selectedRowsChanged (int index)
    {
        const auto* r = rowAt (index);
        const bool audio = r != nullptr && r->type == Row::Type::item && r->item.kind == BrowserItem::Kind::file && ! fileFromPath (r->item.id).hasFileExtension ("mid;midi");
        // Con uno sonando, elegir otro lo cambia: así se repasan muchos
        if (isPreviewing != nullptr && isPreviewing() && onPreview != nullptr)
            onPreview (audio ? fileFromPath (r->item.id) : juce::File());
        previewButton.setEnabled (audio);
        previewChanged();
    }

    void BrowserPanel::togglePreview()
    {
        if (onPreview == nullptr || isPreviewing == nullptr)
            return;
        const auto* r = rowAt (list.getSelectedRow());
        onPreview (isPreviewing() || r == nullptr || r->type != Row::Type::item ? juce::File() : fileFromPath (r->item.id));
        previewChanged();
    }

    void BrowserPanel::previewChanged()
    {
        const bool on = isPreviewing != nullptr && isPreviewing();
        previewButton.setIcon (on ? ui::Icon::stop : ui::Icon::play);
        ui::setPrimary (previewButton, on);
        if (on)
            previewButton.setEnabled (true);
    }

    juce::var BrowserPanel::getDragSourceDescription (const juce::SparseSet<int>& selected)
    {
        const auto* r = selected.isEmpty() ? nullptr : rowAt (selected[0]);
        return r != nullptr && r->type == Row::Type::item ? r->item.toVar() : juce::var();
    }

    void BrowserPanel::paint (juce::Graphics& g) { ui::drawPlate (g, getLocalBounds().toFloat(), false, 8.0f); }

    void BrowserPanel::paintOverChildren (juce::Graphics& g)
    {
        if (! rows.empty())
            return;
        g.setColour (ui::Colours::textDim);
        g.setFont (ui::makeFont (13.5f));
        g.drawFittedText (search.getText().isNotEmpty() ? u ("Nada con ese nombre")
                                                        : tab == Tab::files ? u ("En esta carpeta no hay audio ni MIDI. Elige otra arriba.") : u ("Nada que enseñar"),
                          list.getBounds().reduced (16).removeFromTop (60), juce::Justification::centred, 3);
    }

    void BrowserPanel::resized()
    {
        auto area = getLocalBounds().reduced (8, 8);
        auto top = area.removeFromTop (28);
        for (int i = 0; i < 4; ++i)
            tabs[i].setBounds (top.removeFromLeft (top.getWidth() / (4 - i)));
        area.removeFromTop (6);
        search.setBounds (area.removeFromTop (28));
        area.removeFromTop (6);
        if (tab == Tab::instruments || tab == Tab::files)
        {
            auto line = area.removeFromTop (28);
            kindBox.setBounds (line);
            upButton.setBounds (line.removeFromLeft (32).withTrimmedRight (4));
            previewButton.setBounds (line.removeFromRight (36).withTrimmedLeft (4));
            placeBox.setBounds (line);
            area.removeFromTop (6);
        }
        hint.setBounds (area.removeFromBottom (22));
        list.setBounds (area);
    }
}
