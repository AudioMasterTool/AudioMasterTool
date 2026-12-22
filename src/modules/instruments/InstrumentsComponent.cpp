#include "modules/instruments/InstrumentsComponent.h"
#include "modules/instruments/KeyMapEditor.h"
#include "i18n/I18n.h"

#include "library/DownloadManager.h"
#include "ui/Licence.h"
#include "dsp/NoteUtils.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::modules
{
    namespace
    {
        namespace Keys
        {
            constexpr const char* last           = "instruments.last";
            constexpr const char* pluginState    = "instruments.pluginState";
            constexpr const char* pluginStateFor = "instruments.pluginStateFor";
            constexpr const char* volume         = "instruments.volume";
            constexpr const char* filter         = "instruments.filter";
            constexpr const char* octave         = "instruments.octave";
        }

        enum FilterId
        {
            filterPlayable = 1,
            filterFavourites,
            filterSfz,
            filterSf2,
            filterPluginInstruments,
            filterPluginEffects
        };

        constexpr int rowHeight = 44;
        constexpr int starWidth = 34;

        juce::String fromStd (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }

        juce::String entryKey (library::EntryKind kind)
        {
            switch (kind)
            {
                case library::EntryKind::pluginInstrument: return "vst3i";
                case library::EntryKind::pluginEffect:     return "vst3fx";
                case library::EntryKind::sfz:              return "sfz";
                case library::EntryKind::sf2:              return "sf2";
            }
            return {};
        }

        std::optional<library::EntryKind> entryKindFromKey (const juce::String& key)
        {
            if (key == "vst3i") return library::EntryKind::pluginInstrument;
            if (key == "sfz")   return library::EntryKind::sfz;
            if (key == "sf2")   return library::EntryKind::sf2;
            return std::nullopt;
        }

        juce::Colour kindColour (library::EntryKind kind)
        {
            switch (kind)
            {
                case library::EntryKind::pluginInstrument: return ui::Colours::amber;
                case library::EntryKind::pluginEffect:     return ui::Colours::textDim;
                case library::EntryKind::sfz:              return ui::Colours::verdigris;
                case library::EntryKind::sf2:              return ui::Colours::copper.brighter (0.3f);
            }
            return ui::Colours::text;
        }

        // ---------------------------------------------------------------------
        /** Contenido del diálogo de carpetas de la biblioteca. */
        class FoldersPanel final : public juce::Component,
                                   private juce::ListBoxModel
        {
        public:
            explicit FoldersPanel (library::LibraryManager& lib) : manager (lib)
            {
                info.setText (ui::utf8 ("Añade las carpetas donde guardas bibliotecas SFZ o SoundFont (.sf2). "
                                        "También se buscan en ellas plugins VST3. Las carpetas estándar de VST3 del "
                                        "sistema se revisan siempre:\n")
                                  + amt::library::LibraryManager::defaultPluginFolders().toString().replace (";", "\n"),
                              juce::dontSendNotification);
                info.setFont (ui::makeFont (14.0f));
                info.setColour (juce::Label::textColourId, ui::Colours::textDim);
                info.setJustificationType (juce::Justification::topLeft);
                addAndMakeVisible (info);

                list.setRowHeight (32);
                list.setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
                addAndMakeVisible (list);

                addButton.setButtonText (ui::utf8 ("Añadir carpeta…"));
                addButton.setIcon (ui::Icon::plus);
                addButton.onClick = [this] { chooseFolder(); };
                removeButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Quitar")));
                removeButton.setIcon (ui::Icon::remove);
                removeButton.onClick = [this]
                {
                    const int row = list.getSelectedRow();
                    const auto folders = manager.getFolders();
                    if (row >= 0 && row < folders.size())
                        manager.removeFolder (folders[row]);
                    list.updateContent();
                    list.repaint();
                };
                retryButton.setButtonText (ui::utf8 ("Volver a probar plugins con fallos"));
                retryButton.setIcon (ui::Icon::refresh);
                retryButton.onClick = [this]
                {
                    manager.clearBlacklist();
                    updateBlacklistText();
                };

                blacklist.setFont (ui::makeFont (13.0f));
                blacklist.setColour (juce::Label::textColourId, ui::Colours::warning);
                blacklist.setJustificationType (juce::Justification::topLeft);

                for (auto* c : std::initializer_list<juce::Component*> { &addButton, &removeButton, &retryButton, &blacklist })
                    addAndMakeVisible (c);

                updateBlacklistText();
                setSize (680, 470);
            }

            void paint (juce::Graphics& g) override
            {
                ui::drawPageBackground (g, getLocalBounds().toFloat());
            }

            void resized() override
            {
                auto area = getLocalBounds().reduced (20);
                info.setBounds (area.removeFromTop (110));
                area.removeFromTop (6);

                auto buttons = area.removeFromBottom (38);
                addButton.setBounds (buttons.removeFromLeft (190));
                buttons.removeFromLeft (8);
                removeButton.setBounds (buttons.removeFromLeft (120));
                retryButton.setBounds (buttons.removeFromRight (juce::jmin (300, buttons.getWidth())));
                area.removeFromBottom (8);
                blacklist.setBounds (area.removeFromBottom (retryButton.isVisible() ? 40 : 0));
                list.setBounds (area);
            }

        private:
            int getNumRows() override { return manager.getFolders().size(); }

            void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
            {
                const auto folders = manager.getFolders();
                if (row < 0 || row >= folders.size())
                    return;
                if (selected)
                    g.fillAll (ui::Colours::brass.withAlpha (0.18f));
                ui::drawIcon (g, ui::Icon::folder, { 8.0f, 6.0f, 20.0f, static_cast<float> (height) - 12.0f }, ui::Colours::brass);
                g.setColour (folders[row].isDirectory() ? ui::Colours::text : ui::Colours::bad);
                g.setFont (ui::makeFont (14.5f));
                g.drawFittedText (folders[row].getFullPathName(), 36, 0, width - 44, height, juce::Justification::centredLeft, 1, 0.8f);
            }

            void chooseFolder()
            {
                chooser = std::make_unique<juce::FileChooser> (juce::String::fromUTF8 (amt::i18n::tr ("Carpeta de bibliotecas")),
                                                               juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                      [this] (const juce::FileChooser& fc)
                                      {
                                          if (fc.getResult().isDirectory())
                                              manager.addFolder (fc.getResult());
                                          list.updateContent();
                                          list.repaint();
                                      });
            }

            void updateBlacklistText()
            {
                const auto failed = manager.getBlacklistedPlugins();
                retryButton.setVisible (! failed.isEmpty());
                blacklist.setText (failed.isEmpty() ? juce::String()
                                                    : ui::utf8 ("Plugins que fallaron al escanearse y se saltan: ")
                                                          + failed.joinIntoString (", "),
                                   juce::dontSendNotification);
                resized();
            }

            library::LibraryManager& manager;
            juce::Label info, blacklist;
            juce::ListBox list { "Carpetas", this };
            ui::IconTextButton addButton, removeButton, retryButton;
            std::unique_ptr<juce::FileChooser> chooser;
        };
    }

    // =========================================================================
    class InstrumentsComponent::PluginWindow final : public juce::DocumentWindow
    {
    public:
        PluginWindow (juce::AudioProcessorEditor* editor, const juce::String& title, std::function<void()> onCloseRequest)
            : juce::DocumentWindow (title, ui::Colours::background, juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton),
              onClose (std::move (onCloseRequest))
        {
            setUsingNativeTitleBar (true);
            setContentOwned (editor, true);
            setResizable (editor->isResizable(), false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            if (onClose)
                onClose();
        }

    private:
        std::function<void()> onClose;
    };

    // =========================================================================
    class InstrumentsComponent::KeyMapWindow final : public juce::DocumentWindow
    {
    public:
        KeyMapWindow (std::unique_ptr<KeyMapEditor> newEditor, std::function<void()> onCloseRequest)
            : juce::DocumentWindow (ui::utf8 ("Teclas de «") + newEditor->getFile().getFileNameWithoutExtension() + ui::utf8 ("»"),
                                    ui::Colours::background, juce::DocumentWindow::closeButton),
              editor (*newEditor), onClose (std::move (onCloseRequest))
        {
            setUsingNativeTitleBar (true);
            setContentOwned (newEditor.release(), true);
            setResizable (true, true);
            setResizeLimits (760, 520, 1800, 1200);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            if (onClose)
                onClose();
        }

        KeyMapEditor& editor;

    private:
        std::function<void()> onClose;
    };

    // =========================================================================
    InstrumentsComponent::Keyboard::Keyboard (juce::MidiKeyboardState& keyboardState)
        : juce::MidiKeyboardComponent (keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
    {
        setOctaveForMiddleC (4);
        setColour (whiteNoteColourId, juce::Colour (0xffe9dfca));
        setColour (blackNoteColourId, juce::Colour (0xff17120d));
        setColour (keySeparatorLineColourId, juce::Colour (0xff7d6a52));
        setColour (mouseOverKeyOverlayColourId, ui::Colours::brass.withAlpha (0.35f));
        setColour (keyDownOverlayColourId, ui::Colours::amber.withAlpha (0.85f));
        setColour (textLabelColourId, juce::Colour (0xff5b4a36));
        setColour (shadowColourId, juce::Colours::black.withAlpha (0.4f));
        setColour (upDownButtonBackgroundColourId, ui::Colours::panelRaised);
        setColour (upDownButtonArrowColourId, ui::Colours::brass);
    }

    void InstrumentsComponent::Keyboard::releaseAllKeys()
    {
        // MidiKeyboardComponent suelta sus teclas al perder el foco (resetAnyKeysInUse es privado).
        juce::MidiKeyboardComponent::focusLost (juce::Component::focusChangedDirectly);
    }

    juce::String InstrumentsComponent::Keyboard::getWhiteNoteText (int midiNoteNumber)
    {
        if (midiNoteNumber % 12 == 0)
            return juce::String::fromUTF8 (dsp::noteNameWithOctave (midiNoteNumber, dsp::defaultNaming()).c_str());
        return {};
    }

    // =========================================================================
    InstrumentsComponent::InstrumentsComponent (AudioEngine& audioEngine, DeviceHub& deviceHub,
                                                library::LibraryManager& lib, juce::PropertiesFile& settingsFile)
        : engine (audioEngine), hub (deviceHub), libraryManager (lib), settings (settingsFile)
    {
        // --- Biblioteca ---------------------------------------------------------
        ui::styleSectionHeader (libraryHeader, "Biblioteca");
        addAndMakeVisible (libraryHeader);

        searchBox.setTextToShowWhenEmpty (ui::utf8 ("Buscar por nombre, fabricante o carpeta…"), ui::Colours::textDim);
        searchBox.setFont (ui::makeFont (15.0f));
        searchBox.setIndents (10, 7);
        searchBox.onTextChange = [this] { refreshList(); };
        searchBox.onReturnKey = [this] { list.grabKeyboardFocus(); };
        addAndMakeVisible (searchBox);

        filterBox.addItem (ui::utf8 ("Instrumentos (todos)"), filterPlayable);
        filterBox.addItem (juce::String::fromUTF8 (amt::i18n::tr ("Favoritos")), filterFavourites);
        filterBox.addItem ("SFZ", filterSfz);
        filterBox.addItem ("SoundFont", filterSf2);
        filterBox.addItem (ui::utf8 ("Plugins VST3 instrumento"), filterPluginInstruments);
        filterBox.addItem (ui::utf8 ("Plugins VST3 efecto"), filterPluginEffects);
        filterBox.setSelectedId (juce::jlimit (1, static_cast<int> (filterPluginEffects), settings.getIntValue (Keys::filter, filterPlayable)),
                                 juce::dontSendNotification);
        filterBox.onChange = [this]
        {
            settings.setValue (Keys::filter, filterBox.getSelectedId());
            refreshList();
        };
        addAndMakeVisible (filterBox);

        foldersButton.setButtonText (ui::utf8 ("Carpetas…"));
        foldersButton.setIcon (ui::Icon::folder);
        foldersButton.setTooltip (ui::utf8 ("Carpetas donde guardas bibliotecas SFZ, SoundFont o plugins VST3"));
        foldersButton.onClick = [this] { showFoldersDialog(); };

        scanButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Escanear")));
        scanButton.setIcon (ui::Icon::refresh);
        scanButton.setTooltip (ui::utf8 ("Busca bibliotecas y plugins nuevos en las carpetas"));
        scanButton.onClick = [this] { showScanMenu(); };

        loadButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Cargar")));
        loadButton.setIcon (ui::Icon::piano);
        loadButton.setTooltip (ui::utf8 ("Carga el instrumento seleccionado (también con doble clic o Intro)"));
        ui::setPrimary (loadButton);
        loadButton.onClick = [this] { returnKeyPressed (list.getSelectedRow()); };

        for (auto* b : { &foldersButton, &scanButton, &loadButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        scanLabel.setFont (ui::makeFont (13.0f));
        scanLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
        scanLabel.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (scanLabel);

        list.setRowHeight (rowHeight);
        list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (list);

        emptyHint.setFont (ui::makeFont (15.0f));
        emptyHint.setColour (juce::Label::textColourId, ui::Colours::textDim);
        emptyHint.setJustificationType (juce::Justification::centred);
        emptyHint.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (emptyHint);

        // --- Instrumento activo -------------------------------------------------
        ui::styleSectionHeader (playerHeader, "Instrumento activo");
        ui::styleCaption (programCaption, "Sonido / programa");
        ui::styleCaption (volumeCaption, "Volumen");
        ui::styleCaption (midiCaption, "Entrada MIDI");
        for (auto* l : { &playerHeader, &programCaption, &volumeCaption, &midiCaption })
            addAndMakeVisible (l);

        programBox.onChange = [this]
        {
            if (auto* inst = engine.getInstruments().getInstrument(); inst != nullptr && programBox.getSelectedId() > 0)
                inst->selectProgram (programBox.getSelectedId() - 1);
        };
        addAndMakeVisible (programBox);

        volumeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        volumeSlider.setRange (0.0, 100.0, 1.0);
        volumeSlider.setTextValueSuffix (" %");
        volumeSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 26);
        volumeSlider.onValueChange = [this]
        {
            const double v = volumeSlider.getValue() / 100.0;
            engine.getInstruments().setGain (static_cast<float> (v * v * 1.6));
            settings.setValue (Keys::volume, volumeSlider.getValue());
        };
        volumeSlider.setValue (juce::jlimit (0.0, 100.0, settings.getDoubleValue (Keys::volume, 75.0)), juce::sendNotificationSync);
        addAndMakeVisible (volumeSlider);

        editorButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Interfaz")));
        editorButton.setIcon (ui::Icon::window);
        editorButton.setTooltip (ui::utf8 ("Abre la ventana propia del plugin"));
        editorButton.onClick = [this] { openEditor(); };

        keysButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Teclas")));
        keysButton.setIcon (ui::Icon::sliders);
        keysButton.setTooltip (ui::utf8 ("Cambia en qué teclas suena cada sonido (solo bibliotecas SFZ)"));
        keysButton.onClick = [this] { openKeyMap(); };

        panicButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Silenciar")));
        panicButton.setIcon (ui::Icon::speaker);
        panicButton.setTooltip (ui::utf8 ("Corta todas las notas que se hayan quedado sonando"));
        panicButton.onClick = [this]
        {
            releaseScreenKeyboard();
            engine.getInstruments().panic();
        };

        builtinButton.setButtonText ("Piano");
        builtinButton.setIcon (ui::Icon::piano);
        builtinButton.setTooltip (ui::utf8 ("Carga el piano eléctrico incluido (no necesita ninguna biblioteca)"));
        builtinButton.onClick = [this] { loadBuiltin(); };

        for (auto* b : { &editorButton, &keysButton, &panicButton, &builtinButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        // --- Teclado ------------------------------------------------------------
        baseOctave = juce::jlimit (1, 7, settings.getIntValue (Keys::octave, 4));
        keyboard.setKeyWidth (28.0f);
        addAndMakeVisible (keyboard);
        keyboardState.addListener (this);

        octaveDown.setIcon (ui::Icon::chevronLeft);
        octaveDown.setTooltip (ui::utf8 ("Bajar una octava el teclado del ordenador"));
        octaveDown.onClick = [this] { shiftOctave (-1); };
        octaveUp.setIcon (ui::Icon::chevronRight);
        octaveUp.setTooltip (ui::utf8 ("Subir una octava el teclado del ordenador"));
        octaveUp.onClick = [this] { shiftOctave (+1); };
        for (auto* b : { &octaveDown, &octaveUp })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        keyboardHint.setFont (ui::makeFont (13.0f));
        keyboardHint.setColour (juce::Label::textColourId, ui::Colours::textDim);
        keyboardHint.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (keyboardHint);
        shiftOctave (0);

        libraryManager.addChangeListener (this);

        midiText = ui::utf8 ("Sin teclados MIDI conectados");
        refreshList();
        refreshScanStatus();
        restoreLastInstrument();

        if (libraryManager.needsRescan())
            libraryManager.startScan (false);
    }

    InstrumentsComponent::~InstrumentsComponent()
    {
        stopTimer();
        keyMapWindow = nullptr;
        libraryManager.removeChangeListener (this);
        keyboardState.removeListener (this);

        closeEditor();
        saveCurrentPluginState();
        engine.getInstruments().setInstrument (nullptr);
    }

    // -------------------------------------------------------------------------
    // Biblioteca
    // -------------------------------------------------------------------------
    void InstrumentsComponent::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        refreshList();
        refreshScanStatus();
    }

    void InstrumentsComponent::refreshList()
    {
        library::Filter f;
        f.text = searchBox.getText().toStdString();

        switch (filterBox.getSelectedId())
        {
            case filterFavourites:        f.onlyFavourites = true; break;
            case filterSfz:               f.kind = library::EntryKind::sfz; break;
            case filterSf2:               f.kind = library::EntryKind::sf2; break;
            case filterPluginInstruments: f.kind = library::EntryKind::pluginInstrument; break;
            case filterPluginEffects:     f.kind = library::EntryKind::pluginEffect; break;
            default:                      f.onlyPlayable = true; break;
        }

        visibleRows = libraryManager.index().search (f);
        list.updateContent();
        list.repaint();

        if (libraryManager.index().entries().empty())
            emptyHint.setText (ui::utf8 ("La biblioteca está vacía.\n\nPulsa «Carpetas…» para indicar dónde guardas tus "
                                         "bibliotecas SFZ o SoundFont y luego «Escanear». Los plugins VST3 instalados "
                                         "se encuentran al escanear con plugins.\n\nMientras tanto puedes tocar el "
                                         "«Piano incluido»."),
                               juce::dontSendNotification);
        else
            emptyHint.setText (ui::utf8 ("Nada coincide con la búsqueda o el filtro."), juce::dontSendNotification);

        emptyHint.setVisible (visibleRows.empty());
        loadButton.setEnabled (! loading && list.getSelectedRow() >= 0 && list.getSelectedRow() < static_cast<int> (visibleRows.size()));
    }

    void InstrumentsComponent::refreshScanStatus()
    {
        const auto status = libraryManager.getScanStatus();

        if (status.scanning)
        {
            juce::String text = juce::String::fromUTF8 (amt::i18n::tr ("Escaneando"));
            if (status.progress >= 0.0f)
                text << " " << juce::roundToInt (status.progress * 100.0f) << " %";
            if (status.currentItem.isNotEmpty())
                text << ": " << status.currentItem;
            scanLabel.setText (text, juce::dontSendNotification);
            scanLabel.setColour (juce::Label::textColourId, ui::Colours::amber);
            scanButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Escaneando")));
        }
        else
        {
            const auto& index = libraryManager.index();
            juce::String text;
            const auto dot = ui::utf8 ("  ·  ");
            text << static_cast<int> (index.count (library::EntryKind::sfz)) << " SFZ" << dot
                 << static_cast<int> (index.count (library::EntryKind::sf2)) << " SoundFont" << dot
                 << static_cast<int> (index.count (library::EntryKind::pluginInstrument)) << juce::String::fromUTF8 (amt::i18n::tr (" VST3 instrumento")) << dot
                 << static_cast<int> (index.count (library::EntryKind::pluginEffect)) << juce::String::fromUTF8 (amt::i18n::tr (" VST3 efecto"));
            if (status.lastSummary.isNotEmpty())
                text = ui::utf8 ("Último escaneo: ") + status.lastSummary;
            scanLabel.setText (text, juce::dontSendNotification);
            scanLabel.setColour (juce::Label::textColourId, ui::Colours::textDim);
            scanButton.setButtonText (juce::String::fromUTF8 (amt::i18n::tr ("Escanear")));
        }
    }

    const library::LibraryEntry* InstrumentsComponent::entryForRow (int row) const
    {
        if (row < 0 || row >= static_cast<int> (visibleRows.size()))
            return nullptr;
        const auto index = visibleRows[static_cast<size_t> (row)];
        const auto& entries = libraryManager.index().entries();
        return index < entries.size() ? &entries[index] : nullptr;
    }

    int InstrumentsComponent::getNumRows()
    {
        return static_cast<int> (visibleRows.size());
    }

    void InstrumentsComponent::paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected)
    {
        const auto* e = entryForRow (row);
        if (e == nullptr)
            return;

        if (selected)
        {
            g.setColour (ui::Colours::brass.withAlpha (0.16f));
            g.fillRect (0, 0, width, height);
            g.setColour (ui::Colours::amber);
            g.fillRect (0, 6, 3, height - 12);
        }
        else if (row % 2 == 1)
        {
            g.setColour (juce::Colours::white.withAlpha (0.018f));
            g.fillRect (0, 0, width, height);
        }

        g.setColour (ui::Colours::brassDark.withAlpha (0.25f));
        g.fillRect (10, height - 1, width - 20, 1);

        const bool playable = library::isPlayable (e->kind);
        ui::drawIcon (g, e->favourite ? ui::Icon::starFilled : ui::Icon::star,
                      juce::Rectangle<float> (static_cast<float> (starWidth), static_cast<float> (height)).reduced (8.0f, 11.0f),
                      e->favourite ? ui::Colours::amber : ui::Colours::textDim.withAlpha (0.6f), 1.4f);

        auto area = juce::Rectangle<int> (starWidth, 0, width - starWidth, height).reduced (4, 4);
        auto badge = area.removeFromRight (160);

        g.setColour (playable ? ui::Colours::text : ui::Colours::textDim);
        g.setFont (ui::makeFont (15.0f, true));
        g.drawFittedText (fromStd (e->name), area.removeFromTop (area.getHeight() / 2 + 2), juce::Justification::bottomLeft, 1, 0.8f);

        juce::String detail = fromStd (e->vendor);
        if (! e->category.empty())
            detail << ui::utf8 ("  ·  ") << fromStd (e->category);
        g.setColour (ui::Colours::textDim);
        g.setFont (ui::makeFont (12.5f));
        g.drawFittedText (detail, area, juce::Justification::topLeft, 1, 0.8f);

        g.setColour (kindColour (e->kind));
        g.setFont (ui::makeFont (12.5f, true).withExtraKerningFactor (0.06f));
        g.drawFittedText (ui::toUpperSpanish (ui::utf8 (library::kindLabel (e->kind))),
                          badge.removeFromTop (badge.getHeight() / 2 + 2), juce::Justification::bottomRight, 1, 0.8f);

        // Licencia: lo descargado del catálogo la conoce; lo añadido por el usuario, no.
        const auto* content = library::DownloadManager::contentForEntry (*e, libraryManager);
        const auto use = content != nullptr ? content->use : library::LicenseUse::unknown;
        g.setColour (ui::licenseColour (use));
        g.setFont (ui::makeFont (11.5f));
        g.drawFittedText (ui::utf8 (library::licenseUseLabel (use)), badge, juce::Justification::topRight, 1, 0.7f);
    }

    void InstrumentsComponent::listBoxItemClicked (int row, const juce::MouseEvent& e)
    {
        if (const auto* entry = entryForRow (row); entry != nullptr && e.x < starWidth)
            libraryManager.setFavourite (entry->kind, entry->location, ! entry->favourite);

        loadButton.setEnabled (! loading && entryForRow (list.getSelectedRow()) != nullptr);
    }

    void InstrumentsComponent::listBoxItemDoubleClicked (int row, const juce::MouseEvent& e)
    {
        if (e.x >= starWidth)
            returnKeyPressed (row);
    }

    void InstrumentsComponent::returnKeyPressed (int row)
    {
        if (const auto* entry = entryForRow (row))
            loadEntry (*entry);
    }

    juce::String InstrumentsComponent::getTooltipForRow (int row)
    {
        const auto* e = entryForRow (row);
        if (e == nullptr)
            return {};
        if (! library::isPlayable (e->kind))
            return ui::utf8 ("Efecto VST3: se podrá usar en el Estudio de voz. No se toca como instrumento.");
        return fromStd (e->location) + ui::utf8 ("\n\nDoble clic para cargarlo. Clic en la estrella para marcarlo como favorito.");
    }

    void InstrumentsComponent::showScanMenu()
    {
        juce::PopupMenu menu;
        const bool scanning = libraryManager.getScanStatus().scanning;

        if (scanning)
        {
            menu.addItem (3, ui::utf8 ("Cancelar el escaneo"));
        }
        else
        {
            menu.addItem (1, ui::utf8 ("Buscar bibliotecas de muestras (SFZ y SoundFont)"));
            menu.addItem (2, ui::utf8 ("Buscar muestras y plugins VST3 (más lento)"));
        }

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (scanButton),
                            [safe = juce::Component::SafePointer<InstrumentsComponent> (this)] (int result)
                            {
                                if (safe == nullptr)
                                    return;
                                if (result == 1 || result == 2)
                                    safe->libraryManager.startScan (result == 2);
                                else if (result == 3)
                                    safe->libraryManager.cancelScan();
                                safe->refreshScanStatus();
                            });
    }

    void InstrumentsComponent::showFoldersDialog()
    {
        juce::DialogWindow::LaunchOptions options;
        options.content.setOwned (new FoldersPanel (libraryManager));
        options.dialogTitle = juce::String::fromUTF8 (amt::i18n::tr ("Carpetas de la biblioteca"));
        options.dialogBackgroundColour = ui::Colours::background;
        options.escapeKeyTriggersCloseButton = true;
        options.useNativeTitleBar = true;
        options.resizable = false;
        options.componentToCentreAround = this;
        options.launchAsync();
    }

    // -------------------------------------------------------------------------
    // Instrumento activo
    // -------------------------------------------------------------------------
    void InstrumentsComponent::loadEntry (const library::LibraryEntry& entry)
    {
        if (loading)
            return;

        if (! library::isPlayable (entry.kind))
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, juce::String::fromUTF8 (amt::i18n::tr ("Instrumentos")),
                                                    ui::utf8 ("«") + fromStd (entry.name)
                                                        + ui::utf8 ("» es un efecto. Se podrá usar en el Estudio de voz."));
            return;
        }

        loading = true;
        statusText = ui::utf8 ("Cargando ") + fromStd (entry.name) + ui::utf8 ("…");
        refreshList();
        repaint (displayBounds);

        const auto copy = entry;
        auto& host = engine.getInstruments();

        libraryManager.loadInstrument (entry, host.getSampleRate(), host.getMaxBlockSize(),
            [safe = juce::Component::SafePointer<InstrumentsComponent> (this), copy]
            (std::unique_ptr<instruments::Instrument> instrument, const juce::String& error)
            {
                if (safe == nullptr)
                    return;

                safe->loading = false;
                safe->statusText.clear();

                if (instrument == nullptr)
                {
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, juce::String::fromUTF8 (amt::i18n::tr ("Instrumentos")),
                                                            ui::utf8 ("No se pudo cargar «") + fromStd (copy.name) + ui::utf8 ("»:\n\n")
                                                                + error);
                    safe->refreshList();
                    safe->refreshInstrumentInfo();
                    return;
                }

                // Estado guardado del plugin (ajustes hechos en su interfaz la última vez).
                if (copy.kind == library::EntryKind::pluginInstrument
                    && safe->settings.getValue (Keys::pluginStateFor) == fromStd (copy.location))
                {
                    juce::MemoryBlock state;
                    if (state.fromBase64Encoding (safe->settings.getValue (Keys::pluginState)))
                        instrument->restoreState (state);
                }

                safe->install (std::move (instrument));
                safe->settings.setValue (Keys::last, entryKey (copy.kind) + "|" + fromStd (copy.location));
                safe->refreshList();
            });
    }

    void InstrumentsComponent::loadBuiltin()
    {
        if (loading)
            return;
        install (instruments::createBuiltinInstrument());
        settings.setValue (Keys::last, "builtin");
    }

    void InstrumentsComponent::install (std::unique_ptr<instruments::Instrument> instrument)
    {
        closeEditor();
        saveCurrentPluginState();
        releaseScreenKeyboard();

        auto previous = engine.getInstruments().setInstrument (std::move (instrument));
        previous.reset();   // se destruye aquí, ya fuera del hilo de audio

        refreshInstrumentInfo();
    }

    void InstrumentsComponent::restoreLastInstrument()
    {
        const auto last = settings.getValue (Keys::last, "builtin");
        const auto kindKey = last.upToFirstOccurrenceOf ("|", false, false);
        const auto location = last.fromFirstOccurrenceOf ("|", false, false);

        if (const auto kind = entryKindFromKey (kindKey))
        {
            if (const auto* entry = libraryManager.find (*kind, location.toStdString()))
            {
                // Mientras carga se puede tocar el piano incluido.
                install (instruments::createBuiltinInstrument());
                loadEntry (*entry);
                return;
            }
        }

        install (instruments::createBuiltinInstrument());
    }

    void InstrumentsComponent::saveCurrentPluginState()
    {
        auto* inst = engine.getInstruments().getInstrument();
        if (inst == nullptr || inst->kind() != instruments::Instrument::Kind::plugin)
            return;

        const auto state = inst->saveState();
        if (state.getSize() > 0)
        {
            settings.setValue (Keys::pluginState, state.toBase64Encoding());
            settings.setValue (Keys::pluginStateFor, inst->source());
        }
    }

    void InstrumentsComponent::refreshInstrumentInfo()
    {
        auto* inst = engine.getInstruments().getInstrument();

        instrumentName = inst != nullptr ? inst->name() : juce::String::fromUTF8 (amt::i18n::tr ("Ninguno"));
        instrumentKind = inst != nullptr ? instruments::kindLabel (inst->kind()) : juce::String();

        programBox.clear (juce::dontSendNotification);
        const auto programs = inst != nullptr ? inst->programNames() : juce::StringArray();
        for (int i = 0; i < programs.size(); ++i)
            programBox.addItem (programs[i], i + 1);
        if (! programs.isEmpty())
            programBox.setSelectedId (juce::jlimit (0, programs.size() - 1, inst->currentProgram()) + 1, juce::dontSendNotification);
        programBox.setEnabled (! programs.isEmpty());
        programBox.setTextWhenNothingSelected (ui::utf8 ("Sin programas"));
        programBox.setTextWhenNoChoicesAvailable (ui::utf8 ("Sin programas"));

        editorButton.setEnabled (inst != nullptr && inst->hasEditor());
        keysButton.setEnabled (inst != nullptr && inst->kind() == instruments::Instrument::Kind::sfz);
        repaint (displayBounds);
    }

    void InstrumentsComponent::openEditor()
    {
        if (pluginWindow != nullptr)
        {
            pluginWindow->toFront (true);
            return;
        }

        auto* inst = engine.getInstruments().getInstrument();
        if (inst == nullptr || ! inst->hasEditor())
            return;

        if (auto* editor = inst->createEditor())
        {
            pluginWindow = std::make_unique<PluginWindow> (editor, inst->name(),
                [safe = juce::Component::SafePointer<InstrumentsComponent> (this)]
                {
                    // No se puede borrar la ventana dentro de su propio aviso.
                    juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeEditor(); });
                });
        }
    }

    void InstrumentsComponent::closeEditor()
    {
        pluginWindow = nullptr;   // borra el editor antes de que se pueda borrar el plugin
    }

    // -------------------------------------------------------------------------
    // Teclas de un SFZ
    // -------------------------------------------------------------------------
    void InstrumentsComponent::openKeyMap()
    {
        auto* inst = engine.getInstruments().getInstrument();
        if (inst == nullptr || inst->kind() != instruments::Instrument::Kind::sfz)
            return;

        const juce::File file (inst->source());
        if (keyMapWindow != nullptr)
        {
            keyMapWindow->toFront (true);
            if (keyMapWindow->editor.getFile() != file)
                requestCloseKeyMap();       // al cerrarla se puede abrir la del instrumento nuevo
            return;
        }

        auto editor = std::make_unique<KeyMapEditor> (file);
        if (! editor->isValid())
        {
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, juce::String::fromUTF8 (amt::i18n::tr ("Instrumentos")),
                                                    ui::utf8 ("No se pudieron leer los sonidos de este instrumento."));
            return;
        }

        const auto safe = juce::Component::SafePointer<InstrumentsComponent> (this);
        editor->onPreview = [safe] (int note, bool on)
        {
            if (safe != nullptr)
                safe->sendNote (note, on);
        };
        editor->onSaved = [safe, file]
        {
            if (safe == nullptr)
                return;

            // Se vuelve a cargar solo si sigue siendo el instrumento activo.
            auto* active = safe->engine.getInstruments().getInstrument();
            const auto location = file.getFullPathName().toStdString();
            if (active != nullptr && active->source() == file.getFullPathName())
                if (const auto* entry = safe->libraryManager.find (library::EntryKind::sfz, location))
                    safe->loadEntry (library::LibraryEntry (*entry));
        };

        keyMapWindow = std::make_unique<KeyMapWindow> (std::move (editor), [safe] { if (safe != nullptr) safe->requestCloseKeyMap(); });
    }

    bool InstrumentsComponent::hasUnsavedKeys() const
    {
        return keyMapWindow != nullptr && keyMapWindow->editor.hasUnsavedChanges();
    }

    void InstrumentsComponent::requestCloseKeyMap()
    {
        // La ventana no se puede borrar dentro de su propio aviso.
        const auto closeLater = [safe = juce::Component::SafePointer<InstrumentsComponent> (this)]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->keyMapWindow = nullptr; });
        };

        if (keyMapWindow == nullptr)
            return;
        if (! keyMapWindow->editor.hasUnsavedChanges())
        {
            closeLater();
            return;
        }

        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon)
                                                               .withTitle (ui::utf8 ("Cambios sin guardar"))
                                                               .withMessage (ui::utf8 ("Has cambiado las teclas de este instrumento. ¿Guardar los cambios?"))
                                                               .withButton (ui::utf8 ("Guardar"))
                                                               .withButton (ui::utf8 ("Descartar"))
                                                               .withButton (ui::utf8 ("Cancelar"))
                                                               .withAssociatedComponent (keyMapWindow.get()),
                                      [safe = juce::Component::SafePointer<InstrumentsComponent> (this), closeLater] (int result)
                                      {
                                          if (safe == nullptr || safe->keyMapWindow == nullptr)
                                              return;
                                          if (result == 2 || (result == 1 && safe->keyMapWindow->editor.save()))
                                              closeLater();
                                      });
    }

    void InstrumentsComponent::sendNote (int note, bool on, float velocity)
    {
        midi::MidiEvent e;
        e.size = 3;
        e.data[0] = static_cast<std::uint8_t> (on ? 0x90 : 0x80);
        e.data[1] = static_cast<std::uint8_t> (note & 0x7f);
        e.data[2] = static_cast<std::uint8_t> (on ? juce::jlimit (1, 127, juce::roundToInt (velocity * 127.0f)) : 0);
        engine.getMidiQueue().push (e);
    }

    // -------------------------------------------------------------------------
    // Teclado
    // -------------------------------------------------------------------------
    void InstrumentsComponent::handleNoteOn (juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber, float velocity)
    {
        if (echoingExternal)
            return;

        if (keyMapWindow != nullptr)
            keyMapWindow->editor.notePlayed (midiNoteNumber);

        midi::MidiEvent e;
        e.size = 3;
        e.data[0] = static_cast<std::uint8_t> (0x90 | ((midiChannel - 1) & 0x0f));
        e.data[1] = static_cast<std::uint8_t> (midiNoteNumber & 0x7f);
        e.data[2] = static_cast<std::uint8_t> (juce::jlimit (1, 127, juce::roundToInt (velocity * 127.0f)));
        engine.getMidiQueue().push (e);
    }

    void InstrumentsComponent::handleNoteOff (juce::MidiKeyboardState*, int midiChannel, int midiNoteNumber, float)
    {
        if (echoingExternal)
            return;

        midi::MidiEvent e;
        e.size = 3;
        e.data[0] = static_cast<std::uint8_t> (0x80 | ((midiChannel - 1) & 0x0f));
        e.data[1] = static_cast<std::uint8_t> (midiNoteNumber & 0x7f);
        e.data[2] = 0;
        engine.getMidiQueue().push (e);
    }

    void InstrumentsComponent::releaseScreenKeyboard()
    {
        keyboard.releaseAllKeys();
        keyboardState.allNotesOff (0);
    }

    void InstrumentsComponent::shiftOctave (int delta)
    {
        // Las teclas pulsadas se sueltan antes: con la octava nueva no se podrían apagar.
        // (Lo que llega de un teclado MIDI no depende de esta octava y sigue sonando.)
        keyboard.releaseAllKeys();
        baseOctave = juce::jlimit (1, 7, baseOctave + delta);
        settings.setValue (Keys::octave, baseOctave);

        // MidiKeyboardComponent cuenta la octava del teclado del ordenador desde el Do -1.
        keyboard.setKeyPressBaseOctave (baseOctave + 1);
        keyboard.setLowestVisibleKey (juce::jlimit (0, 108, (baseOctave) * 12));

        keyboardHint.setText (ui::utf8 ("Teclado del ordenador: A S D F G H J K (blancas) y W E T Y U (negras) desde ")
                                  + juce::String::fromUTF8 (dsp::noteNameWithOctave ((baseOctave + 1) * 12, dsp::defaultNaming()).c_str())
                                  + ui::utf8 ("  ·  flechas: cambiar de octava"),
                              juce::dontSendNotification);
    }

    bool InstrumentsComponent::keyPressed (const juce::KeyPress& key)
    {
        if (key == juce::KeyPress::leftKey)  { shiftOctave (-1); return true; }
        if (key == juce::KeyPress::rightKey) { shiftOctave (+1); return true; }
        return false;
    }

    // -------------------------------------------------------------------------
    void InstrumentsComponent::visibilityChanged()
    {
        if (isShowing())
        {
            hub.getDisplayQueue().clear();
            refreshList();
            refreshScanStatus();
            refreshInstrumentInfo();
            startTimerHz (30);
            keyboard.grabKeyboardFocus();
        }
        else
        {
            stopTimer();
            releaseScreenKeyboard();
        }
    }

    void InstrumentsComponent::timerCallback()
    {
        // Notas de los teclados MIDI: se reflejan en el teclado en pantalla.
        hub.getDisplayQueue().popAll ([this] (const midi::MidiEvent& e)
        {
            const int status = e.data[0] & 0xf0;
            const int channel = (e.data[0] & 0x0f) + 1;
            const juce::ScopedValueSetter<bool> echo (echoingExternal, true);

            if (status == 0x90 && e.data[2] > 0)
            {
                keyboardState.noteOn (channel, e.data[1], static_cast<float> (e.data[2]) / 127.0f);
                if (keyMapWindow != nullptr)
                    keyMapWindow->editor.notePlayed (e.data[1]);
            }
            else if (status == 0x80 || status == 0x90)
                keyboardState.noteOff (channel, e.data[1], 0.0f);
            else if (status == 0xb0 && (e.data[1] == 120 || e.data[1] == 123))
                keyboardState.allNotesOff (channel);
        });

        // Actividad MIDI de todos los dispositivos activos
        juce::uint32 total = 0;
        juce::String latest;
        for (const auto& device : hub.getMidiInputs())
        {
            if (! device.enabled)
                continue;
            const auto a = hub.getActivity (device.info.identifier);
            total += a.count;
            if (a.count > 0 && a.lastMessage.isNotEmpty())
                latest = device.info.name + ui::utf8 ("  —  ") + a.lastMessage;
        }

        if (total != lastMidiCount)
        {
            lastMidiCount = total;
            midiFlash = 1.0f;
            midiText = latest;
        }
        else
        {
            midiFlash *= 0.85f;
        }

        if (midiText.isEmpty())
        {
            int enabled = 0;
            for (const auto& d : hub.getMidiInputs())
                enabled += d.enabled ? 1 : 0;
            midiText = enabled == 0 ? ui::utf8 ("Sin teclados MIDI conectados")
                                    : juce::String (enabled) + (enabled == 1 ? juce::String::fromUTF8 (amt::i18n::tr (" dispositivo listo")) : juce::String::fromUTF8 (amt::i18n::tr (" dispositivos listos")));
        }

        outputLevel = juce::jmax (engine.getInstruments().consumeOutputPeak(), outputLevel * 0.85f);

        repaint (meterBounds);
        repaint (midiLampBounds);

        if (libraryManager.getScanStatus().scanning)
            refreshScanStatus();
    }

    // -------------------------------------------------------------------------
    void InstrumentsComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, libraryPlate.toFloat(), true, 12.0f);
        ui::drawPlate (g, playerPlate.toFloat(), true, 12.0f);
        ui::drawPlate (g, keyboardPlate.toFloat(), true, 12.0f);
        ui::drawRecess (g, list.getBounds().toFloat().expanded (2.0f), 8.0f);

        // Pantalla con el nombre del instrumento
        ui::drawDisplayWindow (g, displayBounds.toFloat(), 12.0f);
        auto inner = displayBounds.toFloat().reduced (20.0f, 12.0f);
        const auto title = loading ? statusText : instrumentName;
        ui::drawGlowText (g, title, inner.removeFromTop (inner.getHeight() * 0.62f), ui::makeFont (26.0f, true),
                          loading ? ui::Colours::amber.withAlpha (0.7f) : ui::Colours::amber,
                          juce::Justification::centredLeft, 12.0f, 0.55f);
        g.setColour (ui::Colours::brassLight.withAlpha (0.8f));
        g.setFont (ui::makeFont (13.5f, true).withExtraKerningFactor (0.1f));
        g.drawText (loading ? juce::String ("CARGANDO") : ui::toUpperSpanish (instrumentKind), inner, juce::Justification::centredLeft);

        // Medidor de salida
        {
            ui::drawRecess (g, meterBounds.toFloat(), 4.0f);
            const float db = juce::Decibels::gainToDecibels (outputLevel, -60.0f);
            const float proportion = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            constexpr int segments = 28;
            const auto bar = meterBounds.toFloat().reduced (3.0f);
            const float w = bar.getWidth() / static_cast<float> (segments);
            for (int i = 0; i < segments; ++i)
            {
                const float position = (static_cast<float> (i) + 0.5f) / static_cast<float> (segments);
                const float segDb = -60.0f + 60.0f * position;
                const auto colour = segDb > -3.0f ? ui::Colours::bad : segDb > -12.0f ? ui::Colours::warning : ui::Colours::good;
                g.setColour (position <= proportion ? colour : colour.withAlpha (0.1f));
                g.fillRoundedRectangle (juce::Rectangle<float> (bar.getX() + w * static_cast<float> (i), bar.getY(), w, bar.getHeight())
                                            .reduced (1.0f, 0.0f), 1.5f);
            }
        }

        // Piloto de entrada MIDI
        {
            auto area = midiLampBounds.toFloat();
            const auto lamp = area.removeFromLeft (22.0f).withSizeKeepingCentre (18.0f, 18.0f);
            ui::drawLamp (g, lamp, ui::Colours::amber, 0.12f + 0.88f * midiFlash);
            area.removeFromLeft (10.0f);
            g.setColour (midiFlash > 0.05f ? ui::Colours::amber : ui::Colours::textDim);
            g.setFont (ui::displayFont (14.5f));
            g.drawFittedText (midiText, area.toNearestInt(), juce::Justification::centredLeft, 2, 0.8f);
        }
    }

    void InstrumentsComponent::resized()
    {
        auto area = getLocalBounds().reduced (32, 14);

        keyboardPlate = area.removeFromBottom (juce::jlimit (118, 190, area.getHeight() / 4));
        area.removeFromBottom (14);

        const int gap = 18;
        libraryPlate = area.removeFromLeft ((area.getWidth() - gap) * 11 / 20);
        area.removeFromLeft (gap);
        playerPlate = area;

        // --- Biblioteca ---------------------------------------------------------
        {
            auto inner = libraryPlate.reduced (24, 16);
            auto header = inner.removeFromTop (30);
            libraryHeader.setBounds (header.removeFromLeft (140));
            scanButton.setBounds (header.removeFromRight (juce::jmin (140, header.getWidth() / 3)));
            header.removeFromRight (8);
            foldersButton.setBounds (header.removeFromRight (juce::jmin (140, header.getWidth() / 2)));

            inner.removeFromTop (8);
            auto searchRow = inner.removeFromTop (34);
            filterBox.setBounds (searchRow.removeFromRight (juce::jmin (220, searchRow.getWidth() / 2)));
            searchRow.removeFromRight (8);
            searchBox.setBounds (searchRow);

            inner.removeFromTop (8);
            auto bottom = inner.removeFromBottom (36);
            loadButton.setBounds (bottom.removeFromRight (130));
            bottom.removeFromRight (8);
            scanLabel.setBounds (bottom);
            inner.removeFromBottom (8);
            list.setBounds (inner.reduced (2));
            emptyHint.setBounds (inner.reduced (16));
        }

        // --- Instrumento activo -------------------------------------------------
        {
            auto inner = playerPlate.reduced (24, 16);
            playerHeader.setBounds (inner.removeFromTop (28));
            inner.removeFromTop (6);

            // Lo fijo ocupa ~244 px; la pantalla usa lo que sobre (entre 64 y 92 px).
            const int displayHeight = juce::jlimit (64, 92, inner.getHeight() - 244);
            displayBounds = inner.removeFromTop (displayHeight);
            inner.removeFromTop (6);
            meterBounds = inner.removeFromTop (12);
            inner.removeFromTop (8);

            programCaption.setBounds (inner.removeFromTop (20));
            inner.removeFromTop (4);
            auto programRow = inner.removeFromTop (32);
            keysButton.setBounds (programRow.removeFromRight (120));
            programRow.removeFromRight (8);
            programBox.setBounds (programRow);
            inner.removeFromTop (10);

            auto volumeRow = inner.removeFromTop (32);
            volumeCaption.setBounds (volumeRow.removeFromLeft (80));
            volumeSlider.setBounds (volumeRow);
            inner.removeFromTop (10);

            midiLampBounds = inner.removeFromTop (36);
            midiCaption.setVisible (false);
            inner.removeFromTop (8);

            auto buttons = inner.removeFromBottom (38);
            const int w = (buttons.getWidth() - 16) / 3;
            editorButton.setBounds (buttons.removeFromLeft (w));
            buttons.removeFromLeft (8);
            panicButton.setBounds (buttons.removeFromLeft (w));
            buttons.removeFromLeft (8);
            builtinButton.setBounds (buttons);
        }

        // --- Teclado ------------------------------------------------------------
        {
            auto inner = keyboardPlate.reduced (22, 14);
            keyboardHint.setBounds (inner.removeFromBottom (20));
            inner.removeFromBottom (4);
            octaveDown.setBounds (inner.removeFromLeft (40).reduced (0, inner.getHeight() / 4));
            octaveUp.setBounds (inner.removeFromRight (40).reduced (0, inner.getHeight() / 4));
            inner.reduce (8, 0);
            keyboard.setBounds (inner);
            keyboard.setKeyWidth (juce::jlimit (18.0f, 34.0f, static_cast<float> (inner.getWidth()) / 36.0f));
            keyboard.setLowestVisibleKey (juce::jlimit (0, 108, baseOctave * 12));
        }
    }
}
