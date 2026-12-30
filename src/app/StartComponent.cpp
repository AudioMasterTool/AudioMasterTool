#include "app/StartComponent.h"
#include "core/DataFolder.h"

#include "app/SongTemplates.h"
#include "app/ToolCatalog.h"
#include "app/ToolPicker.h"
#include "i18n/LanguageSetup.h"
#include "keys/ShortcutsPanel.h"
#include "studio/StudioEngine.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"

namespace amt::app
{
    namespace
    {
        constexpr const char* showKey = "app.showStart";
        constexpr const char* setupKey = "app.setupDone";
        constexpr int sideWidth = 230, footerHeight = 64;

        juce::String u (const char* text) { return ui::utf8 (text); }

        /** Título de una página y la frase de debajo. */
        void drawTitle (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title, const juce::String& text)
        {
            ui::drawBrassText (g, title, area.removeFromTop (36).toFloat(), ui::titleFont (25.0f), juce::Justification::centredLeft);
            g.setColour (ui::Colours::textDim);
            g.setFont (ui::makeFont (14.5f));
            g.drawFittedText (text, area.removeFromTop (22), juce::Justification::centredLeft, 1, 0.8f);
        }

        /** «Hoy, 18:20», «Ayer, 18:20» o la fecha. */
        juce::String whenText (const juce::Time& t)
        {
            const auto now = juce::Time::getCurrentTime();
            const auto day = [] (const juce::Time& x) { return juce::Time (x.getYear(), x.getMonth(), x.getDayOfMonth(), 0, 0); };
            const double days = (day (now) - day (t)).inDays();
            const auto hour = t.formatted ("%H:%M");
            if (days < 0.5 && days > -0.5) return u ("Hoy, ") + hour;
            if (days >= 0.5 && days < 1.5) return u ("Ayer, ") + hour;
            return t.formatted ("%d-%m-%Y");
        }

        /** Las teclas de una orden en un programa, sin elegirlo. */
        juce::String keyIn (size_t scheme, const char* area, const char* command)
        {
            const auto* c = keys::findCommand (area, command);
            if (c == nullptr || c->defaults.empty())
                return {};
            const auto parsed = keys::parse (juce::String::fromUTF8 (c->defaults[c->defaults.size() > scheme ? scheme : 0]));
            return parsed.empty() ? juce::String() : keys::display (parsed.front());
        }

        bool languageIsEnglish (const juce::PropertiesFile& settings) { return i18n::savedLanguage (const_cast<juce::PropertiesFile*> (&settings)) == i18n::Language::english; }
    }

    bool showStartScreen (const juce::PropertiesFile& settings)              { return settings.getBoolValue (showKey, true); }
    void setShowStartScreen (juce::PropertiesFile& settings, bool show)      { settings.setValue (showKey, show); }
    bool setupDone (const juce::PropertiesFile& settings)                    { return settings.getBoolValue (setupKey, false); }

    // =====================================================================================
    /** Canción nueva, con sus plantillas, y las recientes. */
    class StartComponent::SongsPage final : public juce::Component, private juce::ListBoxModel
    {
    public:
        explicit SongsPage (StartComponent& o) : owner (o)
        {
            for (const auto& t : songTemplates())
                addCard (std::make_unique<ChoiceCard> (t.icon, u (t.name), u (t.description)), t.id, {});
            holder.setInterceptsMouseClicks (false, true);
            viewport.setViewedComponent (&holder, false);
            viewport.setScrollBarsShown (true, false);
            viewport.setScrollBarThickness (8);
            addAndMakeVisible (viewport);

            ui::styleCaption (nameCaption, "Nombre");
            ui::styleCaption (bpmCaption, "Tempo (BPM)");
            ui::styleCaption (beatsCaption, "Compás");
            name.setFont (ui::makeFont (15.5f));
            name.setIndents (8, 6);
            name.onReturnKey = [this] { create(); };
            bpm.setFont (ui::makeFont (15.5f));
            bpm.setIndents (8, 6);
            bpm.setInputRestrictions (6, "0123456789.,");
            bpm.setText ("120", false);
            bpm.onReturnKey = [this] { create(); };
            for (const int b : { 2, 3, 4, 5, 6, 7, 9, 12 })
                beats.addItem (juce::String (b) + (b >= 6 && b % 3 == 0 ? "/8" : "/4"), b);
            beats.setSelectedId (4, juce::dontSendNotification);
            createButton.setButtonText (u ("Crear canción"));
            ui::setPrimary (createButton);
            createButton.onClick = [this] { create(); };
            problem.setFont (ui::makeFont (13.5f));
            problem.setColour (juce::Label::textColourId, ui::Colours::warning);

            ui::styleSectionHeader (recentTitle, "Canciones recientes");
            openButton.setButtonText (u ("Abrir otra..."));
            openButton.setIcon (ui::Icon::open);
            openButton.setTooltip (u ("Un project.xml, el .zip de una canción que te han pasado, o la de otro programa (DAWproject, AAF)"));
            openButton.onClick = [this] { chooseFile(); };
            list.setModel (this);
            list.setRowHeight (34);
            list.setColour (juce::ListBox::backgroundColourId, ui::Colours::recess.withAlpha (0.6f));
            noSongs.setText (u ("Aquí saldrán las canciones que hagas en el Estudio."), juce::dontSendNotification);
            noSongs.setColour (juce::Label::textColourId, ui::Colours::textDim);
            noSongs.setJustificationType (juce::Justification::centred);
            noSongs.setInterceptsMouseClicks (false, false);
            for (auto* c : std::initializer_list<juce::Component*> { &nameCaption, &name, &bpmCaption, &bpm, &beatsCaption, &beats, &createButton, &problem,
                                                                    &recentTitle, &openButton, &list, &noSongs })
                addAndMakeVisible (*c);
            refresh();
            select (0);
        }

        void refresh()
        {
            // Las plantillas del usuario pueden haber cambiado desde el Estudio
            const auto files = userTemplates();
            if (files != shownTemplates)
            {
                shownTemplates = files;
                const auto included = songTemplates().size();
                cards.resize (included);
                sources.resize (included);
                for (const auto& f : files)
                    addCard (std::make_unique<ChoiceCard> (ui::Icon::save, f.getFileNameWithoutExtension(), u ("Tu plantilla")), {}, f);
                select (std::min (chosen, cards.size() - 1));
                resized();
            }
            juce::Array<juce::File> projects;               // también las de antes de cambiar la carpeta de datos
            for (const auto& root : folders::allRoots())
                projects.add (root.getChildFile (studio::StudioEngine::defaultProjectsFolder().getFileName()));
            songs = recentSongs (owner.host.settings, projects);
            list.updateContent();
            list.repaint();
            noSongs.setVisible (songs.empty());
            name.setText (freeName(), false);
            problem.setText ({}, juce::dontSendNotification);
        }

        void paint (juce::Graphics& g) override
        {
            drawTitle (g, getLocalBounds().withHeight (62), u ("Canción nueva"), u ("Elige con qué empezar, ponle nombre y a grabar."));
        }

        void resized() override
        {
            auto area = getLocalBounds();
            area.removeFromTop (68);
            const int cardHeight = 74, gap = 8;
            const int columns = area.getWidth() >= 760 ? 3 : 2;
            const int rows = (static_cast<int> (cards.size()) + columns - 1) / columns;
            const int needed = rows * (cardHeight + gap) - gap;
            const int visible = std::min (needed, std::max (cardHeight, std::min (area.getHeight() / 2 - 60, 3 * (cardHeight + gap) - gap)));
            viewport.setBounds (area.removeFromTop (visible));
            holder.setSize (viewport.getWidth() - (needed > visible ? 12 : 0), needed);
            layOutGrid (cards, holder.getLocalBounds(), columns, cardHeight, gap);

            area.removeFromTop (12);
            auto row = area.removeFromTop (52);
            auto right = row.removeFromRight (160);
            createButton.setBounds (right.removeFromBottom (34));
            row.removeFromRight (12);
            const auto field = [] (juce::Rectangle<int> r, juce::Label& caption, juce::Component& c)
            {
                caption.setBounds (r.removeFromTop (18));
                c.setBounds (r);
            };
            field (row.removeFromRight (90), beatsCaption, beats);
            row.removeFromRight (10);
            field (row.removeFromRight (100), bpmCaption, bpm);
            row.removeFromRight (10);
            field (row, nameCaption, name);
            problem.setBounds (area.removeFromTop (20));

            auto head = area.removeFromTop (34);
            openButton.setBounds (head.removeFromRight (150).reduced (0, 1));
            recentTitle.setBounds (head);
            area.removeFromTop (6);
            list.setBounds (area);
            noSongs.setBounds (area);
        }

    private:
        struct Source { juce::String id; juce::File file; };

        void addCard (std::unique_ptr<ChoiceCard> card, const juce::String& id, const juce::File& file)
        {
            const auto index = cards.size();
            card->onClick = [this, index] { select (index); };
            holder.addAndMakeVisible (*card);
            cards.push_back (std::move (card));
            sources.push_back ({ id, file });
        }

        void select (size_t index)
        {
            chosen = index;
            for (size_t i = 0; i < cards.size(); ++i)
                cards[i]->setToggleState (i == index, juce::dontSendNotification);
            // Una plantilla propia trae su tempo y su compás
            if (const auto& file = sources[index].file; file != juce::File())
                if (const auto xml = juce::XmlDocument::parse (file))
                {
                    bpm.setText (juce::String (xml->getDoubleAttribute ("tempo", 120.0), 1).upToLastOccurrenceOf (".0", false, false), false);
                    beats.setSelectedId (xml->getIntAttribute ("beatsPerBar", 4), juce::dontSendNotification);
                    if (beats.getSelectedId() == 0)
                        beats.setSelectedId (4, juce::dontSendNotification);
                }
        }

        static juce::String freeName()
        {
            const auto suggested = suggestedSongName();
            const auto folder = studio::StudioEngine::defaultProjectsFolder();
            auto text = suggested;
            for (int i = 2; folder.getChildFile (text).exists(); ++i)
                text = suggested + " (" + juce::String (i) + ")";
            return text;
        }

        void create()
        {
            NewSong song;
            song.name = juce::File::createLegalFileName (name.getText().trim());
            song.bpm = bpm.getText().replaceCharacter (',', '.').getDoubleValue();
            song.beatsPerBar = beats.getSelectedId();
            song.templateId = sources[chosen].id;
            song.templateFile = sources[chosen].file;
            const auto fail = [this] (const juce::String& text, juce::TextEditor& where)
            {
                problem.setText (text, juce::dontSendNotification);
                where.grabKeyboardFocus();
            };
            if (song.name.isEmpty())
                return fail (u ("Ponle un nombre."), name);
            if (studio::StudioEngine::defaultProjectsFolder().getChildFile (song.name).exists())
                return fail (u ("Ya existe un proyecto con ese nombre."), name);
            if (song.bpm < 30.0 || song.bpm > 300.0)
                return fail (u ("El tempo tiene que estar entre 30 y 300."), bpm);
            LaunchRequest request;
            request.kind = LaunchRequest::Kind::newSong;
            request.song = song;
            owner.launch (request);
        }

        void open (const juce::File& file)
        {
            LaunchRequest request;
            request.kind = LaunchRequest::Kind::openSong;
            request.file = file;
            owner.launch (request);
        }

        void chooseFile()
        {
            const auto start = studio::StudioEngine::defaultProjectsFolder();
            start.createDirectory();
            chooser = std::make_unique<juce::FileChooser> (u ("Abrir proyecto (project.xml, el .zip que te han pasado, un DAWproject o un AAF)"), start, "project.xml;*.zip;*.dawproject;*.aaf");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [safe = juce::Component::SafePointer<SongsPage> (this)] (const juce::FileChooser& fc)
                                  {
                                      if (safe != nullptr && fc.getResult().existsAsFile())
                                          safe->open (fc.getResult());
                                  });
        }

        // --- Lista ---------------------------------------------------------------------------
        int getNumRows() override { return static_cast<int> (songs.size()); }
        void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
        {
            if (! juce::isPositiveAndBelow (row, getNumRows()))
                return;
            const auto& song = songs[static_cast<size_t> (row)];
            auto area = juce::Rectangle<int> (width, height).reduced (12, 0);
            if (selected || list.getRowContainingPosition (1, list.getMouseXYRelative().y) == row)
            {
                g.setColour (ui::Colours::brass.withAlpha (selected ? 0.2f : 0.1f));
                g.fillRect (0, 0, width, height);
            }
            ui::drawIcon (g, ui::Icon::studio, area.removeFromLeft (18).toFloat().withSizeKeepingCentre (17.0f, 17.0f), ui::Colours::brass, 1.6f);
            area.removeFromLeft (10);
            g.setFont (ui::makeFont (13.0f));
            g.setColour (ui::Colours::textDim);
            g.drawText (whenText (song.used), area.removeFromRight (110), juce::Justification::centredRight);
            const auto parent = song.folder.getParentDirectory();
            if (parent != studio::StudioEngine::defaultProjectsFolder())
                g.drawText (parent.getFullPathName(), area.removeFromRight (area.getWidth() / 2), juce::Justification::centredRight);
            g.setFont (ui::makeFont (15.0f));
            g.setColour (ui::Colours::text);
            g.drawText (song.name(), area, juce::Justification::centredLeft);
        }
        juce::String getTooltipForRow (int row) override
        {
            return juce::isPositiveAndBelow (row, getNumRows()) ? songs[static_cast<size_t> (row)].folder.getFullPathName() : juce::String();
        }
        void listBoxItemClicked (int row, const juce::MouseEvent& e) override
        {
            if (! juce::isPositiveAndBelow (row, getNumRows()))
                return;
            const auto folder = songs[static_cast<size_t> (row)].folder;
            if (! e.mods.isPopupMenu())
                return;
            juce::PopupMenu m;
            m.addItem (1, u ("Abrir"));
            m.addItem (2, u ("Ver su carpeta"));
            m.addItem (3, u ("Quitar de la lista (no se borra)"));
            m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe = juce::Component::SafePointer<SongsPage> (this), folder] (int r)
            {
                if (safe == nullptr)
                    return;
                if (r == 1) safe->open (folder);
                if (r == 2) folder.revealToUser();
                if (r == 3)
                {
                    forgetSong (safe->owner.host.settings, folder);
                    safe->owner.refresh();
                }
            });
        }
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { returnKeyPressed (row); }
        void returnKeyPressed (int row) override
        {
            if (juce::isPositiveAndBelow (row, getNumRows()))
                open (songs[static_cast<size_t> (row)].folder);
        }

        StartComponent& owner;
        std::vector<std::unique_ptr<ChoiceCard>> cards;
        std::vector<Source> sources;
        juce::Array<juce::File> shownTemplates;
        size_t chosen = 0;
        juce::Component holder;
        juce::Viewport viewport;
        juce::Label nameCaption, bpmCaption, beatsCaption, problem, recentTitle, noSongs;
        juce::TextEditor name, bpm;
        juce::ComboBox beats;
        juce::TextButton createButton;
        ui::IconTextButton openButton;
        std::vector<RecentSong> songs;
        juce::ListBox list;
        std::unique_ptr<juce::FileChooser> chooser;
    };

    // =====================================================================================
    /** Las herramientas elegidas, para entrar directamente en una. */
    class StartComponent::ToolsPage final : public juce::Component
    {
    public:
        explicit ToolsPage (StartComponent& o) : owner (o)
        {
            chooseButton.setButtonText (u ("Elegir herramientas..."));
            chooseButton.setIcon (ui::Icon::sliders);
            chooseButton.setTooltip (u ("Qué herramientas se ven en el programa"));
            chooseButton.onClick = [this]
            {
                ToolPicker::show (chosenTools (owner.host.settings), &owner, [safe = juce::Component::SafePointer<ToolsPage> (this)] (const juce::StringArray& ids)
                {
                    if (safe == nullptr)
                        return;
                    setChosenTools (safe->owner.host.settings, ids);
                    safe->refresh();
                    if (safe->owner.host.toolsChanged)
                        safe->owner.host.toolsChanged();
                });
            };
            addAndMakeVisible (chooseButton);
            viewport.setViewedComponent (&holder, false);
            viewport.setScrollBarsShown (true, false);
            viewport.setScrollBarThickness (8);
            addAndMakeVisible (viewport);
            refresh();
        }

        void refresh()
        {
            sections.clear();
            const auto chosen = chosenTools (owner.host.settings);
            for (const auto group : { ToolGroup::produce, ToolGroup::audio, ToolGroup::perform })
            {
                Section s;
                ui::styleSectionHeader (*s.title, groupName (group));
                for (const auto& t : tools())
                    if (t.group == group && chosen.contains (t.id))
                    {
                        auto card = std::make_unique<ChoiceCard> (t.icon, u (t.title), u (t.subtitle));
                        card->onClick = [this, id = juce::String (t.id)]
                        {
                            LaunchRequest request;
                            request.kind = LaunchRequest::Kind::tool;
                            request.tool = id;
                            owner.launch (request);
                        };
                        holder.addAndMakeVisible (*card);
                        s.cards.push_back (std::move (card));
                    }
                if (s.cards.empty())
                    continue;
                holder.addAndMakeVisible (*s.title);
                sections.push_back (std::move (s));
            }
            resized();
        }

        void paint (juce::Graphics& g) override
        {
            drawTitle (g, getLocalBounds().withHeight (62).withTrimmedRight (240), u ("Herramientas"), u ("Entra directamente en la que necesites, sin abrir una canción."));
        }

        void resized() override
        {
            auto area = getLocalBounds();
            chooseButton.setBounds (area.removeFromTop (68).removeFromRight (220).withSizeKeepingCentre (220, 34));
            viewport.setBounds (area);
            const int width = area.getWidth() - 12;
            const int columns = width >= 740 ? 3 : 2;
            int y = 0;
            for (auto& s : sections)
            {
                s.title->setBounds (0, y, width, 28);
                y += 32;
                y += layOutGrid (s.cards, { 0, y, width, 0 }, columns, 74, 8) + 16;
            }
            holder.setSize (width, std::max (1, y));
        }

    private:
        struct Section
        {
            std::unique_ptr<juce::Label> title = std::make_unique<juce::Label>();
            std::vector<std::unique_ptr<ChoiceCard>> cards;
        };
        StartComponent& owner;
        ui::IconTextButton chooseButton;
        juce::Component holder;
        juce::Viewport viewport;
        std::vector<Section> sections;
    };

    // =====================================================================================
    /** La primera vez: idioma, para qué, de qué programa y con qué suena. */
    class StartComponent::SetupPage final : public juce::Component
    {
    public:
        explicit SetupPage (StartComponent& o) : owner (o), settings (o.host.settings), changingLanguage (o.host.programOpen == nullptr || ! o.host.programOpen())
        {
            if (changingLanguage)
                steps.push_back (Step::language);
            steps.insert (steps.end(), { Step::purpose, Step::program, Step::sound });

            // --- Idioma: cada uno en el suyo
            languages.push_back (std::make_unique<ChoiceCard> (ui::Icon::globe, juce::String::fromUTF8 ("Español"), juce::String::fromUTF8 ("Menús, ayuda y curso en español")));
            languages.push_back (std::make_unique<ChoiceCard> (ui::Icon::globe, "English", "Menus, help and course in English"));
            for (size_t i = 0; i < languages.size(); ++i)
            {
                languages[i]->setToggleState ((i == 1) == languageIsEnglish (settings), juce::dontSendNotification);
                languages[i]->onClick = [this, i]
                {
                    const auto wanted = i == 1 ? i18n::Language::english : i18n::Language::spanish;
                    if (wanted != i18n::getLanguage() && owner.host.changeLanguage)
                        owner.host.changeLanguage (wanted);
                };
                addChildComponent (*languages[i]);
            }

            // --- Para qué
            chosenToolIds = chosenTools (settings);
            const bool everything = chosenToolIds.size() == allChoosableTools().size();
            const auto alreadyIn = everything ? juce::StringArray() : profilesIn (chosenToolIds);
            for (const auto& p : profiles())
            {
                auto card = std::make_unique<ChoiceCard> (p.icon, u (p.name), u (p.description));
                card->setClickingTogglesState (true);
                card->setToggleState (alreadyIn.contains (p.id), juce::dontSendNotification);
                card->onClick = [this] { purposeChanged (false); };
                addChildComponent (*card);
                purposes.push_back (std::move (card));
            }
            auto all = std::make_unique<ChoiceCard> (ui::Icon::home, u ("Todo"), u ("Todas las herramientas a la vista. Siempre puedes quitar las que no uses."));
            all->setClickingTogglesState (true);
            all->setToggleState (everything, juce::dontSendNotification);
            all->onClick = [this] { purposeChanged (true); };
            addChildComponent (*all);
            purposes.push_back (std::move (all));
            pickButton.setButtonText (u ("Elegir una a una..."));
            pickButton.onClick = [this]
            {
                ToolPicker::show (chosenToolIds, &owner, [safe = juce::Component::SafePointer<SetupPage> (this)] (const juce::StringArray& ids)
                {
                    if (safe != nullptr)
                        safe->setTools (ids);
                });
            };
            addChildComponent (pickButton);
            toolsText.setFont (ui::makeFont (14.0f));
            toolsText.setColour (juce::Label::textColourId, ui::Colours::text);
            toolsText.setMinimumHorizontalScale (1.0f);
            toolsText.setJustificationType (juce::Justification::topLeft);
            addChildComponent (toolsText);
            setTools (chosenToolIds);

            // --- De qué programa
            const auto addSchemes = [this] (keys::Family family, std::vector<std::unique_ptr<ChoiceCard>>& cards)
            {
                const auto& list = keys::schemes (family);
                for (size_t i = 0; i < list.size(); ++i)
                {
                    const auto& s = list[i];
                    const bool own = juce::String (s.id) == "classic";
                    auto card = std::make_unique<ChoiceCard> (ui::Icon::none, own ? u ("Ninguno: las de AudioMasterTool") : juce::String (s.name), describe (family, i));
                    card->setToggleState (juce::String (s.id) == keys::shortcuts().getScheme (family).id, juce::dontSendNotification);
                    card->onClick = [this, family, i] { choose (family, i); };
                    addChildComponent (*card);
                    cards.push_back (std::move (card));
                }
            };
            addSchemes (keys::Family::daw, daws);
            addSchemes (keys::Family::dj, djs);
            ui::styleSectionHeader (djTitle, "Y en la mesa de DJ, como en");
            addChildComponent (djTitle);
            allKeysButton.setButtonText (u ("Ver y cambiar todas las teclas..."));
            allKeysButton.onClick = [this] { applyShortcuts(); keys::ShortcutsPanel::showWindow (wantsStudio() ? "studio" : "dj"); };
            addChildComponent (allKeysButton);

            // --- Botones
            skipButton.setButtonText (u ("Saltar"));
            skipButton.setTooltip (u ("Dejarlo como está. Se puede volver desde Ajustes"));
            skipButton.onClick = [this] { owner.finishSetup(); };
            backButton.setButtonText (u ("Atrás"));
            backButton.onClick = [this] { show (current - 1); };
            nextButton.onClick = [this] { next(); };
            ui::setPrimary (nextButton);
            for (auto* b : { &skipButton, &backButton, &nextButton })
                addAndMakeVisible (*b);
            show (0);
        }

        int getNumSteps() const { return static_cast<int> (steps.size()); }
        int getStep() const { return current; }
        juce::String stepName (int i) const
        {
            switch (steps[static_cast<size_t> (i)])
            {
                case Step::language: return u ("Idioma");
                case Step::purpose:  return u ("Qué vas a hacer");
                case Step::program:  return u ("Cómo trabajas");
                case Step::sound:    return u ("Sonido");
            }
            return {};
        }

        void paint (juce::Graphics& g) override
        {
            const auto title = getLocalBounds().withHeight (62);
            switch (steps[static_cast<size_t> (current)])
            {
                case Step::language:
                    drawTitle (g, title, juce::String::fromUTF8 ("Idioma · Language"), juce::String::fromUTF8 ("Se puede cambiar después en Ajustes. / You can change it later in Settings."));
                    break;
                case Step::purpose:
                    drawTitle (g, title, u ("¿Qué vas a hacer?"), u ("Marca una o varias. Solo verás las herramientas que necesitas."));
                    break;
                case Step::program:
                    drawTitle (g, title, u ("¿Qué programa conoces?"), u ("Los atajos de teclado y el sitio de los paneles serán los suyos, o lo más parecido."));
                    break;
                case Step::sound:
                    drawTitle (g, title, u ("¿Por dónde suena?"), u ("Tu tarjeta de sonido y su entrada. Con ASIO o Windows Audio exclusivo hay menos retardo."));
                    break;
            }
        }

        void resized() override
        {
            auto area = getLocalBounds();
            auto buttons = area.removeFromBottom (38);
            skipButton.setBounds (buttons.removeFromLeft (110));
            nextButton.setBounds (buttons.removeFromRight (150));
            buttons.removeFromRight (8);
            backButton.setBounds (buttons.removeFromRight (110));
            area.removeFromBottom (14);
            area.removeFromTop (72);

            layOutGrid (languages, area, 2, 84, 12);
            {
                auto a = area;
                a.removeFromTop (layOutGrid (purposes, a, 2, 84, 10) + 16);
                auto line = a.removeFromTop (34);
                pickButton.setBounds (line.removeFromRight (190));
                toolsText.setBounds (a.withTop (line.getY()).withTrimmedRight (200).withHeight (std::min (90, area.getBottom() - line.getY())));
            }
            {
                auto a = area;
                auto last = a.removeFromBottom (34);
                allKeysButton.setBounds (last.removeFromLeft (270));
                a.removeFromBottom (10);
                const bool dj = wantsDj(), studio = wantsStudio();
                const int available = a.getHeight() - (dj && studio ? 48 : 0);
                const int rowsNeeded = (studio ? 4 : 0) + (dj ? 1 : 0);
                const int h = juce::jlimit (60, 78, rowsNeeded > 0 ? available / rowsNeeded - 8 : 90);
                if (studio)
                    a.removeFromTop (layOutGrid (daws, a, 2, h, 8) + 14);
                if (dj)
                {
                    if (studio)
                        djTitle.setBounds (a.removeFromTop (28));
                    layOutGrid (djs, a, 3, h, 8);
                }
            }
            if (selector != nullptr)
            {
                soundView.setBounds (area);
                selector->setSize (std::min (720, area.getWidth() - 14), std::max (selector->getHeight(), 300));
            }
        }

    private:
        enum class Step { language, purpose, program, sound };

        bool wantsStudio() const { return chosenToolIds.contains ("studio"); }
        bool wantsDj() const { return chosenToolIds.contains ("dj"); }

        /** Dónde están las cosas en ese programa y tres teclas que se reconocen. */
        static juce::String describe (keys::Family family, size_t index)
        {
            juce::StringArray parts;
            const auto add = [&parts, index] (const char* name, const char* area, const char* command)
            {
                if (const auto k = keyIn (index, area, command); k.isNotEmpty())
                    parts.add (u (name) + " " + k);
            };
            if (family == keys::Family::dj)
            {
                add ("Plato A:", "dj", "a.play");
                add ("CUE:", "dj", "a.cue");
                add ("Plato B:", "dj", "b.play");
                return parts.joinIntoString (u (" · "));
            }
            const auto& s = keys::schemes (family)[index];
            add ("Grabar:", "studio", "record");
            add ("Dividir:", "studio", "split");
            add ("Duplicar:", "studio", "duplicate");
            return parts.joinIntoString (u (" · ")) + "\n" + (s.browserLeft ? u ("Explorador a la izquierda") : u ("Explorador a la derecha"))
                   + u (" · ") + (s.transportTop ? u ("transporte arriba") : u ("transporte abajo"));
        }

        void purposeChanged (bool everything)
        {
            auto& all = *purposes.back();
            if (everything)
            {
                all.setToggleState (true, juce::dontSendNotification);
                for (size_t i = 0; i + 1 < purposes.size(); ++i)
                    purposes[i]->setToggleState (false, juce::dontSendNotification);
                setTools (allChoosableTools());
                return;
            }
            juce::StringArray ids;
            for (size_t i = 0; i + 1 < purposes.size(); ++i)
                if (purposes[i]->getToggleState())
                    ids.add (profiles()[i].id);
            all.setToggleState (ids.isEmpty(), juce::dontSendNotification);
            setTools (ids.isEmpty() ? allChoosableTools() : toolsOfProfiles (ids));
        }

        void setTools (const juce::StringArray& ids)
        {
            chosenToolIds = ids;
            juce::StringArray names;
            for (const auto& t : tools())
                if (ids.contains (t.id))
                    names.add (u (t.title));
            toolsText.setText (u ("Se verán: ") + names.joinIntoString (", ") + ".", juce::dontSendNotification);
        }

        void choose (keys::Family family, size_t index)
        {
            auto& cards = family == keys::Family::daw ? daws : djs;
            for (size_t i = 0; i < cards.size(); ++i)
                cards[i]->setToggleState (i == index, juce::dontSendNotification);
        }

        void applyShortcuts()
        {
            const auto apply = [] (keys::Family family, const std::vector<std::unique_ptr<ChoiceCard>>& cards)
            {
                for (size_t i = 0; i < cards.size(); ++i)
                    if (const juce::String id (keys::schemes (family)[i].id); cards[i]->getToggleState() && id != keys::shortcuts().getScheme (family).id)
                        keys::shortcuts().setScheme (family, id);      // si es el mismo, se respetan las teclas cambiadas
            };
            apply (keys::Family::daw, daws);
            apply (keys::Family::dj, djs);
        }

        void next()
        {
            if (steps[static_cast<size_t> (current)] == Step::purpose)
            {
                setChosenTools (settings, chosenToolIds);
                if (owner.host.toolsChanged)
                    owner.host.toolsChanged();
            }
            if (steps[static_cast<size_t> (current)] == Step::program)
                applyShortcuts();
            int to = current + 1;
            if (to < getNumSteps() && steps[static_cast<size_t> (to)] == Step::program && ! wantsStudio() && ! wantsDj())
                ++to;
            if (to >= getNumSteps())
                owner.finishSetup();
            else
                show (to);
        }

        void show (int step)
        {
            current = juce::jlimit (0, getNumSteps() - 1, step);
            if (steps[static_cast<size_t> (current)] == Step::program && ! wantsStudio() && ! wantsDj() && current > 0)
                --current;
            const auto s = steps[static_cast<size_t> (current)];
            if (s == Step::sound && selector == nullptr)
            {
                selector = std::make_unique<juce::AudioDeviceSelectorComponent> (owner.host.engine().getDeviceManager(), 0, 16, 0, 8, false, false, true, false);
                selector->setItemHeight (28);
                soundView.setViewedComponent (selector.get(), false);
                soundView.setScrollBarsShown (true, false);
                addChildComponent (soundView);
            }
            const auto setVisible = [] (auto& cards, bool visible) { for (auto& c : cards) c->setVisible (visible); };
            setVisible (languages, s == Step::language);
            setVisible (purposes, s == Step::purpose);
            pickButton.setVisible (s == Step::purpose);
            toolsText.setVisible (s == Step::purpose);
            setVisible (daws, s == Step::program && wantsStudio());
            setVisible (djs, s == Step::program && wantsDj());
            djTitle.setVisible (s == Step::program && wantsDj() && wantsStudio());
            allKeysButton.setVisible (s == Step::program);
            soundView.setVisible (s == Step::sound);
            backButton.setVisible (current > 0);
            nextButton.setButtonText (current == getNumSteps() - 1 ? u ("Empezar") : u ("Siguiente"));
            resized();
            repaint();
            owner.repaint();
        }

        StartComponent& owner;
        juce::PropertiesFile& settings;
        const bool changingLanguage;           // con el programa abierto, el idioma se cambia en Ajustes (hay que reiniciar)
        std::vector<Step> steps;
        int current = 0;
        std::vector<std::unique_ptr<ChoiceCard>> languages, purposes, daws, djs;
        juce::StringArray chosenToolIds;
        juce::Label toolsText, djTitle;
        juce::TextButton pickButton, allKeysButton, skipButton, backButton, nextButton;
        juce::Viewport soundView;
        std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    };

    // =====================================================================================
    StartComponent::StartComponent (StartHost h, bool runSetup)
        : host (std::move (h))
    {
        struct Item { const char* text; ui::Icon icon; std::function<void()> action; };
        const auto openTool = [this] (const char* id)
        {
            LaunchRequest request;
            request.kind = LaunchRequest::Kind::tool;
            request.tool = id;
            launch (request);
        };
        const std::vector<Item> items {
            { "Canciones", ui::Icon::studio, [this] { showPage (Page::songs); } },
            { "Herramientas", ui::Icon::home, [this] { showPage (Page::tools); } },
            { "Aprender", ui::Icon::learn, [openTool] { openTool ("learn"); } },
            { "Ayuda", ui::Icon::help, [openTool] { openTool ("help"); } },
            { "Atajos de teclado", ui::Icon::piano, [] { keys::ShortcutsPanel::showWindow ("studio"); } },
            { "Configuración inicial", ui::Icon::gear, [this] { startSetup(); } },
        };
        for (const auto& i : items)
        {
            auto b = std::make_unique<ui::NavButton> (u (i.text), i.icon);
            b->onClick = i.action;
            addAndMakeVisible (*b);
            nav.push_back (std::move (b));
        }

        showAtStart.setButtonText (u ("Enseñar esta pantalla al abrir el programa"));
        showAtStart.onClick = [this] { setShowStartScreen (host.settings, showAtStart.getToggleState()); };
        enterButton.onClick = [this] { launch ({}); };
        continueButton.setIcon (ui::Icon::play);
        ui::setPrimary (continueButton);
        continueButton.onClick = [this]
        {
            LaunchRequest request;
            request.kind = LaunchRequest::Kind::continueLast;
            launch (request);
        };
        for (auto* c : std::initializer_list<juce::Component*> { &showAtStart, &enterButton, &continueButton })
            addAndMakeVisible (*c);

        songs = std::make_unique<SongsPage> (*this);
        toolPage = std::make_unique<ToolsPage> (*this);
        addChildComponent (*songs);
        addChildComponent (*toolPage);
        setSize (1080, 700);
        refresh();
        if (runSetup)
            startSetup();
        else
            showPage (Page::songs);
    }

    StartComponent::~StartComponent() = default;

    void StartComponent::refresh()
    {
        songs->refresh();
        toolPage->refresh();
        showAtStart.setToggleState (showStartScreen (host.settings), juce::dontSendNotification);
        const bool open = host.programOpen != nullptr && host.programOpen();
        const auto last = lastSong (host.settings);
        enterButton.setButtonText (open ? u ("Volver al programa") : u ("Entrar sin abrir una canción"));
        continueButton.setButtonText (u ("Seguir con «") + last.getFileName() + u ("»"));
        continueButton.setVisible (page != Page::setup && last != juce::File() && ! open);
        resized();
    }

    void StartComponent::startSetup()
    {
        setup = std::make_unique<SetupPage> (*this);
        addAndMakeVisible (*setup);
        showPage (Page::setup);
    }

    void StartComponent::finishSetup()
    {
        host.settings.setValue (setupKey, true);
        host.settings.saveIfNeeded();
        showPage (Page::songs);
        refresh();
        // Lo ha pedido un botón de dentro
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<StartComponent> (this)]
        {
            if (safe != nullptr && safe->page != Page::setup)
                safe->setup.reset();
        });
    }

    void StartComponent::showPage (Page p)
    {
        page = p;
        songs->setVisible (page == Page::songs);
        toolPage->setVisible (page == Page::tools);
        if (setup != nullptr)
            setup->setVisible (page == Page::setup);
        for (auto& b : nav)
            b->setVisible (page != Page::setup);
        nav[0]->setToggleState (page == Page::songs, juce::dontSendNotification);
        nav[1]->setToggleState (page == Page::tools, juce::dontSendNotification);
        for (auto* c : std::initializer_list<juce::Component*> { &showAtStart, &enterButton })
            c->setVisible (page != Page::setup);
        refresh();
        repaint();
    }

    void StartComponent::launch (LaunchRequest request)
    {
        if (busy || host.launch == nullptr)
            return;
        // El botón que lo pide no debe desaparecer mientras se le atiende
        juce::MessageManager::callAsync ([run = host.launch, request] { run (request); });
    }

    void StartComponent::setBusy (bool nowBusy)
    {
        busy = nowBusy;
        setEnabled (! busy);
        repaint();
    }

    void StartComponent::paint (juce::Graphics& g)
    {
        ui::drawPageBackground (g, getLocalBounds().toFloat());
        const auto side = sideArea.toFloat();
        g.setColour (ui::Colours::sidebar);
        g.fillRect (side);
        g.setColour (ui::Colours::brass.withAlpha (0.04f));
        g.fillPath (ui::makeGearPath ({ side.getX() + 30.0f, side.getBottom() - 20.0f }, 120.0f, 14, 0.12f, 0.5f));
        g.setColour (ui::Colours::brass.withAlpha (0.4f));
        g.fillRect (side.getRight() - 1.0f, side.getY(), 1.0f, side.getHeight());

        auto brand = sideArea.withHeight (96).reduced (16, 20).toFloat();
        const auto emblem = brand.removeFromLeft (40.0f).withSizeKeepingCentre (40.0f, 40.0f);
        const auto gear = ui::makeGearPath (emblem.getCentre(), 19.0f, 10, 0.2f, 0.42f);
        g.setGradientFill (ui::brassGradient (emblem));
        g.fillPath (gear);
        ui::drawLamp (g, emblem.withSizeKeepingCentre (14.0f, 14.0f), ui::Colours::amber, 1.0f);
        brand.removeFromLeft (10.0f);
        ui::drawBrassText (g, "AudioMaster", brand.removeFromTop (30.0f), ui::titleFont (19.0f), juce::Justification::bottomLeft);
        g.setColour (ui::Colours::textDim);
        g.setFont (ui::makeFont (12.0f, true).withExtraKerningFactor (0.2f));
        g.drawText ("TOOL  v" JUCE_APPLICATION_VERSION_STRING, brand, juce::Justification::topLeft);

        if (page == Page::setup && setup != nullptr)
        {
            // Por dónde se va
            auto rows = sideArea.withTrimmedTop (112).reduced (18, 0);
            for (int i = 0; i < setup->getNumSteps(); ++i)
            {
                auto row = rows.removeFromTop (42).toFloat();
                const bool now = i == setup->getStep(), done = i < setup->getStep();
                const auto lamp = row.removeFromLeft (24.0f).withSizeKeepingCentre (22.0f, 22.0f);
                g.setColour (now ? ui::Colours::amber : done ? ui::Colours::verdigris : ui::Colours::outline);
                g.fillEllipse (lamp);
                g.setColour (now || done ? ui::Colours::textOnBrass : ui::Colours::textDim);
                g.setFont (ui::makeFont (13.0f, true));
                g.drawText (juce::String (i + 1), lamp, juce::Justification::centred);
                row.removeFromLeft (12.0f);
                g.setColour (now ? ui::Colours::text : ui::Colours::textDim);
                g.setFont (ui::makeFont (15.5f, now));
                g.drawText (setup->stepName (i), row, juce::Justification::centredLeft);
            }
        }
        else
        {
            g.setColour (ui::Colours::brassDark.withAlpha (0.6f));
            g.fillRect (footerArea.withHeight (1));
        }
    }

    void StartComponent::paintOverChildren (juce::Graphics& g)
    {
        if (! busy)
            return;
        g.fillAll (ui::Colours::background.withAlpha (0.8f));
        ui::drawGlowText (g, u ("Abriendo..."), getLocalBounds().toFloat().withSizeKeepingCentre (500.0f, 60.0f), ui::titleFont (30.0f), ui::Colours::amber, juce::Justification::centred);
    }

    void StartComponent::resized()
    {
        if (songs == nullptr || toolPage == nullptr)
            return;
        auto area = getLocalBounds();
        sideArea = area.removeFromLeft (sideWidth);
        auto side = sideArea.withTrimmedTop (104);
        for (size_t i = 0; i < nav.size(); ++i)
        {
            if (i == 2 || i == 4)
                side.removeFromTop (14);
            nav[i]->setBounds (side.removeFromTop (44).reduced (6, 1));
        }
        if (setup != nullptr)
            setup->setBounds (area.reduced (28, 20));
        footerArea = area.removeFromBottom (footerHeight);
        auto line = footerArea.reduced (28, 14);
        if (continueButton.isVisible())
        {
            const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (ui::makeFont (15.0f, true), continueButton.getButtonText())) + 70;
            continueButton.setBounds (line.removeFromRight (juce::jlimit (160, 280, w)));
            line.removeFromRight (10);
        }
        enterButton.setBounds (line.removeFromRight (230));
        line.removeFromRight (10);
        showAtStart.setBounds (line);
        const auto content = area.reduced (28, 0).withTrimmedTop (20).withTrimmedBottom (14);
        songs->setBounds (content);
        toolPage->setBounds (content);
    }
}
