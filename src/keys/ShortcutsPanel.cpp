#include "keys/ShortcutsPanel.h"

#include "help/HelpDoc.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::keys
{
    namespace
    {
        juce::String u (const char* text) { return ui::utf8 (text); }

        juce::String schemeName (const Scheme& s)
        {
            return juce::String (s.id) == "classic" ? u ("Las de AudioMasterTool") : juce::String (s.name);
        }

        class Window final : public juce::DocumentWindow
        {
        public:
            Window() : juce::DocumentWindow (u ("Atajos de teclado"), ui::Colours::background, juce::DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setResizable (true, false);
            }
            void closeButtonPressed() override { ShortcutsPanel::closeWindow(); }
        };
        std::unique_ptr<Window> window;
    }

    // =====================================================================================
    class ShortcutsPanel::RowView final : public juce::Component
    {
    public:
        explicit RowView (ShortcutsPanel& p) : panel (p)
        {
            change.setTooltip (u ("Pulsa aquí y después la tecla nueva"));
            change.onClick = [this] { panel.wait (panel.waitingRow == index ? Waiting::nothing : Waiting::replace, index); };
            add.setButtonText ("+");
            add.setTooltip (u ("Otra tecla además de la que tiene"));
            add.onClick = [this] { panel.wait (Waiting::add, index); };
            clear.setButtonText (u ("Quitar"));
            clear.setTooltip (u ("Dejar esta orden sin tecla"));
            clear.onClick = [this] { shortcuts().set (row().area->id, row().command->id, {}); };
            reset.setButtonText (u ("De serie"));
            reset.setTooltip (u ("Volver a la tecla de serie"));
            reset.onClick = [this] { shortcuts().reset (row().area->id, row().command->id); };
            for (auto* b : buttons())
            {
                b->setWantsKeyboardFocus (false);
                b->setMouseClickGrabsKeyboardFocus (false);
                addChildComponent (*b);
            }
            setInterceptsMouseClicks (false, true);
        }

        void show (int newIndex)
        {
            index = newIndex;
            const auto* command = row().command;
            for (auto* b : buttons())
                b->setVisible (command != nullptr);
            if (command != nullptr)
            {
                const bool wait = panel.waitingRow == index;
                juce::StringArray names;
                for (const auto& k : shortcuts().keysFor (row().area->id, command->id))
                    names.add (display (k));
                change.setButtonText (wait ? u ("Pulsa la tecla...") : names.isEmpty() ? u ("Sin tecla") : names.joinIntoString (u (" o ")));
                change.setToggleState (wait, juce::dontSendNotification);
                change.setColour (juce::TextButton::textColourOffId, names.isEmpty() ? ui::Colours::textDim : ui::Colours::text);
                add.setEnabled (! names.isEmpty());
                clear.setEnabled (! names.isEmpty());
                reset.setEnabled (! shortcuts().isDefault (row().area->id, command->id));
            }
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds();
            const auto& r = row();
            if (r.command == nullptr)
            {
                g.setColour (ui::Colours::panelRaised);
                g.fillRect (area);
                g.setColour (ui::Colours::brassLight);
                g.setFont (ui::makeFont (15.5f, true));
                g.drawText (u (r.area->title), area.withTrimmedLeft (10), juce::Justification::centredLeft);
                return;
            }
            if (index % 2 == 0)
            {
                g.setColour (ui::Colours::panel.withAlpha (0.6f));
                g.fillRect (area);
            }
            area.removeFromLeft (10);
            g.setFont (ui::makeFont (12.0f));
            g.setColour (ui::Colours::brass);
            const auto group = area.removeFromLeft (100);
            const auto& before = panel.rows[static_cast<size_t> (std::max (0, index - 1))];
            if (before.command == nullptr || index == 0 || juce::String::fromUTF8 (before.command->group) != juce::String::fromUTF8 (r.command->group))
                g.drawFittedText (u (r.command->group), group, juce::Justification::centredLeft, 1, 0.8f);
            g.setFont (ui::makeFont (14.5f));
            g.setColour (ui::Colours::text);
            g.drawFittedText (u (r.command->name), area.withTrimmedRight (buttonsWidth), juce::Justification::centredLeft, 1, 0.75f);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (0, 4).removeFromRight (buttonsWidth);
            reset.setBounds (area.removeFromRight (88).reduced (2, 0));
            clear.setBounds (area.removeFromRight (76).reduced (2, 0));
            add.setBounds (area.removeFromRight (34).reduced (2, 0));
            change.setBounds (area.reduced (2, 0));
        }

    private:
        static constexpr int buttonsWidth = 400;
        const Row& row() const { return panel.rows[static_cast<size_t> (index)]; }
        std::array<juce::TextButton*, 4> buttons() { return { &change, &add, &clear, &reset }; }

        ShortcutsPanel& panel;
        int index = 0;
        juce::TextButton change, add, clear, reset;
    };

    // =====================================================================================
    ShortcutsPanel::ShortcutsPanel (const juce::String& area)
    {
        ui::styleCaption (dawCaption, "ESTUDIO, COMO EN");
        ui::styleCaption (djCaption, "MESA DE DJ, COMO EN");
        ui::styleCaption (areaCaption, "HERRAMIENTA");
        const auto fillBox = [] (juce::ComboBox& box, Family family)
        {
            int id = 1;
            for (const auto& s : schemes (family))
                box.addItem (schemeName (s), id++);
        };
        fillBox (dawBox, Family::daw);
        fillBox (djBox, Family::dj);
        const auto choose = [this] (juce::ComboBox& box, Family family)
        {
            const auto& s = schemes (family)[static_cast<size_t> (box.getSelectedId() - 1)];
            const auto apply = [family, id = juce::String (s.id)] { shortcuts().setScheme (family, id); };
            // Si había teclas cambiadas a mano, se avisa: elegir otro programa las pone todas
            bool own = false;
            for (const auto& a : areas())
                for (const auto& c : a.commands)
                    own = own || (a.family == family && ! shortcuts().isDefault (a.id, c.id));
            if (! own)
            {
                apply();
                say (u ("Puestas las teclas de ") + schemeName (s) + ".");
                return;
            }
            refreshBoxes();
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, u ("Atajos de teclado"),
                u ("Se ponen todas las teclas de ") + schemeName (s) + u (" y se pierden las que has cambiado tú. Para conservarlas, guárdalas antes con «Guardar o abrir...»."),
                u ("Continuar"), u ("Cancelar"), this, juce::ModalCallbackFunction::create ([apply] (int r) { if (r != 0) apply(); }));
        };
        dawBox.onChange = [this, choose] { choose (dawBox, Family::daw); };
        djBox.onChange = [this, choose] { choose (djBox, Family::dj); };

        areaBox.addItem (u ("Todas"), 1);
        int id = 2;
        for (const auto& a : areas())
            areaBox.addItem (u (a.title), id++);
        areaBox.onChange = [this] { rebuild(); };

        search.setTextToShowWhenEmpty (u ("Buscar una orden..."), ui::Colours::textDim);
        search.setFont (ui::makeFont (14.5f));
        search.onTextChange = [this] { wantedKey = {}; rebuild(); };
        search.onEscapeKey = [this] { search.clear(); wantedKey = {}; rebuild(); };
        byKeyButton.setButtonText (u ("Buscar por tecla"));
        byKeyButton.setTooltip (u ("Pulsa una tecla para saber qué hace en cada herramienta"));
        byKeyButton.onClick = [this] { wait (waiting == Waiting::search ? Waiting::nothing : Waiting::search); };
        resetButton.setButtonText (u ("Todas de serie"));
        resetButton.setTooltip (u ("Volver a las teclas de serie en todas las órdenes"));
        resetButton.onClick = [this]
        {
            shortcuts().resetAll();
            say (u ("Todas las teclas vuelven a ser las de serie."));
        };
        fileButton.setButtonText (u ("Guardar o abrir..."));
        fileButton.setTooltip (u ("Guarda tus atajos en un archivo, o abre los que guardaste o te han pasado"));
        fileButton.onClick = [this] { fileMenu(); };
        status.setFont (ui::makeFont (14.0f, true));
        status.setColour (juce::Label::textColourId, ui::Colours::amber);
        status.setMinimumHorizontalScale (0.75f);

        list.setModel (this);
        list.setRowHeight (34);
        list.setColour (juce::ListBox::backgroundColourId, ui::Colours::recess);
        for (auto* c : std::initializer_list<juce::Component*> { &dawBox, &djBox, &areaBox, &byKeyButton, &resetButton, &fileButton, &list })
            c->setWantsKeyboardFocus (false);
        for (auto* c : std::initializer_list<juce::Component*> { &status, &areaCaption, &dawCaption, &djCaption, &areaBox, &dawBox, &djBox,
                                                                  &search, &byKeyButton, &resetButton, &fileButton, &list })
            addAndMakeVisible (*c);
        setWantsKeyboardFocus (true);
        setSize (860, 680);
        shortcuts().addChangeListener (this);
        refreshBoxes();
        showArea (area);
    }

    ShortcutsPanel::~ShortcutsPanel()
    {
        shortcuts().removeChangeListener (this);
        list.setModel (nullptr);
    }

    void ShortcutsPanel::showArea (const juce::String& area)
    {
        int id = 1;
        for (size_t i = 0; i < areas().size(); ++i)
            if (area == areas()[i].id)
                id = static_cast<int> (i) + 2;
        areaBox.setSelectedId (id, juce::dontSendNotification);
        rebuild();
    }

    void ShortcutsPanel::refreshBoxes()
    {
        const auto select = [] (juce::ComboBox& box, Family family)
        {
            const auto& all = schemes (family);
            for (size_t i = 0; i < all.size(); ++i)
                if (&all[i] == &shortcuts().getScheme (family))
                    box.setSelectedId (static_cast<int> (i) + 1, juce::dontSendNotification);
        };
        select (dawBox, Family::daw);
        select (djBox, Family::dj);
    }

    void ShortcutsPanel::rebuild()
    {
        rows.clear();
        waiting = Waiting::nothing;
        waitingRow = -1;
        const auto wanted = help::fold (search.getText().toStdString());
        const int chosen = areaBox.getSelectedId() - 2;
        for (size_t i = 0; i < areas().size(); ++i)
        {
            const auto& a = areas()[i];
            if (chosen >= 0 && static_cast<int> (i) != chosen)
                continue;
            const auto title = rows.size();
            for (const auto& c : a.commands)
            {
                const bool match = wantedKey.isValid() ? std::any_of (shortcuts().keysFor (a.id, c.id).begin(), shortcuts().keysFor (a.id, c.id).end(),
                                                                       [this] (const auto& k) { return same (k, wantedKey); })
                                                       : wanted.empty() || help::fold ((u (c.name) + " " + u (c.group)).toStdString()).find (wanted) != std::string::npos;
                if (match)
                    rows.push_back ({ &a, &c });
            }
            if (chosen < 0 && rows.size() > title)
                rows.insert (rows.begin() + static_cast<std::ptrdiff_t> (title), Row { &a, nullptr });
        }
        list.updateContent();
        list.repaint();
        repaint();
    }

    juce::Component* ShortcutsPanel::refreshComponentForRow (int row, bool, juce::Component* existing)
    {
        if (! juce::isPositiveAndBelow (row, getNumRows()))
        {
            delete existing;
            return nullptr;
        }
        auto* view = dynamic_cast<RowView*> (existing);
        if (view == nullptr)
        {
            delete existing;
            view = new RowView (*this);
        }
        view->show (row);
        return view;
    }

    void ShortcutsPanel::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        refreshBoxes();
        // Lo pide el propio botón de una fila: la lista se rehace cuando haya terminado
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<ShortcutsPanel> (this)]
        {
            if (safe != nullptr)
                safe->list.updateContent();
        });
    }

    void ShortcutsPanel::say (const juce::String& message)
    {
        status.setText (message, juce::dontSendNotification);
        byKeyButton.setToggleState (waiting == Waiting::search, juce::dontSendNotification);
        changeListenerCallback (nullptr);
    }

    void ShortcutsPanel::wait (Waiting what, int row)
    {
        waiting = what;
        waitingRow = what == Waiting::replace || what == Waiting::add ? row : -1;
        if (what != Waiting::nothing)
            grabKeyboardFocus();
        say (what == Waiting::nothing ? juce::String()
             : what == Waiting::search ? u ("Pulsa una tecla para ver qué hace (Esc: dejarlo)")
                                       : u ("Esperando la tecla nueva (Esc: dejarlo como estaba)"));
    }

    bool ShortcutsPanel::keyPressed (const juce::KeyPress& raw)
    {
        if (waiting == Waiting::nothing)
            return false;
        const auto what = std::exchange (waiting, Waiting::nothing);
        const int row = std::exchange (waitingRow, -1);
        if (raw.isKeyCode (juce::KeyPress::escapeKey) && raw.getModifiers().getRawFlags() == 0)
        {
            say ({});
            return true;
        }
        const auto pressed = normalise (raw);
        if (what == Waiting::search)
        {
            search.setText ({}, juce::dontSendNotification);
            areaBox.setSelectedId (1, juce::dontSendNotification);
            wantedKey = pressed;
            rebuild();
            say (rows.empty() ? display (pressed) + ": " + u ("no hace nada todavía.") : display (pressed) + ".");
            return true;
        }
        if (! juce::isPositiveAndBelow (row, getNumRows()) || rows[static_cast<size_t> (row)].command == nullptr)
            return true;
        const auto target = rows[static_cast<size_t> (row)];
        if (const auto problem = Shortcuts::reserved (target.area->id, pressed); problem.isNotEmpty())
        {
            wait (what, row);
            status.setText (problem, juce::dontSendNotification);
            return true;
        }
        const auto* previous = findCommand (target.area->id, shortcuts().find (target.area->id, pressed));
        shortcuts().set (target.area->id, target.command->id, pressed, what == Waiting::add);
        auto message = u (target.command->name) + ": " + display (pressed) + ".";
        if (previous != nullptr && previous != target.command)
            message << " " << (shortcuts().keysFor (target.area->id, previous->id).empty() ? u ("Se queda sin tecla: ") : u ("Antes era también de: "))
                    << u (previous->name) << ".";
        say (message);
        return true;
    }

    void ShortcutsPanel::fileMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, u ("Guardar mis atajos..."));
        m.addItem (2, u ("Abrir de un archivo..."));
        const auto saved = Shortcuts::folder().findChildFiles (juce::File::findFiles, false, juce::String ("*") + Shortcuts::extension);
        if (! saved.isEmpty())
            m.addSectionHeader (u ("Guardados"));
        for (int i = 0; i < saved.size(); ++i)
            m.addItem (100 + i, saved[i].getFileNameWithoutExtension());
        juce::Component::SafePointer<ShortcutsPanel> safe (this);
        const auto load = [safe] (const juce::File& file)
        {
            if (safe == nullptr)
                return;
            const auto error = shortcuts().loadFrom (file);
            safe->say (error.isNotEmpty() ? error : u ("Puestos los atajos de: ") + file.getFileNameWithoutExtension() + ".");
        };
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&fileButton), [safe, saved, load] (int r)
        {
            if (safe == nullptr || r <= 0)
                return;
            if (r >= 100)
            {
                if (juce::isPositiveAndBelow (r - 100, saved.size()))
                    load (saved[r - 100]);
                return;
            }
            const auto start = Shortcuts::folder();
            start.createDirectory();
            const bool saving = r == 1;
            safe->chooser = std::make_unique<juce::FileChooser> (saving ? u ("Guardar mis atajos") : u ("Abrir atajos"),
                                                                 saving ? start.getChildFile (u ("Mis atajos") + Shortcuts::extension) : start,
                                                                 juce::String ("*") + Shortcuts::extension);
            safe->chooser->launchAsync (saving ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting
                                               : juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                        [safe, saving, load] (const juce::FileChooser& fc)
                                        {
                                            if (safe == nullptr || fc.getResult() == juce::File())
                                                return;
                                            if (! saving)
                                            {
                                                load (fc.getResult());
                                                return;
                                            }
                                            const auto file = fc.getResult().withFileExtension (Shortcuts::extension);
                                            const auto error = shortcuts().saveTo (file);
                                            safe->say (error.isNotEmpty() ? error : u ("Guardado: ") + file.getFullPathName());
                                        });
        });
    }

    void ShortcutsPanel::paint (juce::Graphics& g)
    {
        ui::drawPageBackground (g, getLocalBounds().toFloat());
        if (rows.empty())
        {
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (15.0f));
            g.drawText (u ("Ninguna orden con eso"), list.getBounds(), juce::Justification::centred);
        }
    }

    void ShortcutsPanel::resized()
    {
        auto area = getLocalBounds().reduced (16, 12);
        auto captions = area.removeFromTop (16);
        auto boxes = area.removeFromTop (30);
        const int w = (area.getWidth() - 20) / 3;
        for (auto [caption, box] : { std::pair { &dawCaption, &dawBox }, std::pair { &djCaption, &djBox }, std::pair { &areaCaption, &areaBox } })
        {
            caption->setBounds (captions.removeFromLeft (w));
            box->setBounds (boxes.removeFromLeft (w));
            captions.removeFromLeft (10);
            boxes.removeFromLeft (10);
        }
        area.removeFromTop (10);
        auto line = area.removeFromTop (30);
        byKeyButton.setBounds (line.removeFromRight (160));
        line.removeFromRight (8);
        search.setBounds (line);
        auto bottom = area.removeFromBottom (32);
        resetButton.setBounds (bottom.removeFromRight (150));
        bottom.removeFromRight (8);
        fileButton.setBounds (bottom.removeFromRight (180));
        status.setBounds (bottom.withTrimmedRight (10));
        area.removeFromBottom (8);
        list.setBounds (area.withTrimmedTop (8));
    }

    // =====================================================================================
    void ShortcutsPanel::showWindow (const juce::String& area)
    {
        if (window == nullptr)
        {
            window = std::make_unique<Window>();
            window->setContentOwned (new ShortcutsPanel (area), true);
            window->setResizeLimits (720, 420, 1400, 2000);
            window->centreWithSize (window->getWidth(), window->getHeight());
            window->setVisible (true);
        }
        else if (auto* panel = dynamic_cast<ShortcutsPanel*> (window->getContentComponent()))
            panel->showArea (area);
        window->toFront (true);
    }

    void ShortcutsPanel::closeWindow()
    {
        // Lo puede pedir la propia ventana
        juce::MessageManager::callAsync ([] { window.reset(); });
    }

    void ShortcutsPanel::destroyWindow() { window.reset(); }
}
